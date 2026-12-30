#include "graphics/host_gpu/renderer/upscaler/fsr.h"

#include "common/emulatorConfig.h"
#include "common/logging/log.h"
#include "common/stringUtils.h"
#include "graphics/host_gpu/graphicContext.h"
#include "graphics/host_gpu/renderer/upscaler/fsrModels.h"

#include <SDL3/SDL_loadso.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vulkan/vulkan_format_traits.hpp>

// AMD's headers declare the DLL exports for Windows only.
#if KYTY_PLATFORM != KYTY_PLATFORM_WINDOWS
#define __declspec(attribute)
#endif
#include <api/include/vk/ffx_api_vk.h>
#include <upscalers/include/ffx_upscale.h>
#if KYTY_PLATFORM != KYTY_PLATFORM_WINDOWS
#undef __declspec
#endif

namespace Libs::Graphics::Fsr {

using Dlss::Creation;
using Dlss::Inputs;

namespace {

struct Api {
	PfnFfxCreateContext  create;
	PfnFfxDestroyContext destroy;
	PfnFfxQuery          query;
	PfnFfxDispatch       dispatch;
};

SDL_SharedObject*      g_module = nullptr;
Api                    g_api {};
ffxCreateBackendVKDesc g_backend {};
uint64_t               g_version = 0; // The provider contexts get, or 0 for the library's choice.

// With DLSS chosen for the game, that one takes the FSR3 pass.
bool WantsFsr3() {
	static const bool on = [] {
		const char* value = std::getenv("KYTY_FSR4");
		return value != nullptr && value[0] == '1';
	}();
	return on && !Config::Fsr3ToDlssEnabled();
}

float FrameTime(bool reset) {
	static std::chrono::steady_clock::time_point last;
	const auto  now = std::chrono::steady_clock::now();
	const float ms  = std::chrono::duration<float, std::milli>(now - std::exchange(last, now)).count();
	return reset ? 1000.0f / static_cast<float>(Config::GetVblankFrequency())
	             : std::clamp(ms, 1.0f, 100.0f);
}

void Warn(std::string_view text) {
	Log::WriteToConsoleAndLog(
	    fmt::format("WARNING: FSR: {}; {}.\n", text,
	                WantsFsr3() ? "the game's FSR3 runs" : "PSSR scales linearly"));
}

template <typename Function>
bool Bind(Function& function, const char* name) {
	function = reinterpret_cast<Function>(SDL_LoadFunction(g_module, name));
	return function != nullptr;
}

} // namespace

// Images stay in GENERAL, FidelityFX's unordered access state.
FfxApiResource Describe(const Dlss::Resource* resource) {
	if (resource == nullptr) {
		return {};
	}
	FfxApiResourceDescription description {};
	description.type     = FFX_API_RESOURCE_TYPE_TEXTURE2D;
	description.format   = ffxApiGetSurfaceFormatVK(resource->format);
	description.width    = resource->width;
	description.height   = resource->height;
	description.depth    = 1;
	description.mipCount = 1;
	description.usage    = resource->read_write != 0 ? FFX_API_RESOURCE_USAGE_UAV : 0;
	if (ffxApiIsDepthFormat(resource->format)) {
		description.usage |= FFX_API_RESOURCE_USAGE_DEPTHTARGET;
	}
	if (ffxApiIsStencilFormat(resource->format)) {
		description.usage |= FFX_API_RESOURCE_USAGE_STENCILTARGET;
	}
	return ffxApiGetResourceVK(resource->image, description,
	                           FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
}

// FidelityFX views images from their origin, in the formats it knows, sampled as floats.
bool Reads(const Pssr::Request& request, const Inputs& inputs) {
	const auto known = [](const Dlss::Resource* resource) {
		if (resource == nullptr) {
			return true;
		}
		const std::string_view numeric =
		    vk::componentNumericFormat(static_cast<vk::Format>(resource->format), 0);
		return ffxApiGetSurfaceFormatVK(resource->format) != FFX_API_SURFACE_FORMAT_UNKNOWN &&
		       numeric != "UINT" && numeric != "SINT";
	};
	return request.x == 0 && request.y == 0 && known(&inputs.color) && known(&inputs.depth) &&
	       known(&inputs.motion) && known(inputs.exposure) && known(&inputs.output);
}

std::optional<Creation> Choose(const Pssr::Request& request, const Inputs& inputs) {
	const Creation creation {.output_width  = inputs.output.width,
	                         .output_height = inputs.output.height,
	                         .flags         = request.flags & Dlss::FIXED_FLAGS,
	                         .min_width     = 1,
	                         .min_height    = 1,
	                         .max_width     = std::min(inputs.color.width, inputs.output.width),
	                         .max_height    = std::min(inputs.color.height, inputs.output.height)};
	if (!Dlss::Takes(creation, request, inputs)) {
		return std::nullopt;
	}
	return creation;
}

void SetCreation(ffxCreateContextDescUpscale& desc, const Creation& creation) {
	desc.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
	if ((creation.flags & Pssr::kReverseDepth) != 0) {
		desc.flags |= FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
	}
	if ((creation.flags & Pssr::kAutoExposure) != 0) {
		desc.flags |= FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
	}
	desc.maxRenderSize  = {creation.max_width, creation.max_height};
	desc.maxUpscaleSize = {creation.output_width, creation.output_height};
}

void SetDispatch(ffxDispatchDescUpscale& desc, const Pssr::Request& request, const Inputs& inputs,
                 bool reset, float frame_time) {
	desc.color             = Describe(&inputs.color);
	desc.depth             = Describe(&inputs.depth);
	desc.motionVectors     = Describe(&inputs.motion);
	desc.exposure          = Describe(inputs.exposure);
	desc.output            = Describe(&inputs.output);
	desc.jitterOffset      = {request.jitter[0], request.jitter[1]};
	desc.motionVectorScale = {request.motion_scale[0], request.motion_scale[1]};
	desc.renderSize        = {request.width, request.height};
	desc.upscaleSize       = {inputs.output.width, inputs.output.height};
	desc.frameTimeDelta    = frame_time;
	desc.preExposure       = request.pre_exposure > 0.0f ? request.pre_exposure : 1.0f;
	desc.reset             = reset;
	// PSSR has no camera; these pass FidelityFX's checks.
	desc.cameraNear              = 0.1f;
	desc.cameraFar               = 1000.0f;
	desc.cameraFovAngleVertical  = 1.0f;
	desc.viewSpaceToMetersFactor = 1.0f;
}

void Load() {
	if (!WantsFsr3() &&
	    (!Config::Ps5ProEnabled() || Config::GetPssrUpscaler() != Config::PssrUpscaler::FSR)) {
		return;
	}
	const auto& folder = Config::GetFsrFolder();
	if (folder.empty()) {
		Warn("no folder is set");
		return;
	}
	g_module =
	    SDL_LoadObject(Common::PathToString(folder / "amd_fidelityfx_loader_vk.dll").c_str());
	if (g_module == nullptr) {
		Warn(fmt::format("{} has no amd_fidelityfx_loader_vk.dll for this system",
		                 Common::PathToString(folder)));
		return;
	}
	if (!Bind(g_api.create, "ffxCreateContext") || !Bind(g_api.destroy, "ffxDestroyContext") ||
	    !Bind(g_api.query, "ffxQuery") || !Bind(g_api.dispatch, "ffxDispatch")) {
		Warn("the FidelityFX loader lacks an entry point");
		Shutdown();
	}
}

void Init(const GraphicContext& graphics, PFN_vkGetDeviceProcAddr get_device_proc_addr) {
	if (g_module == nullptr) {
		return;
	}
	g_backend = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK, nullptr},
	             {static_cast<VkDevice>(graphics.device),
	              static_cast<VkPhysicalDevice>(graphics.physical_device), get_device_proc_addr}};
	// Contexts get the first version unless another one is chosen.
	std::array<uint64_t, 16>    ids {};
	std::array<const char*, 16> names {};
	uint64_t                    count = ids.size();
	ffxQueryDescGetVersions     versions {{FFX_API_QUERY_DESC_TYPE_GET_VERSIONS, nullptr},
                                      FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,
                                      &g_backend.deviceContext,
                                      &count,
                                      ids.data(),
                                      names.data()};
	const char*                 model = std::getenv("KYTY_FSR_MODEL");
	const auto                  wanted =
        model != nullptr ? FsrModels::Parse(model) : std::optional<FsrModels::Model> {};
	if (wanted) {
		// The first question loads the library, the next one meets the chosen answers.
		(void)g_api.query(nullptr, &versions.header);
		count = ids.size();
		if (!FsrModels::Select(*wanted)) {
			Warn(fmt::format("the library has no choice of the model {}", model));
		}
	}
	if (g_api.query(nullptr, &versions.header) != FFX_API_RETURN_OK || count == 0 ||
	    names[0] == nullptr) {
		Warn("amd_fidelityfx_upscaler_vk.dll is missing or has no upscaler for this GPU");
		Shutdown();
		return;
	}
	std::string list;
	for (uint64_t i = 0; i < count; ++i) {
		list += fmt::format("{}{}: {} ({:#x})", i == 0 ? "" : ", ", i, names[i], ids[i]);
	}
	size_t chosen = 0;
	if (model != nullptr && std::string_view(model) == "fsr3") {
		for (size_t i = 0; i < count; ++i) {
			if (std::string_view(names[i]).starts_with("3.")) {
				chosen    = i;
				g_version = ids[i];
				break;
			}
		}
	}
	Log::WriteToConsoleAndLog(
	    fmt::format("FSR: upscaling {} with FSR {} from the DLLs in {} (has {})\n",
	                WantsFsr3() ? "the game's picture" : "PSSR", names[chosen],
	                Common::PathToString(Config::GetFsrFolder()), list));
}

void Shutdown() {
	SDL_UnloadObject(g_module);
	g_module  = nullptr;
	g_backend = {};
	g_version = 0;
}

bool Enabled() {
	return g_module != nullptr;
}

bool ReplacesFsr3() {
	return Enabled() && WantsFsr3();
}

Context* CreateContext(const Creation& creation) {
	ffxOverrideVersion override_version {{FFX_API_DESC_TYPE_OVERRIDE_VERSION, &g_backend.header},
	                                     g_version};
	ffxCreateContextDescUpscaleVersion version {
	    {FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION,
	     g_version != 0 ? &override_version.header : &g_backend.header},
	    FFX_UPSCALER_VERSION};
	ffxCreateContextDescUpscale desc {{FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE, &version.header}};
	SetCreation(desc, creation);
	ffxContext context = nullptr;
	if (const auto result = g_api.create(&context, &desc.header, nullptr);
	    result != FFX_API_RETURN_OK) {
		Warn(fmt::format("creating a {}x{} to {}x{} context failed ({})", creation.max_width,
		                 creation.max_height, creation.output_width, creation.output_height,
		                 result));
		return nullptr;
	}
	ffxQueryGetProviderVersion provider {{FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION, nullptr}};
	if (g_api.query(&context, &provider.header) == FFX_API_RETURN_OK &&
	    provider.versionName != nullptr) {
		Log::WriteToConsoleAndLog(fmt::format("FSR: {}x{} to {}x{} runs on {} ({:#x})\n",
		                                      creation.max_width, creation.max_height,
		                                      creation.output_width, creation.output_height,
		                                      provider.versionName, provider.versionId));
		if (const auto answers = FsrModels::Answers(); !answers.empty()) {
			Log::WriteToConsoleAndLog(fmt::format("FSR models: {}\n", answers));
		}
	}
	return static_cast<Context*>(context);
}

bool Evaluate(vk::CommandBuffer command, Context* context, const Pssr::Request& request,
              const Inputs& inputs, bool reset) {
	// The time since the last dispatch stands in for the frame time. FidelityFX reuses a dispatch's
	// views three dispatches later, which one dispatch a frame keeps clear of the GPU.
	const float            frame_time = FrameTime(reset);
	ffxDispatchDescUpscale desc {{FFX_API_DISPATCH_DESC_TYPE_UPSCALE, nullptr},
	                             static_cast<VkCommandBuffer>(command)};
	SetDispatch(desc, request, inputs, reset, frame_time);
	ffxContext ffx = context;
	if (const auto result = g_api.dispatch(&ffx, &desc.header); result != FFX_API_RETURN_OK) {
		Warn(fmt::format("dispatch failed ({})", result));
		return false;
	}
	return true;
}

void ReleaseContext(Context* context) {
	ffxContext ffx = context;
	g_api.destroy(&ffx, nullptr);
}

} // namespace Libs::Graphics::Fsr
