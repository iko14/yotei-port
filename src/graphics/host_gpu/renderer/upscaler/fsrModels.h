#ifndef EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_FSRMODELS_H_
#define EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_FSRMODELS_H_

#include <optional>
#include <string>
#include <string_view>

// The models of FSR 4. AMD's library has several, and takes the first that says it supports the
// card. KYTY_FSR_MODEL answers in their place.
namespace Libs::Graphics::FsrModels {

enum class Model { Fp8, Int8, Int8Navi2, Int8Lite };

// fp8, int8, int8-rdna2 or int8-lite.
[[nodiscard]] std::optional<Model> Parse(std::string_view name);
[[nodiscard]] const char*          Name(Model model);
// Call once the library has loaded its upscalers. False when it lacks the model.
bool Select(Model model);
// What each model answered so far, with the library's own answer.
[[nodiscard]] std::string Answers();

} // namespace Libs::Graphics::FsrModels

#endif // EMULATOR_SRC_GRAPHICS_HOST_GPU_RENDERER_UPSCALER_FSRMODELS_H_
