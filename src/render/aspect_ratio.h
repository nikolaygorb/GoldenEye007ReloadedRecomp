#pragma once

#include <cstdint>

namespace ge::aspect
{
  // Resolves display_aspect once, as soon as it can (auto: once the presenter knows the
  // window's shape), and from then on keeps the game drawing for it. Called before each
  // D3D Swap; the hooks in aspect_ratio.cpp call it too, before the game reads the aspect.
  void Update(uint8_t *base);
} // namespace ge::aspect
