#include "upscaler_report.h"

#include <fstream>
#include <string_view>

#include <rex/cvar.h>
#include <rex/filesystem.h>

namespace ge::settings::compare
{
  namespace
  {
    std::string Provider() { return rex::cvar::GetFlagByName("native_temporal_upscaler"); }

    std::string_view DisplayName(std::string_view provider)
    {
      if (provider == "xess") return "Intel XeSS";
      if (provider == "dlss") return "NVIDIA DLSS";
      return "AMD FSR";
    }
  }

  bool UpscalerEnabled()
  {
    const auto provider = Provider();
    return !provider.empty() && provider != "off";
  }

  // The renderer keeps the plain picture while a provider starts or when it
  // can't run, and says so only in this file.
  UpscalerReport ReadUpscalerReport()
  {
    std::ifstream file(rex::filesystem::GetExecutableFolder() / "logs" / "upscaler.log");
    if (!file) return {UpscalerState::Running, {}};
    std::string line;
    // The file is rewritten in place: a line without its end is still being written.
    if (!std::getline(file, line) || file.eof()) return {};
    const auto name = DisplayName(Provider());
    if (!line.starts_with(name)) return {};
    const auto state = std::string_view(line).substr(name.size());
    if (state.starts_with(" on, not used")) return {};
    const bool failed = state.starts_with(" unavailable") || state.starts_with(" failed");
    const auto without_gpu_name = line.substr(0, line.rfind(", "));
    return {failed ? UpscalerState::Failed : UpscalerState::Running, without_gpu_name};
  }
}
