#pragma once

namespace rex::input { class InputSystem; }

namespace ge::settings::compare
{
  class PadInput
  {
  public:
    PadInput() = default;
    PadInput(const PadInput &) = delete;
    PadInput &operator=(const PadInput &) = delete;
    ~PadInput() { Release(); }

    void Acquire();
    void Release();
    unsigned Read();

  private:
    rex::input::InputSystem *input_ = nullptr;
    unsigned ignored_ = 0;
  };
}
