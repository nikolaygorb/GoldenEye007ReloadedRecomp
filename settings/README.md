# Settings

Two hand-authored, checked-in config files that the `goldeneye007reloadedrecomp`
binary loads automatically at startup, plus a downloaded controller mapping
database and this README.

| File | Covers |
|---|---|
| [`hardware.toml`](hardware.toml) | Renderer (plugin and backend), upscaling, window, vsync, resolution, debug output, experimental gameplay patches |
| [`mapping.toml`](mapping.toml) | Input backend selection (gamepad/keyboard+mouse), native mouse look, keybinds |
| [`button_icons.toml`](button_icons.toml) | Where the game's textures have button icons, for the `button_icons` setting. Not a settings file: nothing to change here |
| [`gamecontrollerdb.txt`](gamecontrollerdb.txt) | SDL gamepad mappings for controllers it doesn't already recognize - not hand-authored, see below |
| [`faq.md`](faq.md) | Every ReXGlue (SDK) rendering option. Copy of the SDK's `docs/graphics-options.md` |
| [`texture-replacement.md`](texture-replacement.md), [`split-screen.md`](split-screen.md) | HD texture packs, local split-screen. Copies of the SDK's `docs/` pages of the same name |

`ge_fov_scale` in `hardware.toml` controls the gameplay field of view: `1.0`
is original, range `0.75`–`2.2`. **F6** opens the live slider; **F4 → Save to
config** saves changes. The launcher exposes the same value on its Game page.
`bind_fov_settings` can be rebound in F4 after the overlay binds are registered.

`ge_disable_ads_aim_assist = true` disables automatic target snapping, locking,
aim slowdown and attraction in both hip fire and ADS, including zoom transitions. It
works with mouse and gamepad in both camera views. The default is `false`
(the game's normal behavior). Toggle **Game -> Disable aim assist** in the
launcher, or change it in F4 and use **Save to config**. The existing config key
is retained for compatibility; it now disables assistance outside ADS too.

**V** (`bind_third_person` in `mapping.toml`) toggles the experimental
third-person camera. `ge_tp_enable = false` is the default in `hardware.toml`;
the launcher exposes the toggle on Game and its key on Controls. With
`ge_tp_auto_fp_aim = true`, aiming returns to first person; scoped weapons
always aim in first person. The camera-local
offsets `ge_tp_offset_x/y/z` default to `0.55 / 0.2 / -3.0` metres (right, up,
forward; negative Z puts the camera behind Bond). Adjust these in F4 or
`hardware.toml`. Details and testing limits: [`src/mod/README.md`](../src/mod/README.md).

The SDK pages are copied as they are (only links to `graphics-options.md`
point to `faq.md`, and links to `gpu-traces.md`, a developer page not copied
here, are plain text). After a submodule update, copy them again from
`thirdparty/rexglue-sdk/docs/`.

Split in two on purpose: rendering/perf tweaks and input tweaks are separate
concerns you'll want to touch independently, and both stay tiny because
they only list the cvars this project actually cares about, not the full
~80-flag surface the SDK exposes.

**Format: flat `key = value` only, no `[Table]` headers.** Confirmed via
`rex::cvar::SerializeToTOML()`, which itself dumps a flat list - the loader
reads root-level keys, it does not recurse into nested tables. A key put
under a `[Section]` header is silently ignored (found the hard way: values
under `[Display]`/`[GPU]` headers never took effect until the headers were
removed).

## How the binary consumes them

`ReXApp` (the SDK base class) already auto-loads a single `<exe_dir>/<name>.toml`
config file via `rex::cvar::LoadConfig()`. `Goldeneye007reloadedrecompApp::
OnConfigurePaths()` in [`src/goldeneye007reloadedrecomp_app.h`](../src/goldeneye007reloadedrecomp_app.h)
redirects that single slot to `settings/hardware.toml`, then loads both files
a **second time** in `OnPostSetup()`. Both paths are resolved by walking up
from the exe's folder until an `assets/` directory is found, so it works from
any build preset's output directory.

The second pass exists because not every cvar is registered when
`OnConfigurePaths` runs: window/fullscreen/resolution/monitor (`rex::ui`)
are available immediately, but GPU-backend cvars like `vsync`,
`resolution_scale`, `d3d12_debug` (`rex::graphics`) only register once the
runtime/GPU backend spins up, which happens later. `LoadConfig()` is a
one-shot read, not a live watch, so without the second pass those keys would
be silently dropped (confirmed via `rex::cvar::GetFlagSource()` returning
`kDefault` for them after the first pass, `kConfig` after the second).
Re-applying an already-set value on the second pass is a harmless no-op.

## Why `game_data_root` isn't a key in `hardware.toml`

Unlike every other cvar here, `game_data_root` is read by the SDK (`ReXApp::
SetupEnvironment()`) *before* any config file loads at all - so a
`game_data_root = "..."` line in `hardware.toml` would silently have no
effect, the same one-shot-too-early problem as the two-pass cvars above but
with no later pass to catch it. Instead, `OnConfigurePaths()` defaults
`paths.game_data_root` directly to `<repo_root>/assets` in code whenever
`--game_data_root`/`REX_GAME_DATA_ROOT` didn't already set it, so
`goldeneye007reloadedrecomp.exe` with no flags at all just works from this repo
layout. `--game_data_root <path>` still overrides it for a game dump kept
elsewhere.

Precedence (highest wins), same as any other cvar:

```
--flag=value (CLI)  >  REX_FLAG=value (env var)  >  settings/*.toml  >  compiled-in default
```

So a `--vsync=false` on the command line, or `REX_VSYNC=false` in the
environment, always overrides whatever is in `hardware.toml`.

## The launcher edits both files too

`goldeneye007reloadedrecomp_launcher.exe` (see the root
[README](../README.md#run)) writes the settings it shows into
`hardware.toml` and `mapping.toml` in place: only the changed lines differ,
comments and order stay. Its rows are the SDK's common ones plus this game's
in [`launcher/launcher.toml`](../launcher/launcher.toml) (lens flares, 16x
filtering, native mouse look). A key it doesn't show is never touched.

## PC Settings in the game

**PC Settings** sits after **Options** in the main menu and the campaign
pause menu. It is available when the game is running with the Native renderer
and both `hardware.toml` and `mapping.toml` are present and valid. **Exit
Game** is the last main-menu item and works independently of PC Settings.

Display, Graphics, Controls and Game use the same setting definitions as the
Launcher. Language is under Game. Controls includes keyboard and mouse
bindings, while the gamepad driver stays in the Launcher. Open a binding to
replace, add or clear its keys. Escape cancels capture; Delete clears it.
Controller mappings accept lists and modifiers. Standalone hotkeys such as
Third person accept one keyboard key only.

In the main and pause menus and their submenus, move the mouse to highlight a
row and left-click to select it. Right-click goes back, the wheel moves through
the list, and Shift + wheel adjusts the selected value. In the game's split
option rows, click the left or right side of the value to adjust it one step.
You can also click action prompts such as **Back** and the buttons in
confirmation dialogs. Set **Mouse in menus** under Controls to turn this off.

Use **Apply Changes** to save edits to the appropriate TOML. Rows marked
**[R]** take effect after restarting the game; the others, key bindings
included, take effect at once. **Restart Pending** means a saved value differs
from what this run uses. Command-line and environment
overrides stay in effect and cannot be changed through this menu.
The frame rate limit also takes effect after a restart, when the guest vblank
rate is initialized.

### Compare Graphics

Pause a campaign mission and open **PC Settings > Graphics > Compare
Graphics**. Change a supported setting first to compare its pending value with
the live one. Texture filtering and the available upscalers can be compared.
**Upscaler mode** needs an applied upscaler and a render scale above 1x. The
first start of XeSS on a GPU prepares its shaders and takes longer.

Drag the divider or use Left/Right. Up/Down changes the setting, and Q/E or
LB/RB the proposed value. **R / X** takes Before, **Enter / A** takes After, and
**Esc / B / right-click** returns without a change. Use **Apply Changes** to
save the result. The two pictures are captured a few frames apart, so animated
effects may differ.

## Caveat: the in-game Settings overlay writes to `hardware.toml`

The SDK's built-in Settings overlay's "Save to config" button writes *every*
modified cvar into the one path `OnConfigurePaths` redirected
(`hardware.toml`), including anything you changed at runtime through the
overlay. If you experiment there, expect `git diff` to show more than the
hand-picked keys below - `git checkout -- settings/hardware.toml` reverts it
to the committed defaults.

## Caveat: engine hotkeys aren't in `mapping.toml`

`mapping.toml` only covers static-flag input cvars (table below). The
console/debug/achievements overlay toggle keys ("Keybinds" category) are
registered by the SDK *after* these files load (once the window and
overlays exist), so a key added to `mapping.toml` for one of those would
silently have no effect. Rebind those from the in-game Settings overlay
instead - that persists through the same save mechanism described above.

## Keyboard, mouse, and gamepad all work at once

The SDK always merges every input device assigned to a guest player rather
than picking one active source (`rex::input::MergeInto` - buttons OR'd,
sticks/triggers take whichever device pushed further), and the keyboard as a
gamepad ("MnK") driver marks itself a synthetic device that's always folded
into player one alongside any physical pad, never competing with it for a
slot. So there's no "backend" to choose between keyboard and gamepad the way
`input_backend` chooses between `sdl`/`xinput` - it's `mnk_mode`/`mnk_mouse`
turning the keyboard/mouse side on or off, independent of whatever pad is
also plugged in.

Per-action keybinds (`keybind_a`, `keybind_lstick_up`, ...) are listed at
the end of `mapping.toml` with their WASD-style defaults - edit a line to
rebind one. A value is a comma-separated list of keys with optional
`Shift+` / `Ctrl+` / `Alt+`; mouse buttons are `LMB`, `RMB`, `MMB`, `MB4`,
`MB5` (side buttons), the wheel is `WheelUp` / `WheelDown`. The key names are
defined in the SDK's `src/ui/keybinds.cpp`; the in-game Settings overlay's
control rebinding screen shows the current values too.

## `hardware.toml` reference

Main keys. "Value" is what the checked-in file sets; where the compiled value used when the key is absent differs, "Effect" says so. Every ReXGlue (SDK) rendering option, with its values, is described in [`faq.md`](faq.md).


| Key | Type | Value | Effect |
|---|---|---|---|
| `gpu_plugin` | string | `"native"` | GPU plugin to load: `"xenos"` (Xenos GPU emulation, `rexgpu-xenos.dll`: D3D12, Vulkan, D3D11) or `"native"` (experimental native renderer, `rexgpu-native.dll`: draws the guest's commands directly, Vulkan only; draws with memory export and tessellated draws are skipped). Both are staged by `GPU_PLUGINS xenos native` in `CMakeLists.txt`; switch back to `"xenos"` when something draws wrong. A `--gpu_plugin` flag overrides this file. |
| `graphics_backend` | string | `"vulkan"` | Graphics API backend (with `"native"` only `"vulkan"` applies): `"any"` (D3D12 first when both are compiled in), `"d3d12"`, `"vulkan"`, or `"d3d11"` (experimental, Windows; only by name, never picked by `"any"`; compiled in because `CMakeLists.txt` sets `REXGLUE_USE_D3D11=ON`, see [`faq.md`](faq.md#direct3d-11-experimental)). Project-defined cvar (not from the SDK), wired up in `OnPreSetup()` in [`src/goldeneye007reloadedrecomp_app.h`](../src/goldeneye007reloadedrecomp_app.h) - it loads the plugin itself with the requested backend before the SDK's own auto-load (which only ever requests `"any"`) runs. Falls back to automatic selection with a warning if the requested backend isn't compiled into `rexgpu-xenos`. |
| `vsync` | bool | `true` | Vertical sync. |
| `resolution_scale` | int | `2` | Internal render-target supersampling, independent of window/guest resolution. Built-in default `1`. The native renderer reads it at start only (up to `4`). |
| `native_resolution_scale` | float | `0` (commented out: `2.25`) | Native renderer only: render scale from `1` to `4` in steps of `0.25` instead of `resolution_scale` (`1.5` = 1080p from 720p at about half the cost of `2`). `0` uses `resolution_scale`. Read at start. |
| `present_effect` / `present_fsr_*` / `present_cas_additional_sharpness` / `present_dither` / `swap_post_effect` | | `"fsr"`, sharpness reduction `0.3`, `1` upsampling pass, CAS `0.2`, dither on, `"smaa"` | Upscaling, sharpening and anti-aliasing of the final image; also on the native renderer. `present_fsr_quality_mode` only matters in builds with `REXGLUE_ENABLE_FIDELITYFX=ON` (`fsr2` / `fsr3`). See [`faq.md`](faq.md). |
| `async_shader_compilation` | bool | `true` | Compile shaders on a background thread instead of blocking the render thread - reduces hitches when new shaders are first seen. |
| `native_2x_msaa` | bool | `false` | Native 2x MSAA on the emulated render targets. |
| `anisotropic_override` | int | `5` | Forces anisotropic texture filtering, range `-1`-`5`: `-1` no override, `0` off, `1` 1x, `2` 2x, `3` 4x (SDK default), `4` 8x, `5` 16x. |
| `window_width` / `window_height` | int | `1920` / `1080` | Host window size in logical pixels (`0`-`8192`); overrides the size from `resolution`. |
| `fullscreen` | bool | `true` | Host window fullscreen. |
| `monitor` | int | `0` | Host monitor index for fullscreen. |
| `resolution` | string | `"1920x1080"` | One setting for both the video mode reported to the game (affects the game's own UI scale/aspect logic) and the window size: `""` (the title's own), `720p`, `1080p`, `1440p`, `4k` or `WIDTHxHEIGHT`. `window_width` / `window_height` override the window size from it. What the game renders at is `resolution_scale`. |
| `present_letterbox` | bool | `true` | Letterbox instead of stretch when window and guest aspect ratios differ. |
| `display_aspect` | string | `"auto"` | Ultrawide (SDK setting, launcher and **PC Settings > Display**): `auto` follows the window's or display's shape, so an ultrawide screen shows more at the sides; `original` keeps 16:9; or a ratio such as `21:9`, `43:18`, `32:9`. Limited to 16:9-32:9; a 16:9 screen keeps the original picture. The game draws for it through its own screen-aspect logic (the one it used for 4:3 TVs): the camera keeps its vertical FOV, HUD, menus and movies keep their 16:9 layout in the centre unstretched, and 2D layers that cover the 16:9 screen (blood, fills, backdrops) are stretched to the full width. Hooks in [`src/render/aspect_ratio.cpp`](../src/render/aspect_ratio.cpp). Restart after changing it. |
| `d3d12_debug` | bool | `false` | D3D12 debug layer. Leave off - noticeably slower. |
| `d3d11_*` | | | Direct3D 11 backend settings (`d3d11_adapter`, `d3d11_feature_level`, `d3d11_block_compressed_textures`, `d3d11_resolve_into_textures`, `d3d11_debug`); used only with `graphics_backend = "d3d11"`. `d3d11_feature_level` isn't in the file, so the highest level is used; `"11_0"` caps the backend at 11.0 even on 11.1 GPUs (memexport draws are then skipped). See [`faq.md`](faq.md#direct3d-11-experimental). |
| `native_memory` | bool | `true` (not in the file) | Runs the game's own XDK `memcpy` / `memset` / `memmove` (`sub_82711B60`, `sub_827130B0`, `sub_82711A00`) as host code, falling back to the recompiled routine where the host version would differ. Defined by `REX_NATIVE_MEMORY_HOOKS` in [`src/render/native_memory_hook.cpp`](../src/render/native_memory_hook.cpp). `false` to rule it out when chasing a memory bug. |
| `user_language` | int | `1` | Game language (Xbox locale ID, `1`-`12`, see the comment in [`hardware.toml`](hardware.toml)). SDK cvar, no hook needed: the game's own `XGetLanguage` (`sub_8265D7E8`) reads it through `ExGetXConfigSetting(XCONFIG_USER_LANGUAGE)`, and `sub_82392888` maps it to the game's language index. Values outside `1`-`12` fall back to English. Restart after changing it. |
| `gpu_wait_mode` | int | `1` | Render thread wait for GPU command-buffer space: `0` busy spin (original), `1` yield, `2` sleep 200us, `3` 64 CPU pauses (stays on the core, sees the free space soonest). Hook in [`src/render/gpu_wait_hook.cpp`](../src/render/gpu_wait_hook.cpp). |
| `dev_debug_runtime` | bool | `false` | Stub sweep and missing-function scan at startup (`logs/stub_sweep.txt`, `logs/missed_functions.txt`). Stubs silently swallow calls to unknown code, so turn it off when chasing crashes. |
| `unregistered_function_log` | string | `"unregistered_functions.txt"` | Appends each guest address called without a recompiled function to this file, as a `[functions]` entry for the manifest. SDK default `""` (off). |
| `trace_gpu_prefix` | string | `"traces"` | Folder for GPU frame traces recorded with the `bind_gpu_trace` hotkey (F10); `""` turns recording off. Developer tool, see the SDK's `docs/gpu-traces.md`. |
| `frame_stats_interval` | int | `0` (commented out: `5`) | Logs frame pacing (fps, frame time percentiles), draw and GPU times and uploads every this many seconds; `0` is off. |
| `max_local_users` | int | `2` | Local players that can be signed in, `1`-`4` (SDK default `1`). Players past the first sign in while a controller is assigned to them. See [`split-screen.md`](split-screen.md). |
| `keyboard_own_player` | bool | `false` (not in the file) | Automatic device mode: `true` makes keyboard and mouse player 1 on their own, gamepads start at player 2; `false` (SDK default) keeps keyboard and mouse together with pad 1 as player 1, pad 2 is player 2. Ignored once `input_player1` or `input_player2` is set. |
| `input_player1` / `input_player2` | string | `"auto"` (not in the file) | Devices of players 1 and 2: `keyboard`, `pad1`-`pad4`, `pads`, `none`, `auto`, comma-separated. Setting either one switches to chosen devices (players 3-4 then get none). See [`split-screen.md`](split-screen.md). |
| `user_gamertag_2` | string | `""` (not in the file) | Name shown for player 2 (at most 15 bytes); empty = the first player's name with `(2)`. |
| `disable_lens_flares` | bool | `false` | xenia-canary patch: skips the lens flare draw. |
| `anisotropic_filtering_16x` | bool | `false` | xenia-canary patch: forces 16x anisotropy at both sampler setup sites. |

## `mapping.toml` reference

| Key | Type | Default | Effect |
|---|---|---|---|
| `input_backend` | string | `"sdl"` | `""` is rejected by validation (logs a warning, falls back to default) - must be an explicit `"sdl"`, `"xinput"`, or `"nop"` (input disabled). |
| `hid_mappings_file` | string | `"gamecontrollerdb.txt"` | Extra SDL gamepad mappings loaded for controllers SDL doesn't already recognize, or `""` to skip. `gamecontrollerdb.txt` next to the exe is staged by `CMakeLists.txt` from [`gamecontrollerdb.txt`](gamecontrollerdb.txt) in this folder, sourced from [mdqinc/SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) - re-copy that file from upstream any time to refresh it. |
| `button_icons` | string | `"auto"` | Button icons in the game's prompts: `original` (Xbox), `playstation`, `keyboard` (your key bindings; of several keys the first in the list) or `auto` (the device used last). Changes while the game runs. The textures they are in are listed in [`button_icons.toml`](button_icons.toml). |
| `guide_button` | bool | `true` | Whether the controller Guide/PS button is routed to the guest. |
| `mnk_mode` | bool | `true` | Enables keyboard-as-controller input, merged in alongside any physical gamepad (see below). |
| `mnk_mouse` | bool | `true` | Routes mouse movement to the right stick when `mnk_mode` is on. Off means the right stick only comes from the `keybind_rstick_*` keys. |
| `mnk_sensitivity` | double | `1.0` | Mouse sensitivity for the emulated right stick, range `0.01`-`10.0`. Applies when neither native mouse look nor the menu pointer is active. |
| `ge_mouse_look` | bool | `true` | Native mouse look: on foot and on mounted guns the mouse turns the camera directly, skipping the game's stick dead zone, response curve and aim friction. Hooks in [`src/mouse/mouse_look_hook.cpp`](../src/mouse/mouse_look_hook.cpp). Needs `mnk_mode` and `mnk_mouse`. |
| `ge_mouse_menu_pointer` | bool | `true` | Enable the pointer in the main and pause menus and their submenus when `mnk_mode` is on. |
| `ge_mouse_free_look` | bool | `true` | Free look: where the game turns Bond's head instead of his body (car sections, ladders), the mouse moves the head directly within the game's own limits, and it stays where it is left instead of drifting back to the centre. A gamepad stick keeps the game's behaviour. [`src/mod/free_look.cpp`](../src/mod/free_look.cpp). Needs `ge_mouse_look`. |
| `ge_mouse_sensitivity` | double | `1.8` | Native mouse look: camera turn per mouse count = 0.022 deg x this. Range `0.01`-`100.0`, built-in default `2.0`. Independent of the in-game sensitivity option. |
| `ge_mouse_invert_x` / `ge_mouse_invert_y` | bool | `false` | Invert native mouse look axes. The in-game Invert option doesn't apply to it. |
| `ge_mouse_zoom_scaling` | bool | `true` | Scale native mouse look by `tan(fov/2) / tan(64deg/2)` while zoomed, so the picture moves under the mouse at the same rate. |
| `ge_mouse_zoom_sensitivity` | double | `1.0` | Extra factor on native mouse look while zoomed in. |
| `ge_mouse_look_log` | bool | `false` | Log the native mouse look hooks (dt, FOV, yaw rate before/after, pitch). |

Gamepad button layout itself (DualShock 4, DualSense, Xbox, Switch Pro, ...)
isn't a setting here - SDL auto-detects the controller and maps it to the
Xbox 360 layout the game expects.

## Adding more cvars

Any cvar declared with `REXCVAR_DECLARE` under
`thirdparty/rexglue-sdk/include/rex/**` can be added the same way: pick
the file matching its concern (hardware vs. input), add `key = value`. If it
needs to apply before the window/overlays exist (true for everything
currently listed), it belongs in one of these two files loaded from
`OnConfigurePaths`; if it's a Keybinds-category hotkey, see the caveat above
instead.

`graphics_backend` isn't an SDK cvar - it's defined with
`REXCVAR_DEFINE_STRING` in [`src/game_cvars.cpp`](../src/game_cvars.cpp),
registering at static-init time just like the SDK's own, so it loads fine on
the first pass. This is the pattern to follow for any other
project-specific toggle (e.g. a future ported gameplay patch): define it in
`src/game_cvars.cpp`, declare it in `src/game_cvars.h`, read it with `REXCVAR_GET(name)` wherever it's needed, and document it in
this table.
