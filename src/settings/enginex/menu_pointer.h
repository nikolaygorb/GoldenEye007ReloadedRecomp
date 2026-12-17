#pragma once

#include <cstdint>

namespace rex::ui { class Window; }

namespace ge::enginex
{
  void AttachMenuPointer(rex::ui::Window *window);
  void CaptureMenuProjection(uint8_t *base, uint32_t renderer);
  void UpdateMenuPointer(uint8_t *base, uint32_t address, uint32_t &pressed, uint32_t &buttons);
}
