#pragma once

#include "layout.h"

#include <string>

namespace ge::settings::compare
{
  void AddFonts(ImFontAtlas *atlas);
  void DrawLabel(const Layout &layout, float center, float y, float room, ImU32 color, const std::string &text);
}
