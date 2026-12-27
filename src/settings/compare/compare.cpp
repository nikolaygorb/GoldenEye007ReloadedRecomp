#include "compare.h"
#include "viewer.h"

#include <utility>

namespace ge::settings::compare
{
  namespace
  {
    std::unique_ptr<Viewer> viewer;
  }

  void Init(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *immediate, std::function<bool()> other_overlay)
  {
    if (drawer && immediate) viewer = std::make_unique<Viewer>(drawer, *immediate, std::move(other_overlay));
  }

  void Shutdown() { viewer.reset(); }

  bool Active() { return Viewer::Shown(); }

  void OnSwap() { FrameSettler::CountSwap(); }

  bool Available(const Session &session) { return viewer && !Options(session).empty(); }

  void Open(const Session &session)
  {
    if (!viewer || Active()) return;
    if (auto options = Options(session); !options.empty()) viewer->Begin(std::move(options));
  }

  std::optional<Selection> Take() { return viewer && !Active() ? viewer->TakeSelection() : std::nullopt; }
}
