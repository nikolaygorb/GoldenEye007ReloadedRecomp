#include "pages.h"

#include <algorithm>

#include "compare/compare.h"
#include "input/capture.h"
#include "launcher_bindings.h"

namespace ge::settings
{
  namespace
  {
    std::string_view Name(Page page)
    {
      switch (page)
      {
        case Page::Display: return "Display";
        case Page::Graphics: return "Graphics";
        case Page::Controls: return "Controls";
        case Page::Game: return "Game";
        case Page::Bindings: return "Bindings";
        default: return {};
      }
    }

    std::string Label(const Entry &entry)
    {
      const auto &row = entry.row;
      const auto choice = std::ranges::find_if(row.choices, [&](const auto &candidate) {
        return rex::launcher::SameValue(candidate.value, entry.draft);
      });
      std::string label = row.label + ": ";
      label += choice != row.choices.end() ? choice->label : Unquote(entry.draft);
      if (entry.restart) label += " [R]";
      return label;
    }
  }

  bool Pages::Open(bool paused)
  {
    if (!session_.Begin()) return false;
    paused_ = paused;
    page_ = Page::Sections;
    return true;
  }

  std::vector<MenuRow> Pages::Rows() const
  {
    if (page_ == Page::Closed) return {};
    if (page_ == Page::Discard)
      return {{"KEEP EDITING", Command::Continue}, {"DISCARD CHANGES", Command::Discard}};
    if (page_ == Page::Capture)
      return {{input::ModeFor(session_.Entries()[binding_].row.key) == input::BindingMode::KeyList
                  ? "PRESS KEY OR MOUSE" : "PRESS ONE KEY", Command::Info, Page::Closed, 0, false}};
    if (page_ == Page::BindingEdit)
    {
      std::vector<MenuRow> rows{{"REPLACE BINDING", Command::ReplaceKey}};
      if (input::ModeFor(session_.Entries()[binding_].row.key) == input::BindingMode::KeyList)
        rows.push_back({"ADD BINDING", Command::AddKey});
      rows.push_back({"CLEAR BINDINGS", Command::ClearKeys});
      rows.push_back({"BACK", Command::Back});
      return rows;
    }

    std::vector<MenuRow> rows;
    if (page_ == Page::Sections)
    {
      for (const auto page : {Page::Display, Page::Graphics, Page::Controls, Page::Game})
        rows.push_back({std::string(Name(page)), Command::Open, page});
      rows.push_back({"APPLY CHANGES", Command::Apply});
      if (!session_.Message().empty())
        rows.push_back({session_.Message(), Command::Info, Page::Closed, 0, false});
      else if (session_.PendingRestart())
        rows.push_back({"RESTART PENDING", Command::Info, Page::Closed, 0, false});
    }
    else
    {
      if (page_ == Page::Controls) rows.push_back({"KEY BINDINGS", Command::Open, Page::Bindings});
      const auto entries = session_.Entries();
      for (size_t index = 0; index < entries.size(); ++index)
      {
        const auto &entry = entries[index];
        if (entry.row.page != Name(page_) || !session_.Visible(index)) continue;
        const bool binding = entry.row.kind == rex::launcher::RowKind::kKeybind;
        rows.push_back({Label(entry), binding ? Command::Binding : Command::Value, Page::Closed,
                        index, session_.Enabled(index)});
      }
      if (paused_ && page_ == Page::Graphics)
        rows.push_back({"COMPARE GRAPHICS", Command::Compare, Page::Closed, 0, compare::Available(session_)});
    }
    rows.push_back({"BACK", Command::Back});
    return rows;
  }

  void Pages::Select(const MenuRow &row)
  {
    if (!row.enabled) return;
    switch (row.command)
    {
      case Command::Open: page_ = row.target; break;
      case Command::Value: session_.Step(row.entry, 1); break;
      case Command::Binding: binding_ = row.entry; page_ = Page::BindingEdit; break;
      case Command::ReplaceKey:
      case Command::AddKey:
      {
        const auto mode = input::ModeFor(session_.Entries()[binding_].row.key);
        append_key_ = row.command == Command::AddKey && mode == input::BindingMode::KeyList;
        if (input::Start(mode)) page_ = Page::Capture;
        break;
      }
      case Command::ClearKeys: session_.SetBinding(binding_, ""); page_ = Page::Bindings; break;
      case Command::Compare: compare::Open(session_); break;
      case Command::Apply: session_.Apply(); break;
      case Command::Back: Back(); break;
      case Command::Discard: page_ = Page::Closed; break;
      case Command::Continue: page_ = Page::Sections; break;
      default: break;
    }
  }

  bool Pages::Adjust(const MenuRow &row, int direction)
  {
    return row.enabled && row.command == Command::Value && session_.Step(row.entry, direction);
  }

  bool Pages::UpdateCapture()
  {
    if (page_ != Page::Capture) return false;
    const auto result = input::Take();
    if (!result) return false;
    if (result->key)
    {
      using rex::launcher::bindings::KeyList;
      using rex::launcher::bindings::KeyListValue;
      std::vector<std::string> keys;
      if (append_key_ && !result->key->empty()) keys = KeyList(session_.Entries()[binding_].draft);
      if (!result->key->empty() && std::ranges::find(keys, *result->key) == keys.end())
        keys.push_back(*result->key);
      session_.SetBinding(binding_, Unquote(KeyListValue(keys)));
    }
    page_ = Page::Bindings;
    return true;
  }

  bool Pages::UpdateComparison()
  {
    const auto selection = compare::Take();
    return selection && session_.Select(selection->entry, selection->choice);
  }

  void Pages::Back()
  {
    if (page_ == Page::Sections) page_ = session_.Dirty() ? Page::Discard : Page::Closed;
    else if (page_ == Page::Bindings) page_ = Page::Controls;
    else if (page_ == Page::Capture) { input::Cancel(); page_ = Page::BindingEdit; }
    else if (page_ == Page::BindingEdit) page_ = Page::Bindings;
    else if (page_ != Page::Closed) page_ = Page::Sections;
  }
}