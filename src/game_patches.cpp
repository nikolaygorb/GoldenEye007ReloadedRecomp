// Ported xenia-canary game patches for GE007R retail (415608AF):
// https://github.com/xenia-canary/game-patches/blob/main/patches/415608AF%20-%20GoldenEye%20007%20Reloaded.patch.toml
//
// The patches change instructions, which can't be written into guest memory: the code is
// already recompiled, so changed bytes are never executed. Each one is a [[midasm_hook]]
// in patches.toml instead: when its cvar is on, the hook either jumps where the patched
// branch would go, or runs after the original instruction and overwrites its result.
#include <cstdint>

#include <rex/ppc/context.h>

#include "game_settings.h"

namespace
{
  // Max anisotropy level forced at both sampler setup sites (0x10 = 16x).
  constexpr int64_t kMaxAnisotropy = 16;
  // XGameflowMode_Boot's callback for its logo movies (Activision, Eurocom, MGM).
  constexpr uint32_t kBootMoviesDoneCallback = 0x820DB748;
} // namespace

// 8248CB40: beq cr6,0x8248d8f8 -> b 0x8248d8f8 (skips the lens flare draw)
bool DisableLensFlaresHook()
{
  return GetGameSettings().disable_lens_flares.Get();
}

// 8240EF40: li r9,4 -> li r9,0x10
void AnisotropicFilteringR9Hook(PPCRegister &r9)
{
  if (GetGameSettings().anisotropic_filtering_16x.Get())
  {
    r9.s64 = kMaxAnisotropy;
  }
}

// 826139F4: lbz r5,27(r28) -> li r5,0x10
void AnisotropicFilteringR5Hook(PPCRegister &r5)
{
  if (GetGameSettings().anisotropic_filtering_16x.Get())
  {
    r5.s64 = kMaxAnisotropy;
  }
}

bool SkipIntroMoviesHook(PPCRegister &r27)
{
  return GetGameSettings().skip_intro_movies.Get() && r27.u32 == kBootMoviesDoneCallback;
}
