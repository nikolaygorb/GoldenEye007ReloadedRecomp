#pragma once

#include <imgui.h>

namespace ge::settings::compare
{
  struct Layout
  {
    ImVec2 origin, end;
    float scale;
    float bars_top, bars_bottom;
    ImVec2 picture_min, picture_max;

    float Width() const { return end.x - origin.x; }
    float PictureWidth() const { return picture_max.x - picture_min.x; }
    float X(float part) const { return origin.x + Width() * part; }
  };

  Layout Arrange(ImVec2 origin, ImVec2 size);
}
