// SPDX-License-Identifier: GPL-2.0-or-later
#include "budget.h"

#include <algorithm>

namespace bl::ac123 {
namespace {
// Simple proxy for narrow-phase work. Hull complexity varies within one slot.
// Moving parts also incur updates. Trigger pairs still need overlap tests.
uint64_t simulation_units(const Part &part) {
  switch (part.shape) {
    case Shape::Sphere: return 1;
    case Shape::Box: return 2;
    case Shape::Capsule: return 3;
    case Shape::Hull: return 4 + part.hull.vertices.size() + part.hull.triangles.size();
  }
  return 0;  // Unreachable after compound validation.
}

BudgetCost difference(BudgetCost a, BudgetCost b) {
  return {a.shapes > b.shapes ? a.shapes - b.shapes : 0,
          a.simulation > b.simulation ? a.simulation - b.simulation : 0};
}

bool accumulate_cost(BudgetCost &total, BudgetCost cost) {
  if (cost.shapes > UINT64_MAX - total.shapes || cost.simulation > UINT64_MAX - total.simulation)
    return false;
  total.shapes += cost.shapes;
  total.simulation += cost.simulation;
  return true;
}

OwnerBudget estimate_owner(const Compound &set) {
  OwnerBudget row;
  row.owner = set.owner;
  // Validated compounds have at most 64 parts with bounded hulls.
  for (const Part &part : set.parts) {
    const uint64_t units = simulation_units(part) * (set.moving ? 2 : 1);
    ++row.requested.shapes;
    row.requested.simulation += units;
    if (!part.locked) continue;
    ++row.reserved.shapes;
    row.reserved.simulation += units;
  }
  row.allocated = row.reserved;
  return row;
}
}  // namespace

SceneBudget allocate_scene_budget(const std::vector<Compound> &scene, BudgetCost limits) {
  SceneBudget result;
  result.owners.reserve(scene.size());
  for (const Compound &set : scene) {
    if (!valid_compound(set)) return {};
    const OwnerBudget row = estimate_owner(set);
    if (!accumulate_cost(result.requested, row.requested) ||
        !accumulate_cost(result.reserved, row.reserved)) return {};
    result.owners.push_back(row);
  }

  std::sort(result.owners.begin(), result.owners.end(),
            [](const OwnerBudget &a, const OwnerBudget &b) { return a.owner < b.owner; });
  BudgetCost remaining = difference(limits, result.reserved);
  uint64_t previous = 0;
  for (OwnerBudget &row : result.owners) {
    if (row.owner == previous) return {};
    previous = row.owner;
    // Never turn a partial grant into a collider with different clearance.
    const BudgetCost need = difference(row.requested, row.reserved);
    if (need.shapes > remaining.shapes || need.simulation > remaining.simulation) continue;
    remaining = difference(remaining, need);
    row.allocated = row.requested;
  }
  result.valid = true;
  result.overage = difference(result.requested, limits);
  result.fits = result.overage.shapes == 0 && result.overage.simulation == 0;
  return result;
}
}  // namespace bl::ac123
