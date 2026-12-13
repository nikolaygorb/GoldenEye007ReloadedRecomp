// sub_82678400 is the XDK poll behind BlockUntilRingSpace: it returns nonzero to keep
// waiting for the GPU to free command-ring space and zero once the wait is over. The
// original poll is a few nops, so the render thread spins flat out while the emulated
// GPU is behind. Only the pause between polls changes; the result is untouched.
#include <chrono>
#include <thread>

#include <rex/ppc/hook.h>

#include "../game_settings.h"

REX_EXTERN(__imp__sub_82678400);

namespace
{
  enum GpuWaitMode : int32_t
  {
    kBusySpin = 0,
    kYield = 1,
    kSleep = 2,
  };

  constexpr std::chrono::microseconds kSleepPause{200};
} // namespace

REX_HOOK_RAW(sub_82678400)
{
  __imp__sub_82678400(ctx, base);
  if (ctx.r3.u32 == 0)
    return;

  switch (GetGameSettings().gpu_wait_mode.Get())
  {
  case kYield:
    std::this_thread::yield();
    break;
  case kSleep:
    std::this_thread::sleep_for(kSleepPause);
    break;
  default:
    break;
  }
}
