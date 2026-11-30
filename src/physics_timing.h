#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

namespace ge::physics
{
  struct StepPlan
  {
    uint32_t count;
    float step;
  };

  // The engine clock already caps elapsed time at 0.2 s. Divide a frame into
  // bounded solver steps whose sum covers that frame, including above 60 Hz.
  inline StepPlan PlanSteps(float elapsed, float maximum_step)
  {
    if (!std::isfinite(elapsed) || elapsed <= 0.0f || elapsed > 0.2f ||
        !std::isfinite(maximum_step) || maximum_step <= 0.0f)
      return {0, maximum_step};

    const double needed = std::ceil(double(elapsed) / double(maximum_step));
    if (needed > double(std::numeric_limits<uint32_t>::max()))
      return {0, maximum_step};
    const auto count = static_cast<uint32_t>(needed);
    return {count, elapsed / float(count)};
  }
}
