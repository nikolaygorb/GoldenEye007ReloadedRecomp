// goldeneye007reloadedrecomp - ReXGlue Recompiled Project
//
// The app on the new SDK: a TitleApp. OnConfigure registers the game's
// settings and the aliases that keep the old flat hardware.toml /
// mapping.toml names working, OnInit attaches mouse look, OnTitleLaunch
// starts the render engine hooks.

#pragma once

#include <string>
#include <string_view>
#include <utility>

#include <rex/app/title_app.h>
#include <rex/kernel/title_exit.h>
#include <rex/kernel/title_runtime.h>
#include <rex/result.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>

#include "debug_tools.h"
#include "fov/fov.h"
#include "game_settings.h"
#include "mod/third_person.h"
#include "mouse/mouse_look.h"
#include "render/engine/engine.h"
#include "utils.h"

// Declared by the generated codegen header (included before this one in
// main.cpp); repeated here so this header stands on its own.
extern const rex::ppc::PPCImage kPPCImageConfig;

class Goldeneye007reloadedrecompApp : public rex::app::TitleApp
{
public:
  Goldeneye007reloadedrecompApp()
      : rex::app::TitleApp("goldeneye007reloadedrecomp", kPPCImageConfig)
  {
  }

protected:
  rex::Result<void> OnConfigure(rex::SettingsRegistry &settings) override
  {
    debug_tools::InstallCrashLogger();

    if (auto registered = settings.Register(GetGameSettings()); !registered)
    {
      return registered;
    }

    // The game's own settings under their old flat names (gpu_wait_mode,
    // ge_mouse_look, ...), as hardware.toml and mapping.toml write them.
    for (rex::SettingBase *setting : GetGameSettings().GetOwnedSettings())
    {
      const std::string &full = setting->GetName();
      settings.AddAlias(full.substr(GetGameSettings().GetScope().size() + 1), full);
    }

    // SDK settings the shipped settings files name flat. An empty target
    // retires the name: the value is ignored with a warning, for settings
    // whose feature left the SDK (the native renderer, D3D11, the perf CSV).
    // native_temporal_upscaler and native_frame_generation stay unaliased:
    // the scene producer still reads them by name if a consumer returns.
    static constexpr std::pair<std::string_view, std::string_view> kFlatAliases[] = {
        {"graphics_backend", "gpu.driver"},
        {"vsync", "gpu.vsync"},
        {"anisotropic_override", "gpu.anisotropic_override"},
        {"present_dither", "gpu.xenos.present_dither"},
        {"present_letterbox", "gpu.xenos.present_letterbox"},
        {"swap_post_effect", "gpu.xenos.swap_post_effect"},
        {"async_shader_compilation", "gpu.xenos.async_shader_compilation"},
        {"native_2x_msaa", "gpu.xenos.native_2x_msaa"},
        {"clear_memory_page_state", "gpu.xenos.clear_memory_page_state"},
        {"readback_memexport", "gpu.xenos.readback_memexport"},
        {"readback_memexport_fast", "gpu.xenos.readback_memexport_fast"},
        {"readback_resolve", "gpu.xenos.readback_resolve"},
        {"gpu_allow_invalid_fetch_constants", "gpu.xenos.allow_invalid_fetch_constants"},
        {"store_shaders", "gpu.xenos.store_shaders"},
        {"user_language", "kernel.user_language"},
        {"headless", "kernel.headless"},
        {"hid_mappings_file", "hid.sdl.mappings_file"},
        {"d3d12_adapter", "gpu.d3d12.adapter"},
        {"d3d12_allow_variable_refresh_rate_and_tearing", "gpu.d3d12.allow_tearing"},
        {"d3d12_bindless", "gpu.d3d12.bindless"},
        {"d3d12_break_on_error", "gpu.d3d12.break_on_error"},
        {"d3d12_break_on_warning", "gpu.d3d12.break_on_warning"},
        {"d3d12_debug", "gpu.d3d12.debug"},
        {"d3d12_dxbc_disasm", "gpu.d3d12.dxbc_disasm"},
        {"d3d12_pipeline_creation_threads", "gpu.d3d12.pipeline_creation_threads"},
        {"d3d12_queue_priority", "gpu.d3d12.queue_priority"},
        {"d3d12_readback_resolve", "gpu.d3d12.readback_resolve"},
        {"d3d12_submit_on_primary_buffer_end", "gpu.d3d12.submit_on_primary_buffer_end"},
        {"d3d12_tessellation_wireframe", "gpu.d3d12.tessellation_wireframe"},
        {"render_target_path_d3d12", "gpu.d3d12.render_target_path"},
        {"render_target_path_vulkan", "gpu.vulkan.render_target_path"},
        {"vulkan_device", "gpu.vulkan.device"},
        {"vulkan_pipeline_creation_threads", "gpu.vulkan.pipeline_creation_threads"},
        {"vulkan_log_debug_messages", "gpu.vulkan.log_debug_messages"},
        {"vulkan_allow_present_mode_immediate", "gpu.vulkan.allow_present_mode_immediate"},
        {"vulkan_allow_present_mode_fifo_relaxed", "gpu.vulkan.allow_present_mode_fifo_relaxed"},
        {"vulkan_allow_present_mode_mailbox", "gpu.vulkan.allow_present_mode_mailbox"},
        {"vulkan_async_skip_incomplete_frames", "gpu.vulkan.async_skip_incomplete_frames"},
        // Retired with the native renderer and other removed features.
        {"gpu_plugin", ""},
        {"input_backend", ""},
        {"present_effect", ""},
        {"present_fsr_sharpness_reduction", ""},
        {"present_fsr_quality_mode", ""},
        {"present_fsr_max_upsampling_passes", ""},
        {"present_cas_additional_sharpness", ""},
        {"native_resolution_scale", ""},
        {"native_defer_full_resolve_loads", ""},
        {"native_scene_upscale", ""},
        {"native_fsr_sharpness", ""},
        {"host_present_from_non_ui_thread", ""},
        {"depth_bias_shader_offset", ""},
        {"d3d12_dxbc_disasm_dxilconv", ""},
        {"vulkan_hoist_shared_memory_uploads", ""},
        {"d3d11_adapter", ""},
        {"d3d11_block_compressed_textures", ""},
        {"d3d11_resolve_into_textures", ""},
        {"d3d11_debug", ""},
        {"unregistered_function_log", ""},
        {"trace_gpu_prefix", ""},
        {"max_local_users", ""},
        {"perf_log_csv", ""},
    };
    for (const auto &[old_name, new_name] : kFlatAliases)
    {
      settings.AddAlias(old_name, new_name);
    }

    // Paths, at the title layer so the config file, the environment and the
    // command line still win: the config stays settings/hardware.toml (the
    // in-game Settings overlay's "Save to config" lands there), and the game
    // files default to the repo's assets folder.
    (void)settings.SetText(rex::SettingLayer::kTitle, "app.config_file",
                           (utils::SettingsDir() / "hardware.toml").generic_string());
    (void)settings.SetText(rex::SettingLayer::kTitle, "title.game_root",
                           (utils::RepoRoot() / "assets").generic_string());

    // Input mapping lives in its own file. Load both now so values that
    // other title defaults derive from are known; the SDK loads
    // app.config_file again after this, with the same values.
    utils::LoadSettingsFiles(settings);

    // The old single resolution_scale drives both axes.
    const std::string scale = std::to_string(GetGameSettings().resolution_scale.Get());
    (void)settings.SetText(rex::SettingLayer::kTitle, "gpu.resolution_scale_x", scale);
    (void)settings.SetText(rex::SettingLayer::kTitle, "gpu.resolution_scale_y", scale);

    ge::engine::ConfigureRenderer();
    return rex::Ok();
  }

  rex::Result<void> OnInit() override
  {
    // Native mouse look (ge_mouse_look) only takes the mouse over while the
    // look hooks in src/mouse/mouse_look_hook.cpp run; see
    // src/mouse/mouse_look.h. While an overlay or dialog is open the
    // pointer is handed back so it gets the mouse instead of the game.
    ge::mouse::MouseLook::Get().Attach(GetInput(), GetUI());
    ge::fov::Init(GetUI());
    ge::third_person::Init(GetUI());
    return rex::Ok();
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime &) override
  {
    // Run debug tools only if enabled via hardware.toml (dev_debug_runtime).
    if (GetGameSettings().dev_debug_runtime.Get())
    {
      debug_tools::PerformMissingFunctionScan();
    }
    ge::engine::Initialize();
    return rex::Ok();
  }

  void OnTitleExit(rex::kernel::TitleExitReason reason) override
  {
    ge::third_person::Reset();
    ge::engine::Shutdown();
    rex::app::TitleApp::OnTitleExit(reason);
  }

  void OnShutdown() override
  {
    ge::third_person::Shutdown();
    ge::engine::Shutdown();
  }
};
