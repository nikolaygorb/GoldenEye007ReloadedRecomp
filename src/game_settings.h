// game_settings.h - GoldenEye's own settings, under the "ge" scope.
// Replaces the old rex/cvar.h cvars (removed in ReXGlue 0.11).
// The owner is registered with the settings registry in the app's
// OnConfigure, where aliases map the old flat hardware.toml names.
#pragma once

#include <cstdint>
#include <string>

#include <rex/setting.h>

class GameSettings : public rex::SettingOwner {
 public:
  GameSettings();

  // Game (from game_cvars.cpp; graphics_backend is gpu.driver now, aliased
  // in the app's OnConfigure)
  REX_SETTING(rex::i32, resolution_scale, 2,
              "Draw resolution scale for both axes (sets gpu.resolution_scale_x and "
              "gpu.resolution_scale_y)",
              rex::Range{1, 8}, rex::kRestart);
  REX_SETTING(bool, disable_lens_flares, false, "Disable lens flare effects");
  REX_SETTING(bool, anisotropic_filtering_16x, false,
              "Force 16x anisotropic texture filtering");
  REX_SETTING(bool, skip_intro_movies, false,
              "Skip the Activision / Eurocom / MGM logo movies at startup");
  REX_SETTING(rex::i32, gpu_wait_mode, 1,
              "Pause between polls while the game waits for free command-buffer space: "
              "0 = busy spin (original), 1 = yield the core, 2 = sleep 200us",
              rex::Range{0, 2});
  REX_SETTING(bool, dev_debug_runtime, false,
              "Enable runtime debug tools (missing function scan)");

  // Gameplay (from physics_timing.cpp)
  REX_SETTING(bool, ge_physics_timing_fix, true,
              "Keep physics and character motion in step with game time at all frame rates");

  // Mouse (from mouse_look_hook.cpp)
  REX_SETTING(bool, ge_mouse_zoom_scaling, true,
              "Scale mouse look with the camera's field of view, so zoomed aiming turns the "
              "picture by the same amount per mouse count");
  REX_SETTING(rex::f64, ge_mouse_zoom_sensitivity, 1.0,
              "Extra mouse look factor while zoomed in; the turn is already scaled to the FOV",
              rex::Range{0.01, 10.0});
  REX_SETTING(bool, ge_mouse_look_log, false,
              "Log the mouse look hooks (first calls, then every 240th) - needs log_level info "
              "or lower");

  // Mouse (from mouse_look.cpp)
  REX_SETTING(bool, ge_mouse_look, true,
              "Native mouse look: mouse motion turns the camera directly (1:1, no dead zone, "
              "response curve or aim friction) instead of emulating the right stick. Where the "
              "look hook does not run (menus, vehicles) the stick emulation stays in charge. "
              "Needs mnk_mode and mnk_mouse");
  REX_SETTING(rex::f64, ge_mouse_sensitivity, 2.0,
              "Mouse look sensitivity: camera turn per mouse count = 0.022 deg x this (as in "
              "Source games)",
              rex::Range{0.01, 100.0});
  REX_SETTING(bool, ge_mouse_invert_x, false, "Invert the horizontal mouse look axis");
  REX_SETTING(bool, ge_mouse_invert_y, false, "Invert the vertical mouse look axis");

  // Render/Engine (from engine.cpp)
  REX_SETTING(std::string, ge_engine_report_dir, "",
              "Scene diagnostics parent folder (producer report, trace, SDK probe and frame "
              "exports); each run creates a subfolder. Empty: no files.",
              rex::kRestart);

  // Render/Engine (from scene_probe.cpp)
  REX_SETTING(bool, ge_engine_scene_stream, false,
              "Emit scene markers every frame for the Native scene consumer. On by itself while "
              "the SDK's consumer is (native_scene_frames, native_temporal_upscaler, "
              "native_frame_generation); this forces it for diagnostics.");
  REX_SETTING(bool, ge_engine_scene_probe, false,
              "Capture series only: an SDK scene probe (target export) before every scene-sized "
              "colour resolve, to see where the shaded scene is complete. Needs "
              "ge_engine_report_dir.",
              rex::kRestart);
  REX_SETTING(rex::i32, ge_engine_capture_request, 0,
              "Scene capture: change to a new nonzero number (F4) to capture a series after "
              "ge_engine_capture_delay_frames; the SDK exports its frames into "
              "ge_engine_report_dir.",
              rex::Range{0, INT32_MAX});
  REX_SETTING(rex::i32, ge_engine_capture_frames, 1,
              "Scene capture: consecutive frames per request.", rex::Range{1, 4},
              rex::kRestart);
  REX_SETTING(rex::i32, ge_engine_capture_delay_frames, 0,
              "Scene capture: frames to wait after a request (time to close F4 and move the "
              "camera).",
              rex::Range{0, 600}, rex::kRestart);
  REX_SETTING(std::string, ge_engine_scene_end_caller, "",
              "Scene stream: where the scene ends, the return address (hex) of the title's call "
              "of its resolve wrapper (sub_8260C060), optionally \"/n\" for its n-th call in the "
              "frame (default 1). The scene end (and the temporal upscaler's output) goes right "
              "before that resolve. Empty: learned (the last resolve of the view's colour target "
              "before post-processing); scene-producer.json shows it.");
  REX_SETTING(rex::f64, ge_engine_scene_cut_distance, 5.0,
              "Scene stream: a camera position jump above this (world units, per frame) resets "
              "temporal history.",
              rex::Range{0.0, 100000.0});
  REX_SETTING(rex::f64, ge_engine_scene_meters_per_unit, 1.0,
              "Scene stream: metres per world unit (FSR and DLSS scale hints). Default 1.0 "
              "matches the camera/depth geometry captured from this title.",
              rex::Range{0.0001, 1000.0});
  REX_SETTING(bool, ge_engine_scene_auto_opaque, false,
              "Scene stream: ask the SDK to snapshot opaque colour before the first blended scene "
              "draw (reactive mask). Off until the opaque/translucent boundary is verified for "
              "this title.");
  REX_SETTING(bool, ge_engine_scene_view_hdr, false,
              "Scene stream: the view is a camera draw into an HDR colour target (optional "
              "filter; the title also uses LDR/RGBM surfaces), so the view's target is the same "
              "every frame. Off: any colour target.");
  REX_SETTING(rex::i32, ge_engine_trace_interval, 0,
              "Diagnostics: every this many frames, trace ge_engine_trace_frames frames (every "
              "draw, resolve and marker) into ge_engine_report_dir/trace.jsonl. 0: off.",
              rex::Range{0, 1000000});
  REX_SETTING(rex::i32, ge_engine_trace_frames, 2,
              "Diagnostics: consecutive frames per trace.", rex::Range{1, 16});
  REX_SETTING(rex::f64, ge_engine_scene_locked_distance, 0.0,
              "Camera-locked weapon distance in game units. 0: disabled; check "
              "native_scene_debug=4 before tuning.",
              rex::Range{0.0, 10000.0});
  REX_SETTING(std::string, ge_engine_scene_frame_rect, "0 0 1280 720",
              "Scene placement in the 1280x720 guest front buffer: x y width height. Empty: no "
              "mapping override.");

  // Gameplay (upstream 1.9: FOV, third person, aim assist, free look)
  REX_SETTING(rex::f64, ge_fov_scale, 1.0,
              "Field of view: multiply the gameplay camera's view height by this "
              "(1 = original). Aim zoom keeps its ratio; F6 opens the slider",
              rex::Range{0.75, 2.2});
  REX_SETTING(bool, ge_tp_enable, false,
              "Third-person camera; toggle in game with V");
  REX_SETTING(bool, ge_disable_ads_aim_assist, false,
              "Disable target snap, lock, aim slowdown and attraction in hip fire and ADS; "
              "works with mouse/gamepad in first and third person");
  REX_SETTING(bool, ge_tp_auto_fp_aim, true,
              "Third person: use first person while aiming (including the phone); "
              "scoped weapons always use first person");
  REX_SETTING(bool, ge_mouse_free_look, true,
              "Where the game uses its free look (car sections, ladders) the mouse turns "
              "Bond's head directly within the game's limits and the head stays where it is "
              "left instead of drifting back. Needs ge_mouse_look");
  REX_SETTING(rex::f64, ge_tp_offset_x, 0.55,
              "Third-person camera offset to the right, in metres", rex::Range{-2.0, 2.0});
  REX_SETTING(rex::f64, ge_tp_offset_y, 0.2,
              "Third-person camera offset upwards, in metres", rex::Range{-1.0, 2.0});
  REX_SETTING(rex::f64, ge_tp_offset_z, -3.0,
              "Third-person camera offset forwards, in metres (negative is behind)",
              rex::Range{-8.0, -0.5});

  REX_SETTING(bool, ge_engine_disable_post_aa, false,
              "Bypass the title's IPPostProcessAA with IPImageQuad while a temporal upscaler "
              "runs.");
};

/** The process-wide game settings. */
GameSettings& GetGameSettings();
