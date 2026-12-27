#pragma once

#include "model.h"

namespace ge::settings
{
  enum class Page { Closed, Sections, Display, Graphics, Controls, Game, Bindings, BindingEdit, Capture, Discard };
  enum class Command { Open, Value, Binding, ReplaceKey, AddKey, ClearKeys, Compare, Apply, Back, Discard, Continue, Info };

  struct MenuRow
  {
    std::string label;
    Command command = Command::Info;
    Page target = Page::Closed;
    size_t entry = 0;
    bool enabled = true;
  };

  class Pages
  {
  public:
    bool Open(bool paused);
    bool Active() const { return page_ != Page::Closed; }
    std::vector<MenuRow> Rows() const;
    void Select(const MenuRow &row);
    bool Adjust(const MenuRow &row, int direction);
    bool UpdateCapture();
    bool UpdateComparison();
    void Back();

  private:
    Session session_;
    Page page_ = Page::Closed;
    size_t binding_ = 0;
    bool append_key_ = false;
    bool paused_ = false;
  };
}