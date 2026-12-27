// goldeneye007reloadedrecomp - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <cstdlib>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>

#include "debug_tools.h"
#include "game_cvars.h"
#include "fov/fov.h"
#include "mouse/mouse_look.h"
#include "mod/third_person.h"
#include "render/engine/engine.h"
#include "settings/compare/compare.h"
#include "settings/compare/text.h"
#include "settings/enginex/main_menu.h"
#include "utils.h"

#ifdef REXGLUE_ENABLE_PERF_COUNTERS
#include <rex/perf/counter.h>
#endif

class Goldeneye007reloadedrecompApp : public rex::ReXApp
{
public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext &ctx)
  {
    return std::unique_ptr<Goldeneye007reloadedrecompApp>(
        new Goldeneye007reloadedrecompApp(ctx, "goldeneye007reloadedrecomp", PPCImageConfig));
  }

  void OnPreSetup(rex::RuntimeConfig &config) override
  {
    debug_tools::InstallCrashLogger();
    ge::InitializeFrameRate();

    std::string backend = REXCVAR_GET(graphics_backend);
    if (backend != "any" && !config.gpu_plugin.empty())
    {
      config.graphics = rex::system::LoadGpuPlugin(config.gpu_plugin, backend);
      if (!config.graphics)
      {
        REXLOG_WARN("graphics_backend '{}' unavailable, falling back to automatic selection",
                    backend);
      }
    }
    ge::engine::ConfigureRenderer();
  }

  void OnPostSetup() override
  {
    utils::LoadSettingsFiles();
    ge::enginex::AttachMainMenu(window());

#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    // SDK exposes the perf_log_csv cvar but never wires it up; do it here so
    // --perf_log_csv=<path> actually produces per-frame CSV output.
    // Use GetFlagByName to avoid needing a cross-DLL declaration of the cvar.
    rex::perf::SetCsvLogPath(rex::cvar::GetFlagByName("perf_log_csv"));
#endif

    // Run debug tools only if enabled via hardware.toml (dev_debug_runtime = true)
    if (REXCVAR_GET(dev_debug_runtime))
    {
      debug_tools::PerformMissingFunctionScan();
      debug_tools::PerformStubSweep();
    }
  }

  void OnPostLoadXexImage() override
  {
    ge::engine::Initialize();
  }

  void OnConfigureFonts(ImFontAtlas *atlas) override
  {
    ge::settings::compare::AddFonts(atlas);
  }

  void OnCreateDialogs(rex::ui::ImGuiDrawer *drawer) override
  {
    ge::fov::Init(drawer);
    ge::settings::compare::Init(drawer, immediate_drawer(), [this] { return HasInteractiveOverlay(); });
    ge::third_person::Init(window(), [this] { return HasInteractiveOverlay(); });
    // Window exists from this point on. Native mouse look (ge_mouse_look) only
    // takes the mouse over while the look hooks in src/mouse/mouse_look_hook.cpp
    // run; see src/mouse/mouse_look.h. While an interactive overlay (F4
    // Settings, console, achievements) is open the pointer is handed back so
    // the overlay gets the mouse instead of the game.
    ge::mouse::MouseLook::Get().Attach(window(), drawer, [this]
                                       { return HasInteractiveOverlay() || ge::settings::compare::Active(); });
  }

  bool HasAppOverlay() const override
  {
    return ge::fov::IsOpen();
  }

  void OnShutdown() override
  {
    ge::mouse::MouseLook::Get().Detach();
    ge::enginex::ShutdownMainMenu();
    ge::third_person::Shutdown();
    ge::fov::Shutdown();
    ge::engine::Shutdown();
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    rex::perf::FlushCsv();
#endif
  }

  void OnPreTerminateTitle() override
  {
    ge::mouse::MouseLook::Get().Detach();
    ge::enginex::ShutdownMainMenu();
    ge::third_person::Reset();
    ge::engine::Shutdown();
#ifdef REXGLUE_ENABLE_PERF_COUNTERS
    rex::perf::FlushCsv();
#endif
  }

  void OnConfigurePaths(rex::PathConfig &paths) override
  {
    // --game_data_root / REX_GAME_DATA_ROOT still win: this cvar is read
    // before any config file loads, so it's already non-empty here if set.
    if (paths.game_data_root.empty())
    {
      paths.game_data_root = utils::RepoRoot() / "assets";
    }

    // Hardware/rendering settings become the SDK's primary config file, so
    // the in-game Settings overlay's "Save to config" also lands here.
    paths.config_path = utils::SettingsDir() / "hardware.toml";

    // Input mapping lives in its own file, loaded manually below (the SDK
    // only auto-loads the single path above).
    utils::LoadSettingsFiles();
  }

  // Override virtual hooks for customization:
  // void OnPostInitLogging() override {}
  // void OnPreSetup(rex::RuntimeConfig& config) override {}
  // void OnLoadXexImage(std::string& xex_image) override {}
  // void OnPostLoadXexImage() override {}
  // void OnPostSetup() override {}
  // void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {}
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override;
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementNotificationDialog() override;
  // void OnShutdown() override {}
  // void OnConfigurePaths(rex::PathConfig& paths) override {}
};
