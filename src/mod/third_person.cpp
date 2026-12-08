#include "third_person.h"
#include "../game_cvars.h"
#include "camera_math.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <mutex>
#include <utility>

#include <rex/hook.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/window.h>

REX_EXTERN(__imp__sub_821060D0); // XSgCameraNode update.
REX_EXTERN(__imp__sub_82105BD0); // Blend one camera control stack.
REX_EXTERN(__imp__sub_822071F8); // Local player view-model / body visibility.
REX_EXTERN(__imp__sub_82211E80); // Player weapon reticle HUD update.
REX_EXTERN(__imp__sub_823EBB40); // Synchronous raycast request.
REX_EXTERN(__imp__sub_823EB4B8); // Raycast candidate filter.
REX_EXTERN(__imp__sub_821ECE30); // Eye ray through a screen point (shot ray, target acquisition).
REX_EXTERN(sub_820FEF48);        // Resolve a first-person handler's local player.
REX_EXTERN(sub_82224CB0);        // Segment visibility query (owns/releases its raycast request).
REX_EXTERN(sub_822EE258);        // Look up a live item by its handle.
REX_EXTERN(sub_820D4038);        // Camera-manager window -> camera lookup.
REX_EXTERN(sub_8221C980);        // Player position, using the active physics body if present.
REX_EXTERN(sub_8221C720);        // Player Euler rotation, same source as its look integrator.
REX_EXTERN(sub_821FD7A8);        // Aiming through a scope (the title hides the gun model for its mask).

namespace ge::third_person
{
  namespace
  {
    using math::Quaternion;
    using math::Vec3;
    constexpr uint32_t kFirstPersonVtable = 0x82004C20;
    constexpr uint32_t kStackBegin = 608, kStackStride = 784;
    constexpr uint32_t kPosition = 672, kRotation = 720;
    constexpr uint32_t kPlayerHandle = 40, kFirstPerson = 2217;
    constexpr uint32_t kModelFirstPerson = 752, kModelBody = 748;
    // sub_821ECD60 sets the eye pose (+1312/+1328) from this same first-person
    // camera, and sub_821ECE30 unprojects the reticle point (+964/+968, screen
    // 0..1) from it into the shot ray: origin +2288, unit direction +2304.
    // Weapons add their spread to exactly this ray, and the HUD draws the
    // reticle at the same point (sub_821ED148). Target acquisition and lock-on
    // (sub_8222A198) cast their own ray through the same point into locals.
    constexpr uint32_t kReticle = 964;
    constexpr uint32_t kAimBlend = 2244;
    constexpr uint32_t kScreenCentre = 0x82000BDC; // The title's 0.5 constant.
    // Depth (m) at which the third-person crosshair line crosses the first-person
    // one, so switching views keeps the target near the centre (as in PDZ).
    constexpr float kConvergeDistance = 10.f;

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
    Vec3 LoadVec(const uint8_t *base, uint32_t a)
    {
      return {LoadFloat(base, a), LoadFloat(base, a + 4), LoadFloat(base, a + 8)};
    }
    void StoreVec(uint8_t *base, uint32_t a, Vec3 v)
    {
      StoreFloat(base, a, v.x);
      StoreFloat(base, a + 4, v.y);
      StoreFloat(base, a + 8, v.z);
    }

    struct ViewState
    {
      uint32_t camera = 0, handle = 0, window = 0;
      float fraction = 1.f;
      bool moved = false;
      bool distance_valid = false;
      bool visited = false;
      bool follow_valid = false;
      float height_velocity = 0.f;
      Vec3 pivot{}, pivot_target{};
      // The first-person view direction in control-local axes, smoothed.
      Vec3 sight{0, 0, 1};
      uint64_t serial = 0;
    };
    // Camera stacks update on the guest scene thread. Only identity is published
    // to player visibility callbacks; no cached player pointer is dereferenced.
    std::array<ViewState, 4> views;
    std::array<std::atomic<uint32_t>, 4> visible_handles{};

    // The third-person camera, published for the shot-ray hook (player update).
    // Position and view direction are kept relative to the player in
    // control-local axes, so they follow a turn made after the camera update.
    struct AimShare
    {
      std::mutex lock;
      uint32_t handle = 0;
      Vec3 local{}, direction{};
      // The last trace, reused while camera and control pose are unchanged:
      // the title rebuilds the shot ray several times per player update.
      // Every camera update clears it, so moving characters are seen.
      bool cached = false, cache_clear = false;
      Vec3 cache_camera{}, cache_forward{}, cache_origin{}, cache_target{};
    };
    std::array<AimShare, 4> aim_shares;

    void PublishCamera(int index, uint32_t handle, Vec3 local, Vec3 direction)
    {
      std::lock_guard guard(aim_shares[index].lock);
      aim_shares[index].handle = handle;
      aim_shares[index].local = local;
      aim_shares[index].direction = direction;
      aim_shares[index].cached = false;
    }
    Vec3 ToLocal(const math::Basis &axes, Vec3 v)
    {
      return {math::Dot(v, axes.right), math::Dot(v, axes.up), math::Dot(v, axes.forward)};
    }
    Vec3 ToWorld(const math::Basis &axes, Vec3 v)
    {
      return axes.right * v.x + axes.up * v.y + axes.forward * v.z;
    }
    thread_local uint32_t updating_camera = 0;
    thread_local int updating_view = -1;
    uint64_t view_serial = 0;

    struct RayScope
    {
      uint32_t owner, first_model, body_model;
      float distance;
      bool called = false;
      bool hit = false;
    };
    thread_local RayScope *ray_scope = nullptr;

    template <typename T> struct ScopedValue
    {
      T &slot;
      T previous;
      ScopedValue(T &slot, T value) : slot(slot), previous(std::exchange(slot, value)) {}
      ~ScopedValue() { slot = previous; }
    };

    bool Active(const uint8_t *base, uint32_t player)
    {
      const uint32_t handle = Load32(base, player + kPlayerHandle);
      for (auto &v : visible_handles)
        if (handle && v.load(std::memory_order_relaxed) == handle)
          return true;
      return false;
    }

    // Use the title's complete request lifecycle. The two raycast hooks below
    // only inspect requests made inside this scope, and exclude this player's
    // geometry before the engine selects the nearest hit.
    float Trace(PPCContext &ctx, uint8_t *base, uint32_t player, Vec3 from, Vec3 to)
    {
      const Vec3 delta = to - from;
      const float length = delta.Length();
      if (!from.Finite() || !to.Finite() || !(length > 1e-4f))
        return 0.f;
      const uint32_t owner = Load32(base, player + 24);
      RayScope ray{owner, Load32(base, owner + kModelFirstPerson), Load32(base, owner + kModelBody), length};
      rex::CallFrame frame(ctx);
      frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      frame.ctx.lr = 0;
      // PPC vector lanes are reversed in their host representation.
      frame.ctx.v1.f32[3] = from.x;
      frame.ctx.v1.f32[2] = from.y;
      frame.ctx.v1.f32[1] = from.z;
      frame.ctx.v1.f32[0] = 1.f;
      frame.ctx.v2.f32[3] = delta.x;
      frame.ctx.v2.f32[2] = delta.y;
      frame.ctx.v2.f32[1] = delta.z;
      frame.ctx.v2.f32[0] = 0.f;
      frame.ctx.r4.u64 = owner;
      ScopedValue guard(ray_scope, &ray);
      sub_82224CB0(frame.ctx, base);
      // A missing/invalid query must pull the camera back to the eyes.
      return ray.called ? (ray.hit ? ray.distance : std::numeric_limits<float>::infinity()) : 0.f;
    }

    float Clearance(PPCContext &ctx, uint8_t *base, uint32_t player, Vec3 from, Vec3 to,
                    const math::Basis &axes)
    {
      const float length = (to - from).Length();
      if (length <= 1e-4f)
        return 1.f;
      float free = math::WallFraction(Trace(ctx, base, player, from, to), length);
      for (Vec3 side : {axes.right * .12f, axes.right * -.12f, axes.up * .12f, axes.up * -.12f})
        free = std::min(free, math::WallFraction(Trace(ctx, base, player, from + side, to + side), length));
      return free;
    }

    bool PlayerPose(PPCContext &ctx, uint8_t *base, uint32_t player, Vec3 &position, math::Basis &axes)
    {
      rex::CallFrame frame(ctx);
      frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      frame.ctx.lr = 0;
      const uint32_t scratch = frame.ctx.r1.u32 + 0x40;
      frame.ctx.r3.u64 = scratch;
      frame.ctx.r4.u64 = player;
      sub_8221C980(frame.ctx, base);
      position = LoadVec(base, scratch);
      frame.ctx.r3.u64 = scratch;
      frame.ctx.r4.u64 = player;
      sub_8221C720(frame.ctx, base);
      const Vec3 angles = LoadVec(base, scratch);
      const float pitch = LoadFloat(base, player + 2140);
      if (!position.Finite() || !angles.Finite() || !std::isfinite(pitch))
        return false;
      axes = math::ControlAxes(angles.y, pitch);
      return axes.right.Finite() && axes.up.Finite() && axes.forward.Finite();
    }

    // A scoped weapon (or scope attachment) while aiming. The title shows its
    // scope mask for this, so it must never be seen from behind Bond's head.
    bool Scoped(PPCContext &ctx, uint8_t *base, uint32_t player)
    {
      rex::CallFrame frame(ctx);
      frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      frame.ctx.lr = 0;
      frame.ctx.r3.u64 = player;
      sub_821FD7A8(frame.ctx, base);
      return frame.ctx.r3.u8 != 0;
    }

    void Visibility(PPCContext &ctx, uint8_t *base, uint32_t player)
    {
      rex::CallFrame frame(ctx);
      frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      frame.ctx.lr = 0;
      frame.ctx.r3.u64 = player;
      frame.ctx.r4.u64 = Active(base, player) ? 0 : base[player + kFirstPerson];
      __imp__sub_822071F8(frame.ctx, base);
    }

    void RestoreVisibility(PPCContext &ctx, uint8_t *base, uint32_t handle)
    {
      if (!handle)
        return;
      uint32_t player;
      {
        rex::CallFrame frame(ctx);
        frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
        frame.ctx.lr = 0;
        frame.ctx.r3.u64 = 0x8283D648;
        frame.ctx.r4.u64 = handle;
        sub_822EE258(frame.ctx, base);
        player = frame.ctx.r3.u32;
      }
      // Never use a player pointer retained from another level or respawn.
      if (player && Load32(base, player) == 0x82016560 && Load32(base, player + kPlayerHandle) == handle)
        Visibility(ctx, base, player);
    }

    uint32_t CurrentHandler(const uint8_t *base, uint32_t stack)
    {
      const uint32_t top = Load32(base, stack + 148);
      return top < 32 ? Load32(base, stack + 20 + 4 * top) : 0;
    }

    // Only an ordinary, fully blended first-person view. Special camera layers,
    // cutscene blends and death cameras retain all of the title's authored poses.
    bool OrdinaryView(const uint8_t *base, uint32_t camera)
    {
      const uint32_t stack = camera + kStackBegin;
      if (LoadFloat(base, stack + 4) < .999f || LoadFloat(base, stack + 8) < .999f)
        return false;
      for (uint32_t layer = 1; layer < 3; ++layer)
      {
        const uint32_t other = stack + layer * kStackStride;
        if (CurrentHandler(base, other) && LoadFloat(base, other + 4) > .001f)
          return false;
      }
      return true;
    }

    class RepeatFilter final : public rex::ui::WindowInputListener
    {
    public:
      std::function<bool()> overlay_open;
      void OnKeyDown(rex::ui::KeyEvent &e) override
      {
        const auto key = rex::ui::ParseVirtualKey(rex::cvar::GetFlagByName("bind_third_person"));
        if (key != rex::ui::VirtualKey::kNone && e.virtual_key() == key &&
            (e.prev_state() || (overlay_open && overlay_open())))
          e.set_handled(true);
      }
    } repeat_filter;
    rex::ui::Window *input_window = nullptr;
  } // namespace

  void Init(rex::ui::Window *window, std::function<bool()> overlay_open)
  {
    rex::ui::RegisterBind("bind_third_person", "V", "Toggle third-person camera",
                          []
                          {
                            REXCVAR_SET(ge_tp_enable, !REXCVAR_GET(ge_tp_enable));
                            REXLOG_INFO("third person: {} requested",
                                        REXCVAR_GET(ge_tp_enable) ? "on" : "off");
                          });
    input_window = window;
    repeat_filter.overlay_open = std::move(overlay_open);
    if (window)
      window->AddInputListener(&repeat_filter, 1); // Before the SDK's bind dispatcher (0).
  }

  void Reset()
  {
    for (auto &handle : visible_handles)
      handle.store(0, std::memory_order_relaxed);
    // Guest views are deliberately not dereferenced during title termination.
  }

  void Shutdown()
  {
    if (input_window)
      input_window->RemoveInputListener(&repeat_filter);
    input_window = nullptr;
    repeat_filter.overlay_open = {};
    rex::ui::UnregisterBind("bind_third_person");
    Reset();
  }

  // Stack output is rebuilt every update. No authored handler, player eye ray,
  // global orbit camera singleton or camera-manager references are modified.
  REX_HOOK_RAW(sub_82105BD0)
  {
    const uint32_t stack = ctx.r3.u32;
    __imp__sub_82105BD0(ctx, base);
    if (updating_view < 0 || stack != updating_camera + kStackBegin)
      return;
    auto &state = views[updating_view];
    const uint32_t handler = CurrentHandler(base, stack);
    if (!handler || Load32(base, handler) != kFirstPersonVtable)
      return;

    uint32_t player;
    {
      rex::CallFrame frame(ctx);
      frame.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      frame.ctx.lr = 0;
      frame.ctx.r3.u64 = handler;
      sub_820FEF48(frame.ctx, base);
      player = frame.ctx.r3.u32;
    }
    if (!player)
      return;

    state.visited = true;

    const uint32_t handle = Load32(base, player + kPlayerHandle);
    const uint32_t owner = Load32(base, player + 24);
    const uint32_t previous = visible_handles[updating_view].exchange(0, std::memory_order_relaxed);
    const bool was_active = previous == handle;
    if (previous && previous != handle)
      RestoreVisibility(ctx, base, previous);
    bool moved = false;
    bool distance_valid = false;
    bool follow_valid = false;
    if (REXCVAR_GET(ge_tp_enable) && OrdinaryView(base, updating_camera) && base[player + kFirstPerson] &&
        !base[player + 124] && // Scripted player control keeps its authored camera.
        owner && Load32(base, owner + kModelBody) &&
        !(LoadFloat(base, player + kAimBlend) > .01f &&
          (REXCVAR_GET(ge_tp_auto_fp_aim) || Scoped(ctx, base, player))))
    {
      Quaternion rotation;
      for (uint32_t i = 0; i < 4; ++i)
        rotation[i] = LoadFloat(base, stack + kRotation + i * 4);
      const Vec3 eye = LoadVec(base, stack + kPosition);
      const Vec3 offset{float(REXCVAR_GET(ge_tp_offset_x)), float(REXCVAR_GET(ge_tp_offset_y)),
                        float(REXCVAR_GET(ge_tp_offset_z))};
      if (eye.Finite() && offset.Finite() && offset.Length() <= 10.f && math::Valid(rotation))
      {
        Vec3 body;
        math::Basis axes;
        if (!PlayerPose(ctx, base, player, body, axes))
        {
          state.follow_valid = false;
          state.distance_valid = false;
          state.moved = false;
          if (was_active)
            Visibility(ctx, base, player);
          return;
        }
        const float dt = LoadFloat(base, 0x8283E904);
        // The first-person camera is attached to an animated weapon bone.
        // Use the physical player position for lateral movement, retain the
        // authored eye height for crouching/ladders, and filter translation.
        const Vec3 pivot_target{body.x, eye.y, body.z};
        const bool continuing = state.follow_valid && state.handle == handle;
        const bool reset_follow = !continuing || !std::isfinite(dt) || dt > .1f ||
                                  (pivot_target - state.pivot_target).Length() > 3.f;
        if (reset_follow)
          state.height_velocity = 0.f;
        state.pivot = reset_follow ? pivot_target : math::FollowPivot(
            state.pivot, state.pivot_target, pivot_target, dt, state.height_velocity);
        state.pivot_target = pivot_target;
        follow_valid = true;
        // Where the first-person view - its crosshair and the title's shot ray -
        // points. It is the animated eye bone, not the control yaw/pitch, so
        // keep any steady difference but filter the weapon bob out of it.
        Vec3 sight = ToLocal(axes, math::Forward(rotation));
        if (!sight.Finite() || !(sight.z > .7f))
          sight = {0, 0, 1};
        if (!reset_follow)
          sight = state.sight + (sight - state.sight) * -std::expm1(-8.f * dt);
        state.sight = sight;
        const Vec3 delta = axes.right * offset.x + axes.up * offset.y + axes.forward * offset.z;
        const Vec3 desired = state.pivot + delta;
        const Vec3 displacement = desired - eye;
        // Always trace from the current real eye, even while the pivot follows
        // smoothly. Collision may shorten the camera immediately for safety.
        const float free = Clearance(ctx, base, player, eye, desired, axes);
        const float fraction = !reset_follow && state.distance_valid && std::isfinite(dt)
                                   ? math::EaseDistance(state.fraction, free, dt)
                                   : free;
        state.fraction = fraction;
        distance_valid = true;
        Vec3 position = eye + displacement * fraction;
        // A shortened boom must not reintroduce (1-fraction) of the animated
        // eye on any axis: steps include lateral/forward animation as well.
        // Sweep from the already safe endpoint before correcting it, including
        // the near-plane envelope, so walls/floors/ceilings can still stop it.
        const Vec3 correction = (state.pivot - eye) * (1.f - fraction);
        if (correction.Length() > 1e-4f)
          position = position + correction * Clearance(ctx, base, player, position, position + correction, axes);
        // Separate enter/exit distances prevent model/camera flicker while
        // moving along an edge near the first-person fallback threshold.
        if ((position - eye).Length() > (was_active ? .5f : .7f))
        {
          // Look at a fixed point on the first-person line of sight, so both
          // crosshairs meet there and stay close at other depths. A fixed depth
          // keeps the camera from turning by itself when the depth under the
          // crosshair jumps. Shots and target acquisition follow this
          // camera's centre line at any depth: see sub_821ECE30.
          const Vec3 aim_point = eye + math::Normalize(ToWorld(axes, sight)) * kConvergeDistance;
          const Vec3 direction = math::Normalize(aim_point - position);
          const Quaternion look = math::LookDirection(direction, axes.up);
          if (math::Valid(look) && direction.Finite())
          {
            StoreVec(base, stack + kPosition, position);
            for (uint32_t i = 0; i < 4; ++i)
              StoreFloat(base, stack + kRotation + i * 4, look[i]);
            PublishCamera(updating_view, handle, ToLocal(axes, position - body), ToLocal(axes, direction));
            visible_handles[updating_view].store(handle, std::memory_order_relaxed);
            moved = true;
          }
        }
      }
    }
    state.handle = handle;
    state.moved = moved;
    state.distance_valid = distance_valid;
    state.follow_valid = follow_valid;
    if (was_active != moved)
    {
      Visibility(ctx, base, player);
      REXLOG_INFO("third person: player {:08X}, camera {:08X}: {}", handle, updating_camera,
                  moved ? "third person" : "first person");
    }
  }

  REX_HOOK_RAW(sub_821060D0)
  {
    const uint32_t camera = ctx.r3.u32;
    const uint32_t window = Load32(base, camera + 592);
    int index = -1;
    for (int i = 0; i < int(views.size()); ++i)
      if (views[i].window == window && views[i].camera)
      {
        index = i;
        break;
      }

    uint32_t registered;
    {
      rex::CallFrame lookup(ctx);
      lookup.ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      lookup.ctx.lr = 0;
      lookup.ctx.r3.u64 = 0x8282E820 + 224;
      lookup.ctx.r4.u64 = window;
      sub_820D4038(lookup.ctx, base);
      registered = lookup.ctx.r3.u32;
    }
    if (registered != camera)
    {
      // An unregistered/off-screen camera cannot take ownership of a local
      // view, or evict the body's visibility state for another camera.
      if (index >= 0 && views[index].camera == camera)
      {
        const uint32_t retired = visible_handles[index].exchange(0, std::memory_order_relaxed);
        views[index] = {};
        RestoreVisibility(ctx, base, retired);
      }
      __imp__sub_821060D0(ctx, base);
      return;
    }
    if (index < 0)
    {
      const uint32_t handler = CurrentHandler(base, camera + kStackBegin);
      if (!REXCVAR_GET(ge_tp_enable) || !handler || Load32(base, handler) != kFirstPersonVtable)
      {
        __imp__sub_821060D0(ctx, base);
        return;
      }
      for (int i = 0; i < int(views.size()); ++i)
        if (!visible_handles[i].load(std::memory_order_relaxed))
        {
          index = i;
          break;
        }
      if (index < 0)
      {
        index = 0;
        for (int i = 1; i < int(views.size()); ++i)
          if (views[i].serial < views[index].serial)
            index = i;
      }
    }
    if (views[index].camera != camera)
    {
      const uint32_t retired = visible_handles[index].exchange(0, std::memory_order_relaxed);
      RestoreVisibility(ctx, base, retired);
      views[index] = {};
    }
    views[index].camera = camera;
    views[index].window = window;
    views[index].visited = false;
    views[index].serial = ++view_serial;
    ScopedValue camera_scope(updating_camera, camera);
    ScopedValue view_scope(updating_view, index);
    __imp__sub_821060D0(ctx, base);
    if (!views[index].visited)
    {
      const uint32_t retired = visible_handles[index].exchange(0, std::memory_order_relaxed);
      views[index].moved = false;
      views[index].distance_valid = false;
      views[index].follow_valid = false;
      RestoreVisibility(ctx, base, retired);
    }
  }

  REX_HOOK_RAW(sub_822071F8)
  {
    if (Active(base, ctx.r3.u32))
      ctx.r4.u64 = 0; // Original toggles first-person model off and full body on.
    __imp__sub_822071F8(ctx, base);
  }

  REX_HOOK_RAW(sub_82211E80)
  {
    const uint32_t player = ctx.r3.u32;
    if (!REXCVAR_GET(ge_tp_enable) || REXCVAR_GET(ge_tp_auto_fp_aim) || !Active(base, player) ||
        !base[player + 2242] || !(LoadFloat(base, player + kAimBlend) > 0.f) ||
        Scoped(ctx, base, player)) // Keep the scope mask; the camera returns to first person.
    {
      __imp__sub_82211E80(ctx, base);
      return;
    }

    // This HUD-only routine fades the ordinary crosshair with the ADS blend
    // and selects the empty reticle at >= .999. Let it build the hip-fire
    // reticle while the camera stays in third person. Restore the exact bits
    // before gameplay/camera code runs; weapon state and FOV stay authored.
    struct RestoreZoom
    {
      uint8_t *address;
      uint32_t bits;
      ~RestoreZoom() { std::memcpy(address, &bits, sizeof(bits)); }
    } restore{base + player + kAimBlend, 0};
    std::memcpy(&restore.bits, restore.address, sizeof(restore.bits));
    StoreFloat(base, player + kAimBlend, 0.f);
    __imp__sub_82211E80(ctx, base);
  }

  // Third person: the crosshair is the camera's centre line, but the title
  // fires along the eye's ray, which crosses that line at only one depth.
  // Fire along the crosshair line itself, from the point level with the eye:
  // the title's own hit test (characters included - the mod's world-only trace
  // passes through them) then finds exactly what the crosshair shows. If a wall
  // stands between the eye and that point (Bond's right shoulder against it),
  // keep the eye as the origin so nothing is shot through the wall, and aim at
  // the first world hit on the crosshair line instead.
  // Both the shot ray (+2288/+2304, via sub_82221D98) and the ray target
  // acquisition casts are built here, so lock-on and the red reticle pick what
  // the crosshair shows too. Weapon spread and aim assist read the result.
  REX_HOOK_RAW(sub_821ECE30)
  {
    // Player, screen point, out origin, out direction, optional eye pose.
    const uint32_t player = ctx.r3.u32, point = ctx.r4.u32;
    const uint32_t out_origin = ctx.r5.u32, out_direction = ctx.r6.u32, pose = ctx.r7.u32;
    __imp__sub_821ECE30(ctx, base);
    if (!REXCVAR_GET(ge_tp_enable) || pose || point != player + kReticle || !out_origin || !out_direction)
      return;
    const uint32_t handle = Load32(base, player + kPlayerHandle);
    int index = -1;
    for (int i = 0; handle && i < int(visible_handles.size()); ++i)
      if (visible_handles[i].load(std::memory_order_relaxed) == handle)
      {
        index = i;
        break;
      }
    if (index < 0)
      return;
    // Only the ordinary centred reticle: a lock-on moves this point to its
    // target for one ray and restores it afterwards.
    const float centre = LoadFloat(base, kScreenCentre);
    if (!(std::abs(LoadFloat(base, player + kReticle) - centre) < 1e-4f) ||
        !(std::abs(LoadFloat(base, player + kReticle + 4) - centre) < 1e-4f))
      return;
    const Vec3 origin = LoadVec(base, out_origin);
    Vec3 body;
    math::Basis axes;
    if (!origin.Finite() || !PlayerPose(ctx, base, player, body, axes))
      return;

    auto &share = aim_shares[index];
    const auto same = [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
    Vec3 camera, forward;
    bool cached = false, clear = false;
    Vec3 target;
    {
      std::lock_guard guard(share.lock);
      if (share.handle != handle)
        return;
      camera = body + ToWorld(axes, share.local);
      forward = math::Normalize(ToWorld(axes, share.direction));
      if (share.cached && same(share.cache_camera, camera) && same(share.cache_forward, forward) &&
          same(share.cache_origin, origin))
      {
        cached = true;
        clear = share.cache_clear;
        target = share.cache_target;
      }
    }
    if (!camera.Finite() || !forward.Finite())
      return;
    // Level with the eye, so walls between the camera and Bond, or Bond
    // himself, are never on the shot's path.
    const Vec3 start = camera + forward * std::max(0.f, math::Dot(origin - camera, forward));
    if (!cached)
    {
      const float side = (start - origin).Length();
      clear = side < .05f || !(Trace(ctx, base, player, origin, start) < side);
      if (!clear)
      {
        constexpr float kRange = 1000.f;
        const float hit = Trace(ctx, base, player, start, start + forward * kRange);
        if (!(hit > .05f)) // No query, or the start is already inside geometry.
          return;
        target = start + forward * std::min(hit, kRange);
      }
      std::lock_guard guard(share.lock);
      if (share.handle == handle)
      {
        share.cached = true;
        share.cache_clear = clear;
        share.cache_camera = camera;
        share.cache_forward = forward;
        share.cache_origin = origin;
        share.cache_target = target;
      }
    }
    if (clear)
    {
      if (start.Finite())
      {
        StoreVec(base, out_origin, start);
        StoreVec(base, out_direction, forward);
      }
      return;
    }
    const Vec3 toward = target - origin;
    if (toward.Length() > .5f && toward.Finite())
      StoreVec(base, out_direction, math::Normalize(toward));
  }

  REX_HOOK_RAW(sub_823EB4B8)
  {
    if (ray_scope)
    {
      const uint32_t shape = ctx.r4.u32;
      const uint32_t owner = Load32(base, shape + 148);
      if (owner == ray_scope->owner || shape == ray_scope->first_model || shape == ray_scope->body_model ||
          (owner && (owner == ray_scope->first_model || owner == ray_scope->body_model)))
      {
        ctx.r3.u64 = 0;
        return;
      }
    }
    __imp__sub_823EB4B8(ctx, base);
  }

  REX_HOOK_RAW(sub_823EBB40)
  {
    const uint32_t query = ctx.r3.u32;
    __imp__sub_823EBB40(ctx, base);
    if (ray_scope)
    {
      ray_scope->called = true;
      if (Load32(base, query + 120) & 8)
      {
        ray_scope->hit = true;
        const float hit = LoadFloat(base, query + 208);
        ray_scope->distance = std::isfinite(hit) ? std::clamp(hit, 0.f, ray_scope->distance) : 0.f;
      }
    }
  }
} // namespace ge::third_person
