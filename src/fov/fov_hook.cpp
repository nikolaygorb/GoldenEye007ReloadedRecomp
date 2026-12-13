#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>

#include <rex/ppc/hook.h>

#include "../game_settings.h"
#include "fov.h"

REX_EXTERN(__imp__sub_821038F0);

namespace
{
  constexpr double kRadians = std::numbers::pi / 180.0;
  constexpr uint32_t kVerticalFov = 544;
  constexpr uint32_t kPrimaryStack = 608;
  constexpr uint32_t kStackTop = 148;
  constexpr uint32_t kStackHandlers = 20;
  constexpr uint32_t kFirstPersonVtable = 0x82004C20;
  constexpr uint32_t kShoulderVtable = 0x82005088;

  std::atomic<float> g_game_fov{0.f}, g_applied_fov{0.f};

  uint32_t Load32(const uint8_t *base, uint32_t address)
  {
    uint32_t bits;
    std::memcpy(&bits, base + address, sizeof(bits));
    return std::byteswap(bits);
  }

  bool GameplayCamera(const uint8_t *base, uint32_t camera)
  {
    const uint32_t stack = camera + kPrimaryStack;
    const uint32_t top = Load32(base, stack + kStackTop);
    if (top >= 32) // Includes an empty stack (-1).
      return false;
    const uint32_t handler = Load32(base, stack + kStackHandlers + top * 4);
    if (!handler)
      return false;
    const uint32_t vtable = Load32(base, handler);
    return vtable == kFirstPersonVtable || vtable == kShoulderVtable;
  }
} // namespace

namespace ge::fov
{
  float LastGameFov() { return g_game_fov.load(std::memory_order_relaxed); }
  float LastAppliedFov() { return g_applied_fov.load(std::memory_order_relaxed); }
} // namespace ge::fov

// XSgCameraNode update sub_821060D0 has just blended its handlers' FOVs into
// camera+544 (vertical degrees). sub_821038F0 derives +548 (horizontal degrees)
// using the viewport aspect. Change the freshly computed vertical value here,
// before either angle is used for projection/culling, on both GPU plugins.
REX_HOOK_RAW(sub_821038F0)
{
  const uint32_t caller = uint32_t(ctx.lr);
  const uint32_t camera = ctx.r3.u32;
  if (caller >= 0x821060D0 && caller < 0x821065B0 && GameplayCamera(base, camera))
  {
    const float game = std::bit_cast<float>(Load32(base, camera + kVerticalFov));
    const double scale = GetGameSettings().ge_fov_scale.Get();
    if (std::isfinite(game) && game > 0.f && game < 179.f &&
        std::isfinite(scale) && scale >= ge::fov::kScaleMin && scale <= ge::fov::kScaleMax)
    {
      // Scaling tan(FOV/2) preserves the ratio between normal and aimed views.
      // At 100% leave the guest value untouched, including its rounding.
      const float applied = scale == 1.0 ? game :
          float(2.0 * std::atan(std::tan(game * kRadians * 0.5) * scale) / kRadians);
      g_game_fov.store(game, std::memory_order_relaxed);
      g_applied_fov.store(applied, std::memory_order_relaxed);
      if (scale != 1.0)
      {
        const uint32_t bits = std::byteswap(std::bit_cast<uint32_t>(applied));
        std::memcpy(base + camera + kVerticalFov, &bits, sizeof(bits));
      }
    }
  }
  __imp__sub_821038F0(ctx, base);
}
