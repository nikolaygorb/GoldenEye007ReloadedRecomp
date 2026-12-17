#include "config_rollback.h"

namespace ge::settings
{
  bool RestoreConfigKeys(rex::launcher::Settings &files, const std::string &file,
                         std::span<const ConfigUndo> changes, std::string &error)
  {
    if (!files.Validate({file}, error)) return false;
    std::vector<rex::cvar::ConfigEdit> edits;
    std::vector<std::string> removals;
    std::string conflicts;
    for (const auto &change : changes)
    {
      const auto &[key, written] = change.applied;
      const auto current = files.Get(file, key);
      if (!current || !rex::launcher::SameValue(*current, written))
      {
        if (!conflicts.empty()) conflicts += ", ";
        conflicts += key;
      }
      else if (change.previous) edits.push_back({key, *change.previous});
      else removals.push_back(key);
    }
    if ((!edits.empty() || !removals.empty()) && !files.Write(file, edits, error, removals)) return false;
    if (conflicts.empty()) return true;
    error = "External edits kept in " + file + ": " + conflicts;
    return false;
  }
}