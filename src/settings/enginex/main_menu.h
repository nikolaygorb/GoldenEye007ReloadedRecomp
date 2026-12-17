#pragma once

#include <cstdint>
#include <string>

namespace rex::ui { class Window; }

namespace ge::enginex
{
  void AttachMainMenu(rex::ui::Window *window);
  void ShutdownMainMenu();
  void BuildMainMenu(uint32_t address);
  bool SelectMainMenuRow(uint32_t address, uint32_t entry);
  bool BackMainMenu(uint32_t address);
  void AdjustMainMenuRow(uint32_t address);
  bool IsPauseObjectives(uint32_t address, uint32_t slot);
  std::string MainMenuLabel(uint32_t entry);
}
