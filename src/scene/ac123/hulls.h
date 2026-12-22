// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "model.h"

namespace bl::ac123 {
// Indexed closed triangle boundary in owner metres. Points reserve empty space.
// Output has identity part frames, no padding. Failure clears all pieces.
bool decompose_hulls(const Hull &solid, const std::vector<Vec3> &cavity_points,
                     int max_parts, std::vector<Hull> &pieces);
}  // namespace bl::ac123
