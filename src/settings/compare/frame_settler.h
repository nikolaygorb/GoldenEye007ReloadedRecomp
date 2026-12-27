#pragma once

#include "upscaler_report.h"

#include <cstdint>

namespace ge::settings::compare
{
  struct Option;

  enum class Settling { Waiting, Done, Failed };

  class FrameSettler
  {
  public:
    static void CountSwap();

    void Restart(bool after);
    Settling Poll(const Option &option);
    const std::string &Message() const { return message_; }
    const std::string &UpscalerStatus() const { return report_.status; }

  private:
    Settling AwaitRenderer(bool upscaler, double now, uint64_t swap);
    Settling AwaitSwaps(bool history, double now, uint64_t swap);
    Settling Fail(std::string reason);

    bool after_ = false;
    uint64_t start_swap_ = 0, last_swap_ = 0;
    double start_time_ = 0, last_progress_ = 0, next_report_ = 0;
    UpscalerReport report_;
    std::string message_;
  };
}
