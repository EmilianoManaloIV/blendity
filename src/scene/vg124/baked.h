// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

#include <cstddef>

namespace bl {
class GameObject;

namespace vg124 {

struct BakedRoom {
  OwnerId owner = 0, source = 0;
  Mat4 local;  // Centered air box to baked owner space.
  Vec3 half_extents;
  std::string label;
};

struct BakedRecovery {
  std::vector<BakedRoom> rooms;
  Id revision = 0;  // Baked mesh hash. Compare retained source transforms and sizes separately.
  std::string error;
  std::size_t skipped = 0;  // Unsupported non-box rooms.
};

// On the scene thread. Failure returns no rooms and a diagnostic.
BakedRecovery recover_baked_rooms(const GameObject &owner);

}  // namespace vg124
}  // namespace bl
