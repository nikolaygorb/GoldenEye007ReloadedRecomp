#pragma once

#include "layout.h"

#include <memory>

#include <rex/ui/immediate_drawer.h>

namespace ge::settings::compare
{
  using Picture = std::unique_ptr<rex::ui::ImmediateTexture>;

  Picture CapturePicture(rex::ui::ImmediateDrawer &drawer);
  void DrawPicture(const Layout &layout, const Picture &picture, float from, float to);
}
