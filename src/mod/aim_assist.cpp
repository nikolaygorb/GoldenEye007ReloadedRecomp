#include "../game_settings.h"

#include <cstdint>
#include <cstring>
#include <initializer_list>

#include <rex/ppc/hook.h>

REX_EXTERN(__imp__sub_821FDB18); // Player look update, including native mouse hooks.
REX_EXTERN(__imp__sub_8222A198); // Snap/lock acquisition and update.
REX_EXTERN(__imp__sub_82229310); // Sticky-aim target selection.

namespace
{
  void ClearAssist(uint8_t *base, uint32_t player)
  {
    // Consume pending requests too, so turning assistance back on cannot
    // execute an old snap queued while assistance was disabled.
    for (uint32_t offset : {2616u, 2617u, 2618u, 2660u, 2661u, 2662u, 2663u})
      base[player + offset] = 0;
    base[player + 2584] = 0; // No sticky-aim target.
    std::memset(base + player + 2612, 0, sizeof(float)); // No residual friction blend.
  }
} // namespace

REX_HOOK_RAW(sub_821FDB18)
{
  // Clear an existing lock before the original's early-return checks, even
  // when the mouse is stationary or native mouse look is disabled.
  if (GetGameSettings().ge_disable_ads_aim_assist.Get())
    ClearAssist(base, ctx.r3.u32);
  __imp__sub_821FDB18(ctx, base);
}

REX_HOOK_RAW(sub_8222A198)
{
  if (GetGameSettings().ge_disable_ads_aim_assist.Get())
  {
    ClearAssist(base, ctx.r3.u32);
    return;
  }
  __imp__sub_8222A198(ctx, base);
}

REX_HOOK_RAW(sub_82229310)
{
  if (GetGameSettings().ge_disable_ads_aim_assist.Get())
  {
    ClearAssist(base, ctx.r3.u32);
    return;
  }
  __imp__sub_82229310(ctx, base);
}
