// mouse_look.cpp - see mouse_look.h.
#include "mouse_look.h"

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/windowed_app_context.h>

#include <algorithm>
#include <cmath>
#include <utility>

REXCVAR_DEFINE_BOOL(ge_mouse_look, true, "Mouse",
                    "Native mouse look: mouse motion turns the camera directly (1:1, no dead "
                    "zone, response curve or aim friction) instead of emulating the right stick. "
                    "Stick emulation takes over when neither native mouse look nor the menu "
                    "pointer uses the mouse. Needs mnk_mode and mnk_mouse")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_DOUBLE(ge_mouse_sensitivity, 2.0, "Mouse",
                      "Mouse look sensitivity: camera turn per mouse count = 0.022 deg x this "
                      "(as in Source games)")
    .range(0.01, 100.0)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ge_mouse_invert_x, false, "Mouse", "Invert the horizontal mouse look axis")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(ge_mouse_invert_y, false, "Mouse", "Invert the vertical mouse look axis")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace ge::mouse
{

  namespace
  {
    // If Consume() stops being called (no look hook runs in this game state:
    // menu, cutscene...) the pointer must not stay hidden and
    // locked with nothing consuming its motion.
    constexpr std::chrono::milliseconds kConsumerTimeout{300};
    constexpr std::chrono::milliseconds kWatchdogPeriod{100};

    // After asking mnk to let go: never engage before the short one (a capture
    // update may already be queued on its side), and stop waiting for it to
    // release after the long one.
    constexpr std::chrono::milliseconds kHandoffMin{50};
    constexpr std::chrono::milliseconds kHandoffMax{300};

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

  void MouseLook::Attach(rex::ui::Window *window, rex::ui::ImGuiDrawer *imgui,
                         std::function<bool()> overlay_open)
  {
    if (!window)
    {
      return;
    }
    {
      std::lock_guard lock(mu_);
      if (window_)
      {
        return; // already attached
      }
      window_ = window;
      ui_ = &window->app_context();
      imgui_ = imgui;
      overlay_open_ = std::move(overlay_open);
      watchdog_stop_ = false;
      // Assumed focused until told otherwise, like the mnk driver does: the
      // window may not report its state yet and a focus event may never come.
      has_focus_ = true;
    }
    window->AddInputListener(this, 0);
    window->AddListener(this);
    watchdog_ = std::thread([this] { WatchdogLoop(); });
  }

  void MouseLook::Detach()
  {
    rex::ui::Window *window;
    bool captured;
    rex::ui::Window::CursorVisibility restore_to;
    {
      std::lock_guard lock(mu_);
      if (!window_) return;
      window = std::exchange(window_, nullptr);
      ++window_generation_;
      captured = std::exchange(captured_, false);
      restore_to = saved_cursor_;
      phase_ = Phase::kIdle;
      has_focus_ = false;
      pending_dx_ = pending_dy_ = 0.0;
      menu_pointer_until_ = {};
      ui_ = nullptr;
      imgui_ = nullptr;
      overlay_open_ = {};
      watchdog_stop_ = true;
    }
    watchdog_cv_.notify_all();
    if (watchdog_.joinable()) watchdog_.join();
    window->RemoveInputListener(this);
    window->RemoveListener(this);
    if (captured)
    {
      window->SetRelativeMouseMode(false);
      window->ReleaseMouse();
      window->SetCursorVisibility(restore_to);
    }
    rex::input::mnk::SetMouseLookActive(true);
  }

  bool MouseLook::Enabled() const
  {
    return REXCVAR_QUERY(bool, ge_mouse_look);
  }

  void MouseLook::KeepMenuPointer()
  {
    UiTask task;
    {
      std::lock_guard lock(mu_);
      if (!window_) return;
      menu_pointer_until_ = Clock::now() + kMenuPointerTimeout;
      rex::input::mnk::SetMouseLookActive(false);
      task = BeginReleaseLocked();
    }
    Post(std::move(task));
  }

  bool MouseLook::CanUseMenuPointer() const
  {
    std::lock_guard lock(mu_);
    return window_ && phase_ == Phase::kIdle && has_focus_ && Clock::now() < menu_pointer_until_ &&
           !OverlayWantsMouse();
  }

  void MouseLook::OnMouseMove(rex::ui::MouseEvent &e)
  {
    std::lock_guard lock(mu_);
    if (phase_ != Phase::kEngaged)
    {
      return;
    }
    pending_dx_ += e.dx();
    pending_dy_ += e.dy();
  }

  void MouseLook::OnLostFocus(rex::ui::UISetupEvent &)
  {
    UiTask task;
    {
      std::lock_guard lock(mu_);
      has_focus_ = false;
      task = BeginReleaseLocked();
    }
    Post(std::move(task));
  }

  void MouseLook::OnGotFocus(rex::ui::UISetupEvent &)
  {
    std::lock_guard lock(mu_);
    has_focus_ = true;
  }

  void MouseLook::OnClosing(rex::ui::UIEvent &) { Detach(); }

  bool MouseLook::OverlayWantsMouse() const
  {
    return (overlay_open_ && overlay_open_()) || (imgui_ && imgui_->GetIO().WantCaptureMouse);
  }

  MouseLook::UiTask MouseLook::BeginEngageLocked()
  {
    phase_ = Phase::kEngaging;
    return [this, generation = window_generation_]
    {
      rex::ui::Window *window = nullptr;
      {
        std::lock_guard lock(mu_);
        if (generation != window_generation_ || phase_ != Phase::kEngaging)
        {
          return; // released again before this ran
        }
        window = window_;
      }
      if (!window)
      {
        return;
      }

      // Window state is touched on the UI thread only, and outside the lock.
      const auto visibility = window->GetCursorVisibility();
      const auto restore_to = visibility == rex::ui::Window::CursorVisibility::kHidden
                                  ? rex::ui::Window::CursorVisibility::kVisible
                                  : visibility;
      window->SetCursorVisibility(rex::ui::Window::CursorVisibility::kHidden);
      window->CaptureMouse();
      if (!window->SetRelativeMouseMode(true))
      {
        REXLOG_WARN("ge_mouse_look: this window backend has no pointer lock, mouse motion is "
                    "taken from raw pointer deltas without re-centering");
      }

      std::lock_guard lock(mu_);
      captured_ = true;
      saved_cursor_ = restore_to;
      pending_dx_ = pending_dy_ = 0.0;
      // A release posted meanwhile keeps its phase and undoes the capture.
      if (phase_ == Phase::kEngaging)
      {
        phase_ = Phase::kEngaged;
      }
    };
  }

  MouseLook::UiTask MouseLook::BeginReleaseLocked()
  {
    if (phase_ == Phase::kIdle || phase_ == Phase::kReleasing)
    {
      return {};
    }
    phase_ = Phase::kReleasing;
    return [this, generation = window_generation_]
    {
      rex::ui::Window *window = nullptr;
      bool captured = false;
      auto restore_to = rex::ui::Window::CursorVisibility::kVisible;
      {
        std::lock_guard lock(mu_);
        if (generation != window_generation_) return;
        window = window_;
        captured = captured_;
        restore_to = saved_cursor_;
      }
      if (captured && window)
      {
        window->SetRelativeMouseMode(false);
        window->ReleaseMouse();
        window->SetCursorVisibility(restore_to);
      }
      {
        std::lock_guard lock(mu_);
        captured_ = false;
        pending_dx_ = pending_dy_ = 0.0;
        phase_ = Phase::kIdle;
        rex::input::mnk::SetMouseLookActive(Clock::now() >= menu_pointer_until_);
      }
    };
  }

  void MouseLook::Post(UiTask task)
  {
    if (!task)
    {
      return;
    }
    std::lock_guard lock(mu_);
    if (ui_) ui_->CallInUIThreadDeferred(std::move(task));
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
      if (menu_pointer_until_ != Clock::time_point{} && Clock::now() >= menu_pointer_until_)
      {
        menu_pointer_until_ = {};
        if (phase_ == Phase::kIdle) rex::input::mnk::SetMouseLookActive(true);
      }
      if (phase_ != Phase::kIdle && phase_ != Phase::kReleasing &&
          Clock::now() - last_consume_ > kConsumerTimeout)
      {
        UiTask task = BeginReleaseLocked();
        lock.unlock();
        Post(std::move(task));
        lock.lock();
      }
    }
  }

  std::optional<Turn> MouseLook::Consume(double extra_scale)
  {
    UiTask task;
    std::optional<Turn> result;
    {
      std::lock_guard lock(mu_);
      const auto now = Clock::now();
      last_consume_ = now;

      const bool want =
          window_ && has_focus_ && now >= menu_pointer_until_ && Enabled() &&
          !OverlayWantsMouse();
      if (!want)
      {
        task = BeginReleaseLocked();
      }
      else
      {
        switch (phase_)
        {
        case Phase::kIdle:
          // Claim: mnk stops mapping the mouse to the stick and releases its
          // own capture on its next poll.
          rex::input::mnk::SetMouseLookActive(false);
          phase_ = Phase::kHandoff;
          handoff_since_ = now;
          break;

        case Phase::kHandoff:
        {
          const auto waited = now - handoff_since_;
          const bool mnk_let_go =
              window_->GetCursorVisibility() != rex::ui::Window::CursorVisibility::kHidden;
          if (waited >= kHandoffMin && (mnk_let_go || waited >= kHandoffMax))
          {
            task = BeginEngageLocked();
          }
          break;
        }

        case Phase::kEngaging:
        case Phase::kReleasing:
          break;

        case Phase::kEngaged:
          result = TakeTurnLocked(extra_scale);
          break;
        }
      }
    }
    Post(std::move(task));
    return result;
  }

  bool MouseLook::HoldForSnap(double min_counts)
  {
    std::lock_guard lock(mu_);
    if (phase_ != Phase::kEngaged || !window_ || !has_focus_ || !Enabled() ||
        OverlayWantsMouse())
    {
      return false;
    }
    last_consume_ = Clock::now();
    return std::abs(pending_dx_) + std::abs(pending_dy_) >= min_counts;
  }

  Turn MouseLook::TakeTurnLocked(double extra_scale)
  {
    const double dx = pending_dx_;
    const double dy = pending_dy_;
    pending_dx_ = pending_dy_ = 0.0;

    const double radians_per_count =
        REXCVAR_QUERY(double, ge_mouse_sensitivity) * kDegreesPerCount * kRadiansPerDegree * extra_scale;
    const double x_sign = REXCVAR_QUERY(bool, ge_mouse_invert_x) ? -1.0 : 1.0;
    // Pointer y grows downward, and so does the game's pitch.
    const double y_sign = REXCVAR_QUERY(bool, ge_mouse_invert_y) ? -1.0 : 1.0;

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
