#include "pad_input.h"

#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <rex/ui/window.h>

namespace ge::settings::compare
{
  void PadInput::Acquire()
  {
    Release();
    auto *runtime = rex::Runtime::instance();
    input_ = runtime ? dynamic_cast<rex::input::InputSystem *>(runtime->input_system()) : nullptr;
    if (input_) input_->AddUIInputBlocker();
    // The press that opened the comparison is still held.
    ignored_ = ~0u;
  }

  void PadInput::Release()
  {
    if (input_) input_->RemoveUIInputBlocker();
    input_ = nullptr;
  }

  unsigned PadInput::Read()
  {
    rex::input::X_INPUT_STATE state{};
    if (!input_ || !input_->window() || !input_->window()->HasFocus() || input_->GetStateForUI(0, &state)) return 0;
    const unsigned buttons = state.gamepad.buttons;
    ignored_ &= buttons;
    return buttons & ~ignored_;
  }
}
