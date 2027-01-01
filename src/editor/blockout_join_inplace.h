// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../scene/blockout_sections.h"
#include "../scene/blockout_piece_stack.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace bl {
namespace inplace_join {
using Selection = std::unordered_set<uint64_t>;

inline bool finite(Vec3 p) {
  return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z);
}

inline bool valid_frame(const Mat4 &frame) {
  for (float value : frame.m)
    if (!finite_bits(value)) return false;
  const float det = dot(frame.column(0), cross(frame.column(1), frame.column(2)));
  return finite_bits(det) && std::fabs(det) >= 1e-30f;
}

// Compare the full frame, including the basis vectors. Decomposing the
// transform between two branches can otherwise silently discard shear.
inline bool matches(const Mat4 &before, const Mat4 &after) {
  for (int i = 0; i < 16; ++i) {
    if (!finite_bits(before.m[i]) || !finite_bits(after.m[i])) return false;
    const float scale = std::max(1.f, std::fabs(before.m[i]));
    if (std::fabs(before.m[i] - after.m[i]) > 2e-6f * scale) return false;
  }
  return true;
}

// Use a local reference point so distant objects don't lose the small
// tetrahedra of their surface to cancellation. A cut or an open boundary
// cannot define a volume by itself.
struct Volume {
  std::unordered_map<uint64_t, int> edges;
  Vec3 origin;
  double weight = 0, moment[3]{};
  bool closed = true;

  void face(const Mesh &mesh, size_t f) {
    const auto *v = mesh.face_verts(f);
    const auto n = mesh.face_size(f);
    if (edges.empty()) origin = mesh.positions[v[0]];
    const Vec3 a = mesh.positions[v[0]] - origin;
    for (size_t i = 0; i < n; ++i) {
      const auto first = v[i], last = v[(i+1)%n];
      const int direction = first < last ? 1 : -1;
      auto edge = edges.emplace(Mesh::edge_key(first, last), direction);
      if (!edge.second) {
        if (edge.first->second != -direction) closed = false;
        edge.first->second = 0;
      }
      if (!i || i+1 == n) continue;
      const Vec3 b = mesh.positions[first] - origin, c = mesh.positions[last] - origin;
      const double w = dot(a, cross(b, c));
      weight += w;
      for (int axis = 0; axis < 3; ++axis)
        moment[axis] += w * (double(a[axis]) + b[axis] + c[axis]) * .25;
    }
  }

  bool center(Vec3 &out) const {
    if (!closed || !finite_bits(weight) || weight == 0) return false;
    for (const auto &edge : edges)
      if (edge.second) return false;
    Vec3 p = origin;
    for (int axis = 0; axis < 3; ++axis) p[axis] += float(moment[axis] / weight);
    if (!finite(p)) return false;
    out = p;
    return true;
  }
};

// Face ownership in the finished mesh depends on neighboring cuts. Measure
// selected operands before the Boolean so a neighbor cannot move the pivot.
inline bool add_shape_bounds(const blockout::Piece &piece, const GameObject &g,
                             const Mat4 &frame, AABB &box) {
  using Shape = blockout::Shape;
  const auto matrix = frame * piece.to_blockout;
  if (!piece.room && (piece.shape == Shape::Cylinder || piece.shape == Shape::Sphere ||
                      piece.shape == Shape::Wedge || piece.shape == Shape::Mesh ||
                      piece.shape == Shape::Convex)) {
    Mesh shape;
    if (!blockout::piece_shape_mesh(piece, shape)) return false;
    for (const auto index : shape.corner_verts) {
      const auto p = matrix.point(shape.positions[index]);
      if (!finite(p)) return false;
      box.add(p);
    }
    return true;
  }
  // Avoid launching another grid build for a staircase, outline or arch.
  Vec3 lo, hi;
  if (piece.shape == Shape::Box || piece.shape == Shape::Stairs) {
    hi = piece.size * .5f;
    lo = hi * -1.f;
  } else {
    blockout_piece_bounds(*g.get<BlockoutPiece>(), lo, hi);
  }
  RoomGrowth growth;
  if (piece.room && blockout_room_growth(piece, growth)) {
    lo -= Vec3(float(growth.x), float(growth.down), float(growth.z));
    hi += Vec3(float(growth.x), float(growth.up), float(growth.z));
  }
  const auto bounds = AABB{lo, hi}.transformed(matrix);
  if (!finite(bounds.min) || !finite(bounds.max) || !bounds.valid()) return false;
  box.add(bounds);
  return true;
}

inline bool selected_bounds(const GameObject &owner, const Selection &picked, AABB &box) {
  std::vector<blockout::Piece> pieces;
  BlockoutSnapshotNotes notes;
  blockout::Settings settings;
  blockout_snapshot(owner, pieces, settings, &notes);
  blockout_piece_stacks_cached(pieces, notes.surface);
  Mat4 frame = owner.world_matrix();
  for (int axis = 0; axis < 3; ++axis) frame.at(axis, 3) = 0;
  Selection found;
  for (const auto &piece : pieces) {
    const auto id = blockout_piece_owner(piece.id);
    if (!picked.count(id)) continue;
    const auto *g = owner.scene->find(id);
    if (!g || !add_shape_bounds(piece, *g, frame, box)) return false;
    found.insert(id);
  }
  return found.size() == picked.size() && box.valid();
}

inline bool pivot(const GameObject &owner, const Selection &picked, bool centroid,
                  Vec3 &world, std::vector<std::string> &details, std::string &error) {
  const auto &state = owner.get<Blockout>()->state;
  const auto *filter = owner.mesh_filter();
  if (!filter || !filter->mesh || filter->mesh.get() != state.faces_mesh ||
      filter->mesh->version != state.faces_version || state.faces.piece.size() != filter->mesh->face_count()) {
    error = "Refresh " + owner.name + " before joining its pieces.";
    return false;
  }
  const auto &mesh = *filter->mesh;
  const Mat4 frame = owner.world_matrix();
  if (centroid) {
    Volume volume;
    Selection visible;
    for (size_t f = 0; f < mesh.face_count(); ++f) {
      const auto id = blockout_piece_owner(state.faces.piece[f]);
      if (!picked.count(id)) continue;
      if (mesh.face_size(f) < 3) return error = "Invalid selected surface.", false;
      visible.insert(id);
      volume.face(mesh, f);
    }
    Vec3 center;
    if (visible.size() == picked.size() && volume.center(center)) {
      world = frame.point(center);
      if (!finite(world)) return error = "Invalid joined origin.", false;
      return true;
    }
    details.push_back("Open or incomplete selection. Using Bounding Box Center.");
  }
  AABB box;
  if (!selected_bounds(owner, picked, box)) return error = "Invalid selected bounds.", false;
  world = frame.translation() + box.min * .5f + box.max * .5f;
  if (!finite(world)) return error = "Invalid joined origin.", false;
  return true;
}

inline void collect_roots(GameObject &parent, const Selection &picked,
                          std::vector<GameObject *> &roots, std::vector<std::string> &details) {
  for (auto *child : parent.children) {
    if (child->get<Blockout>()) continue;
    if (!picked.count(child->id)) {
      collect_roots(*child, picked, roots, details);
      continue;
    }
    roots.push_back(child);
    std::vector<const GameObject *> pieces;
    blockout_piece_objects(*child, pieces);
    for (const auto *piece : pieces)
      if (!picked.count(piece->id)) details.push_back("Stays with " + child->name + " within the group: " + piece->name);
  }
}

// The first selected root may be the last piece in a folder. In that case
// insert after its folder so the preceding pieces stay ahead of the group.
inline int insertion_index(const GameObject &parent, const GameObject &first) {
  const auto *branch = &first;
  while (branch->parent != &parent) branch = branch->parent;
  const int index = int(std::find(parent.children.begin(), parent.children.end(), branch) - parent.children.begin());
  if (branch == &first) return index;
  const auto *piece = branch->get<BlockoutPiece>();
  if (piece && piece->enabled) return index + 1;
  std::vector<const GameObject *> pieces;
  blockout_piece_objects(*branch, pieces);
  return !pieces.empty() && pieces.front() != &first ? index + 1 : index;
}

inline const GameObject *section(const GameObject *g, const GameObject &owner) {
  for (; g && g != &owner; g = g->parent)
    if (g->get<BlockoutSection>()) return g;
  return nullptr;
}
}  // namespace inplace_join

// The preview owns this scene. Validate the full selection and its local
// placements before moving any piece. The caller checks the resulting surface.
inline GameObject *join_pieces_inplace(Scene &copy, GameObject &owner, const std::vector<uint64_t> &ids,
                                      const std::string &name, bool centroid,
                                      std::vector<std::string> &details, std::string &error) {
  using namespace inplace_join;
  error.clear();
  const auto *block = owner.get<Blockout>();
  if (owner.scene != &copy || !block || !block->enabled || owner.blockout_peer || owner.get<BlockoutBaked>()) {
    error = owner.name + " must be enabled, editable and unlinked.";
    return nullptr;
  }
  Selection picked;
  for (const auto id : ids) {
    auto *g = copy.find(id);
    const auto *piece = g ? g->get<BlockoutPiece>() : nullptr;
    if (!piece || g->get<Blockout>() || blockout_of_piece(*g) != &owner) {
      error = "Choose pieces under the same Blockout as " + owner.name + ".";
      return nullptr;
    }
    if (!piece->enabled || !g->active_in_hierarchy() || !valid_frame(g->world_matrix())) {
      error = "Enable " + g->name + " and correct its transform before joining.";
      return nullptr;
    }
    picked.insert(id);
  }
  if (picked.size() < 2) {
    error = "Select at least two different pieces.";
    return nullptr;
  }
  std::vector<GameObject *> roots;
  collect_roots(owner, picked, roots, details);
  if (roots.empty()) {
    error = "Select pieces inside " + owner.name + ".";
    return nullptr;
  }
  auto *parent = roots.front()->parent;
  for (const auto *g : roots)
    while (!copy.is_ancestor(parent, g)) parent = parent->parent;
  const auto &frame = parent->world_matrix();
  if (!valid_frame(frame)) {
    error = "Correct the transform of " + parent->name + " before joining.";
    return nullptr;
  }
  Vec3 world;
  if (!pivot(owner, picked, centroid, world, details, error)) return nullptr;
  const Vec3 shift = frame.inverse().dir(world - frame.translation());
  if (!finite(shift) || !finite(frame.point(shift))) {
    error = "Invalid joined origin.";
    return nullptr;
  }
  const int index = insertion_index(*parent, *roots.front());
  const auto group_frame = Mat4::translate(shift);
  std::vector<Transform> transforms;
  for (auto *g : roots) {
    if (section(g->parent, owner) != section(parent, owner)) {
      error = "Joining " + g->name + " would move it out of its section.";
      return nullptr;
    }
    const auto relative = blockout_piece_matrix(*g, *parent);
    Transform local = g->parent == parent ? g->local() : transform_from_matrix(relative);
    local.position -= shift;
    if (!matches(relative, group_frame * Mat4::trs(local.position, local.rotation, local.scale))) {
      error = "Joining " + g->name + " would change its transform.";
      return nullptr;
    }
    transforms.push_back(local);
  }
  auto *group = copy.create(name, parent);
  copy.set_parent(group, parent, index, false);
  group->set_local_position(shift);
  for (size_t i = 0; i < roots.size(); ++i) {
    copy.set_parent(roots[i], group, -1, false);
    roots[i]->set_local(transforms[i]);
  }
  return group;
}
}  // namespace bl
