#include "capture.h"

#include <array>
#include <chrono>
#include <mutex>
#include <utility>

#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

namespace ge::settings::input
{
  namespace
  {
    using Key = rex::ui::VirtualKey;
    using Clock = std::chrono::steady_clock;

    class Capture final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      std::mutex mutex;
      rex::ui::Window *window = nullptr;
      rex::input::InputSystem *input = nullptr;
      bool active = false;
      BindingMode mode = BindingMode::SingleKey;
      Key modifier = Key::kNone;
      Clock::time_point ready;
      std::optional<CaptureResult> result;
      std::array<bool, 256> consumed_keys{};
      std::array<bool, 6> consumed_buttons{};

      bool Ready() const { return Clock::now() >= ready; }

      void Finish(std::optional<std::string> key)
      {
        if (!active) return;
        active = false;
        result = CaptureResult{std::move(key)};
        if (input) input->RemoveUIInputBlocker();
      }

      static bool IsModifier(Key key)
      {
        switch (key)
        {
          case Key::kShift: case Key::kLShift: case Key::kRShift:
          case Key::kControl: case Key::kLControl: case Key::kRControl:
          case Key::kMenu: case Key::kLMenu: case Key::kRMenu: return true;
          default: return false;
        }
      }

      void OnKeyDown(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        const auto key = event.virtual_key();
        auto &consumed = consumed_keys[size_t(key) & 255];
        if (!active && !consumed) return;
        event.set_handled(true);
        // A key held before capture still owes its original listener a key-up.
        if (!active || event.prev_state()) return;
        consumed = true;
        if (!Ready()) return;
        if (key == Key::kEscape) { Finish(std::nullopt); return; }
        if (key == Key::kDelete) { Finish(std::string{}); return; }
        if (IsModifier(key)) { modifier = key; return; }
        auto name = rex::ui::VirtualKeyToString(key);
        if (name.empty()) return;
        if (mode == BindingMode::SingleKey)
        {
          modifier = Key::kNone;
          if (!event.is_shift_pressed() && !event.is_alt_pressed() && !event.is_ctrl_pressed() && IsSingleKey(name))
            Finish(std::move(name));
          return;
        }
        if (event.is_shift_pressed()) name = "Shift+" + name;
        if (event.is_alt_pressed()) name = "Alt+" + name;
        if (event.is_ctrl_pressed()) name = "Ctrl+" + name;
        Finish(std::move(name));
      }

      void OnKeyUp(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        const auto key = event.virtual_key();
        if (!std::exchange(consumed_keys[size_t(key) & 255], false)) return;
        event.set_handled(true);
        if (active && Ready() && key == modifier) Finish(rex::ui::VirtualKeyToString(key));
      }

      void OnKeyChar(rex::ui::KeyEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (active || consumed_keys[size_t(event.virtual_key()) & 255]) event.set_handled(true);
      }

      void OnMouseDown(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!active) return;
        event.set_handled(true);
        const auto index = size_t(event.button());
        if (index < consumed_buttons.size()) consumed_buttons[index] = true;
        if (!Ready() || mode == BindingMode::SingleKey) return;
        using Button = rex::ui::MouseEvent::Button;
        switch (event.button())
        {
          case Button::kLeft: Finish("LMB"); break;
          case Button::kRight: Finish("RMB"); break;
          case Button::kMiddle: Finish("MMB"); break;
          case Button::kX1: Finish("MB4"); break;
          case Button::kX2: Finish("MB5"); break;
          default: break;
        }
      }

      void OnMouseUp(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        const auto index = size_t(event.button());
        if (index < consumed_buttons.size() && std::exchange(consumed_buttons[index], false))
          event.set_handled(true);
      }

      void OnMouseWheel(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!active) return;
        event.set_handled(true);
        if (mode == BindingMode::KeyList && Ready() && event.scroll_y())
          Finish(event.scroll_y() > 0 ? "WheelUp" : "WheelDown");
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override
      {
        std::lock_guard lock(mutex);
        Finish(std::nullopt);
        consumed_keys.fill(false);
        consumed_buttons.fill(false);
      }

      void OnDestroying(rex::ui::UIEvent &) override
      {
        std::lock_guard lock(mutex);
        Disconnect();
      }

      rex::ui::Window *Disconnect()
      {
        Finish(std::nullopt);
        input = nullptr;
        result.reset();
        consumed_keys.fill(false);
        consumed_buttons.fill(false);
        return std::exchange(window, nullptr);
      }
    } listener;
  }

  bool IsSingleKey(std::string_view value)
  {
    if (value.empty()) return true;
    const auto key = uint32_t(rex::ui::ParseVirtualKey(value));
    return key >= uint32_t(Key::kBack) && key <= 0xFF && value != "WheelUp" && value != "WheelDown";
  }

  void Attach(rex::ui::Window *window)
  {
    if (!window) return;
    {
      std::lock_guard lock(listener.mutex);
      if (window == listener.window) return;
    }
    Detach();
    auto *runtime = rex::Runtime::instance();
    window->AddInputListener(&listener, 64);
    window->AddListener(&listener);
    std::lock_guard lock(listener.mutex);
    listener.window = window;
    listener.input = runtime ? dynamic_cast<rex::input::InputSystem *>(runtime->input_system()) : nullptr;
  }

  void Detach()
  {
    rex::ui::Window *window;
    {
      std::lock_guard lock(listener.mutex);
      window = listener.Disconnect();
    }
    if (window)
    {
      window->RemoveInputListener(&listener);
      window->RemoveListener(&listener);
    }
  }

  bool Start(BindingMode mode)
  {
    std::lock_guard lock(listener.mutex);
    if (listener.active || !listener.window || !listener.input) return false;
    listener.result.reset();
    listener.mode = mode;
    listener.modifier = Key::kNone;
    listener.ready = Clock::now() + std::chrono::milliseconds(200);
    listener.active = true;
    listener.input->AddUIInputBlocker();
    return true;
  }

  void Cancel()
  {
    std::lock_guard lock(listener.mutex);
    listener.Finish(std::nullopt);
  }

  bool Busy()
  {
    std::lock_guard lock(listener.mutex);
    return listener.active;
  }

  std::optional<CaptureResult> Take()
  {
    std::lock_guard lock(listener.mutex);
    return std::exchange(listener.result, std::nullopt);
  }
}
