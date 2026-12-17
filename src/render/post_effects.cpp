#include <rex/cvar.h>
#include <rex/ppc/context.h>

REXCVAR_DEFINE_BOOL(ge_disable_motion_blur, false, "Graphics", "Disable GoldenEye camera motion blur");
REXCVAR_DEFINE_BOOL(ge_disable_depth_of_field, false, "Graphics", "Disable GoldenEye depth of field");

bool GeDisableMotionBlur() { return REXCVAR_QUERY(bool, ge_disable_motion_blur); }

bool GeDisableDepthOfField() { return REXCVAR_QUERY(bool, ge_disable_depth_of_field); }

void GeDepthOfFieldViewMask(PPCRegister &result, PPCRegister &previous_mask, PPCRegister &view_bit)
{
  if (GeDisableDepthOfField())
    result.u64 = previous_mask.u32 & ~view_bit.u32;
}
