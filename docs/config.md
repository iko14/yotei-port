# config.json

One file holds the settings of the emulator and the launcher. The emulator reads `config.json` in its working directory, or the file given with `--config <file>`. With a game set there, or a game in the folder `game`, it starts without any option.

Later sources win:

1. built-in defaults
2. `config.json`
3. environment variables named `KYTY_...`
4. the command line

An option without a value can also be turned off on the command line: `--no-fullscreen`, `--no-shader-cache`. `--splash` and `--trophy-notifications` undo `--no-splash` and `--no-trophy-notifications`. `kyty_emulator --help` lists all options.

## Rules

- Every setting is optional. `""` means "not set".
- Relative paths count from the folder of `config.json`.
- In paths, write `/` or `\\`, not a single `\`.
- Unknown settings give one warning and are left out.
- A wrong value stops the start with exit code 1 and names the setting.

## Example with every setting

These are the launcher's settings, not the built-in defaults.

```json
{
  "version": 1,
  "game": { "folder": "game", "updateFolder": "", "patch": "game_patch.json", "addContentFolder": "", "language": 1, "skipIntro": true, "userName": "Kyty" },
  "display": { "width": 2560, "height": 1440, "fullscreen": true, "hideCursor": true, "hdr": false, "stretch": false, "presentMode": "Mailbox", "gpu": -1, "vblankFrequency": 60, "flipTicks": 1, "maxFps": 0, "overlay": true },
  "upscaling": {
    "dlss": { "enabled": true, "folder": "", "preset": "" },
    "fsr": { "enabled": false, "model": "", "folder": "" },
    "frameGeneration": { "enabled": true, "maxPercent": 20 }
  },
  "graphics": { "rayTracing": true, "skipTextureLevels": 1, "readbackLinearImages": true, "asyncCompute": false, "tessellation": false, "occlusionQueries": false, "relaxedShaderFloat": false, "lastParticleCount": false },
  "advanced": {
    "asyncEarlyLabels": true, "upscaleGuard": 1, "fastImageClears": true, "narrowImageStages": true, "skipEmptySubmits": true, "loadInPlace": true, "emitterLoads": 3,
    "rayTracingEarly": true, "uniformDescriptors": true, "vectorLoads": true, "drawSpin": 100, "protectGapPages": 64, "uploadGapPages": 32
  },
  "shaders": {
    "cache": true, "list": true, "background": true, "onDemand": true, "threads": 8, "readAhead": true,
    "pauseOnCompile": { "mode": "auto", "auto": { "waitWords": 90000, "drawWords": 90000, "sumWords": 270000, "leaveOutDraws": true, "skipNonPausing": true } }
  },
  "audio": { "output": "TV", "3d": false, "microphone": "" },
  "controller": { "lightColor": "", "vibration": 100, "speakerVolume": 50, "keyboardPlayer": 0, "keymap": { "Square": "Mouse:Left", "Pad:Square": "West", "MouseLook": "On" } },
  "trophies": { "notifications": true, "seconds": 6 },
  "cpu": { "amd": false },
  "log": { "output": "Silent", "file": "_kyty.txt", "performance": false },
  "arguments": [],
  "environment": {},
  "launcher": {}
}
```

## Notes

| Setting | Meaning |
| --- | --- |
| `game.folder` | Game folder, ELF or ZArchive. Not set: the folder `game`, if it or the update folder holds `eboot.bin`. |
| `game.updateFolder` | Folder with the files of an update, laid out like the game folder, also `eboot.bin` and `sce_sys/param.json`. A file there is used in place of the game folder's; all others come from the game folder. It must exist, and is looked through once at the start. Also `--update-dir <folder>`. |
| `game.patch` | Patch file. It must exist. |
| `game.skipIntro` | Skips the emulator's splash screen and the game's logos and notices. |
| `display.presentMode` | `Fifo`, `Mailbox` or `Immediate`. |
| `display.gpu` | Number of the graphics card, `-1` for automatic. |
| `display.flipTicks` | How often in one vblank period a finished frame can be shown. `4` suits a 240 Hz screen: a late frame waits 4 ms and not 17 ms. The game keeps its own 60 Hz. Also `KYTY_FLIP_TICKS`. |
| `display.maxFps` | Shows no more frames per second than this, evenly spaced. `0`: no limit. Also `KYTY_MAX_FPS`. |
| `upscaling.dlss` | Runs DLSS in place of the game's FSR3. `preset`: a letter from `A` to `O`. |
| `upscaling.dlss.folder` | Folder with `nvngx_dlss.dll`. Not set: `dlss`, then the folder of `config.json`, then `dlss` next to the program. |
| `upscaling.fsr.enabled` | Runs AMD's FSR library, with FSR 4 where the card can, in place of the game's FSR3. Not together with `upscaling.dlss.enabled`. Off by default; also `KYTY_FSR4=1`. |
| `upscaling.fsr.model` | The model of FSR 4. `int8-lite`: the fastest. `int8` and `int8-rdna2`: larger and slower. `fp8`: only where the driver supports 8-bit floats. `fsr3`: the library's FSR 3 instead. Not set: the library's choice. Also `KYTY_FSR_MODEL`. |
| `upscaling.fsr.folder` | Folder with `amd_fidelityfx_loader_vk.dll`. Not set: `fsr`, then the folder of `config.json`, then `fsr` next to the program. |
| `graphics.lastParticleCount` | Only Ghost of Yotei 1.512. The game reads how many particles are alive in each effect and waits for the graphics card to know. `true` gives it the last finished count plus what was added since, so it does not wait; some effects still make it wait. Particles then stop or start again a few frames late. Off by default; also `KYTY_LAST_PARTICLE_COUNT=1`, and `2` waits as usual and compares the counts in the performance log. |
| `graphics.asyncCompute` | Runs the cloth work of Ghost of Yotei on a separate queue of the card, beside the picture. Off by default; also `KYTY_ASYNC_COMPUTE=1`. |
| `advanced` | Fine tuning of the emulator. The values above are the built-in ones and right for most; change them to look for a fault or to compare speed. |
| `advanced.asyncEarlyLabels` | Only with `graphics.asyncCompute`: lets the card wait for the separate queue, instead of the emulator. |
| `advanced.upscaleGuard` | Replaces broken numbers in what DLSS, FSR and frame generation are given; they can turn the scene black. `0`: off. `1`: in the motion vectors, once per frame. `2`: also in colour and exposure, slower. |
| `advanced.fastImageClears` | Clears images of the format R16G16 SNORM directly instead of loading them. |
| `advanced.narrowImageStages` | Lets the card wait for fewer stages between passes. `false`: the older, wider waits. |
| `advanced.skipEmptySubmits` | Sends no empty command lists to the card. |
| `advanced.loadInPlace` | Reads what only the processor wrote without waiting for the card. |
| `advanced.emitterLoads` | The same for the particle emitters of Ghost of Yotei 1.512. `0`: off, `1`: only the proven places, `3`: all. |
| `advanced.rayTracingEarly` | Treats ray tracing geometry as still again once it has not changed for a while. |
| `advanced.uniformDescriptors`, `advanced.vectorLoads` | Shorter shader code. A change builds shaders anew. |
| `advanced.drawSpin` | Microseconds a helper thread stays awake for the next draw, up to 100000. |
| `advanced.protectGapPages`, `advanced.uploadGapPages` | Memory pages between two changed places up to which both are handled in one step: when pages are protected again (`0`: no limit), and when data goes to the card. |
| `shaders.threads` | Threads that build shaders. `0`: one less than the processor has. |
| `shaders.background` | An update of the emulator can change how shaders are built. The game then starts with the stored ones, and new ones are built at low priority while you play; the next start uses them. Needs `shaders.cache` and `shaders.list`. `false`: the stored ones stay as they are. On by default; also `KYTY_BACKGROUND_SHADERS=0` or `--no-background-shaders`. To build everything anew before the game starts, delete the `.shaders` files in `_PipelineCache`, but keep the `.shaderlist`. The work stops when the `.bin` file there comes near its size limit (3.5 GiB, or `KYTY_DRIVER_CACHE_COMPACT_MB`); the log says so. Keep the folder `GLCache` beside it: with it a start makes a `.bin` that has grown to twice its size (and over 1 GiB) anew in seconds, without it only at the limit, which takes many minutes. Do not run older versions of the emulator on the same folder: they throw most of the stored shaders away. |
| `shaders.onDemand` | A start loads the shader pipelines that the last four sessions used, and the game loads any other from `_PipelineCache` when it needs it, which takes a few milliseconds at most. `false` loads all at the start, which takes several GB of memory. Needs `shaders.cache`. On by default; also `KYTY_PIPELINES_ON_DEMAND=0` or `--no-pipelines-on-demand`. The file `.shaders.used` there names what was used; it can be deleted, and the next start then checks every pipeline. |
| `shaders.pauseOnCompile.mode` | `auto` holds the game only for large shaders, `always` for all, `never` for none. |
| `shaders.pauseOnCompile.auto` | Sizes in SPIR-V words above which `auto` holds the game: for a shader the game waits for (`waitWords`), for a draw (`drawWords`), and for everything being built (`sumWords`). `leaveOutDraws` leaves small draws out until their shader is there. `skipNonPausing` does so for more of the draws, those whose shader is too small to pause for (up to `waitWords`). |
| `audio.output` | `TV`, `AVReceiver`, `SoundBar` or `Headphones`. |
| `controller.lightColor` | `#RRGGBB`. Not set: the game chooses. |
| `controller.keymap` | Same names as `--keymap`. |
| `log.output` | `Silent`, `Console` or `File`. |
| `log.performance` | Prints performance statistics. |
| `arguments` | Any other command line option, one list entry per word: `["--gpu-assisted-validation"]`. |
| `environment` | Any other `KYTY_` variable: `{ "KYTY_GPU_PROFILE": "1" }`. |
| `launcher` | Only for the launcher; the emulator skips it. |

If DLSS or frame generation is on but its DLL is missing, the emulator prints a warning and runs without it.
