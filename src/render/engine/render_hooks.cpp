#include "device_layout.h"
#include "scene_probe.h"

#include <chrono>

#include <rex/hook.h>
#include <rex/thread.h>

#include "../../game_cvars.h"
#include "../../settings/compare/compare.h"
#include "../../settings/enginex/guest_menu.h"
#include "../aspect_ratio.h"

REX_EXTERN(__imp__sub_82616530); // Vertex shader wrapper creation (wrapper, source).
REX_EXTERN(__imp__sub_82616370); // Pixel shader wrapper creation.
REX_EXTERN(__imp__sub_82386550); // Built-in vertex shader by index.
REX_EXTERN(__imp__sub_82386558); // Built-in pixel shader by index.
REX_EXTERN(__imp__sub_826712D8); // DrawVertices.
REX_EXTERN(__imp__sub_826716F0); // DrawIndexedVertices.
REX_EXTERN(__imp__sub_82671290); // DrawVerticesUP; after the inline data has been committed.
REX_EXTERN(__imp__sub_8260C060); // Title resolve wrapper (caller identifies the pass).
REX_EXTERN(__imp__sub_8267FB78); // D3D Resolve.
REX_EXTERN(__imp__sub_8267D888); // D3D Swap.
REX_EXTERN(__imp__sub_82676B20); // New command ring segment.
REX_EXTERN(__imp__sub_823C85B8); // CopyTo - FinalTarget (composition).
REX_EXTERN(__imp__sub_824D0178); // Full-screen/image quad, shader index in r4.

namespace scene = ge::engine::scene;
namespace
{
struct ResolveSite
{
  const PPCContext *context = nullptr;
  uint32_t site = 0;
};
thread_local ResolveSite resolve_site;

uint32_t Load32(const uint8_t *base, uint32_t address) { return ge::engine::Be32(base + address); }

// The comparison shows the paused world without the menu over it.
bool HidesMenuDraw(const uint8_t *base)
{
  return ge::settings::compare::Active() && ge::enginex::IsMenuCamera(base + ge::enginex::kRenderer);
}

void PaceFrame()
{
  using Clock = std::chrono::steady_clock;
  thread_local Clock::time_point previous{};
  if (previous != Clock::time_point{})
  {
    const auto period = std::chrono::nanoseconds{1'000'000'000 / ge::TargetFrameRate()};
    const auto remaining = std::chrono::ceil<std::chrono::microseconds>(previous + period - Clock::now());
    if (remaining > std::chrono::microseconds::zero())
      rex::thread::Sleep(remaining);
  }
  previous = Clock::now();
}
} // namespace

REX_HOOK_RAW(sub_82616530)
{
  const uint32_t wrapper = ctx.r3.u32, source = ctx.r4.u32;
  __imp__sub_82616530(ctx, base);
  if (scene::Enabled())
    scene::OnCreateShader(false, source, Load32(base, wrapper + 8));
}
REX_HOOK_RAW(sub_82616370)
{
  const uint32_t wrapper = ctx.r3.u32, source = ctx.r4.u32;
  __imp__sub_82616370(ctx, base);
  if (scene::Enabled())
    scene::OnCreateShader(true, source, Load32(base, wrapper + 8));
}
REX_HOOK_RAW(sub_82386550)
{
  const uint32_t index = ctx.r4.u32;
  __imp__sub_82386550(ctx, base);
  if (scene::Enabled())
    scene::OnSelectShader(false, index, ctx.r3.u32);
}
REX_HOOK_RAW(sub_82386558)
{
  const uint32_t index = ctx.r4.u32;
  __imp__sub_82386558(ctx, base);
  if (scene::Enabled())
    scene::OnSelectShader(true, index, ctx.r3.u32);
}

#define GE_SCENE_DRAW(symbol, hidden)                                                                        \
  REX_HOOK_RAW(symbol)                                                                                       \
  {                                                                                                          \
    if (hidden)                                                                                              \
      return;                                                                                                \
    const uint32_t device = ctx.r3.u32;                                                                      \
    const bool active = scene::Active();                                                                     \
    if (active)                                                                                              \
      scene::BeforeDraw(device);                                                                             \
    __imp__##symbol(ctx, base);                                                                              \
    if (active)                                                                                              \
      scene::AfterDraw(device);                                                                              \
  }
GE_SCENE_DRAW(sub_826712D8, HidesMenuDraw(base))
GE_SCENE_DRAW(sub_826716F0, HidesMenuDraw(base))
// Full-screen passes, which can follow the menu while its camera is still set.
GE_SCENE_DRAW(sub_82671290, false)
#undef GE_SCENE_DRAW

REX_HOOK_RAW(sub_8260C060)
{
  const ResolveSite outer = resolve_site;
  resolve_site = {&ctx, uint32_t(ctx.lr)};
  __imp__sub_8260C060(ctx, base);
  resolve_site = outer;
}
REX_HOOK_RAW(sub_8267FB78)
{
  const uint32_t device = ctx.r3.u32;
  if (scene::Active())
    scene::BeforeResolve(device, resolve_site.context == &ctx ? resolve_site.site : uint32_t(ctx.lr),
                         ctx.r4.u32);
  __imp__sub_8267FB78(ctx, base);
  if (scene::Active())
    scene::AfterResolve(device);
}
REX_HOOK_RAW(sub_8267D888)
{
  PaceFrame();
  ge::aspect::Update(base);
  const uint32_t device = ctx.r3.u32;
  if (scene::Active())
    scene::BeforeSwap(device);
  __imp__sub_8267D888(ctx, base);
  ge::settings::compare::OnSwap();
  if (scene::Enabled())
    scene::OnSwap(device);
}
REX_HOOK_RAW(sub_82676B20)
{
  const uint32_t device = ctx.r3.u32;
  const bool active = scene::Active();
  if (active)
    scene::BeforeKick(device);
  __imp__sub_82676B20(ctx, base);
  if (active)
    scene::AfterKick(device);
}
REX_HOOK_RAW(sub_823C85B8)
{
  __imp__sub_823C85B8(ctx, base);
  if (scene::Active())
    scene::AfterComposition(Load32(base, 0x828750F0 + 2376));
}
REX_HOOK_RAW(sub_824D0178)
{
  // Same quad, UVs and source texture; only replace the AA pixel shader with
  // the title's ordinary copy. Opt-in until image comparisons are complete.
  if (ctx.r4.u32 == 77 && scene::ReplacePostAA())
    ctx.r4.u64 = 0;
  __imp__sub_824D0178(ctx, base);
}
