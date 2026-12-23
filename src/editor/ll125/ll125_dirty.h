// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

namespace bl::ll125 {

// All rooms sharing possible bounce paths use the same nonzero revision.
inline bool lighting_current(uint64_t baked, uint64_t current) {
  return baked && baked == current;
}

// One per scene and target. Negative deadline means consumed or cancelled.
struct RebakeTimer {
  uint64_t revision = 0;
  double deadline = 0;

  bool poll(uint64_t current, double now);
  void cancel(uint64_t current) {
    revision = current;
    deadline = -1;
  }
};

}  // namespace bl::ll125
