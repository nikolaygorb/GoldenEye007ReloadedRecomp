#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/runtime.h>

#include <bit>
#include <cstdint>
#include <cstring>

REXCVAR_DEFINE_BOOL(ge_input_latch_fix, true, "Gameplay",
                    "Keep single presses (shots, weapon switch, reload) working above 60 FPS")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_823F17F8); // Input device latch.

namespace
{
  constexpr uint32_t kLatchedRecord = 52; // record the game's queries read
  constexpr uint32_t kLatestRecord = 56;  // record of the latest poll
  // Fields 0x8256AA60 copies from the latest record into the latched one.
  constexpr uint32_t kTime = 8;
  constexpr uint32_t kHeld = 12;
  constexpr uint32_t kAxesOffset = 24;
  constexpr uint32_t kAxesSize = 104;

  uint32_t Load32(const uint8_t *base, uint32_t address)
  {
    uint32_t value;
    std::memcpy(&value, base + address, sizeof(value));
    return std::byteswap(value);
  }
}

REX_HOOK_RAW(sub_823F17F8)
{
  const uint32_t device = ctx.r3.u32;
  __imp__sub_823F17F8(ctx, base);
  if (!REXCVAR_GET(ge_input_latch_fix))
    return;

  const uint32_t latched = Load32(base, device + kLatchedRecord);
  const uint32_t latest = Load32(base, device + kLatestRecord);
  if (!latched || !latest || latched == latest)
    return;
  std::memcpy(base + latched + kAxesOffset, base + latest + kAxesOffset, kAxesSize);
  std::memcpy(base + latched + kHeld, base + latest + kHeld, 4);
  std::memcpy(base + latched + kTime, base + latest + kTime, 4);
}
