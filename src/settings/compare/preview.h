#pragma once

#include <optional>
#include <string>

namespace ge::settings::compare
{
  struct Option;

  class Preview
  {
  public:
    Preview() = default;
    Preview(const Preview &) = delete;
    Preview &operator=(const Preview &) = delete;
    ~Preview() { End(); }

    bool Begin(const Option &option);
    void End();

  private:
    std::string key_, original_;
    std::optional<std::string> applied_;
  };
}
