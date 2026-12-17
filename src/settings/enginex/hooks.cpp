#include "guest_menu.h"
#include "main_menu.h"
#include "menu_pointer.h"

#include <limits>

#include <rex/hook.h>
#include <rex/runtime.h>
#include <rex/string/utf8.h>

REX_EXTERN(__imp__sub_82175DC0);
REX_EXTERN(__imp__sub_8260C350);
REX_EXTERN(sub_825F2320);
REX_EXTERN(sub_825F2B88);

REX_HOOK_RAW(sub_8260C350)
{
  const auto renderer = ctx.r3.u32;
  __imp__sub_8260C350(ctx, base);
  ge::enginex::CaptureMenuProjection(base, renderer);
}

void GeMenuPointer(PPCRegister &menu_address)
{
  using namespace ge::enginex;
  auto *base = rex::Runtime::instance()->virtual_membase();
  auto *menu = rex::memory::GuestPtr(base, menu_address.u32);
  if (ReadWord(menu + kMenuUid) == kInfoDialogUid) return;
  auto pressed = ReadWord(menu + kPressed);
  auto buttons = ReadWord(menu + kButtons);
  UpdateMenuPointer(base, menu_address.u32, pressed, buttons);
  WriteWord(menu + kPressed, pressed);
  WriteWord(menu + kButtons, buttons);
}

void GeMenuDialogPointer(PPCRegister &menu, PPCRegister &pressed)
{
  auto *base = rex::Runtime::instance()->virtual_membase();
  uint32_t unused_buttons = 0;
  ge::enginex::UpdateMenuPointer(base, menu.u32, pressed.u32, unused_buttons);
}

void GePcMenuBuildMain(PPCRegister &r30)
{
  ge::enginex::BuildMainMenu(r30.u32);
}

bool GePcMenuSelect(PPCRegister &r31, PPCRegister &r28, PPCRegister &r30)
{
  if (!ge::enginex::SelectMainMenuRow(r31.u32, r28.u32))
    return false;
  r30.u64 = 0;
  return true;
}

void GePcMenuAdjust(PPCRegister &r31) { ge::enginex::AdjustMainMenuRow(r31.u32); }

bool GePcMenuKeepPauseObjectives(PPCRegister &menu, PPCRegister &slot)
{
  return ge::enginex::IsPauseObjectives(menu.u32, slot.u32);
}

bool GePcMenuBack(PPCRegister &r31) { return ge::enginex::BackMainMenu(r31.u32); }

REX_HOOK_RAW(sub_82175DC0)
{
  using ge::enginex::ReadWord;
  using ge::enginex::kTextString;
  using ge::enginex::WriteWord;
  const auto text = ge::enginex::MainMenuLabel(ctx.r5.u32);
  if (text.empty() || !ctx.r4.u32)
  {
    __imp__sub_82175DC0(ctx, base);
    return;
  }

  const auto node = ReadWord(rex::memory::GuestPtr(base, ctx.r4.u32) + 20);
  if (!node)
    return;

  auto *label = rex::memory::GuestPtr(base, node);
  constexpr uint32_t kTextId = 820;
  constexpr uint32_t kAlternateTextId = 824;
  const auto string = ReadWord(label + kTextString);
  auto wide = rex::string::to_utf16(text);
  // The guest string stores length and capacity (including the terminator)
  // as 16-bit UTF-16 code unit counts.
  constexpr size_t kMaxLength = std::numeric_limits<uint16_t>::max() - 1;
  if (wide.size() > kMaxLength)
  {
    wide.resize(kMaxLength);
    if (wide.back() >= 0xD800 && wide.back() <= 0xDBFF) wide.pop_back();
  }
  for (auto &unit : wide)
    unit = std::byteswap(uint16_t(unit));
  const auto *existing = string ? rex::memory::GuestPtr(base, string) : nullptr;
  const auto existing_size = existing ? (size_t(existing[-4]) << 8) | existing[-3] : 0;
  if (!existing || ReadWord(label + kTextId) != UINT32_MAX || existing_size != wide.size() ||
      std::memcmp(existing, wide.data(), wide.size() * sizeof(char16_t)))
  {
    rex::CallFrame frame(ctx);
    frame.ctx.r1.u32 -= 0x70;
    constexpr uint32_t kHeaderSize = 8;
    const auto length = uint32_t(wide.size());
    const auto capacity = length + 1;
    const auto bytes = capacity * uint32_t(sizeof(char16_t));
    // Allocate before releasing the old text. EngineX's string resize
    // routine writes the header even when its allocator returns zero.
    const auto storage = rex::ppc::ImportFunction<uint32_t(uint32_t)>{sub_825F2320}(
      frame, base, kHeaderSize + bytes);
    if (!storage) return;
    auto *header = rex::memory::GuestPtr(base, storage);
    WriteWord(header, 1); // Reference count held by the label.
    WriteWord(header + 4, (length << 16) | capacity);
    std::memcpy(header + kHeaderSize, wide.c_str(), bytes);
    rex::ppc::ImportFunction<void(uint32_t)>{sub_825F2B88}(frame, base, node + kTextString);
    WriteWord(label + kTextString, storage + kHeaderSize);
  }
  WriteWord(label + kTextId, UINT32_MAX);
  WriteWord(label + kAlternateTextId, UINT32_MAX);
  label[881] = 0;
}
