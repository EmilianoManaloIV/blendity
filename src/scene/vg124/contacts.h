// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

namespace bl {
struct PhysicsWorld;

namespace vg124 {
struct TriggerPair {
  ActorId actor; // Rigidbody object. The runtime resolves logical roots.
  OwnerId owner;
  PartId part;
  std::uint32_t layer; // Actor layer index.
};

// Complete, sorted and unique until the next step or world destruction.
const std::vector<TriggerPair> &physics_trigger_pairs(const PhysicsWorld &world);
void normalize_trigger_pairs(std::vector<TriggerPair> &pairs);
}  // namespace vg124
}  // namespace bl
