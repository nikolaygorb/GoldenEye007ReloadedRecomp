#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace ge::enginex
{
  inline constexpr uint32_t kRenderer = 0x828750F0;
  inline constexpr uint32_t kCampaignPauseUid = 0x64B0012A;
  inline constexpr uint32_t kInfoDialogUid = 0x64B00133;
  inline constexpr uint32_t kFocus = 120;
  inline constexpr uint32_t kVisibleCount = 124;
  inline constexpr uint32_t kMenuUid = 128;
  inline constexpr uint32_t kRows = 380;
  inline constexpr uint32_t kSlotSize = 12;
  inline constexpr uint32_t kMaxRows = 50;
  inline constexpr uint32_t kPressed = 980;
  inline constexpr uint32_t kButtons = 984;
  inline constexpr uint32_t kIndexed = 996;
  inline constexpr uint32_t kRowCount = 1000;
  inline constexpr uint32_t kScroll = 1004;
  inline constexpr uint32_t kEntrySize = 36;
  inline constexpr uint32_t kTextString = 828;

  inline uint32_t ReadWord(const uint8_t *bytes)
  {
    uint32_t word;
    std::memcpy(&word, bytes, sizeof(word));
    return std::byteswap(word);
  }

  inline void WriteWord(uint8_t *bytes, uint32_t word)
  {
    word = std::byteswap(word);
    std::memcpy(bytes, &word, sizeof(word));
  }

  inline float ReadFloat(const uint8_t *bytes) { return std::bit_cast<float>(ReadWord(bytes)); }

  // EngineX draws front-end and pause menus from the same camera at (0, 0, -19).
  // The scene and interface use the renderer's matrix in turn during campaign pause.
  inline bool IsMenuCamera(const uint8_t *renderer)
  {
    constexpr std::array<float, 16> view = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 19, 1};
    for (size_t i = 0; i < view.size(); ++i)
      if (!(std::abs(ReadFloat(renderer + i * 4) - view[i]) < 0.0001f)) return false;
    return true;
  }
}
