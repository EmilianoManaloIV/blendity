// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../scene/blockout_extract.h"
#include "../scene/blockout_object.h"
#include "../scene/material.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_set>

namespace bl {
namespace join_guard {

// Moving the pivot can introduce float rounding. Bound the error in both
// frames to ten micrometres, well below the smallest editable piece.
inline bool close(float a, float b) {
  return finite_bits(a) && finite_bits(b) && std::fabs(a - b) <= 1e-5f;
}

inline bool close(Vec3 a, Vec3 b) {
  return close(a.x, b.x) && close(a.y, b.y) && close(a.z, b.z);
}

inline bool same_placement(const Mat4 &a, const Mat4 &b, const Mat4 &world) {
  for (int i = 0; i < 16; ++i) {
    if (!finite_bits(a.m[i]) || !finite_bits(b.m[i])) return false;
    if (i % 4 == 3 && a.m[i] != b.m[i]) return false;
  }
  // Changing the parent can round a basis vector as well as the origin.
  // The rebuilt surface below also checks the full size of every piece.
  for (int i = 0; i < 4; ++i) {
    const auto p = a.column(i), q = b.column(i);
    if (!close(p, q) || !close(world.dir(p - q), {})) return false;
  }
  return true;
}

struct Snapshot {
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;

  explicit Snapshot(const GameObject &owner) {
    blockout_snapshot(owner, pieces, settings, &notes);
  }

  uint64_t hash() const {
    return blockout_snapshot_hash(pieces, settings, &notes);
  }
};

inline bool current(const GameObject &owner, uint64_t hash) {
  const auto *filter = owner.mesh_filter();
  const auto &state = owner.get<Blockout>()->state;
  return filter && filter->mesh && state.hash_valid && state.faces_hash == hash &&
         state.faces_mesh == filter->mesh.get() && state.faces_version == filter->mesh->version;
}

inline bool same_slots(const GameObject &a, const GameObject &b) {
  const auto *left = a.mesh_renderer(), *right = b.mesh_renderer();
  if (!left || !right || left->materials.size() != right->materials.size()) return false;
  for (size_t i = 0; i < left->materials.size(); ++i) {
    const auto &x = left->materials[i], &y = right->materials[i];
    if (bool(x) != bool(y)) return false;
    if (x && (x->asset_path != y->asset_path || x->name != y->name || x->version != y->version)) return false;
  }
  return true;
}

inline bool same_contacts(const Mesh &a, const Mesh &b) {
  if (!a.contacts || !b.contacts) return !a.contacts && !b.contacts;
  const auto &left = *a.contacts, &right = *b.contacts;
  if (left.by_face != right.by_face || left.edges.size() != right.edges.size()) return false;
  auto equal_uv = [](Vec2 x, Vec2 y) { return close(x.x, y.x) && close(x.y, y.y); };
  for (size_t i = 0; i < left.edges.size(); ++i) {
    const auto &x = left.edges[i], &y = right.edges[i];
    if (x.slot != y.slot || !close(x.origin, y.origin) || !close(x.along, y.along) ||
        !close(x.across, y.across) || !close(x.extent, y.extent) || !close(x.width, y.width) ||
        !equal_uv(x.uv, y.uv) || !equal_uv(x.du, y.du) || !equal_uv(x.dv, y.dv)) return false;
  }
  return true;
}

inline bool same_channels(const Mesh &a, const Mesh &b, const Mat4 &world) {
  if (a.positions.size() != b.positions.size() || a.uvs.size() != b.uvs.size() ||
      a.custom_normals.size() != b.custom_normals.size()) return false;
  bool rounded = false;
  for (size_t i = 0; i < a.positions.size(); ++i) {
    const auto p = a.positions[i], q = b.positions[i];
    if (!close(p, q) || !close(world.dir(p - q), {})) return false;
    rounded |= p.x != q.x || p.y != q.y || p.z != q.z;
  }
  for (size_t i = 0; i < a.uvs.size(); ++i)
    if (!close(a.uvs[i].x, b.uvs[i].x) || !close(a.uvs[i].y, b.uvs[i].y)) return false;
  for (size_t i = 0; i < a.custom_normals.size(); ++i)
    if (!close(a.custom_normals[i], b.custom_normals[i])) return false;
  if (!rounded) return true;

  // Small vertex shifts can change normals at a crease or a thin edge.
  const Mesh original(a), proposed(b);
  const auto &left = original.render_mesh().normals;
  const auto &right = proposed.render_mesh().normals;
  return std::equal(left.begin(), left.end(), right.begin(), right.end(),
                    [](Vec3 p, Vec3 q) { return close(p, q); });
}

inline bool same_surface(const GameObject &a, const GameObject &b, const Mat4 &world) {
  const auto &x = *a.mesh_filter()->mesh, &y = *b.mesh_filter()->mesh;
  const auto &u = a.get<Blockout>()->state.faces, &v = b.get<Blockout>()->state.faces;
  if (u.piece != v.piece || u.side != v.side || u.flat != v.flat ||
      x.face_offsets != y.face_offsets || x.corner_verts != y.corner_verts ||
      x.face_material != y.face_material || x.face_group != y.face_group ||
      x.seams != y.seams || x.sharp_edges != y.sharp_edges || x.loose_edges != y.loose_edges ||
      x.face_smooth != y.face_smooth || x.smooth != y.smooth ||
      x.smooth_angle != y.smooth_angle || x.seams_sharp != y.seams_sharp) return false;
  return same_slots(a, b) && same_contacts(x, y) && same_channels(x, y, world);
}

inline void conflict(const GameObject &owner, uint64_t id, std::vector<std::string> &details,
                     std::vector<uint64_t> &conflicts, std::unordered_set<uint64_t> &seen) {
  id = blockout_piece_owner(id);
  if (!id || !seen.insert(id).second) return;
  conflicts.push_back(id);
  const auto *piece = owner.scene->find(id);
  if (piece) details.push_back("Check " + piece->name + " in " + owner.name + ".");
}

}  // namespace join_guard

// The candidate belongs to a disposable preview. Never rebuild the live
// Blockout to establish a baseline, even when it has just been loaded.
inline bool guard_joined_pieces(GameObject &before, GameObject &after,
                                std::vector<std::string> &details,
                                std::vector<uint64_t> &conflicts, std::string &error) {
  using namespace join_guard;
  if (!before.scene || !after.scene || before.id != after.id ||
      !before.get<Blockout>() || !after.get<Blockout>()) {
    error = "The joined pieces must keep their original Blockout.";
    return false;
  }

  const Mat4 world = before.world_matrix(), next = after.world_matrix();
  for (int i = 0; i < 16; ++i) {
    if (finite_bits(world.m[i]) && world.m[i] == next.m[i]) continue;
    conflicts.push_back(before.id);
    error = "Joining would move " + before.name + ".";
    return false;
  }

  Snapshot original(before), proposed(after);
  const auto original_hash = original.hash(), proposed_hash = proposed.hash();
  std::unordered_set<uint64_t> seen;
  auto flag = [&](uint64_t id) { conflict(before, id, details, conflicts, seen); };
  for (const auto &item : original.notes.refused) flag(item.first);
  for (const auto &item : proposed.notes.refused) flag(item.first);
  const size_t count = std::max(original.pieces.size(), proposed.pieces.size());
  for (size_t i = 0; i < count; ++i) {
    const auto *a = i < original.pieces.size() ? &original.pieces[i] : nullptr;
    auto *b = i < proposed.pieces.size() ? &proposed.pieces[i] : nullptr;
    if (a && b && a->id == b->id && same_placement(a->to_blockout, b->to_blockout, world)) {
      // Allow only rounding in the reparented transform. The other inputs, including
      // section targets and material overrides, must agree exactly.
      b->to_blockout = a->to_blockout;
      continue;
    }
    if (a) flag(a->id);
    if (b) flag(b->id);
  }
  if (!seen.empty() || !count || original_hash != proposed.hash()) {
    if (seen.empty()) flag(before.id);
    error = "Joining would change the order, placement or cuts in " + before.name + ".";
    return false;
  }

  if (!current(after, proposed_hash)) {
    flag(after.id);
    error = "Rebuild the preview for " + after.name + " before joining.";
    return false;
  }
  std::unique_ptr<Scene> scratch;
  const GameObject *baseline = &before;
  if (!current(before, original_hash)) {
    scratch = before.scene->clone();
    auto *source = scratch->find(before.id);
    if (!source || !rebuild_blockout_preview(*source, error)) {
      flag(before.id);
      return false;
    }
    baseline = source;
  }
  if (same_surface(*baseline, after, world)) return true;
  for (const auto &piece : original.pieces) flag(piece.id);
  error = "Joining would change the surface, openings or materials in " + before.name + ".";
  return false;
}

}  // namespace bl
