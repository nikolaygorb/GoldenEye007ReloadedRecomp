#include "../game_settings.h"
#include "../mouse/mouse_look.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

#include <rex/ppc/hook.h>

namespace
{
  // rex::CallFrame left the SDK; a plain context copy serves the same use.
  struct CallFrame
  {
    PPCContext ctx;
    explicit CallFrame(const PPCContext &c) : ctx(c) {}
  };
} // namespace

REX_EXTERN(__imp__sub_821F17C0); // Free look update (player+2353 set).
REX_EXTERN(sub_822218C8);        // Player input (player+328), 0 when blocked.
REX_EXTERN(sub_821EFCA8);        // Player is in XPlayerMode_LadderGeneric.

namespace
{
  constexpr uint32_t kFreeLookOn = 2353, kFreeLook = 2368; // x = pitch, y = yaw.
  constexpr uint32_t kScripted = 124;
  // While scripted (car sections) the sequence sets the limits, in degrees:
  // pitch min/max, then yaw min/max.
  constexpr uint32_t kScriptedLimits = 1156;
  // The title's limits otherwise (degrees, same order): on a ladder, and the rest.
  constexpr uint32_t kLadderLimits = 0x827F02CC, kDefaultLimits = 0x827F02BC;
  constexpr uint32_t kRightStick = 24; // In the input block: x, then y.
  constexpr uint32_t kPlayerFov = 2576, kUnzoomedFov = 0x827F2854;
  constexpr float kRadiansPerDegree = 0.017453292f;
  // Stick deflection that counts as a gamepad taking over.
  constexpr float kStickActive = 0.05f;

  uint32_t Load32(const uint8_t *base, uint32_t a)
  {
    uint32_t v;
    std::memcpy(&v, base + a, 4);
    return std::byteswap(v);
  }
  float LoadFloat(const uint8_t *base, uint32_t a) { return std::bit_cast<float>(Load32(base, a)); }
  void StoreFloat(uint8_t *base, uint32_t a, float f)
  {
    const uint32_t v = std::byteswap(std::bit_cast<uint32_t>(f));
    std::memcpy(base + a, &v, 4);
  }

  uint32_t Call(PPCContext &ctx, uint8_t *base, PPCFunc *fn, uint32_t r3)
  {
    CallFrame frame(ctx);
    frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
    frame.ctx.lr = 0;
    frame.ctx.r3.u64 = r3;
    fn(frame.ctx, base);
    return frame.ctx.r3.u32;
  }

  struct Limits
  {
    float pitch_min, pitch_max, yaw_min, yaw_max;
  };

  // The same choice as sub_821F17C0 makes.
  Limits FreeLookLimits(PPCContext &ctx, uint8_t *base, uint32_t player)
  {
    uint32_t table = kDefaultLimits;
    if (Call(ctx, base, sub_821EFCA8, player) & 0xFF)
      table = kLadderLimits;
    else if (base[player + kScripted])
      table = player + kScriptedLimits;
    return {LoadFloat(base, table) * kRadiansPerDegree, LoadFloat(base, table + 4) * kRadiansPerDegree,
            LoadFloat(base, table + 8) * kRadiansPerDegree, LoadFloat(base, table + 12) * kRadiansPerDegree};
  }

  // Same scaling as the on-foot mouse look (mouse_look_hook.cpp).
  double ZoomScale(const uint8_t *base, uint32_t player)
  {
    if (!GetGameSettings().ge_mouse_zoom_scaling.Get())
      return 1.0;
    const double fov = LoadFloat(base, player + kPlayerFov);
    const double unzoomed = LoadFloat(base, kUnzoomedFov);
    const auto plausible = [](double f) { return std::isfinite(f) && f > 0.02 && f < 3.0; };
    if (!plausible(fov) || !plausible(unzoomed))
      return 1.0;
    const double scale = std::tan(fov * 0.5) / std::tan(unzoomed * 0.5);
    if (scale >= 0.999)
      return 1.0;
    return std::clamp(scale * GetGameSettings().ge_mouse_zoom_sensitivity.Get(), 0.02, 1.0);
  }

  float Clamp(float v, float lo, float hi)
  {
    // Limits come from game data; never let a reversed pair produce NaN/garbage.
    return lo <= hi ? std::clamp(v, lo, hi) : v;
  }
} // namespace

REX_HOOK_RAW(sub_821F17C0)
{
  const uint32_t player = ctx.r3.u32;
  auto &look = ge::mouse::MouseLook::Get();
  if (!GetGameSettings().ge_mouse_free_look.Get() || !look.Enabled() || !base[player + kFreeLookOn])
  {
    __imp__sub_821F17C0(ctx, base);
    return;
  }
  const float pitch_before = LoadFloat(base, player + kFreeLook);
  const float yaw_before = LoadFloat(base, player + kFreeLook + 4);
  __imp__sub_821F17C0(ctx, base);

  const uint32_t input = Call(ctx, base, sub_822218C8, player);
  if (!input)
    return; // The title did not move it either.
  const bool stick = std::abs(LoadFloat(base, input + kRightStick)) +
                         std::abs(LoadFloat(base, input + kRightStick + 4)) >
                     kStickActive;
  // Also keeps the mouse captured (away from the stick emulation) while here.
  const std::optional<ge::mouse::Turn> turn = look.Consume(ZoomScale(base, player));

  // A gamepad stick keeps the title's update; without one the head stays put
  // instead of drifting back to the centre.
  float pitch = stick ? LoadFloat(base, player + kFreeLook) : pitch_before;
  float yaw = stick ? LoadFloat(base, player + kFreeLook + 4) : yaw_before;
  if (turn)
  {
    yaw += float(turn->yaw);
    pitch += float(turn->pitch);
  }
  if (!std::isfinite(pitch) || !std::isfinite(yaw))
    return;
  const Limits limits = FreeLookLimits(ctx, base, player);
  StoreFloat(base, player + kFreeLook, Clamp(pitch, limits.pitch_min, limits.pitch_max));
  StoreFloat(base, player + kFreeLook + 4, Clamp(yaw, limits.yaw_min, limits.yaw_max));
}
