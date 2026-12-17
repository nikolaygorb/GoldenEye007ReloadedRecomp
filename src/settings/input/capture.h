#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace rex::ui { class Window; }

namespace ge::settings::input
{
  struct CaptureResult { std::optional<std::string> key; };
  enum class BindingMode { SingleKey, KeyList };

  constexpr BindingMode ModeFor(std::string_view bind)
  {
    return bind.starts_with("keybind_") ? BindingMode::KeyList : BindingMode::SingleKey;
  }

  bool IsSingleKey(std::string_view value);

  void Attach(rex::ui::Window *window);
  void Detach();
  bool Start(BindingMode mode);
  bool Busy();
  void Cancel();
  std::optional<CaptureResult> Take();
}
