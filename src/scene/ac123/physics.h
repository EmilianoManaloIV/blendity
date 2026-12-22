// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "api.h"
#include "../physics.h"

#include <map>

namespace bl::ac123 {
struct Surface {
  float friction = 0.5f, restitution = 0;
};
struct PhysicsDefaults {
  Surface surface;
  int layer = 0;
  uint32_t mask = UINT32_MAX;
  std::map<std::string, Surface> materials;
};
struct PhysicsGroup {
  Surface surface;
  int layer;
  uint32_t mask;
  bool trigger;
  std::vector<Part> parts;
};
struct PhysicsPlan {
  Status status;
  const char *reason;
  std::vector<PhysicsGroup> groups;
};

// The matrix maps owner space to the desired frame, including scale.
PhysicsPlan physics_plan(const Compound &set, const Mat4 &frame, bool moving,
                         const PhysicsDefaults &defaults = {});
bool physics_pair(int a, uint32_t mask_a, int b, uint32_t mask_b);
// Read back the installed dynamic mass and principal moments.
bool physics_mass(const PhysicsWorld &world, uint64_t owner, float &mass, Vec3 &inertia);
// Cumulative sensor contact additions since world creation.
uint64_t physics_overlaps(const PhysicsWorld &world);
std::shared_ptr<PhysicsWorld> physics_create_with_defaults(Scene &scene, const PhysicsDefaults &defaults);
}  // namespace bl::ac123
