#include "controls.h"
#include "options.h"
#include "text.h"
#include "theme.h"

#include <algorithm>
#include <array>

#include <rex/input/input.h>

namespace ge::settings::compare
{
  namespace
  {
    // from and to are parts of the bar's width.
    struct Button
    {
      Action action;
      float from, to;
      const char *label;
      ImU32 color;
      ImGuiKey key;
      unsigned pad;
    };

    constexpr std::array kButtons{
        Button{Action::Previous, 0, .05f, "<", theme::kSilver, ImGuiKey_UpArrow,
               rex::input::X_INPUT_GAMEPAD_DPAD_UP},
        Button{Action::Next, .25f, .30f, ">", theme::kSilver, ImGuiKey_DownArrow,
               rex::input::X_INPUT_GAMEPAD_DPAD_DOWN},
        Button{Action::Lower, .30f, .35f, "<", theme::kGold, ImGuiKey_Q,
               rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER},
        Button{Action::Higher, .50f, .55f, ">", theme::kGold, ImGuiKey_E,
               rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER},
        Button{Action::UseBefore, .55f, .71f, "Use before", theme::kText, ImGuiKey_R,
               rex::input::X_INPUT_GAMEPAD_X},
        Button{Action::KeepAfter, .71f, .86f, "Keep after", theme::kGold, ImGuiKey_Enter,
               rex::input::X_INPUT_GAMEPAD_A},
        Button{Action::Back, .86f, 1, "Back", theme::kSilver, ImGuiKey_Escape,
               rex::input::X_INPUT_GAMEPAD_B},
    };

    constexpr float kButtonHeight = 40;

    bool Hovered(const Layout &layout, const Button &button)
    {
      const auto mouse = ImGui::GetIO().MousePos;
      return mouse.y >= layout.bars_bottom && mouse.y < layout.bars_bottom + kButtonHeight * layout.scale &&
             mouse.x >= layout.X(button.from) && mouse.x < layout.X(button.to);
    }

    bool KeyPressed(const Button &button) { return ImGui::IsKeyPressed(button.key, false); }

    bool ChangesValue(Action action) { return action == Action::Lower || action == Action::Higher; }
  }

  bool ActionSet::operator()(Action action) const
  {
    if (ChangesValue(action)) return value;
    if (action == Action::UseBefore || action == Action::KeepAfter) return choice;
    return true;
  }

  Action Controls::Read(const Layout &layout, ActionSet available, unsigned pad_buttons)
  {
    // The pad state includes keys bound to pad buttons: by default R is also
    // LB, and Q is X. A key handled here must not act a second time.
    const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool direct = click || std::ranges::any_of(kButtons, KeyPressed);
    const unsigned pressed = direct ? 0 : pad_buttons & ~held_;
    held_ = pad_buttons;

    const auto moved = ImGui::GetIO().MouseDelta;
    if (pressed) gamepad_ = true;
    if (direct || moved.x || moved.y) gamepad_ = false;

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) return Action::Back;
    for (const auto &button : kButtons)
    {
      const bool used = KeyPressed(button) || (pressed & button.pad) || (click && Hovered(layout, button));
      if (used && available(button.action)) return button.action;
    }
    return Action::None;
  }

  void Controls::Draw(const Layout &layout, ActionSet available, const Option &option, bool hover) const
  {
    auto *draw = ImGui::GetForegroundDrawList();
    const float scale = layout.scale, row = layout.bars_bottom + kButtonHeight / 2 * scale;
    const bool many_values = option.choices.size() > 2;
    draw->AddRectFilled({layout.origin.x, layout.bars_bottom}, layout.end, theme::kBar);
    for (const auto &button : kButtons)
    {
      if (ChangesValue(button.action) && !many_values) continue;
      const bool enabled = available(button.action);
      draw->AddRectFilled({layout.X(button.from) + scale, layout.bars_bottom + scale},
                          {layout.X(button.to) - scale, layout.bars_bottom + (kButtonHeight - 1) * scale},
                          enabled && hover && Hovered(layout, button) ? theme::kButtonHot : theme::kButton, 3 * scale);
      DrawLabel(layout, (button.from + button.to) / 2, row, button.to - button.from - .01f,
                enabled ? button.color : theme::kDim, button.label);
    }
    DrawLabel(layout, .15f, row, .19f, theme::kSilver, option.label);
    DrawLabel(layout, .425f, row, many_values ? .14f : .23f, theme::kGold, option.choices[option.after].label);
    DrawLabel(layout, .5f, layout.bars_bottom + 56 * scale, .96f, theme::kText,
              gamepad_ ? "Left/right slide    Up/down setting    LB/RB value    X before    A after    B back"
                       : "Drag to slide    Up/down setting    Q/E value    R before    Enter after    Esc back");
  }
}
