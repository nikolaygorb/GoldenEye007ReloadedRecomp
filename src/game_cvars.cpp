#include "game_cvars.h"
#include "fov/fov.h"

#include <algorithm>
#include <charconv>

REXCVAR_DEFINE_STRING(graphics_backend, "any", "GPU",
                      "Graphics API backend: any, d3d12, d3d11 (experimental), vulkan")
    .allowed({"any", "d3d12", "d3d11", "vulkan"});

REXCVAR_DEFINE_BOOL(disable_lens_flares, false, "Graphics",
                    "Disable lens flare effects");

REXCVAR_DEFINE_BOOL(anisotropic_filtering_16x, false, "Graphics",
                    "Force 16x anisotropic texture filtering");

REXCVAR_DEFINE_BOOL(skip_intro_movies, false, "Game",
                    "Skip the Activision / Eurocom / MGM logo movies at startup");

REXCVAR_DEFINE_STRING(ge_target_fps, "60", "Gameplay", "Maximum game frame rate (FPS)")
    .allowed({"30", "60", "100", "120", "144", "240"})
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace
{
constinit int target_frame_rate = 60;
}

int ge::TargetFrameRate() { return target_frame_rate; }

void ge::InitializeFrameRate()
{
    const auto setting = rex::cvar::GetFlagByName("ge_target_fps");
    int fps = 60;
    const auto end = setting.data() + setting.size();
    const auto result = std::from_chars(setting.data(), end, fps);
    target_frame_rate = result.ec == std::errc{} && result.ptr == end ? std::clamp(fps, 30, 240) : 60;
    if (rex::cvar::GetFlagSource("guest_vblank_rate") == rex::cvar::Source::kDefault)
        rex::cvar::SetFlagByName("guest_vblank_rate", std::to_string(std::max(60, target_frame_rate)));
}

REXCVAR_DEFINE_DOUBLE(ge_fov_scale, 1.0, "Gameplay",
                      "Field of view: multiply the gameplay camera's view height by this "
                      "(1 = original). Aim zoom keeps its ratio; F6 opens the slider")
    .range(ge::fov::kScaleMin, ge::fov::kScaleMax)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(ge_tp_enable, false, "Gameplay",
                    "Third-person camera; toggle in game with bind_third_person (V)");
// Keep the existing config key; assistance is now disabled in hip fire as well as ADS.
REXCVAR_DEFINE_BOOL(ge_disable_ads_aim_assist, false, "Gameplay",
                    "Disable target snap, lock, aim slowdown and attraction in hip fire and ADS; "
                    "works with mouse/gamepad in first and third person")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ge_tp_auto_fp_aim, true, "Gameplay",
                    "Third person: use first person while aiming (including the phone); "
                    "scoped weapons always use first person");
REXCVAR_DEFINE_BOOL(ge_mouse_free_look, true, "Mouse",
                    "Where the game uses its free look (car sections, ladders) the mouse turns "
                    "Bond's head directly within the game's limits and the head stays where it is "
                    "left instead of drifting back. Needs ge_mouse_look")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_DOUBLE(ge_tp_offset_x, 0.55, "Gameplay",
                      "Third-person camera offset to the right, in metres")
    .range(-2.0, 2.0);
REXCVAR_DEFINE_DOUBLE(ge_tp_offset_y, 0.2, "Gameplay",
                      "Third-person camera offset upwards, in metres")
    .range(-1.0, 2.0);
REXCVAR_DEFINE_DOUBLE(ge_tp_offset_z, -3.0, "Gameplay",
                      "Third-person camera offset forwards, in metres (negative is behind)")
    .range(-8.0, -0.5);

REXCVAR_DEFINE_INT32(gpu_wait_mode, 1, "Performance",
                     "Pause between polls while the game waits for free command-buffer space: "
                     "0 = busy spin (original), 1 = yield the core, 2 = sleep 200us, "
                     "3 = 64 CPU pauses (stays on the core, sees the free space soonest)")
    .range(0, 3)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(dev_debug_runtime, false, "Debug",
                    "Enable runtime debug tools (stub sweep, missing function scan)");
