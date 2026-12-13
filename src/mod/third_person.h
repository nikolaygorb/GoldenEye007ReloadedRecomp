#pragma once

namespace rex::ui
{
  class IUISystem;
}

namespace ge::third_person
{
  // Registers the V toggle listener with the UI system.
  void Init(rex::ui::IUISystem &ui);
  void Shutdown();
  void Reset();
} // namespace ge::third_person
