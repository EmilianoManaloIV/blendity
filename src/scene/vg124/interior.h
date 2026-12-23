// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "sources.h"

namespace bl::vg124 {

struct InteriorFit {
  std::vector<AABB> boxes; // Owner-local, disjoint interiors. No physical shapes.
  bool review = false;
  double omitted_m3 = 0; // Upper bound against authored air minus uncut Adds and Keep walls (local m³).
  std::string diagnostic;
};

InteriorFit fit_interior(const std::vector<AABB> &air, const std::vector<AABB> &solids,
                         const std::atomic<bool> *cancel = nullptr);
InteriorFit fit_room(const std::vector<SourcePiece> &pieces, Id source,
                     const std::atomic<bool> *cancel = nullptr);

}  // namespace bl::vg124
