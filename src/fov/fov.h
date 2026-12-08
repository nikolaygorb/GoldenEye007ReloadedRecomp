#pragma once

namespace rex::ui
{
  class ImGuiDrawer;
}

namespace ge::fov
{
  constexpr double kScaleMin = 0.75;
  constexpr double kScaleMax = 2.2;

  // The last gameplay camera's vertical FOV in degrees (zero before gameplay).
  float LastGameFov();
  float LastAppliedFov();

  void Init(rex::ui::ImGuiDrawer *drawer);
  bool IsOpen();
  // Release the dialog before the ImGui drawer is destroyed.
  void Shutdown();
} // namespace ge::fov
