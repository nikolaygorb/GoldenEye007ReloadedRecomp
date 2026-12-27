#pragma once

#include "layout.h"

namespace ge::settings::compare
{
  struct Option;

  enum class Action { Back, Previous, Next, Lower, Higher, UseBefore, KeepAfter, None };

  struct ActionSet
  {
    bool value = false;
    bool choice = false;

    bool operator()(Action action) const;
  };

  class Controls
  {
  public:
    void Reset() { *this = {}; }
    Action Read(const Layout &layout, ActionSet available, unsigned pad_buttons);
    void Draw(const Layout &layout, ActionSet available, const Option &option, bool hover) const;

  private:
    unsigned held_ = 0;
    bool gamepad_ = false;
  };
}
