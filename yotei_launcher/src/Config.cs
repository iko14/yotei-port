using System.Globalization;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Yotei;

/// config.json, the one file for launcher and emulator. Keys that nobody here knows stay as they are.
public static class Config
{
    // The name of a setting in Settings, and its place in the file.
    static readonly (string Key, string Path)[] Places =
    [
        ("updateDir", "game.updateFolder"), ("language", "game.language"), ("skipIntro", "game.skipIntro"),
        ("fullscreen", "display.fullscreen"), ("hdr", "display.hdr"), ("stretch", "display.stretch"), ("presentMode", "display.presentMode"), ("gpu", "display.gpu"), ("flipTicks", "display.flipTicks"), ("maxFps", "display.maxFps"), ("overlay", "display.overlay"),
        ("dlssDir", "upscaling.dlss.folder"), ("dlssPreset", "upscaling.dlss.preset"), ("fsrDir", "upscaling.fsr.folder"),
        ("frameGen", "upscaling.frameGeneration.enabled"), ("frameGenMax", "upscaling.frameGeneration.maxPercent"),
        ("rayTracing", "graphics.rayTracing"), ("textureSkip", "graphics.skipTextureLevels"),
        ("asyncCompute", "graphics.asyncCompute"), ("tessellation", "graphics.tessellation"), ("lastParticleCount", "graphics.lastParticleCount"), ("occlusionQueries", "graphics.occlusionQueries"), ("backgroundShaders", "shaders.background"),
        ("asyncEarlyLabels", "advanced.asyncEarlyLabels"), ("upscaleGuard", "advanced.upscaleGuard"), ("fastImageClears", "advanced.fastImageClears"), ("narrowImageStages", "advanced.narrowImageStages"),
        ("skipEmptySubmits", "advanced.skipEmptySubmits"), ("loadInPlace", "advanced.loadInPlace"), ("emitterLoads", "advanced.emitterLoads"), ("rayTracingEarly", "advanced.rayTracingEarly"),
        ("uniformDescriptors", "advanced.uniformDescriptors"), ("vectorLoads", "advanced.vectorLoads"), ("drawSpin", "advanced.drawSpin"), ("protectGapPages", "advanced.protectGapPages"), ("uploadGapPages", "advanced.uploadGapPages"),
        ("chunks", "advanced.chunks"),
        ("shaderThreads", "shaders.threads"), ("compile", "shaders.pauseOnCompile.mode"),
        ("waitWords", "shaders.pauseOnCompile.auto.waitWords"), ("drawWords", "shaders.pauseOnCompile.auto.drawWords"), ("sumWords", "shaders.pauseOnCompile.auto.sumWords"),
        ("leaveOutDraws", "shaders.pauseOnCompile.auto.leaveOutDraws"), ("skipNonPausing", "shaders.pauseOnCompile.auto.skipNonPausing"),
        ("audio", "audio.output"), ("audio3d", "audio.3d"),
        ("vibration", "controller.vibration"), ("speaker", "controller.speakerVolume"),
        ("trophyNotice", "trophies.notifications"), ("trophySeconds", "trophies.seconds"),
        ("amdCpu", "cpu.amd"),
        ("emulatorExe", "launcher.emulator"), ("checkUpdates", "launcher.checkUpdates"), ("suggested", "launcher.suggested"), ("scale", "launcher.scale"), ("detail", "launcher.detail"),
        ("fps", "launcher.fps"), ("patches", "launcher.patches"), ("mouseLook", "launcher.mouseLook"), ("lightColor", "launcher.lightColor"),
        ("backup", "launcher.backup"), ("minimize", "launcher.minimize"), ("above", "launcher.morePriority"),
    ];
    // What the launcher has no switch for: only written when missing, so an edit by hand stays.
    static readonly (string Path, bool On)[] Usual =
        [("graphics.readbackLinearImages", true), ("shaders.cache", true), ("shaders.list", true), ("shaders.readAhead", true)];

    /// Null when this is no JSON object. Comments and commas too many are fine; of a key that is there twice the last one counts.
    public static JsonObject? Parse(string text)
    {
        static JsonNode? Node(JsonElement e)
        {
            if (e.ValueKind == JsonValueKind.Null) return null;
            if (e.ValueKind == JsonValueKind.Array) return new JsonArray(e.EnumerateArray().Select(Node).ToArray());
            if (e.ValueKind != JsonValueKind.Object) return JsonValue.Create(e.Clone());
            var all = new JsonObject();
            foreach (var p in e.EnumerateObject()) all[p.Name] = Node(p.Value);
            return all;
        }
        try
        {
            using var doc = JsonDocument.Parse(text, new() { CommentHandling = JsonCommentHandling.Skip, AllowTrailingCommas = true });
            return Node(doc.RootElement) as JsonObject;
        }
        catch (JsonException) { return null; }
    }

    public static string Text(JsonObject json)
    {
        using var stream = new MemoryStream();
        using (var writer = new Utf8JsonWriter(stream, new JsonWriterOptions { Indented = true, Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping })) json.WriteTo(writer);
        return Encoding.UTF8.GetString(stream.ToArray());
    }

    static JsonNode? Get(JsonObject from, string path)
    {
        JsonNode? at = from;
        foreach (var part in path.Split('.')) at = (at as JsonObject)?[part];
        return at;
    }
    /// FSR 4 in place of the game's FSR 3. Null: the file says nothing about it.
    public static bool? Fsr4(JsonObject from) => Get(from, "upscaling.fsr.enabled")?.GetValueKind() switch { JsonValueKind.True => true, JsonValueKind.False => false, _ => null };
    public static string Fsr4Model(JsonObject from) => Word(Get(from, "upscaling.fsr.model")) ?? "";
    /// The lite model is what was tested. An edit by hand stays.
    public static void UseFsr4(JsonObject to)
    {
        if (to["upscaling"]?["fsr"] is not JsonObject fsr || Fsr4(to) != null) return;
        fsr["enabled"] = true;
        if (Fsr4Model(to) == "") fsr["model"] = "int8-lite";
    }
    /// Without it other pictures shine through moving things on AMD's cards. An edit by hand stays.
    public static void UseImageFills(JsonObject to)
    {
        if (to["environment"] is not JsonObject) to["environment"] = new JsonObject();
        if (to["environment"]!["KYTY_IMAGE_FILLS"] == null) to["environment"]!["KYTY_IMAGE_FILLS"] = "1";
    }
    static string? Word(JsonNode? node) => node?.GetValueKind() == JsonValueKind.String ? node.GetValue<string>() : null;

    public static Settings Read(JsonObject from)
    {
        var flat = new JsonObject();
        foreach (var (key, path) in Places) flat[key] = Get(from, path)?.DeepClone();
        // A file made by hand is somebody's choice: no suggestion over it.
        if (Get(from, "launcher.suggested") == null) flat["suggested"] = true;
        flat["gameDir"] = Word(Get(from, "game.folder"));
        flat["output"] = $"{Get(from, "display.width")}x{Get(from, "display.height")}";
        if (Get(from, "upscaling.dlss.enabled")?.GetValueKind() == JsonValueKind.False) flat["upscaler"] = "game";
        if (Word(Get(from, "controller.lightColor")) is { Length: > 0 } color) { flat["lightMode"] = "mine"; flat["lightColor"] = color; }
        // 0 leaves it to the emulator: one less than the processor has.
        if (flat["shaderThreads"]?.ToString() == "0") flat["shaderThreads"] = Math.Max(1.0, Environment.ProcessorCount - 1);
        flat["logs"] = Logs(from);
        flat["extra"] = Extra(from);

        if (Get(from, "controller.keymap") is not JsonObject map) return Settings.Parse(flat);
        // Without any key the emulator uses its own layout, with one it uses only what is there.
        foreach (var (table, front, off) in new[] { ("keys", "", "Keyboard"), ("padKeys", "Pad:", "Pad") })
            if (map.ContainsKey(off) || Logic.Controls.Any(c => map.ContainsKey(front + c.Id)))
                flat[table] = new JsonObject(Logic.Controls.Select(c => KeyValuePair.Create<string, JsonNode?>(c.Id, map[front + c.Id]?.DeepClone() ?? "")));
        if (double.TryParse(map["MouseSensitivity"]?.ToString(), NumberStyles.Float, CultureInfo.InvariantCulture, out var speed) && double.IsFinite(speed)) flat["mouseSpeed"] = speed;
        // "auto" was worked out at the last start, so the entry says nothing then.
        var look = Word(map["MouseLook"]) == "On";
        if (Word(flat["mouseLook"]) != "auto") flat["mouseLook"] = look ? "always" : flat["mouseLook"] == null ? "auto" : "never";
        return Settings.Parse(flat);
    }

    static bool Logs(JsonObject from) => Word(Get(from, "log.output")) is not (null or "Silent");
    static string Extra(JsonObject from) => string.Join(" ", (Get(from, "arguments") as JsonArray ?? []).Select(a => a?.ToString() ?? "").Select(a => a == "" || a.Any(char.IsWhiteSpace) ? $"\"{a}\"" : a));

    /// gameDir: where the game really is, or "" when it is not there yet.
    public static void Write(JsonObject to, Settings s, string gameDir, bool padConnected)
    {
        void Put(string path, JsonNode? value)
        {
            var parts = path.Split('.');
            var at = to;
            foreach (var part in parts[..^1]) { if (at[part] is not JsonObject) at[part] = new JsonObject(); at = at[part]!.AsObject(); }
            at[parts[^1]] = value;
        }
        void Missing(string path, JsonNode value) { if (Get(to, path) == null) Put(path, value); }

        Missing("version", 1);
        Put("game.folder", gameDir != "" ? gameDir : s.GameDir != "" ? s.GameDir : "game");
        Put("game.patch", "game_patch.json");
        var output = Logic.OutputOf(s);
        Put("display.width", output.W);
        Put("display.height", output.H);
        // The pointer goes along with full screen, unless somebody set it by hand.
        if (Get(to, "display.hideCursor") == null || (Get(to, "display.fullscreen")?.GetValueKind() == JsonValueKind.True) != s.Fullscreen) Put("display.hideCursor", s.Fullscreen);
        Put("upscaling.dlss.enabled", s.Upscaler == "dlss");
        var flat = s.ToNode();
        foreach (var (key, path) in Places) Put(path, flat[key]?.DeepClone());
        foreach (var (path, on) in Usual) Missing(path, on);
        Put("controller.lightColor", s.LightMode == "mine" ? s.LightColor : "");

        var old = Get(to, "controller.keymap") as JsonObject;
        var map = new JsonObject();
        foreach (var entry in Logic.Keymap(s, Logic.MouseLookOn(s, padConnected))) { var cut = entry.IndexOf('='); map[entry[..cut]] = entry[(cut + 1)..]; }
        foreach (var (id, value) in old ?? []) if (!Mine(id)) map[id] = value?.DeepClone();
        Put("controller.keymap", map);

        if (Get(to, "log.output") == null || Logs(to) != s.Logs) { Put("log.output", s.Logs ? "File" : "Silent"); Put("log.performance", s.Logs); }
        Missing("log.file", "_kyty.txt");
        if (Get(to, "arguments") is not JsonArray || Extra(to) != s.Extra) Put("arguments", new JsonArray(Logic.SplitArgs(s.Extra).Select(a => (JsonNode?)a).ToArray()));
    }
    static bool Mine(string id) => id is "Keyboard" or "Pad" or "MouseSensitivity" or "MouseLook" || Logic.Controls.Any(c => id == c.Id || id == "Pad:" + c.Id);
}
