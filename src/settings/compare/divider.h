#pragma once

#include "layout.h"

namespace ge::settings::compare
{
  class Divider
  {
  public:
    void Reset() { *this = {}; }
    void Update(const Layout &layout, unsigned pad_buttons);
    void Draw(const Layout &layout) const;

    bool Dragging() const { return dragging_; }
    int Percent() const { return int(position_ * 100 + 0.5f); }
    float Edge(const Layout &layout) const { return layout.picture_min.x + layout.PictureWidth() * position_; }

  private:
    float position_ = 0.5f;
    bool dragging_ = false;
  };
}
