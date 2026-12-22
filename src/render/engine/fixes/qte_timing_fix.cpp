#include <rex/cvar.h>
#include <rex/ppc/context.h>

#include <cmath>

REXCVAR_DEFINE_BOOL(ge_qte_timing_fix, true, "Gameplay",
                    "Keep button-mash QTEs winnable above 30 FPS")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Action-scene QTE update sub_82285EC8 (the "button Bash %f" log), bash branch:
//   +220 time left        -= dt
//   +208 bar (100 = lost)  = max(bar - 300 * dt, 0)  on a frame with a counted press
//                          = min(bar + regen(+216) * 60 * dt, 100)
//   +212 shown bar        += (bar - shown) * 0.2     per frame
// The press is counted once per press, yet worth 300 * dt: 10 at 30 FPS,
// 1.25 at 240 FPS, while regen is per second. The bar can no longer reach 5.
namespace
{
  constexpr double kReferenceDt = 1.0 / 30.0;

  bool ValidDt(double dt)
  {
    return std::isfinite(dt) && dt >= 0.0 && dt <= 0.2;
  }
}

// 822862D8 fnmsubs f10,f0,f12,f11: f0 = game dt, f12 = 300. A press is worth
// at least one 30 FPS frame; at or below 30 FPS the original value is kept.
void GeQteBashPress(PPCRegister &f0)
{
  if (!REXCVAR_GET(ge_qte_timing_fix) || !ValidDt(f0.f64))
    return;
  if (f0.f64 < kReferenceDt)
    f0.f64 = kReferenceDt;
}

// 82286330 fmadds f0,f4,f0,f9: f0 = 0.2 per frame, f12 = game dt.
// Same smoothing per second as at 30 FPS.
void GeQteBashSmoothing(PPCRegister &f0, PPCRegister &f12)
{
  if (!REXCVAR_GET(ge_qte_timing_fix) || !ValidDt(f12.f64))
    return;
  const double keep = 1.0 - f0.f64;
  if (!(keep > 0.0 && keep < 1.0))
    return;
  f0.f64 = float(1.0 - std::pow(keep, f12.f64 / kReferenceDt));
}
