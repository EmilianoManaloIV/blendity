// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

namespace bl::ac123 {

struct BudgetCost {
  uint64_t shapes = 0;
  uint64_t simulation = 0;  // Relative work units, independent of platform timings.
};

struct OwnerBudget {
  uint64_t owner = 0;
  BudgetCost requested, reserved, allocated;
};

struct SceneBudget {
  bool valid = false, fits = false;
  BudgetCost requested, reserved, overage;
  std::vector<OwnerBudget> owners;
};

// Pass the complete proposed scene, one compound per owner. Locks always count,
// even above the caps. Allocations are advisory. Only fits admits the proposal.
SceneBudget allocate_scene_budget(const std::vector<Compound> &scene, BudgetCost limits);
}  // namespace bl::ac123
