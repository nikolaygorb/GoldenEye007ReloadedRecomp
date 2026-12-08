#pragma once

#include <functional>

namespace rex::ui
{
  class Window;
}

namespace ge::third_person
{
  void Init(rex::ui::Window *window, std::function<bool()> overlay_open);
  void Shutdown();
  void Reset();
} // namespace ge::third_person
