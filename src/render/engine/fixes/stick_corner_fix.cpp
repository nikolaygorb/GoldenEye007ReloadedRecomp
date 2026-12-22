#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/runtime.h>

#include <bit>
#include <cstdint>
#include <cstring>

REXCVAR_DEFINE_BOOL(ge_stick_corner_fix, true, "Gameplay",
                    "Keep a stick (or two movement keys) pushed fully down-left working")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_824E6DB0); // XINPUT_STATE to the game's buttons and axes.

// The game maps a thumb axis to 0..1 and stores it in 1/256 steps, so anything
// below -32512 becomes 0. Its radial dead zone (823F25D8 in sub_823F2338) takes
// a pair of exactly (0, 0) for "no input" and leaves the stick centred, but that
// pair is the full down-left corner: A+S on a keyboard, or a gamepad whose stick
// reaches the corner. One step off the corner, the dead zone handles it like the
// other three. The function runs only for a connected controller.
namespace
{
  constexpr uint32_t kLeftThumb = 8; // In XINPUT_STATE: x, then y (big-endian int16).
  constexpr uint32_t kRightThumb = 12;
  constexpr int16_t kLowestNonZero = -32512;

  int16_t LoadAxis(const uint8_t *axis)
  {
    uint16_t value;
    std::memcpy(&value, axis, sizeof(value));
    return static_cast<int16_t>(std::byteswap(value));
  }

  void StoreAxis(uint8_t *axis, int16_t value)
  {
    const uint16_t swapped = std::byteswap(static_cast<uint16_t>(value));
    std::memcpy(axis, &swapped, sizeof(swapped));
  }

  void LeaveCorner(uint8_t *thumb)
  {
    if (LoadAxis(thumb) >= kLowestNonZero || LoadAxis(thumb + 2) >= kLowestNonZero)
      return;
    StoreAxis(thumb, kLowestNonZero);
    StoreAxis(thumb + 2, kLowestNonZero);
  }
}

REX_HOOK_RAW(sub_824E6DB0)
{
  if (REXCVAR_GET(ge_stick_corner_fix))
  {
    uint8_t *state = base + ctx.r5.u32;
    LeaveCorner(state + kLeftThumb);
    LeaveCorner(state + kRightThumb);
  }
  __imp__sub_824E6DB0(ctx, base);
}
