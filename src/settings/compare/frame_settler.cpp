#include "frame_settler.h"
#include "options.h"

#include <atomic>
#include <chrono>

#include <fmt/format.h>
#include <imgui.h>
#include <rex/ui/shader_compile_activity.h>

namespace ge::settings::compare
{
  namespace
  {
    // The longest jitter sequence of FSR, XeSS and DLSS (72 phases at 3x):
    // after it, no history from the previous setting is left.
    constexpr uint64_t kHistorySwaps = 72;
    constexpr uint64_t kPlainSwaps = 8;
    constexpr double kStartLimit = 60, kSwapLimit = 10, kReportInterval = 0.1;
    // The indicator reports shaders only once making them has taken this long.
    constexpr double kShadersKnown =
        std::chrono::duration<double>(rex::ui::ShaderCompileFilter::kShowAfter).count() + 0.25;

    std::atomic<uint64_t> swaps{0};
  }

  void FrameSettler::CountSwap() { swaps.fetch_add(1, std::memory_order_relaxed); }

  void FrameSettler::Restart(bool after)
  {
    after_ = after;
    start_swap_ = last_swap_ = swaps.load(std::memory_order_relaxed);
    start_time_ = last_progress_ = ImGui::GetTime();
    next_report_ = 0;
    report_ = {};
    message_.clear();
  }

  Settling FrameSettler::Poll(const Option &option)
  {
    const bool history = UpscalerEnabled();
    const double now = ImGui::GetTime();
    const auto swap = swaps.load(std::memory_order_relaxed);
    if (history && now >= next_report_)
    {
      next_report_ = now + kReportInterval;
      report_ = ReadUpscalerReport();
    }
    const bool starting = history && report_.state == UpscalerState::Starting;
    if (starting || rex::ui::IsShaderCompileIndicatorShown()) return AwaitRenderer(starting, now, swap);
    // Without its upscaler the picture after isn't what its label says. The
    // one before still is what the game shows now.
    if (after_ && history && option.temporal && report_.state == UpscalerState::Failed) return Fail(report_.status);
    return AwaitSwaps(history, now, swap);
  }

  Settling FrameSettler::AwaitRenderer(bool upscaler, double now, uint64_t swap)
  {
    start_swap_ = last_swap_ = swap;
    last_progress_ = now;
    if (now - start_time_ > kStartLimit)
      return Fail(upscaler ? "The upscaler didn't start" : "Shaders are still compiling. Try again later.");
    message_ = fmt::format("{}... {} s", upscaler ? "Starting the upscaler" : "Compiling shaders",
                           int(now - start_time_));
    return Settling::Waiting;
  }

  Settling FrameSettler::AwaitSwaps(bool history, double now, uint64_t swap)
  {
    message_ = after_ ? "Rendering after..." : "Rendering before...";
    if (swap != last_swap_)
    {
      last_swap_ = swap;
      last_progress_ = now;
    }
    const bool shaders_known = !after_ || now - start_time_ >= kShadersKnown;
    if (shaders_known && swap - start_swap_ >= (history ? kHistorySwaps : kPlainSwaps)) return Settling::Done;
    return now - last_progress_ > kSwapLimit ? Fail("No new game frames") : Settling::Waiting;
  }

  Settling FrameSettler::Fail(std::string reason)
  {
    message_ = std::move(reason);
    return Settling::Failed;
  }
}
