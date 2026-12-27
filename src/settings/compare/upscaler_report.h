#pragma once

#include <string>

namespace ge::settings::compare
{
  enum class UpscalerState { Starting, Running, Failed };

  struct UpscalerReport
  {
    UpscalerState state = UpscalerState::Starting;
    std::string status;
  };

  bool UpscalerEnabled();
  UpscalerReport ReadUpscalerReport();
}
