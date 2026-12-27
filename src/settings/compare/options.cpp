#include "options.h"
#include "upscaler_report.h"

#include <algorithm>
#include <cstdlib>

#include <rex/cvar.h>

namespace ge::settings::compare
{
  namespace
  {
    constexpr std::string_view kTextureFiltering = "anisotropic_override";
    constexpr std::string_view kUpscaler = "native_temporal_upscaler";
    constexpr std::string_view kUpscalerMode = "native_scene_upscale";

    double Number(std::string_view key) { return std::strtod(rex::cvar::GetFlagByName(key).c_str(), nullptr); }

    double ResolutionScale()
    {
      const double native = Number("native_resolution_scale");
      return native > 0 ? native : Number("resolution_scale");
    }

    size_t Alternative(const Option &option)
    {
      const size_t last = option.choices.size() - 1;
      if (option.key == kTextureFiltering && option.before != last) return last;
      return option.before == 0 ? 1 : 0;
    }

    std::optional<Option> MakeOption(size_t index, const Entry &entry)
    {
      const auto &row = entry.row;
      Option option{index, row.key, row.label, row.choices};
      option.temporal = row.key != kTextureFiltering;
      for (auto &choice : option.choices) choice.value = Unquote(choice.value);

      const auto before = std::ranges::find(option.choices, rex::cvar::GetFlagByName(row.key),
                                            &rex::launcher::Choice::value);
      if (before == option.choices.end()) return std::nullopt;
      option.before = size_t(before - option.choices.begin());

      const auto draft = std::ranges::find(option.choices, Unquote(entry.draft), &rex::launcher::Choice::value);
      option.pending = draft != option.choices.end() && draft != before;
      option.after = option.pending ? size_t(draft - option.choices.begin()) : Alternative(option);
      return option;
    }
  }

  std::vector<Option> Options(const Session &session)
  {
    // Native AA and Upscale draw the same picture at a render scale of 1x, and
    // an upscaler that is only in the draft isn't running yet.
    const bool modes_differ = UpscalerEnabled() && ResolutionScale() > 1;
    std::vector<Option> options;
    const auto entries = session.Entries();
    for (size_t index = 0; index < entries.size(); ++index)
    {
      const auto &entry = entries[index];
      const auto &key = entry.row.key;
      const bool comparable = key == kTextureFiltering || key == kUpscaler || (key == kUpscalerMode && modes_differ);
      if (!comparable || entry.restart || entry.row.choices.size() < 2) continue;
      if (!session.Visible(index) || !session.Enabled(index)) continue;
      if (auto option = MakeOption(index, entry)) options.push_back(std::move(*option));
    }
    return options;
  }

  size_t InitialOption(const std::vector<Option> &options)
  {
    auto initial = std::ranges::find(options, true, &Option::pending);
    if (initial == options.end()) initial = std::ranges::find(options, kTextureFiltering, &Option::key);
    return initial == options.end() ? 0 : size_t(initial - options.begin());
  }

  bool IsLive(const Option &option, size_t choice)
  {
    return rex::cvar::GetFlagByName(option.key) == option.choices[choice].value;
  }
}
