#pragma once

#include "../model.h"

namespace ge::settings::compare
{
  struct Option
  {
    size_t entry = 0;
    std::string key, label;
    std::vector<rex::launcher::Choice> choices;
    size_t before = 0, after = 0;
    bool temporal = false;
    bool pending = false;
  };

  std::vector<Option> Options(const Session &session);
  size_t InitialOption(const std::vector<Option> &options);
  bool IsLive(const Option &option, size_t choice);
}
