// mouse_look.h - mouse motion for the native mouse look hooks (mouse_look_hook.cpp).
//
// The SDK's keyboard/mouse pad (mnk) turns the mouse into the right stick, which the game
// then runs through its dead zone, response curve and speed cap. While the look hooks run,
// MouseLook takes the mouse from mnk (hid.mnk_mouse off), keeps the pointer locked itself
// and hands the raw motion to the hooks as an angle. When the hooks stop running (menus,
// cutscenes, vehicles) a watchdog gives the mouse back to mnk, so the emulated stick takes
// over there.
#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

namespace rex::hid
{
  class IInputSystem;
} // namespace rex::hid

namespace rex::ui
{
  class IUISystem;
} // namespace rex::ui

namespace ge::mouse
{

  // Radians, in the look hooks' convention.
  struct Turn
  {
    double yaw;   // + = turn right
    double pitch; // + = look down (player+2140 grows downward)
  };

  class MouseLook final
  {
  public:
    static MouseLook &Get();

    MouseLook(const MouseLook &) = delete;
    MouseLook &operator=(const MouseLook &) = delete;

    // Call once, after the input and UI systems exist. While an overlay or
    // dialog is open the pointer stays free, since a locked pointer can't
    // reach it.
    void Attach(rex::hid::IInputSystem &input, rex::ui::IUISystem &ui);

    // ge_mouse_look is on. Cheap; lets a hook skip its own work.
    bool Enabled() const;

    // Called by the look hook once per look update (guest thread). Drives the
    // hand-over from mnk and returns the mouse turn since the last call, or
    // nullopt while the pointer is not ours yet. extra_scale multiplies the
    // turn (zoom).
    std::optional<Turn> Consume(double extra_scale);

    bool HoldForSnap(double min_counts);

  private:
    MouseLook() = default;
    ~MouseLook();

    enum class Phase
    {
      kIdle,    // mnk owns the mouse
      kEngaged, // pointer locked for us, deltas flowing
    };

    using Clock = std::chrono::steady_clock;

    // Call with mu_ held.
    void EngageLocked();
    void ReleaseLocked();
    void DrainMotionLocked();
    Turn TakeTurnLocked(double extra_scale);
    bool OverlayWantsMouse() const;

    void WatchdogLoop();

    rex::hid::IInputSystem *input_ = nullptr;
    rex::ui::IUISystem *ui_ = nullptr;

    mutable std::mutex mu_;
    Phase phase_ = Phase::kIdle;
    // hid.mnk_mouse as it was before EngageLocked turned it off.
    bool saved_mnk_mouse_ = false;
    Clock::time_point last_consume_{};

    double pending_dx_ = 0.0;
    double pending_dy_ = 0.0;

    std::thread watchdog_;
    std::condition_variable watchdog_cv_;
    bool watchdog_stop_ = false;
  };

} // namespace ge::mouse
