#pragma once

#include <span>
#include <string_view>

#include "launcher_settings.h"

namespace ge::settings
{
  using rex::launcher::Row;
  using rex::launcher::ValueText;

  struct Entry
  {
    Row row;
    ValueText running;
    ValueText saved;
    ValueText draft;
    bool restart = false;
    bool dirty() const;
  };

  bool NativeRenderer();
  bool Available();
  std::vector<Row> LoadCatalog(std::string &error);
  std::string Unquote(const ValueText &value);

  class Session
  {
  public:
    bool Begin();
    bool Apply();
    bool Dirty() const;
    bool PendingRestart() const;
    bool Enabled(size_t index) const;
    bool Visible(size_t index) const;
    bool Step(size_t index, int direction);
    bool Select(size_t index, size_t choice);
    bool SetBinding(size_t index, std::string_view value);
    std::span<const Entry> Entries() const { return entries_; }
    const std::string &Message() const { return message_; }

  private:
    bool Matches(const rex::launcher::Condition &condition) const;
    std::vector<Entry> entries_;
    rex::launcher::Settings files_;
    std::string message_;
  };
}