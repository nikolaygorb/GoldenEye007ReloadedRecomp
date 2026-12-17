// sub_82678400 is the XDK poll behind BlockUntilRingSpace: it returns nonzero to keep
// waiting for the GPU to free command-ring space and zero once the wait is over. The
// original poll is a few nops, so the render thread spins flat out while the emulated
// GPU is behind. Only the pause between polls changes; the result is untouched.
#include <rex/system/gpu_ring_wait.h>

#include "../game_cvars.h"

// The SDK's hook (rex/system/gpu_ring_wait.h): the original poll, then the pause.
REX_GPU_RING_WAIT_HOOK(sub_82678400, REXCVAR_GET(gpu_wait_mode))
