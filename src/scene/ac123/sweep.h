// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "model.h"
#include <limits>

namespace bl::ac123 {
enum class SweepState { Unknown, Clear, Caution, Blocked };
struct SweepProfile {
  float radius = .3f, height = 1.8f, margin = .02f, max_step = .2f, max_drop = .2f, max_slope = 30.f;
};
struct SweepResult {
  SweepState state = SweepState::Unknown;
  // Metres. Infinity means no solid / no overhead restriction.
  double clearance = std::numeric_limits<double>::infinity(), reserved = clearance, ceiling = clearance;
  double step = 0, drop = 0, slope = 0; // maxima, slope in degrees
  uint64_t blocker = 0;                 // zero for movement policy
  Vec3 snag;                            // capsule bottom at first reserve crossing on a blocked segment
  bool penetration = false;
  std::vector<uint64_t> triggers;
};

// Supply world parts with query-unique IDs, excluding walking supports. Feet contain
// explicit vertical lifts/drops and inclined runs. No ground or controller inference.
SweepResult sweep_route(const std::vector<Part> &obstacles, const std::vector<Vec3> &feet,
                        const SweepProfile &profile = {});
} // namespace bl::ac123
