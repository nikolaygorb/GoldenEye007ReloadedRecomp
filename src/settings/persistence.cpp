#include "model.h"
#include "config_rollback.h"

#include <map>

#include <rex/cvar.h>

#include "utils.h"

namespace ge::settings
{
  bool Session::Apply()
  {
    message_.clear();
    if (!Dirty()) return true;
    if (!NativeRenderer())
    {
      message_ = "NATIVE RENDERER REQUIRED";
      return false;
    }
    const auto directory = utils::SettingsDir();
    files_.Load(directory, {"hardware", "mapping"}, true);
    if (!files_.Validate({"hardware", "mapping"}, message_)) return false;

    std::map<std::string, std::vector<rex::cvar::ConfigEdit>> edits;
    for (const auto &entry : entries_)
    {
      if (!entry.dirty()) continue;
      const auto &file = entry.row.file;
      const auto source = rex::cvar::GetFlagSource(entry.row.key);
      if (!rex::cvar::GetFlagInfo(entry.row.key) || source == rex::cvar::Source::kCommandLine ||
          source == rex::cvar::Source::kEnvironment || !files_.File(file))
      {
        message_ = "SETTING UNAVAILABLE: " + entry.row.label;
        return false;
      }
      edits[file].push_back({entry.row.key, entry.draft});
    }

    struct RuntimeChange { std::string key, previous, applied; };
    std::vector<RuntimeChange> applied;
    std::vector<std::pair<std::string, std::vector<ConfigUndo>>> written;
    auto rollback = [&] {
      for (auto change = applied.rbegin(); change != applied.rend(); ++change)
      {
        if (rex::cvar::GetFlagByName(change->key) != change->applied) continue;
        if (!rex::cvar::SetFlagByName(change->key, change->previous))
          message_ += " COULD NOT RESTORE: " + change->key;
      }
      for (auto file = written.rbegin(); file != written.rend(); ++file)
      {
        std::string error;
        files_.Load(directory, {file->first}, true);
        if (!RestoreConfigKeys(files_, file->first, file->second, error)) message_ += " " + error;
      }
    };

    for (const auto &entry : entries_)
    {
      if (!entry.dirty() || entry.restart) continue;
      const auto previous = rex::cvar::GetFlagByName(entry.row.key);
      if (!rex::cvar::SetFlagByName(entry.row.key, Unquote(entry.draft)))
      {
        message_ = "COULD NOT APPLY: " + entry.row.label;
        rollback();
        return false;
      }
      applied.push_back({entry.row.key, previous, rex::cvar::GetFlagByName(entry.row.key)});
    }
    for (const auto &[file, changes] : edits)
    {
      files_.Load(directory, {file}, true);
      if (!files_.Validate({file}, message_)) { rollback(); return false; }
      std::vector<ConfigUndo> undo;
      undo.reserve(changes.size());
      for (const auto &[key, value] : changes)
        undo.push_back({{key, value}, files_.Get(file, key)});
      if (!files_.Write(file, changes, message_)) { rollback(); return false; }
      written.emplace_back(file, std::move(undo));
    }
    for (auto &entry : entries_)
    {
      entry.saved = entry.draft;
      if (!entry.restart) entry.running = entry.draft;
    }
    if (!PendingRestart()) message_ = "SETTINGS APPLIED";
    return true;
  }
}