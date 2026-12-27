#include "model.h"

#include <algorithm>

#include <rex/cvar.h>

#include "input/capture.h"
#include "utils.h"

namespace ge::settings
{
  using rex::launcher::SameValue;

  std::string Unquote(const ValueText &value)
  {
    try { return toml::parse("value = " + value)["value"].value_or(value); }
    catch (const toml::parse_error &) { return value; }
  }

  bool Entry::dirty() const { return !SameValue(draft, saved); }

  bool Available()
  {
    if (!NativeRenderer()) return false;
    rex::launcher::Settings files;
    std::string error;
    files.Load(utils::SettingsDir(), {"hardware", "mapping"}, true);
    return files.Validate({"hardware", "mapping"}, error);
  }

  bool Session::Begin()
  {
    entries_.clear();
    message_.clear();
    if (!NativeRenderer())
    {
      message_ = "NATIVE RENDERER REQUIRED";
      return false;
    }
    files_.Load(utils::SettingsDir(), {"hardware", "mapping"}, true);
    if (!files_.Validate({"hardware", "mapping"}, message_)) return false;

    for (auto &row : LoadCatalog(message_))
    {
      const auto *flag = rex::cvar::GetFlagInfo(row.key);
      if (!flag) continue;
      auto running = rex::cvar::GetFlagByName(row.key);
      if (flag->type == rex::cvar::FlagType::String)
        running = rex::launcher::QuoteString(running);
      const auto source = rex::cvar::GetFlagSource(row.key);
      const bool locked = source == rex::cvar::Source::kCommandLine || source == rex::cvar::Source::kEnvironment;
      const bool restart = row.restart || flag->lifecycle != rex::cvar::Lifecycle::kHotReload;
      const auto current = restart && !locked ? files_.Get(row.file, row.key).value_or(running) : running;
      row.disabled = row.disabled || locked;
      entries_.push_back({std::move(row), std::move(running), current, current, restart});
    }
    return !entries_.empty();
  }

  bool Session::Dirty() const { return std::ranges::any_of(entries_, &Entry::dirty); }

  bool Session::PendingRestart() const
  {
    return std::ranges::any_of(entries_, [](const Entry &entry) {
      return entry.restart && !SameValue(entry.running, entry.saved);
    });
  }

  bool Session::Matches(const rex::launcher::Condition &condition) const
  {
    if (!condition.any.empty())
      return std::ranges::any_of(condition.any, [&](const auto &child) { return Matches(child); });
    if (condition.key.empty()) return true;
    if (condition.key == "gpu_plugin") return Unquote(condition.value) == "native";
    const auto found = std::ranges::find_if(entries_, [&](const auto &entry) { return entry.row.key == condition.key; });
    return found == entries_.end() ? rex::cvar::GetFlagByName(condition.key) == Unquote(condition.value)
                                   : SameValue(found->draft, condition.value);
  }

  bool Session::Enabled(size_t index) const
  {
    const auto &row = entries_.at(index).row;
    return !row.disabled && Matches(row.enable_if) && (!row.lock_if.set() || !Matches(row.lock_if));
  }

  bool Session::Visible(size_t index) const
  {
    const auto &row = entries_.at(index).row;
    return Matches(row.visible_if) && (!row.hide_if.set() || !Matches(row.hide_if));
  }

  bool Session::Step(size_t index, int direction)
  {
    if (!Enabled(index)) return false;
    const auto &entry = entries_.at(index);
    const auto &choices = entry.row.choices;
    if (choices.empty()) return false;
    const auto current = std::ranges::find_if(choices, [&](const auto &choice) { return SameValue(choice.value, entry.draft); });
    const auto count = int(choices.size());
    const auto next = current == choices.end() ? 0 : (int(current - choices.begin()) + (direction < 0 ? -1 : 1) + count) % count;
    return Select(index, size_t(next));
  }

  bool Session::Select(size_t index, size_t choice)
  {
    if (!Enabled(index) || choice >= entries_.at(index).row.choices.size()) return false;
    auto &entry = entries_[index];
    entry.draft = entry.row.choices[choice].value;
    return true;
  }

  bool Session::SetBinding(size_t index, std::string_view value)
  {
    if (!Enabled(index) || entries_.at(index).row.kind != rex::launcher::RowKind::kKeybind) return false;
    if (input::ModeFor(entries_[index].row.key) == input::BindingMode::SingleKey && !input::IsSingleKey(value))
      return false;
    entries_[index].draft = rex::launcher::QuoteString(value);
    return true;
  }
}
