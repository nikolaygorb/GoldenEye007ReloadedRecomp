#include "viewer.h"
#include "text.h"
#include "theme.h"

#include <exception>
#include <utility>

#include <fmt/format.h>
#include <rex/logging.h>
#include <rex/ui/imgui_drawer.h>

namespace ge::settings::compare
{
  Viewer::Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &immediate,
                 std::function<bool()> other_overlay)
      : ImGuiDialog(drawer), immediate_(immediate), other_overlay_(std::move(other_overlay))
  {
    // The base class added the dialog before this IsActive could be called.
    drawer->RequestActivityUpdate();
  }

  Viewer::~Viewer()
  {
    if (Shown()) Finish();
  }

  void Viewer::Begin(std::vector<Option> options)
  {
    options_ = std::move(options);
    current_ = InitialOption(options_);
    phase_ = Phase::Start;
    selection_.reset();
    divider_.Reset();
    controls_.Reset();
    pad_.Acquire();
    shown_ = true;
    imgui_drawer()->RequestActivityUpdate();
  }

  std::optional<Selection> Viewer::TakeSelection() { return std::exchange(selection_, std::nullopt); }

  void Viewer::Finish(std::optional<size_t> choice)
  {
    preview_.End();
    if (choice) selection_ = Selection{Selected().entry, *choice};
    before_.reset();
    after_.reset();
    pad_.Release();
    shown_ = false;
  }

  ActionSet Viewer::AvailableActions() const
  {
    return {.value = before_ && Selected().choices.size() > 2, .choice = phase_ == Phase::Ready};
  }

  void Viewer::OnDraw(ImGuiIO &)
  {
    if (!Shown()) return;
    const auto *viewport = ImGui::GetMainViewport();
    if (other_overlay_() || viewport->Size.x <= 0 || viewport->Size.y <= 0) return Finish();
    const unsigned buttons = pad_.Read();
    // The click that opened the viewer can still be new in this frame.
    if (phase_ == Phase::Start) return Render(Phase::Before);

    const auto layout = Arrange(viewport->Pos, viewport->Size);
    divider_.Update(layout, buttons);
    // Before drawing: actions free pictures that the draw list would refer to.
    Handle(controls_.Read(layout, AvailableActions(), buttons));
    if (!Shown()) return;
    Advance();
    DrawPictures(layout);
    DrawHeader(layout);
    controls_.Draw(layout, AvailableActions(), Selected(), !divider_.Dragging());
  }

  void Viewer::Handle(Action action)
  {
    switch (action)
    {
      case Action::Back: Finish(); break;
      case Action::UseBefore: Finish(Selected().before); break;
      case Action::KeepAfter: Finish(Selected().after); break;
      case Action::Previous: ChangeOption(-1); break;
      case Action::Next: ChangeOption(1); break;
      case Action::Lower: ChangeValue(-1); break;
      case Action::Higher: ChangeValue(1); break;
      case Action::None: break;
    }
  }

  void Viewer::ChangeOption(int direction)
  {
    preview_.End();
    current_ = (current_ + options_.size() + direction) % options_.size();
    before_.reset();
    Render(Phase::Before);
  }

  void Viewer::ChangeValue(int direction)
  {
    preview_.End();
    auto &option = options_[current_];
    const auto count = option.choices.size();
    do { option.after = (option.after + count + direction) % count; } while (option.after == option.before);
    Render(Phase::After);
  }

  void Viewer::Render(Phase phase)
  {
    after_.reset();
    if (!IsLive(Selected(), Selected().before)) return Fail("Live settings changed. Reopen Compare Graphics.");
    if (phase == Phase::After && !preview_.Begin(Selected())) return Fail("Setting unavailable");
    phase_ = phase;
    settler_.Restart(phase == Phase::After);
  }

  void Viewer::Advance()
  {
    if (phase_ != Phase::Before && phase_ != Phase::After) return;
    const auto &option = Selected();
    if (!IsLive(option, phase_ == Phase::Before ? option.before : option.after)) return Fail("Live setting changed");
    const auto settling = settler_.Poll(option);
    message_ = settler_.Message();
    if (settling == Settling::Failed) return Fail(message_);
    if (settling == Settling::Waiting) return;

    auto &picture = phase_ == Phase::Before ? before_ : after_;
    try { picture = CapturePicture(immediate_); }
    catch (const std::exception &error) { REXLOG_WARN("Compare graphics: {}", error.what()); }
    if (!picture) return Fail("Preview unavailable");
    if (phase_ == Phase::Before) return Render(Phase::After);
    preview_.End();
    phase_ = Phase::Ready;
  }

  // The picture before stays: another value can still be tried against it.
  void Viewer::Fail(std::string reason)
  {
    preview_.End();
    after_.reset();
    phase_ = Phase::Failed;
    message_ = std::move(reason);
    REXLOG_WARN("Compare graphics: {} ({})", message_, Selected().key);
  }

  void Viewer::DrawPictures(const Layout &layout) const
  {
    auto *draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(layout.origin, layout.end, theme::kBackground);
    if (phase_ == Phase::Ready)
    {
      const float edge = divider_.Edge(layout);
      DrawPicture(layout, before_, layout.picture_min.x, edge);
      DrawPicture(layout, after_, edge, layout.picture_max.x);
      divider_.Draw(layout);
      return;
    }
    DrawPicture(layout, before_, layout.picture_min.x, layout.picture_max.x);
    const float middle = (layout.origin.y + layout.end.y) / 2, half = 24 * layout.scale;
    draw->AddRectFilled({layout.origin.x, middle - half}, {layout.end.x, middle + half}, theme::kBar);
    DrawLabel(layout, .5f, middle, .95f, theme::kGold, message_);
  }

  void Viewer::DrawHeader(const Layout &layout) const
  {
    const auto &option = Selected();
    const float row = layout.origin.y + 19 * layout.scale;
    ImGui::GetForegroundDrawList()->AddRectFilled(layout.origin, {layout.end.x, layout.bars_top}, theme::kBar);
    DrawLabel(layout, .21f, row, .4f, theme::kText, "Before   " + option.choices[option.before].label);
    DrawLabel(layout, .5f, row, .14f, theme::kSilver, fmt::format("{}%", divider_.Percent()));

    // The renderer explains a fallback in parentheses, such as FSR 4 running as FSR 3.
    const auto &status = settler_.UpscalerStatus();
    const bool fallback = phase_ == Phase::Ready && option.temporal && status.contains('(');
    DrawLabel(layout, .79f, row, .4f, theme::kGold,
              "After   " + option.choices[option.after].label + (fallback ? ": " + status : ""));
  }
}
