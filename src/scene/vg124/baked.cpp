// SPDX-License-Identifier: GPL-2.0-or-later
#include "baked.h"

#include "../blockout_object.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace bl::vg124 {
namespace {

BakedRecovery refused(const char *why) {
  BakedRecovery result;
  result.error = why;
  return result;
}

bool usable(const Mat4 &matrix) {
  for (float v : matrix.m)
    if (!finite_bits(v)) return false;
  // Test the angle independently of scale. Mirrored rooms are valid.
  Vec3 axes[3];
  for (int i = 0; i < 3; ++i) {
    const Vec3 column = matrix.column(i);
    const float n = length(column);
    if (!finite_bits(n) || n <= 0) return false;
    axes[i] = column / n;
  }
  return std::fabs(dot(axes[0], cross(axes[1], axes[2]))) > 1e-6f;
}

const GameObject *retained_holder(const GameObject &owner, const BlockoutBaked &bake) {
  // Unbake can fall back to a name. Automatic recovery needs the original ID.
  const GameObject *holder = nullptr;
  for (const auto *child : owner.children) {
    if (!child || child->parent != &owner) return nullptr;
    if (std::to_string(child->id) != bake.pieces_id) continue;
    if (holder || !child->id || child->id == owner.id || child->active || child->get<Blockout>()) return nullptr;
    holder = child;
  }
  if (!holder) return nullptr;
  const Mat4 local = holder->local_matrix(), identity;
  if (!std::equal(local.m, local.m + 16, identity.m)) return nullptr;
  return holder;
}

// A legacy bake has no fingerprint for the retained subtree. A source outside
// the baked mesh is demonstrably stale even when the mesh hash still matches.
bool inside_bake(const BakedRoom &room, const AABB &bounds) {
  const Vec3 h = room.half_extents;
  for (int i = 0; i < 8; ++i) {
    const Vec3 p = room.local.point({i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z});
    for (int axis = 0; axis < 3; ++axis) {
      const double lo = bounds.min[axis], hi = bounds.max[axis];
      const double tolerance = 8 * std::numeric_limits<float>::epsilon() * std::max({1.0, std::fabs(lo), std::fabs(hi)});
      if (!finite_bits(p[axis]) || p[axis] < lo - tolerance || p[axis] > hi + tolerance) return false;
    }
  }
  return true;
}

bool append_room(BakedRecovery &result, const GameObject &object, Id owner, const Mat4 &local) {
  const auto *piece = object.get<BlockoutPiece>();
  if (!piece || !piece->enabled || !piece->is_room()) return true;
  if (piece->shape != static_cast<int>(blockout::Shape::Box)) {
    ++result.skipped;
    return true;
  }
  const Vec3 half = piece->box_size() * 0.5f;
  for (float extent : {half.x, half.y, half.z})
    if (!finite_bits(extent) || extent <= 0) return false;
  result.rooms.push_back({owner, object.id, local, half, object.name});
  return true;
}

}  // namespace

BakedRecovery recover_baked_rooms(const GameObject &owner) {
  const auto *bake = owner.get<BlockoutBaked>();
  const auto *filter = owner.get<MeshFilter>();
  if (!owner.id || !owner.active_in_hierarchy() || !bake || !bake->enabled || owner.get<Blockout>() ||
      !filter || !filter->enabled || !filter->mesh || filter->mesh->positions.empty() || filter->mesh->face_offsets.size() < 2)
    return refused("Select an active baked Blockout with its original mesh.");
  const auto *holder = retained_holder(owner, *bake);
  if (!holder) return refused("The retained Blockout Pieces holder is missing or changed.");
  const Mat4 world = owner.world_matrix_uncached();
  if (!usable(world)) return refused("The baked object's transform is invalid.");

  BakedRecovery result;
  result.revision = blockout_mesh_hash(*filter->mesh);
  if (!result.revision || bake->mesh_hash != std::to_string(result.revision))
    return refused("The baked mesh has changed or has no valid bake hash.");
  const Mesh *evaluated = owner.evaluated_mesh();
  if (!evaluated || owner.evaluation_pending(0)) return refused("Wait for the baked mesh evaluation to finish.");
  if (evaluated != filter->mesh.get() && blockout_mesh_hash(*evaluated) != result.revision)
    return refused("Modifiers have changed the baked mesh.");

  // Follow the live Blockout traversal under the one intentionally inactive holder.
  struct Frame {
    const GameObject *object;
    Mat4 local;
    std::size_t next = 0;
  };
  std::vector<Frame> stack{{holder, Mat4::identity()}};
  std::unordered_set<Id> seen{owner.id, holder->id};
  while (!stack.empty()) {
    Frame &frame = stack.back();
    const auto &children = frame.object->children;
    if (frame.next == children.size()) {
      stack.pop_back();
      continue;
    }
    const auto *child = children[frame.next++];
    if (!child || child->parent != frame.object || !child->id || !seen.insert(child->id).second)
      return refused("A retained Blockout source has missing or duplicate identity.");
    if (!child->active || child->get<Blockout>()) continue;
    const Mat4 local = frame.local * child->local_matrix();
    if (!usable(local) || !usable(world * local) || !append_room(result, *child, owner.id, local))
      return refused("A retained Blockout source has invalid dimensions or transform.");
    stack.push_back({child, local});
  }
  AABB bounds{filter->mesh->positions.front(), filter->mesh->positions.front()};
  for (const Vec3 p : filter->mesh->positions) {
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return refused("Invalid baked mesh positions.");
    bounds.add(p);
  }
  for (const auto &room : result.rooms)
    if (!inside_bake(room, bounds)) return refused("A retained room extends outside the baked mesh.");
  if (result.rooms.empty()) result.error = "No supported box rooms remain in the baked Blockout.";
  return result;
}

}  // namespace bl::vg124
