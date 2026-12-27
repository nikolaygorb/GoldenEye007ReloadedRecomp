#pragma once

#include "compare.h"
#include "controls.h"
#include "divider.h"
#include "frame_settler.h"
#include "options.h"
#include "pad_input.h"
#include "picture.h"
#include "preview.h"

#include <atomic>

#include <rex/ui/imgui_dialog.h>

namespace ge::settings::compare
{
  class Viewer final : public rex::ui::ImGuiDialog
  {
  public:
    Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &immediate, std::function<bool()> other_overlay);
    ~Viewer() override;

    static bool Shown() { return shown_.load(); }
    bool IsActive() const override { return Shown(); }
    bool WantsContinuousRepaint() const override { return Shown(); }

    void Begin(std::vector<Option> options);
    std::optional<Selection> TakeSelection();

  private:
    enum class Phase { Start, Before, After, Ready, Failed };

    void OnDraw(ImGuiIO &io) override;
    void Handle(Action action);
    void Finish(std::optional<size_t> choice = {});
    void ChangeOption(int direction);
    void ChangeValue(int direction);
    void Render(Phase phase);
    void Advance();
    void Fail(std::string reason);
    void DrawPictures(const Layout &layout) const;
    void DrawHeader(const Layout &layout) const;

    const Option &Selected() const { return options_[current_]; }
    ActionSet AvailableActions() const;

    // Hands the viewer over between the guest's menu thread and the UI thread:
    // the guest sets it after filling the options, the UI clears it after
    // storing the selection.
    static inline std::atomic<bool> shown_{false};

    rex::ui::ImmediateDrawer &immediate_;
    std::function<bool()> other_overlay_;
    Phase phase_ = Phase::Start;
    std::vector<Option> options_;
    size_t current_ = 0;
    Picture before_, after_;
    Preview preview_;
    FrameSettler settler_;
    PadInput pad_;
    Divider divider_;
    Controls controls_;
    std::string message_;
    std::optional<Selection> selection_;
  };
}
