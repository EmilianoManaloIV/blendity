// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../scene/ac123/input.h"
#include "../../../scene/ac123/metrics.h"

namespace bl::artist126::physics {
// Fit complete rectangular shells in owner-local metres. Part IDs are temporary.
// Unsupported geometry is left to the existing fit producers.
ac123::FitResult fit_angled(const ac123::FitInput &input, const ac123::Cancellation &cancel = {});

// For ac123::fit after snapshot validation and analysis of this same input.
// Its normal reconciliation, distance bounds and route checks still apply.
ac123::FitResult fit_angled_validated(const ac123::FitInput &input, const ac123::InputAnalysis &analysis,
                                     const ac123::Cancellation &cancel);
// For the final, validated compound after simplification and refit. Unsupported
// means the caller must use its general distance check.
ac123::FitDistanceBounds angled_distance_bounds(const ac123::FitInput &input,
                                                const ac123::InputAnalysis &analysis,
                                                const std::vector<ac123::Part> &parts,
                                                const ac123::Cancellation &cancel);
}  // namespace bl::artist126::physics
