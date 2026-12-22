// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "api.h"

#include <map>

namespace bl::ac123 {
using PartFaces = std::map<uint64_t, std::vector<uint64_t>>;

struct RefitResult {
  Status status = Status::Unresolved;
  Compound compound;
  PartFaces faces;
  Diagnostic diagnostic;
};

// Each part needs a nonempty set of persistent face IDs. Generated IDs are
// temporary keys only. Supply a validated snapshot and candidates fitted to
// selected, non-excluded faces. Recheck clearance before applying the result.
RefitResult refit(const FitInput &input, const PartFaces &previous,
                  const Compound &generated, const PartFaces &current);
}  // namespace bl::ac123
