#include "main_menu.h"
#include "guest_menu.h"
#include "menu_pointer.h"
#include "../compare/compare.h"
#include "../input/capture.h"
#include "../pages.h"

#include <array>
#include <mutex>
#include <span>

#include <rex/runtime.h>
#include <rex/ui/window.h>

namespace ge::enginex
{
  namespace
  {
    constexpr std::array kMainRows = {
        0x7170004Cu, 0x7170004Bu, 0x71700005u, 0x71700006u, 0x71700007u};
    constexpr std::array kCampaignPauseRows = {
      0x7170018Fu, 0x71700197u, 0x71700198u, 0x71700146u, 0x71700196u};
    constexpr uint32_t kEmptyRowUid = 0x71700000u;
    constexpr size_t kOptionsIndex = 3;
    constexpr size_t kSettingsIndex = kOptionsIndex + 1;
    enum class Action : uint32_t { Exit, Cancel, Confirm, Settings, SettingsUnavailable, Blank, Count };
    using Slot = std::array<uint8_t, kSlotSize>;

    struct Root
    {
      uint32_t address = 0;
      std::array<Slot, kMainRows.size() + 2> slots{};
      size_t count = 0;

      std::span<const Slot> Rows() const { return std::span(slots).first(count); }
    };

    std::mutex menu_mutex;
    rex::ui::Window *window = nullptr;
    uint64_t window_generation = 0;
    uint32_t entries = 0;
    Root main_root;
    Root pause_root;
    uint32_t settings_owner = 0;
    settings::Pages settings_pages;
    std::vector<settings::MenuRow> settings_rows;
    bool confirming_exit = false;

    const Root *FindRoot(uint32_t address)
    {
      if (!window || !address) return nullptr;
      if (address == main_root.address) return &main_root;
      return address == pause_root.address ? &pause_root : nullptr;
    }

    uint32_t Entry(Action action) { return entries + uint32_t(action) * kEntrySize; }
    uint32_t SettingsEntry(size_t index) { return Entry(Action::Count) + uint32_t(index) * kEntrySize; }

    std::optional<size_t> SettingsIndex(uint32_t entry)
    {
      if (!entries || entry < SettingsEntry(0)) return std::nullopt;
      const auto offset = entry - SettingsEntry(0);
      if (offset % kEntrySize || offset / kEntrySize >= settings_rows.size()) return std::nullopt;
      return offset / kEntrySize;
    }

    void Show(uint8_t *menu, std::span<const Slot> slots, uint32_t focus, uint32_t scroll)
    {
      std::memset(menu + kRows, 0, kMaxRows * kSlotSize);
      std::memcpy(menu + kRows, slots.data(), slots.size_bytes());
      const auto visible = std::min(ReadWord(menu + kVisibleCount), kMaxRows);
      for (size_t index = slots.size(); index < visible; ++index)
      {
        auto *slot = menu + kRows + index * kSlotSize;
        WriteWord(slot, Entry(Action::Blank));
        WriteWord(slot + 8, 2);
      }
      menu[kIndexed] = 1;
      WriteWord(menu + kRowCount, uint32_t(slots.size()));
      WriteWord(menu + kFocus, focus);
      WriteWord(menu + kScroll, scroll);
    }

    Slot MakeSlot(uint32_t entry, bool enabled = true)
    {
      Slot result{};
      WriteWord(result.data(), entry);
      WriteWord(result.data() + 8, enabled ? 0u : 2u);
      return result;
    }

    uint8_t *Menu(uint32_t address)
    {
      return rex::Runtime::instance()->memory()->TranslateVirtual<uint8_t *>(address);
    }

    void ShowSettings(uint8_t *menu, const Root &root, bool keep_focus = false)
    {
      settings_rows = settings_pages.Rows();
      if (!settings_pages.Active())
      {
        settings_owner = 0;
        Show(menu, root.Rows(), kSettingsIndex, 0);
        return;
      }
      if (settings_rows.size() > kMaxRows) settings_rows.resize(kMaxRows);
      std::array<Slot, kMaxRows> slots{};
      size_t first = 0;
      while (first + 1 < settings_rows.size() && !settings_rows[first].enabled) ++first;
      for (size_t index = 0; index < settings_rows.size(); ++index)
        slots[index] = MakeSlot(SettingsEntry(index), settings_rows[index].enabled);
      const auto last = uint32_t(settings_rows.size() - 1);
      uint32_t focus = keep_focus ? std::min(ReadWord(menu + kFocus), last) : uint32_t(first);
      if (!settings_rows[focus].enabled) focus = uint32_t(first);
      const auto visible = ReadWord(menu + kVisibleCount);
      const auto max_scroll = last + 1 > visible ? last + 1 - visible : 0;
      const auto scroll = keep_focus ? std::min(ReadWord(menu + kScroll), max_scroll) : std::min(focus, max_scroll);
      Show(menu, std::span(slots).first(settings_rows.size()), focus, scroll);
    }
  }

  void AttachMainMenu(rex::ui::Window *value)
  {
    std::lock_guard lock(menu_mutex);
    if (window == value) return;
    window = value;
    ++window_generation;
    AttachMenuPointer(value);
    if (value) settings::input::Attach(value);
    else settings::input::Detach();
  }

  void ShutdownMainMenu()
  {
    AttachMainMenu(nullptr);
    std::lock_guard lock(menu_mutex);
    main_root = {};
    pause_root = {};
    settings_owner = 0;
    settings::compare::Shutdown();
    settings_pages = {};
    settings_rows = std::vector<settings::MenuRow>{};
    confirming_exit = false;
    // Guest slots can still reference these records while the title is
    // stopping. The runtime tears down their heap with guest memory.
    entries = 0;
  }

  namespace
  {
  void BuildRoot(uint32_t address)
  {
    if (!window || !address)
      return;

    auto *memory = rex::Runtime::instance()->memory();
    auto *menu = memory->TranslateVirtual<uint8_t *>(address);
    const bool campaign_pause = ReadWord(menu + kMenuUid) == kCampaignPauseUid;
    const auto visible = ReadWord(menu + kVisibleCount);
    if (visible != kMainRows.size() + campaign_pause || ReadWord(menu + kRowCount))
      return;

    std::array<uint32_t, kMainRows.size()> original{}, ids{};
    for (size_t index = 0; index < original.size(); ++index)
    {
      original[index] = ReadWord(menu + kRows + (index + 1) * kSlotSize);
      if (!original[index]) return;
      ids[index] = ReadWord(memory->TranslateVirtual<const uint8_t *>(original[index]));
    }
    if (ids != (campaign_pause ? kCampaignPauseRows : kMainRows)) return;
    if (campaign_pause)
    {
      const auto padding = ReadWord(menu + kRows + visible * kSlotSize);
      if (!padding || ReadWord(memory->TranslateVirtual<const uint8_t *>(padding)) != kEmptyRowUid) return;
    }
    auto *root = campaign_pause ? &pause_root : &main_root;

    if (!entries)
    {
      entries = memory->SystemHeapAlloc((uint32_t(Action::Count) + kMaxRows) * kEntrySize);
      if (!entries) return;
      const auto *options = memory->TranslateVirtual<const uint8_t *>(original[kOptionsIndex]);
      for (uint32_t index = 0; index < uint32_t(Action::Count) + kMaxRows; ++index)
      {
        auto *record = memory->TranslateVirtual<uint8_t *>(entries + index * kEntrySize);
        std::memcpy(record, options, kEntrySize);
        WriteWord(record, 0x7FFE6700u + index);
        WriteWord(record + 4, 0);
        WriteWord(record + 24, UINT32_MAX);
        WriteWord(record + 28, UINT32_MAX);
      }
    }

    if (settings_owner && (settings_owner == root->address || settings_owner == address))
    {
      settings::input::Cancel();
      settings_pages = {};
      settings_rows.clear();
      settings_owner = 0;
    }
    const bool main = root == &main_root;
    if (main) confirming_exit = false;
    root->address = address;
    root->count = original.size() + 1;
    for (size_t index = 0; index < original.size(); ++index)
      std::memcpy(root->slots[index + (index >= kSettingsIndex)].data(),
                  menu + kRows + (index + 1) * kSlotSize, kSlotSize);
    const bool available = settings::Available();
    root->slots[kSettingsIndex] = MakeSlot(Entry(available ? Action::Settings : Action::SettingsUnavailable), available);
    if (main) root->slots[root->count++] = MakeSlot(Entry(Action::Exit));
    else WriteWord(menu + kVisibleCount, uint32_t(kCampaignPauseRows.size()));
    Show(menu, root->Rows(), 0, 0);
  }

  std::string_view Label(uint32_t entry)
  {
    if (!entries)
      return {};
    if (entry == Entry(Action::Exit) || entry == Entry(Action::Confirm))
      return "EXIT GAME";
    if (entry == Entry(Action::Cancel))
      return "CANCEL";
    if (entry == Entry(Action::Blank))
      return " ";
    if (entry == Entry(Action::Settings))
      return "PC SETTINGS";
    if (entry == Entry(Action::SettingsUnavailable))
      return "PC SETTINGS (UNAVAILABLE)";
    if (const auto index = SettingsIndex(entry))
      return settings_rows[*index].label;
    return {};
  }

  void RestoreExitRoot(uint8_t *menu)
  {
    confirming_exit = false;
    Show(menu, main_root.Rows(), uint32_t(main_root.count - 1), uint32_t(main_root.count - kMainRows.size()));
  }
  }

  void BuildMainMenu(uint32_t address)
  {
    std::lock_guard lock(menu_mutex);
    BuildRoot(address);
  }

  std::string MainMenuLabel(uint32_t entry)
  {
    std::lock_guard lock(menu_mutex);
    return std::string(Label(entry));
  }

  bool SelectMainMenuRow(uint32_t address, uint32_t entry)
  {
    std::unique_lock lock(menu_mutex);
    const auto *root = FindRoot(address);
    if (!entries || !root || entry == Entry(Action::Blank) || Label(entry).empty())
      return false;

    auto *menu = Menu(address);
    if (const auto index = SettingsIndex(entry))
    {
      if (settings_owner != address) return false;
      const auto &row = settings_rows[*index];
      const bool keep_focus = row.command == settings::Command::Value || row.command == settings::Command::Compare ||
                              row.command == settings::Command::Apply;
      settings_pages.Select(row);
      ShowSettings(menu, *root, keep_focus);
    }
    else if (entry == Entry(Action::Settings))
    {
      if (settings_pages.Open(root == &pause_root))
      {
        settings_owner = address;
        ShowSettings(menu, *root);
      }
    }
    else if (root != &main_root || entry == Entry(Action::SettingsUnavailable)) return true;
    else if (entry == Entry(Action::Exit))
    {
      confirming_exit = true;
      const std::array confirmation = {MakeSlot(Entry(Action::Cancel)), MakeSlot(Entry(Action::Confirm))};
      Show(menu, confirmation, 0, 0);
    }
    else if (entry == Entry(Action::Cancel))
    {
      RestoreExitRoot(menu);
    }
    else if (entry == Entry(Action::Confirm) && confirming_exit && window)
    {
      auto &context = window->app_context();
      const auto generation = window_generation;
      lock.unlock();
      context.CallInUIThreadDeferred([generation] {
        rex::ui::Window *current;
        {
          std::lock_guard guard(menu_mutex);
          current = generation == window_generation ? window : nullptr;
        }
        if (current) current->RequestClose();
      });
    }
    return true;
  }

  bool BackMainMenu(uint32_t address)
  {
    std::lock_guard lock(menu_mutex);
    const auto *root = FindRoot(address);
    if (!root || !entries) return false;
    auto *menu = Menu(address);
    if (root == &main_root && confirming_exit)
    {
      RestoreExitRoot(menu);
    }
    else if (settings_owner == address && settings_pages.Active())
    {
      settings_pages.Back();
      ShowSettings(menu, *root);
    }
    else return false;
    return true;
  }

  void AdjustMainMenuRow(uint32_t address)
  {
    std::lock_guard lock(menu_mutex);
    if (!window || !address) return;
    auto *menu = Menu(address);
    if (ReadWord(menu + kMenuUid) == kCampaignPauseUid && !menu[kIndexed])
    {
      const auto focus = ReadWord(menu + kFocus);
      BuildRoot(address);
      if (menu[kIndexed] && focus > 0 && focus <= kCampaignPauseRows.size())
      {
        const auto index = focus - 1 + (focus > kSettingsIndex);
        WriteWord(menu + kFocus, index);
        WriteWord(menu + kScroll, index >= kCampaignPauseRows.size() ? 1 : 0);
      }
    }
    if (address != settings_owner || !settings_pages.Active()) return;
    const auto *root = FindRoot(address);
    if (!root) return;
    if (settings_pages.UpdateCapture()) { ShowSettings(menu, *root); return; }
    if (settings_pages.UpdateComparison()) { ShowSettings(menu, *root, true); return; }
    const auto flags = ReadWord(menu + kButtons);
    const auto focus = ReadWord(menu + kFocus);
    if (!(flags & 12) || focus >= settings_rows.size()) return;
    if (settings_pages.Adjust(settings_rows[focus], flags & 8 ? 1 : -1)) ShowSettings(menu, *root, true);
  }

  bool IsPauseObjectives(uint32_t address, uint32_t slot)
  {
    if (!address || slot != kCampaignPauseRows.size() + 1) return false;
    std::lock_guard lock(menu_mutex);
    return address == pause_root.address && Menu(address)[kIndexed];
  }
}
