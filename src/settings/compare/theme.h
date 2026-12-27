#pragma once

#include <imgui.h>

namespace ge::settings::compare::theme
{
  // Taken from [theme] in launcher/launcher.toml, so both menus look alike.
  inline constexpr ImU32 kBackground = IM_COL32(6, 6, 7, 255);
  inline constexpr ImU32 kBar = IM_COL32(14, 14, 16, 245);
  inline constexpr ImU32 kButton = IM_COL32(27, 26, 30, 240);
  inline constexpr ImU32 kButtonHot = IM_COL32(74, 48, 8, 255);
  inline constexpr ImU32 kText = IM_COL32(238, 235, 228, 255);
  inline constexpr ImU32 kDim = IM_COL32(110, 106, 98, 255);
  inline constexpr ImU32 kSilver = IM_COL32(216, 216, 220, 255);
  inline constexpr ImU32 kGold = IM_COL32(219, 184, 102, 255);
}
