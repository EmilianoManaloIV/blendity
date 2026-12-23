// SPDX-License-Identifier: GPL-2.0-or-later
#include "sources.h"
#include "../blockout_object.h"
#include "../blockout_piece_stack.h"
#include "../../core/hash.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace bl::vg124 {
namespace {
using Objects = std::unordered_map<Id, const GameObject *>;
using Ids = std::unordered_set<Id>;

SourceSnapshot failed(const std::string &error) {
  SourceSnapshot result;
  result.error = error;
  return result;
}

bool usable(const Mat4 &matrix) {
  for (float f : matrix.m) if (!finite_bits(f)) return false;
  const float *m = matrix.m;
  const double a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9];
  return a*(e*m[10]-f*m[6]) - b*(d*m[10]-f*m[2]) + c*(d*m[6]-e*m[2]) != 0;
}

bool usable(const Mesh &mesh) {
  const auto &offsets = mesh.face_offsets;
  if (offsets.size() < 2 || offsets.front() || offsets.back() != mesh.corner_verts.size()) return false;
  for (size_t i = 1; i < offsets.size(); ++i)
    if (offsets[i] < offsets[i-1] || offsets[i] - offsets[i-1] < 3) return false;
  for (auto v : mesh.corner_verts) if (v >= mesh.positions.size()) return false;
  for (Vec3 p : mesh.positions)
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return false;
  return true;
}

bool usable(const blockout::Piece &piece, bool inspect_mesh) {
  using Kind = blockout::Shape;
  const auto positive = [](float f) { return finite_bits(f) && f > 0; };
  if (piece.room_stack && inspect_mesh) {
    for (const auto &part : piece.room_stack->parts)
      if (!part.mesh || !usable(*part.mesh)) return false;
  }
  switch (piece.shape) {
    case Kind::Box:
    case Kind::Wedge:
    case Kind::Stairs:
      return positive(piece.size.x) && positive(piece.size.y) && positive(piece.size.z);
    case Kind::Cylinder: return positive(piece.radius) && positive(piece.height);
    case Kind::Sphere: return positive(piece.radius);
    case Kind::Arch:
      return positive(piece.radius) && positive(piece.height) && finite_bits(piece.inner_radius) &&
             piece.inner_radius >= 0 && piece.inner_radius < piece.radius && positive(piece.angle) && piece.angle <= 360;
    case Kind::Outline:
      for (Vec2 p : piece.outline) if (!finite_bits(p.x) || !finite_bits(p.y)) return false;
      return positive(piece.height) && piece.outline.size() >= 3 && piece.outline.size() <= 256;
    case Kind::Convex:
      for (Vec3 p : piece.points) if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return false;
      return piece.points.size() >= 4 && piece.points.size() <= 64;
    case Kind::Mesh: return piece.mesh && (!inspect_mesh || usable(*piece.mesh));
  }
  return false;
}

std::vector<Id> path_of(const GameObject &g) {
  std::vector<Id> path;
  for (auto *p = &g; p; p = p->parent) path.push_back(p->id);
  std::reverse(path.begin(), path.end());
  return path;
}

Id placed(Id key, const Mat4 &world, const std::vector<Id> &path) {
  key = mix_bytes(key, world.m, sizeof(world.m));
  key = mix_bytes(hash_mix(key, path.size()), path.data(), path.size()*sizeof(Id));
  return key ? key : 1;
}

std::string live_sources(const GameObject &root, const Objects &objects, const Ids &selected,
                         SourceSnapshot &out, const std::atomic<bool> *cancel, bool copy) {
  const Mat4 world = root.world_matrix();
  if (!usable(world)) return "Invalid Blockout transform";
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(root, pieces, settings, &notes);
  if (!notes.refused.empty()) return notes.refused.front().second;
  for (Id id : notes.sources)
    if (!objects.count(id) || objects.at(id)->evaluation_pending(0)) return "Mesh operand unavailable";
  const Id key = blockout_snapshot_hash(pieces, settings, &notes);
  // Never approximate a pending modifier with the unmodified primitive.
  blockout_piece_stacks_cached(pieces, notes.surface);
  for (const auto &stack : notes.surface.stacks)
    if (stack.index >= pieces.size() || pieces[stack.index].mesh_key != stack.key)
      return "Wait for Blockout modifiers to finish";
  const bool room_selected = std::any_of(pieces.begin(), pieces.end(), [&](const blockout::Piece &p) {
    return p.room && selected.count(blockout_piece_owner(p.id));
  });
  for (auto &piece : pieces) {
    if (cancel && cancel->load()) return "Cancelled";
    const Id source = blockout_piece_owner(piece.id);
    // Fitting without a neighbouring Keep shell could put air inside a solid wall.
    if (room_selected && piece.room && piece.keep_walls && !selected.count(source))
      return "Select the full Blockout to account for neighbouring Keep walls";
    if (!selected.count(source) && (!room_selected || piece.room)) continue;
    if (!objects.count(source)) return "Missing piece owner";
    if (!usable(piece, copy)) return "Invalid Blockout geometry";
    const GameObject &object = *objects.at(source);
    const auto *bp = object.get<BlockoutPiece>();
    if (!bp || !usable(piece.to_blockout) || !usable(world * piece.to_blockout))
      return "Invalid Blockout piece";
    if (copy && piece.mesh) piece.mesh = mesh_copy_bare(*piece.mesh);
    SourcePiece item;
    item.owner = root.id;
    item.source = source;
    item.path = path_of(object);
    item.world = world;
    item.opening = bp->opening;
    item.style = bp->style;
    item.door_open = blockout_door_open(*bp);
    Id shape = hash_mix(hash_mix(hash_mix(key, piece.id), bp->opening), bp->style);
    item.revision = placed(mix_float(shape, item.door_open), world, item.path);
    item.piece = std::move(piece);
    out.pieces.push_back(std::move(item));
  }
  return {};
}

std::string mesh_source(const GameObject &g, SourceSnapshot &out, bool copy) {
  const auto *filter = g.get<MeshFilter>();
  const auto *baked = g.get<BlockoutBaked>();
  if ((filter && !filter->enabled) || (baked && !baked->enabled)) return {};
  if (!filter && !baked) return {};
  if (!filter || !filter->mesh) return "Missing source mesh";
  const Mesh *mesh = g.evaluated_mesh();
  if (!mesh || g.evaluation_pending(0)) return "Waiting for evaluated mesh";
  SourceMesh item;
  item.owner = g.id;
  item.path = path_of(g);
  item.world = g.world_matrix();
  if (!usable(item.world) || (copy && !usable(*mesh))) return "Invalid mesh or transform";
  Id key = hash_mix(hash_mix(hash_mix(g.evaluated_key(), mesh->uid.v), mesh->version), mesh->deform_version);
  item.baked = baked != nullptr;
  if (baked) {
    key = fnv1a(baked->pieces_id.data(), baked->pieces_id.size(), key);
    key = fnv1a(baked->mesh_hash.data(), baked->mesh_hash.size(), key);
  }
  item.revision = placed(hash_mix(key, item.baked), item.world, item.path);
  if (copy) item.mesh = mesh_copy_bare(*mesh);
  out.meshes.push_back(std::move(item));
  return {};
}

SourceSnapshot collect_sources(const Scene &scene, const std::vector<Id> &selection,
                               const std::atomic<bool> *cancel, bool copy) {
  if (selection.empty()) return failed("Select a source");
  Objects objects;
  for (const auto &g : scene.objects()) {
    if (cancel && cancel->load()) return failed("Cancelled");
    if (!g->id || !objects.emplace(g->id, g.get()).second) return failed("Invalid or duplicate object ID");
  }
  SourceSnapshot out;
  Ids selected, roots;
  std::vector<const GameObject *> todo;
  for (Id id : selection) {
    if (!objects.count(id)) return failed("Missing source");
    if (roots.insert(id).second) {
      out.selection.push_back(id);
      todo.push_back(objects.at(id));
    }
  }
  Ids blocks;
  while (!todo.empty()) {
    const GameObject *g = todo.back();
    todo.pop_back();
    if (!selected.insert(g->id).second) continue;
    todo.insert(todo.end(), g->children.begin(), g->children.end());
    if (!g->get<BlockoutPiece>()) continue;
    for (const GameObject *p = g->parent; p; p = p->parent) {
      if (!p->get<Blockout>()) continue;
      blocks.insert(p->id);
      break;
    }
  }
  for (const auto &g : scene.objects()) {
    if (cancel && cancel->load()) return failed("Cancelled");
    if ((!selected.count(g->id) && !blocks.count(g->id)) || !g->active_in_hierarchy()) continue;
    std::string error;
    if (auto *block = g->get<Blockout>()) {
      if (block->enabled) error = live_sources(*g, objects, selected, out, cancel, copy);
    } else if (!g->get<BlockoutPiece>() && !g->get<BlockoutLeaf>() && !blockout_uses_as_piece(*g)) {
      error = mesh_source(*g, out, copy);
    }
    if (!error.empty()) return failed(error);
  }
  if (cancel && cancel->load()) return failed("Cancelled");
  if (out.pieces.empty() && out.meshes.empty()) return failed("No active sources");
  Id key = hash_mix(kFnvBasis, out.pieces.size());
  for (const auto &piece : out.pieces) key = hash_mix(key, piece.revision);
  for (const auto &mesh : out.meshes) key = hash_mix(key, mesh.revision);
  out.revision = key ? key : 1;
  return out;
}
}  // namespace

SourceSnapshot capture_sources(const Scene &scene, const std::vector<Id> &selection,
                               const std::atomic<bool> *cancel) {
  return collect_sources(scene, selection, cancel, true);
}

bool sources_current(const Scene &scene, const SourceSnapshot &snapshot) {
  return snapshot && collect_sources(scene, snapshot.selection, nullptr, false).revision == snapshot.revision;
}
}  // namespace bl::vg124
