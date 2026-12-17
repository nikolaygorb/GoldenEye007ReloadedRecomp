// game_cvars.h - Game-specific CVAR declarations
#pragma once

#include <string>

#include <rex/cvar.h>

REXCVAR_DECLARE(std::string, graphics_backend);
REXCVAR_DECLARE(bool, disable_lens_flares);
REXCVAR_DECLARE(bool, anisotropic_filtering_16x);
REXCVAR_DECLARE(bool, skip_intro_movies);
REXCVAR_DECLARE(double, ge_fov_scale);
REXCVAR_DECLARE(bool, ge_disable_ads_aim_assist);
REXCVAR_DECLARE(bool, ge_tp_enable);
REXCVAR_DECLARE(bool, ge_tp_auto_fp_aim);
REXCVAR_DECLARE(double, ge_tp_offset_x);
REXCVAR_DECLARE(double, ge_tp_offset_y);
REXCVAR_DECLARE(double, ge_tp_offset_z);
REXCVAR_DECLARE(int32_t, gpu_wait_mode);
REXCVAR_DECLARE(bool, dev_debug_runtime);
REXCVAR_DECLARE(bool, ge_mouse_free_look);
REXCVAR_DECLARE(bool, ge_mouse_zoom_scaling);
REXCVAR_DECLARE(double, ge_mouse_zoom_sensitivity);

namespace ge
{
int TargetFrameRate();
void InitializeFrameRate();
}
