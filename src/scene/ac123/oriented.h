// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "model.h"

namespace bl::ac123 {
// Owner-local points in metres. Padding is applied here. Leaves out unchanged
// on failure.
bool fit_oriented(const std::vector<Vec3> &points, Shape shape, float padding,
                  uint64_t id, Part &out);
} // namespace bl::ac123
