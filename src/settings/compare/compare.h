#pragma once

#include <cstddef>
#include <functional>
#include <optional>

namespace rex::ui { class ImGuiDrawer; class ImmediateDrawer; }
namespace ge::settings { class Session; }

namespace ge::settings::compare
{
  struct Selection { size_t entry, choice; };

  void Init(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *immediate, std::function<bool()> other_overlay);
  void Shutdown();
  bool Active();
  void OnSwap();

  bool Available(const Session &session);
  void Open(const Session &session);
  std::optional<Selection> Take();
}
