// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

namespace bl::ac123 {
struct VoidMap {
  bool complete = false;
  std::vector<Part> openings, exclusions;
};

// One complete wall per call. Unpadded boxes share local X across, Y up, Z through.
// Inputs must be valid Parts. Opening IDs are temporary and local to this map.
VoidMap detect_openings(const std::vector<Part> &solids, const std::vector<Part> &exclusions = {});

// Check each proposed replacement, including after padding and manual edits.
// A conservative rejection for curved shapes or hulls may require a finer check.
bool preserves_openings(const VoidMap &map, const Part &candidate);
}  // namespace bl::ac123
