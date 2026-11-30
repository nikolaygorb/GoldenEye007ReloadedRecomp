#pragma once

namespace ge::engine
{
// Before the GPU starts (the native plugin loaded): GoldenEye's defaults for the
// SDK's scene consumer, where nothing set them.
void ConfigureRenderer();
void Initialize();
void Shutdown();
} // namespace ge::engine
