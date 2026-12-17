#include "model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/runtime.h>
#include <rex/ui/displays.h>
#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/fsr_versions.h>
#include <rex/ui/vulkan/provider.h>

namespace ge::settings
{
  namespace
  {
    using rex::launcher::RowKind;

    struct Capabilities
    {
      bool fsr3 = false, fsr4 = false, fg3 = false, fg4 = false;
      bool xess = false, dlss = false, dlss_fg = false;

      bool Allows(std::string_view name) const
      {
        if (name.empty()) return true;
        const auto separator = name.find('|');
        if (separator != std::string_view::npos)
          return Allows(name.substr(0, separator)) || Allows(name.substr(separator + 1));
#ifdef _WIN32
        if (name == "windows") return true;
#else
        if (name == "linux") return true;
#endif
        if (name == "fsr4:upscaler") return fsr4;
        if (name == "fsr4:frame_generation") return fg4;
        if (name == "xess:upscaler" || name == "file:libxess") return xess;
        if (name == "dlss:upscaler" || name == "file:nvngx_dlss") return dlss;
        if (name == "dlss:frame_generation" || name == "file:nvngx_dlssg") return dlss_fg;
        if (name == "file:amd_fidelityfx_upscaler_vk") return fsr3 || fsr4;
        if (name == "file:amd_fidelityfx_framegeneration_vk") return fg3 || fg4;
        return false;
      }
    };

    Capabilities DetectCapabilities()
    {
      Capabilities caps;
      auto *runtime = rex::Runtime::instance();
      auto *graphics = runtime ? runtime->graphics_system() : nullptr;
      auto *provider = graphics ? dynamic_cast<rex::ui::vulkan::VulkanProvider *>(graphics->provider()) : nullptr;
      if (auto *device = provider ? provider->vulkan_device() : nullptr)
      {
        caps.xess = device->xess_ready();
        caps.dlss = device->ngx_sr_ready();
        caps.dlss_fg = device->ngx_fg_ready();
        rex::ui::vulkan::FsrVersions versions;
        std::string reason;
        if (rex::ui::vulkan::QueryFsrVersions(*device, versions, reason))
        {
          caps.fsr3 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 3);
          caps.fsr4 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 4);
          caps.fg3 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 3);
          caps.fg4 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 4);
        }
      }
      return caps;
    }

    bool Include(const Row &row)
    {
      if (row.key.empty()) return false;
      if (row.page == "Game" || row.key == "user_language") return true;
      if (row.page == "Controls" || row.kind == RowKind::kKeybind) return row.key != "input_backend";
      if (row.page == "Display") return row.key != "monitor";
      constexpr std::array<std::string_view, 12> graphics = {
          "native_resolution_scale", "native_temporal_upscaler", "native_scene_upscale",
          "native_fsr_sharpness", "native_frame_generation", "present_effect",
          "present_fsr_sharpness_reduction", "present_cas_additional_sharpness", "swap_post_effect",
          "anisotropic_override", "ge_disable_motion_blur", "ge_disable_depth_of_field"};
      return row.page == "Graphics" && std::ranges::find(graphics, row.key) != graphics.end();
    }

    void AddBindings(std::vector<Row> &rows)
    {
      constexpr std::array keys = {"a", "b", "x", "y", "left_trigger", "right_trigger",
          "left_shoulder", "right_shoulder", "lstick_up", "lstick_down", "lstick_left",
          "lstick_right", "lstick_press", "rstick_up", "rstick_down", "rstick_left", "rstick_right",
          "rstick_press", "dpad_up", "dpad_down", "dpad_left", "dpad_right", "back", "start", "guide"};
      for (const auto *key : keys)
      {
        Row row;
        row.key = fmt::format("keybind_{}", key);
        row.label = key;
        std::ranges::replace(row.label, '_', ' ');
        row.kind = RowKind::kKeybind;
        row.page = "Bindings";
        row.file = "mapping";
        rows.push_back(std::move(row));
      }
    }

    void FillChoices(Row &row, const Capabilities &caps)
    {
      using rex::launcher::QuoteString;
      if (row.source == "display_modes")
      {
        row.choices.push_back({"\"\"", "Default", ""});
        const auto displays = rex::ui::EnumerateDisplays();
        const auto monitor = rex::launcher::ValueNumber(rex::cvar::GetFlagByName("monitor")).value_or(0);
        if (!displays.empty())
        {
          std::set<std::pair<int, int>> sizes;
          for (const auto &mode : displays[size_t(std::clamp(monitor, 0.0, double(displays.size() - 1)))].modes)
            sizes.emplace(mode.width, mode.height);
          for (const auto &[width, height] : sizes)
          {
            const auto label = fmt::format("{}x{}", width, height);
            row.choices.push_back({QuoteString(label), label, ""});
          }
        }
      }
      if (row.kind == RowKind::kToggle)
        row.choices = {{"false", row.invert ? "On" : "Off", ""}, {"true", row.invert ? "Off" : "On", ""}};
      if (row.kind == RowKind::kSlider && row.step > 0)
      {
        if (row.key == "native_resolution_scale") row.choices.push_back({"0", "Auto", ""});
        const int steps = std::clamp(int(std::round((row.max - row.min) / row.step)), 0, 1000);
        for (int step = 0; step <= steps; ++step)
        {
          const double value = row.min + step * row.step;
          const auto stored = row.integer ? fmt::format("{}", int(std::round(value))) : fmt::format("{:.6g}", value);
          row.choices.push_back({stored, fmt::format("{:.{}f}", value, row.decimals), ""});
        }
      }
      std::erase_if(row.choices, [&](const auto &choice) {
        if (!caps.Allows(choice.only)) return true;
        if (Unquote(choice.value) != "fsr3") return false;
        return (row.key == "native_frame_generation" && !caps.fg3) ||
               (row.key == "native_temporal_upscaler" && !caps.fsr3);
      });
    }
  }

  bool NativeRenderer()
  {
    auto *runtime = rex::Runtime::instance();
    auto *graphics = runtime ? runtime->graphics_system() : nullptr;
    return graphics && graphics->GetTitleSceneProtocolVersion() != 0;
  }

  std::vector<Row> LoadCatalog(std::string &error)
  {
    rex::launcher::Manifest manifest;
    if (!rex::launcher::LoadManifest(rex::filesystem::GetExecutableFolder() / "launcher", manifest, error))
      return {};
    const auto caps = DetectCapabilities();
    std::vector<Row> rows;
    for (auto &row : manifest.rows)
    {
      if (!Include(row) || !caps.Allows(row.only)) continue;
      if (row.key == "user_language") row.page = "Game";
      if (row.kind == RowKind::kKeybind) row.page = "Bindings";
      // The guest video mode and the screen aspect the game's windows are placed for are set at start.
      if (row.key == "resolution" || row.key == "display_aspect" || row.key == "skip_intro_movies")
        row.restart = true;
      FillChoices(row, caps);
      rows.push_back(std::move(row));
    }
    AddBindings(rows);
    return rows;
  }
}