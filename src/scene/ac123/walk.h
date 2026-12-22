// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "sweep.h"

namespace bl::ac123 {

// Each link certifies continuous support in both directions (treads for a step).
// Derive these from the floor, never from proximity across holes or storeys.
struct WalkLink {
  uint32_t from, to;
  bool step = false;
};

struct WalkGraph {
  std::vector<Vec3> feet;  // Supported world positions in metres, Y up.
  std::vector<WalkLink> links;
  bool complete = false;  // All possible connections represented.
};

struct WalkResult {
  SweepState state = SweepState::Unknown;
  std::vector<Vec3> path;  // Includes the vertical leg of each step.
  SweepResult sweep;      // Full path or failed endpoint when available.
  std::vector<uint32_t> reachable;  // Confirmed from start, including caution.
};

// Exclude traversed supports from obstacles as in sweep_route. Up to 4096
// samples and 16384 links per query. Larger or malformed graphs yield Unknown.
WalkResult walk_route(const std::vector<Part> &obstacles, const WalkGraph &graph,
                      uint32_t start, uint32_t goal, const SweepProfile &profile = {});
}  // namespace bl::ac123
