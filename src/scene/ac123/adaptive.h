// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "api.h"

namespace bl::ac123 {
// Candidate stage after input and closed-shell validation. IDs are provisional.
// Recheck constraints, protected space and sampled error before installation.
// resolution is the maximum sampled cell edge in local metres.
FitResult adaptive_fit(const FitInput &input, const Cancellation &cancel = {}, float resolution = 0.125f);
}  // namespace bl::ac123
