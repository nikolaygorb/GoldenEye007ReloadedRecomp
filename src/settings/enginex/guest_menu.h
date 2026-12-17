#pragma once

#include <bit>
#include <cstdint>
#include <cstring>

namespace ge::enginex
{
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
}
