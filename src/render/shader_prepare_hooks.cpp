#include "generated/default/goldeneye007reloadedrecomp_pch.h"

#include <rex/graphics/title_shader.h>

REX_EXTERN(__imp__sub_8266D658);
REX_EXTERN(__imp__sub_8266CDB8);
REX_EXTERN(__imp__sub_824AA988);
REX_EXTERN(__imp__sub_820DFB90);
REX_EXTERN(sub_8212AA98);

namespace {

// Which variant of a material's shader is drawn with depends on flags of the pass (0x8283FB78 at
// the draw: fog, shadows, lights) and of the draw.
struct VariantFlags {
  uint16_t pass;
  uint16_t draw;
};

// Those of 87 % of the variants drawn in seven levels. All combinations seen there would be twice as
// many shaders to compile, everything a shader may have over a hundred of each.
constexpr VariantFlags kUsualFlags[] = {
    {0x000, 0x00}, {0x000, 0x02}, {0x000, 0x03}, {0x000, 0x04}, {0x000, 0x06}, {0x000, 0x07},
    {0x000, 0x0E}, {0x000, 0x11}, {0x004, 0x0E}, {0x020, 0x0E}, {0x020, 0x10}, {0x024, 0x0E},
    {0x040, 0x06}, {0x044, 0x10}, {0x060, 0x10}, {0x064, 0x10}, {0x200, 0x0C}, {0x200, 0x0D},
    {0x204, 0x0D}, {0x220, 0x0D}, {0x220, 0x0F}, {0x224, 0x0D}, {0x225, 0x0D}, {0x240, 0x0F},
    {0x244, 0x0F}, {0x245, 0x0F}, {0x260, 0x0F}, {0x264, 0x0F}, {0x265, 0x0F},
};

// As sub_824C9918 finds it at a draw; 0 if the shader has no such variant.
uint32_t FindPixelShader(const uint8_t* base, uint32_t variants, VariantFlags flags) {
  constexpr uint32_t kPixelShaders = 24, kGroups = 56, kDrawFlags = 108, kGroupOfDrawFlags = 112;
  constexpr uint32_t kGroupSize = 12, kGroupCount = 2, kGroupList = 8;
  if (!(REX_LOAD_U32(variants + kDrawFlags) >> flags.draw & 1)) {
    return 0;
  }
  const uint32_t group = REX_LOAD_U32(variants + kGroups) +
                         REX_LOAD_U16(variants + kGroupOfDrawFlags + flags.draw * 2) * kGroupSize;
  // The pass flags the group tells apart; of those above 0xFFF the others don't matter.
  const uint32_t known = REX_LOAD_U16(group);
  const uint32_t pass = flags.pass & (known | 0xFFF);
  if (pass & ~known) {
    return 0;
  }
  uint32_t index = 0, bit = 0;
  for (uint32_t left = known; left; left &= left - 1) {
    index |= uint32_t((pass & left & (0 - left)) != 0) << bit++;
  }
  if (index >= REX_LOAD_U16(group + kGroupCount)) {
    return 0;
  }
  const uint32_t number = REX_LOAD_U16(REX_LOAD_U32(group + kGroupList) + index * 2);
  return REX_LOAD_U32(REX_LOAD_U32(variants + kPixelShaders) + number * 4);
}

}  // namespace

REX_HOOK_RAW(sub_8266D658) {
  rex::graphics::title::OnShaderInitialized(false, ctx.r3.u32, ctx.r4.u32);
  __imp__sub_8266D658(ctx, base);
}

// The pixel shaders of the whole game are created at its start; its materials tell below which
// ones a level draws with.
REX_HOOK_RAW(sub_8266CDB8) {
  rex::graphics::title::OnShaderInitialized(true, ctx.r3.u32, ctx.r4.u32, false);
  __imp__sub_8266CDB8(ctx, base);
}

// The end of a material's loading.
REX_HOOK_RAW(sub_824AA988) {
  constexpr uint32_t kMaterialType = 40, kTypeShader = 28, kShaderVariants = 100;
  constexpr uint32_t kObject = 8, kMicrocode = 12;  // Of a pixel shader.
  const uint32_t type = REX_LOAD_U32(ctx.r3.u32 + kMaterialType);
  const uint32_t shader = type ? REX_LOAD_U32(type + kTypeShader) : 0;
  if (const uint32_t variants = shader ? REX_LOAD_U32(shader + kShaderVariants) : 0) {
    for (const VariantFlags flags : kUsualFlags) {
      if (const uint32_t pixel_shader = FindPixelShader(base, variants, flags)) {
        rex::graphics::title::OnShaderInitialized(true, REX_LOAD_U32(pixel_shader + kObject),
                                                  REX_LOAD_U32(pixel_shader + kMicrocode));
      }
    }
  }
  __imp__sub_824AA988(ctx, base);
}

// XGameflowMode_Load's update(mode): goes to the next mode once loaded, then updates the loading
// screen. Only the latter until the shaders of the level are compiled.
REX_HOOK_RAW(sub_820DFB90) {
  constexpr uint32_t kState = 8, kLoadedLevel = 4, kLoadedMenu = 5;
  constexpr uint32_t kLoadingScreen = 0x8282EFC8;
  const uint32_t state = REX_LOAD_U32(ctx.r3.u32 + kState);
  if ((state == kLoadedLevel || state == kLoadedMenu) &&
      rex::graphics::title::HoldLoadingForShaders()) {
    ctx.r3.u64 = kLoadingScreen;
    sub_8212AA98(ctx, base);
    return;
  }
  __imp__sub_820DFB90(ctx, base);
}
