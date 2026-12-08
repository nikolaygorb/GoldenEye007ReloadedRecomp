#include <atomic>
#include <memory>

#include <imgui.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/keybinds.h>

#include "../game_cvars.h"
#include "fov.h"

namespace
{
  class FovDialog final : public rex::ui::ImGuiDialog
  {
  public:
    explicit FovDialog(rex::ui::ImGuiDrawer *drawer) : ImGuiDialog(drawer) {}

  protected:
    void OnDraw(ImGuiIO & /*io*/) override
    {
      ImGui::SetNextWindowSize(ImVec2(500, 220), ImGuiCond_FirstUseEver);
      if (!ImGui::Begin("Field of view##ge", nullptr, ImGuiWindowFlags_NoCollapse))
      {
        ImGui::End();
        return;
      }

      float percent = float(REXCVAR_GET(ge_fov_scale) * 100.0);
      if (ImGui::SliderFloat("Field of view", &percent, float(ge::fov::kScaleMin * 100.0),
                             float(ge::fov::kScaleMax * 100.0), "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        REXCVAR_SET(ge_fov_scale, double(percent) / 100.0);
      if (ImGui::Button("Reset to original (100%)"))
        REXCVAR_SET(ge_fov_scale, 1.0);

      const float game = ge::fov::LastGameFov();
      if (game > 0.f)
        ImGui::Text("Last gameplay camera: %.1f -> %.1f degrees (vertical)",
                    game, ge::fov::LastAppliedFov());
      ImGui::TextWrapped("Updates on the next gameplay camera frame. Aim zoom keeps its ratio. "
                         "Press the FOV menu key again to close.");
      ImGui::TextWrapped("To keep this value, use Save to config in the F4 Settings overlay.");
      ImGui::End();
    }
  };

  std::unique_ptr<FovDialog> g_dialog;
  // Input threads poll HasAppOverlay; do not read the UI-owned unique_ptr there.
  std::atomic<bool> g_open{false};
} // namespace

namespace ge::fov
{
  void Init(rex::ui::ImGuiDrawer *drawer)
  {
    rex::ui::RegisterBind("bind_fov_settings", "F6", "Toggle field of view slider", [drawer]
                          {
      if (g_dialog)
      {
        g_dialog.reset();
        g_open.store(false, std::memory_order_relaxed);
      }
      else
      {
        g_dialog = std::make_unique<FovDialog>(drawer);
        g_open.store(true, std::memory_order_relaxed);
      } });
  }

  bool IsOpen() { return g_open.load(std::memory_order_relaxed); }

  void Shutdown()
  {
    rex::ui::UnregisterBind("bind_fov_settings");
    g_dialog.reset();
    g_open.store(false, std::memory_order_relaxed);
  }
} // namespace ge::fov
