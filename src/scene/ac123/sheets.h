// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "api.h"

namespace bl::ac123 {

// Positive follows evaluated local winding. Thickness is the full depth in metres.
// Supply a fresh snapshot of open, convex planar faces and advance the request on settings changes.
enum class SheetSide { Positive, Negative, Centered };
FitResult fit_sheets(const FitInput &input, float thickness, SheetSide side,
                     const Cancellation &cancel = {});
}  // namespace bl::ac123
