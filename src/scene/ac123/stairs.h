// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "api.h"

namespace bl::ac123 {
// Detached candidate for 0958. Include conversion in the request/cache key.
// Closed, separate local box and wedge shells, Y up. No route clearance claim.
FitResult fit_stairs(const FitInput &input, const Cancellation &cancel = {}, bool convert_to_ramp = false);
}  // namespace bl::ac123
