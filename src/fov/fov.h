#pragma once

#include <memory>

namespace rex::ui
{
  class IDialog;
  class IUISystem;
} // namespace rex::ui

namespace ge::fov
{
  constexpr double kScaleMin = 0.75;
  constexpr double kScaleMax = 2.2;

  // The last gameplay camera's vertical FOV in degrees (zero before gameplay).
  float LastGameFov();
  float LastAppliedFov();

  // Registers the F6 overlay (ui.bind.fov) with the UI system.
  void Init(rex::ui::IUISystem &ui);
  std::unique_ptr<rex::ui::IDialog> MakeDialog(rex::ui::IUISystem &ui);
} // namespace ge::fov
