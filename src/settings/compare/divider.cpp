#include "divider.h"
#include "theme.h"

#include <algorithm>

#include <rex/input/input.h>

namespace ge::settings::compare
{
  void Divider::Update(const Layout &layout, unsigned pad_buttons)
  {
    const auto &io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    const bool over_picture = mouse.x >= layout.picture_min.x && mouse.x <= layout.picture_max.x &&
                              mouse.y > layout.bars_top && mouse.y < layout.bars_bottom;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) dragging_ = over_picture;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_ = false;
    if (dragging_) position_ = (mouse.x - layout.picture_min.x) / layout.PictureWidth();
    if (over_picture || dragging_) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

    const bool right = ImGui::IsKeyDown(ImGuiKey_RightArrow) ||
                       (pad_buttons & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT);
    const bool left = ImGui::IsKeyDown(ImGuiKey_LeftArrow) || (pad_buttons & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT);
    constexpr float kSpeed = 0.65f, kLongestFrame = 0.05f;
    const float step = std::min(io.DeltaTime, kLongestFrame) * kSpeed;
    position_ = std::clamp(position_ + float(int(right) - int(left)) * step, 0.f, 1.f);
  }

  void Divider::Draw(const Layout &layout) const
  {
    auto *draw = ImGui::GetForegroundDrawList();
    const float scale = layout.scale, edge = Edge(layout);
    draw->AddLine({edge, layout.bars_top}, {edge, layout.bars_bottom}, theme::kGold, std::max(1.f, 2 * scale));

    const float radius = 16 * scale, margin = radius + scale;
    const float leftmost = layout.picture_min.x + margin;
    const ImVec2 grip{std::clamp(edge, leftmost, std::max(leftmost, layout.picture_max.x - margin)),
                      (layout.bars_top + layout.bars_bottom) / 2};
    draw->AddCircleFilled(grip, radius, theme::kBar);
    draw->AddCircle(grip, radius, theme::kGold, 32, scale);
    for (const float side : {-scale, scale})
      draw->AddTriangleFilled({grip.x + side * 10, grip.y}, {grip.x + side * 3, grip.y - 5 * scale},
                              {grip.x + side * 3, grip.y + 5 * scale}, theme::kGold);
  }
}
