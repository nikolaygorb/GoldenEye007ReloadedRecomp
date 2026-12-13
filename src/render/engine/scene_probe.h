#pragma once
#include <cstdint>
#include <filesystem>
namespace rex::kernel
{
class TitleRuntime;
}
// GoldenEye scene producer: annotates the title's command stream with SDK scene
// markers (rex/graphics/title_scene.h). All GoldenEye knowledge of the camera, the
// shaders and the frame's passes lives here.
namespace ge::engine::scene
{
// Starts tracking when the GPU plugin takes scene markers. The stream runs
// while the SDK's consumer is on (a temporal upscaler, frame generation,
// native_scene_frames, ge_engine_scene_stream), switched at the next
// frame, or for a capture. Empty directory: no diagnostic files.
void Initialize(rex::kernel::TitleRuntime &runtime, const std::filesystem::path &directory);
bool Enabled(); // Tracking (shader creation, swaps).
bool Active();  // Markers or a trace this frame.
void OnCreateShader(bool pixel, uint32_t source, uint32_t object);
void OnSelectShader(bool pixel, uint32_t index, uint32_t result);
bool ReplacePostAA();
void BeforeDraw(uint32_t device);
void AfterDraw(uint32_t device);
// site: where the title asked for the resolve (its engine wrapper's caller).
void BeforeResolve(uint32_t device, uint32_t site, uint32_t flags);
void AfterResolve(uint32_t device); // A scene end the full ring segment refused.
void AfterComposition(uint32_t device);
// D3D's ring segment change (the producer reads the title's packets).
void BeforeKick(uint32_t device);
void AfterKick(uint32_t device);
void BeforeSwap(uint32_t device);
void OnSwap(uint32_t device); // After the guest Swap: the next frame.
void Shutdown();
} // namespace ge::engine::scene
