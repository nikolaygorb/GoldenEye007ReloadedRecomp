#include "layout.h"

#include <algorithm>

#include <rex/ui/display_aspect.h>
#include <rex/ui/flags.h>

namespace ge::settings::compare
{
  Layout Arrange(ImVec2 origin, ImVec2 size)
  {
    const float scale = std::min(size.x / 960, size.y / 510);
    ImVec2 picture = size;
    if (REXCVAR_GET(present_letterbox))
    {
      const auto ratio = rex::ui::display_aspect::GetTitleFrameAspect();
      const float aspect = ratio.valid() ? float(ratio.value()) : 16.f / 9;
      picture = {std::min(size.x, size.y * aspect), std::min(size.y, size.x / aspect)};
    }
    const ImVec2 corner{origin.x + (size.x - picture.x) / 2, origin.y + (size.y - picture.y) / 2};
    return {.origin = origin,
            .end = {origin.x + size.x, origin.y + size.y},
            .scale = scale,
            .bars_top = origin.y + 38 * scale,
            .bars_bottom = origin.y + size.y - 74 * scale,
            .picture_min = corner,
            .picture_max = {corner.x + picture.x, corner.y + picture.y}};
  }
}
