#include "physics_timing.h"

#include <bit>
#include <chrono>
#include <cstring>

#include <rex/kernel/title_runtime.h>
#include <rex/ppc/hook.h>

#include "game_settings.h"

REX_EXTERN(__imp__sub_823984C8);
REX_EXTERN(__imp__sub_82397898);

namespace
{
  constexpr uint32_t kGameDeltaTime = 0x8283E904;
  constexpr uint32_t kHalfStep = 612;
  constexpr uint32_t kStep = 616;
  constexpr uint32_t kStepsRemaining = 624;
  constexpr uint32_t kStepsTotal = 628;
  constexpr uint32_t kAccumulateTime = 632;
  thread_local uint32_t g_updating_world = 0;

  uint32_t Load32(uint8_t *base, uint32_t address)
  {
    uint32_t value;
    std::memcpy(&value, base + address, sizeof(value));
    return std::byteswap(value);
  }

  void Store32(uint8_t *base, uint32_t address, uint32_t value)
  {
    value = std::byteswap(value);
    std::memcpy(base + address, &value, sizeof(value));
  }

  float LoadFloat(uint8_t *base, uint32_t address)
  {
    return std::bit_cast<float>(Load32(base, address));
  }
}

// 820D0904: f31 was min(game dt, 1/60). The normal physics path must receive
// the whole frame. The later slow-motion branch retains its original 0.05 cap.
void GePhysicsElapsed(PPCRegister &f31)
{
  if (!GetGameSettings().ge_physics_timing_fix.Get())
    return;
  rex::kernel::TitleRuntime *runtime = REX_RUNTIME();
  if (runtime == nullptr)
    return;
  uint8_t *base = runtime->GetMembase().GetBase();
  if (base == nullptr)
    return;
  const float elapsed = LoadFloat(base, kGameDeltaTime);
  if (std::isfinite(elapsed) && elapsed >= 0.0f && elapsed <= 0.2f)
    f31.f64 = elapsed;
}

// The world's update calls its scheduler before passing world+616 to the
// solver and character callbacks. Restore the authored step after the update;
// neither this nor other worlds should inherit the previous frame's step.
REX_HOOK_RAW(sub_823984C8)
{
  const uint32_t world = ctx.r3.u32;
  if (!GetGameSettings().ge_physics_timing_fix.Get() || base[world + kAccumulateTime])
  {
    __imp__sub_823984C8(ctx, base);
    return;
  }
  struct RestoreStep
  {
    uint8_t *base;
    uint32_t world, step, half_step, previous_world;
    ~RestoreStep()
    {
      Store32(base, world + kStep, step);
      Store32(base, world + kHalfStep, half_step);
      g_updating_world = previous_world;
    }
  } restore{base, world, Load32(base, world + kStep),
            Load32(base, world + kHalfStep), g_updating_world};
  g_updating_world = world;
  __imp__sub_823984C8(ctx, base);
}

// The original normal-mode scheduler rounds dt / step and forces at least
// one step, even at dt == 0. It therefore advances 1/60 s per rendered frame.
// Keep the game's accumulator/interpolation path for slow motion unchanged.
REX_HOOK_RAW(sub_82397898)
{
  const uint32_t world = ctx.r3.u32;
  if (g_updating_world != world || !GetGameSettings().ge_physics_timing_fix.Get() ||
      base[world + kAccumulateTime])
  {
    __imp__sub_82397898(ctx, base);
    return;
  }

  const float elapsed = float(ctx.f1.f64);
  const float maximum_step = LoadFloat(base, world + kStep);
  const auto plan = ge::physics::PlanSteps(elapsed, maximum_step);
  if (plan.count)
  {
    Store32(base, world + kStep, std::bit_cast<uint32_t>(plan.step));
    Store32(base, world + kHalfStep, std::bit_cast<uint32_t>(plan.step * 0.5f));
  }
  Store32(base, world + kStepsRemaining, plan.count);
  Store32(base, world + kStepsTotal, plan.count);
}
