// SPDX-License-Identifier: GPL-2.0-or-later
#include "physics.h"

#include <algorithm>

namespace bl::ac123 {
bool physics_pair(int a, uint32_t mask_a, int b, uint32_t mask_b) {
  return a >= 0 && a < 32 && b >= 0 && b < 32 &&
         (mask_a & (uint32_t(1) << b)) && (mask_b & (uint32_t(1) << a));
}

PhysicsPlan physics_plan(const Compound &set, const Mat4 &frame, bool moving, const PhysicsDefaults &defaults) {
  if (!valid_compound(set) || set.parts.empty()) return {Status::Invalid, "invalid compound", {}};
  if (moving != set.moving) return {Status::Unsupported, "body and moving opt-in disagree", {}};

  PhysicsPlan plan{Status::Ready, "", {}};
  for (const Part &part : set.parts) {
    if (moving && part.trigger) return {Status::Unsupported, "moving sensors require a separate body", {}};
    Surface surface = defaults.surface;
    if (!part.material.empty()) {
      auto it = defaults.materials.find(part.material);
      if (it == defaults.materials.end()) return {Status::Unsupported, "unresolved physics material", {}};
      surface = it->second;
    }
    int layer = part.layer.value_or(defaults.layer);
    uint32_t mask = part.mask.value_or(defaults.mask);
    if (layer < 0 || layer >= 32 || !finite_bits(surface.friction) || !finite_bits(surface.restitution) || surface.friction < 0 ||
        !(surface.restitution >= 0 && surface.restitution <= 1))
      return {Status::Invalid, "invalid layer or material", {}};

    Part transformed;
    if (!world_part(frame, part, transformed)) return {Status::Unsupported, "unsupported transform", {}};
    // Jolt stores these properties per body. Static sets may split by properties.
    auto group = std::find_if(plan.groups.begin(), plan.groups.end(), [&](const PhysicsGroup &g) {
      return layer == g.layer && mask == g.mask && part.trigger == g.trigger &&
             surface.friction == g.surface.friction && surface.restitution == g.surface.restitution;
    });
    if (group == plan.groups.end()) {
      if (moving && !plan.groups.empty()) return {Status::Unsupported, "moving body needs uniform filters and material", {}};
      plan.groups.push_back({surface, layer, mask, part.trigger, {}});
      group = plan.groups.end() - 1;
    }
    group->parts.push_back(std::move(transformed));
  }
  return plan;
}
}  // namespace bl::ac123
