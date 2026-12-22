// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

namespace bl::ac123 {
struct MergeResult {
  bool ok;
  std::vector<Part> parts;
  std::string reason;
};

// Detached, padded proposals. Retain the owner's allocation high-water mark separately.
// Preserves occupancy exactly. The caller still checks the original fit against protected space.
MergeResult simplify_parts(const std::vector<Part> &parts, int limit);
}  // namespace bl::ac123
