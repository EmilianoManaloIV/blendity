// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include <memory>

namespace bl::vg124 {

struct QueryHit {
  MemberId member;
  float depth; // World metres to the nearest member face, zero for exterior contact.
};

bool accepts_target(const Group &group, const Point &point);

struct BlendSolid;
class SpatialIndex {
 public:
  // Invalid or disabled replacements retire the old region. Convex uses 4 to 64 hull points.
  bool upsert(const Member &member, const Mat4 &owner_world);
  void erase(MemberId id);
  void clear();
  const BlendSolid *blend_solid(MemberId id) const;
  bool axis_box(MemberId id, Vec3 &lo, Vec3 &hi) const;

  // Sorted by member ID. Only actors may supply a sphere radius in world metres.
  // Zero radius samples a point and does not imply a native physics contact.
  // Optional candidate count measures narrow-phase work without wall-clock tests.
  std::vector<QueryHit> sample(const Point &point, float actor_radius = 0,
                               std::size_t *candidate_count = nullptr) const;

 private:
  struct Data;
  std::shared_ptr<Data> data_;
  Data &writable();
};

} // namespace bl::vg124
