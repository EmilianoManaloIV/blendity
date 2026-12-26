// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../scene/ac123/metrics.h"

namespace bl::artist126::physics {

enum class StairChoice { Automatic, Ramp, IndividualSteps, Hybrid, Mesh };
bool valid_stair_choice(int choice);

// Uses the existing stair parser after triangulation while retaining the caller's token.
ac123::FitResult stair_candidate(const ac123::FitInput &source, bool ramp, int limit,
                               const ac123::Cancellation &cancel);

// A separately indexed, closed box may touch another box without overlapping it.
bool disjoint_stair_shells(const ac123::FitInput &surface, const std::vector<ac123::Part> &exact,
                          const ac123::Cancellation &cancel);

ac123::FitDistanceBounds stair_distance_bounds(const ac123::FitInput &in,
                                               const std::vector<ac123::Part> &exact,
                                               const std::vector<ac123::Part> &candidate,
                                               const ac123::Cancellation &cancel);

}  // namespace bl::artist126::physics
