#pragma once

#include <span>

#include "launcher_settings.h"

namespace ge::settings
{
  struct ConfigUndo
  {
    rex::cvar::ConfigEdit applied;
    std::optional<rex::launcher::ValueText> previous;
  };

  bool RestoreConfigKeys(rex::launcher::Settings &files, const std::string &file,
                         std::span<const ConfigUndo> changes, std::string &error);
}