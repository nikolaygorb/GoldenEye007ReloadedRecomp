// mouse_look.cpp - see mouse_look.h.
#include "mouse_look.h"

#include <rex/hid/input_system.h>
#include <rex/logging/log_category.h>
#include <rex/ui/ui_system.h>

#include <algorithm>
#include <cmath>

#include "../game_settings.h"

namespace ge::mouse
{

  namespace
  {
    // If Consume() stops being called (no look hook runs in this game state:
    // menu, cutscene...) the pointer must not stay hidden and
    // locked with nothing consuming its motion.
    constexpr std::chrono::milliseconds kConsumerTimeout{300};
    constexpr std::chrono::milliseconds kWatchdogPeriod{100};

    constexpr double kRadiansPerDegree = 3.14159265358979323846 / 180.0;
    constexpr double kDegreesPerCount = 0.022;

    // Guards against a stalled frame or a pointer teleport turning into one
    // huge snap: no single Consume() turns the camera by more than this.
    constexpr double kMaxRadiansPerCall = 1.5;
  } // namespace

  MouseLook &MouseLook::Get()
  {
    static MouseLook instance;
    return instance;
  }

  MouseLook::~MouseLook()
  {
    {
      std::lock_guard lock(mu_);
      watchdog_stop_ = true;
    }
    watchdog_cv_.notify_all();
    if (watchdog_.joinable())
    {
      watchdog_.join();
    }
  }

  void MouseLook::Attach(rex::hid::IInputSystem &input, rex::ui::IUISystem &ui)
  {
    std::lock_guard lock(mu_);
    if (input_)
    {
      return; // already attached
    }
    input_ = &input;
    ui_ = &ui;
    watchdog_ = std::thread([this] { WatchdogLoop(); });
  }

  bool MouseLook::Enabled() const
  {
    return GetGameSettings().ge_mouse_look.Get();
  }

  bool MouseLook::OverlayWantsMouse() const
  {
    // Not HasDialogs(): the SDK keeps a permanent toast dialog registered, so
    // it reports true even with nothing on screen and the look never engages.
    return ui_ && ui_->IsAnyOverlayVisible();
  }

  void MouseLook::EngageLocked()
  {
    // Keep the pointer locked, now at our request, then stop mnk mapping the
    // mouse to the stick. The keyboard side of mnk keeps working.
    input_->SetPointerMode(rex::PointerMode::kLocked);
    saved_mnk_mouse_ = input_->GetSettings().mnk_mouse.Get();
    if (saved_mnk_mouse_)
    {
      (void)input_->GetSettings().mnk_mouse.Set(false);
    }
    // Motion from before the lock was ours is not a turn.
    input_->TakeMotion();
    pending_dx_ = pending_dy_ = 0.0;
    phase_ = Phase::kEngaged;
  }

  void MouseLook::ReleaseLocked()
  {
    if (phase_ == Phase::kIdle)
    {
      return;
    }
    phase_ = Phase::kIdle;
    pending_dx_ = pending_dy_ = 0.0;
    // mnk first: with hid.mnk_mouse back on the SDK locks the pointer for the
    // stick again while the window has focus. Our own lock request goes away
    // either way, so it cannot linger if mnk_mouse stays off.
    if (saved_mnk_mouse_)
    {
      (void)input_->GetSettings().mnk_mouse.Set(true);
      saved_mnk_mouse_ = false;
    }
    input_->SetPointerMode(rex::PointerMode::kFree);
  }

  void MouseLook::DrainMotionLocked()
  {
    const rex::PointerDelta motion = input_->TakeMotion();
    pending_dx_ += motion.dx;
    pending_dy_ += motion.dy;
  }

  void MouseLook::WatchdogLoop()
  {
    std::unique_lock lock(mu_);
    while (!watchdog_stop_)
    {
      watchdog_cv_.wait_for(lock, kWatchdogPeriod);
      if (watchdog_stop_)
      {
        break;
      }
      if (phase_ == Phase::kEngaged &&
          (Clock::now() - last_consume_ > kConsumerTimeout || !ui_->HasWindow() ||
           !ui_->IsFocused()))
      {
        ReleaseLocked();
      }
    }
  }

  std::optional<Turn> MouseLook::Consume(double extra_scale)
  {
    std::lock_guard lock(mu_);
    last_consume_ = Clock::now();

    const bool want = GetGameSettings().ge_mouse_look.Get() && input_ && ui_ && ui_->HasWindow() &&
                      ui_->IsFocused() && !OverlayWantsMouse();
    if (!want)
    {
      ReleaseLocked();
      return std::nullopt;
    }
    if (phase_ == Phase::kIdle)
    {
      EngageLocked();
      return std::nullopt;
    }
    DrainMotionLocked();
    return TakeTurnLocked(extra_scale);
  }

  bool MouseLook::HoldForSnap(double min_counts)
  {
    std::lock_guard lock(mu_);
    if (phase_ != Phase::kEngaged || !GetGameSettings().ge_mouse_look.Get() || !input_ || !ui_ ||
        !ui_->HasWindow() || !ui_->IsFocused() || OverlayWantsMouse())
    {
      return false;
    }
    last_consume_ = Clock::now();
    DrainMotionLocked();
    return std::abs(pending_dx_) + std::abs(pending_dy_) >= min_counts;
  }

  Turn MouseLook::TakeTurnLocked(double extra_scale)
  {
    const double dx = pending_dx_;
    const double dy = pending_dy_;
    pending_dx_ = pending_dy_ = 0.0;

    const double radians_per_count =
        GetGameSettings().ge_mouse_sensitivity.Get() * kDegreesPerCount * kRadiansPerDegree *
        extra_scale;
    const double x_sign = GetGameSettings().ge_mouse_invert_x.Get() ? -1.0 : 1.0;
    // Pointer y grows downward, and so does the game's pitch.
    const double y_sign = GetGameSettings().ge_mouse_invert_y.Get() ? -1.0 : 1.0;

    const double yaw = dx * radians_per_count * x_sign;
    const double pitch = dy * radians_per_count * y_sign;
    if (!std::isfinite(yaw) || !std::isfinite(pitch))
    {
      return Turn{0.0, 0.0};
    }
    return Turn{std::clamp(yaw, -kMaxRadiansPerCall, kMaxRadiansPerCall),
                std::clamp(pitch, -kMaxRadiansPerCall, kMaxRadiansPerCall)};
  }

} // namespace ge::mouse
