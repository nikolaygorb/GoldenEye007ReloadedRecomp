#include <memory>

#include <imgui.h>
#include <rex/input_keys.h>
#include <rex/ui/ui_system.h>

#include "../game_settings.h"
#include "fov.h"

namespace
{
  class FovDialog final : public rex::ui::DialogBase
  {
  public:
    bool Draw(ImGuiIO & /*io*/) override
    {
      ImGui::SetNextWindowSize(ImVec2(500, 220), ImGuiCond_FirstUseEver);
      if (!ImGui::Begin("Field of view##ge", nullptr, ImGuiWindowFlags_NoCollapse))
      {
        ImGui::End();
        return true;
      }

      auto &scale = GetGameSettings().ge_fov_scale;
      float percent = float(scale.Get() * 100.0);
      if (ImGui::SliderFloat("Field of view", &percent, float(ge::fov::kScaleMin * 100.0),
                             float(ge::fov::kScaleMax * 100.0), "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        (void)scale.Set(double(percent) / 100.0);
      if (ImGui::Button("Reset to original (100%)"))
        (void)scale.Set(1.0);

      const float game = ge::fov::LastGameFov();
      if (game > 0.f)
        ImGui::Text("Last gameplay camera: %.1f -> %.1f degrees (vertical)",
                    game, ge::fov::LastAppliedFov());
      ImGui::TextWrapped("Updates on the next gameplay camera frame. Aim zoom keeps its ratio. "
                         "Press the FOV menu key again to close.");
      ImGui::TextWrapped("To keep this value, use Save to config in the F4 Settings overlay.");
      ImGui::End();
      return true;
    }
  };
} // namespace

namespace ge::fov
{
  std::unique_ptr<rex::ui::IDialog> MakeDialog(rex::ui::IUISystem & /*ui*/)
  {
    return std::make_unique<FovDialog>();
  }

  void Init(rex::ui::IUISystem &ui)
  {
    static constexpr rex::ui::OverlayConfig kOverlays[] = {
        {"fov", {rex::VirtualKey::kF6}, &MakeDialog},
    };
    (void)ui.AddOverlays(kOverlays);
  }
} // namespace ge::fov
