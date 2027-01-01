// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_extract.h"
#include "blockout_sections.h"
#include "blockout_partition.h"
#include "blockout_protection.h"
#include "colliders.h"
#include <unordered_map>
#include "blockout_object.h"
#include "blockout_pair.h"
#include "blockout_piece_stack.h"
#include "blockout_selection.h"
#include "material.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace bl {
namespace {

std::string path(const GameObject &object) {
  auto name = object.name;
  for (auto *p = object.parent; p; p = p->parent) name = p->name + "/" + name;
  return name + " (#" + std::to_string(object.id) + ")";
}

// A preview uses the same modifiers, origin records and material remapping as a normal editor build.
struct Surface {
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout::Faces faces;
  blockout::Report report;
  MeshPtr mesh = std::make_shared<Mesh>();
  std::vector<std::string> slots;
  uint64_t hash = 0;

  bool build(GameObject &owner, std::string &error) {
    hash = blockout_snapshot_hash(pieces, settings, &notes);
    if (!notes.refused.empty()) {
      auto *bad = owner.scene->find(notes.refused.front().first);
      error = path(bad ? *bad : owner) + " - " + notes.refused.front().second;
      return false;
    }
    if (pieces.empty()) return true;
    std::string problem;
    std::vector<blockout::Skipped> failures;
    blockout_piece_stacks_apply(pieces, notes.surface, &problem, &failures);
    if (!problem.empty() || !failures.empty()) {
      error = path(owner) + " - " + (problem.empty() ? failures.front().why : problem);
      return false;
    }
    if (!blockout::build_surface(pieces, settings, notes.surface, *mesh, faces, report, slots)) {
      error = path(owner) + " - " + (report.why.empty() ? "Could not build this surface." : report.why);
      return false;
    }
    for (const auto &skip : report.skipped) {
      auto *bad = owner.scene->find(blockout_piece_owner(skip.id));
      error = path(bad ? *bad : owner) + " - " + skip.why;
      return false;
    }
    return true;
  }

  void assign(GameObject &dest, Blockout &block, bool update) {
    auto *filter = dest.mesh_filter();
    if (!filter) filter = dest.add<MeshFilter>();
    filter->mesh = mesh;
    auto *renderer = dest.mesh_renderer();
    if (!renderer) renderer = dest.add<MeshRenderer>();
    const bool plain = slots.empty() || (slots.size() == 1 && slots[0].empty());
    if (plain && !block.slots_set) return;
    const auto previous = renderer->materials;
    renderer->materials.clear();
    if (plain) return;
    for (const auto &slot : slots) {
      if (slot.compare(0, 9, "#section/") == 0) {
        renderer->materials.push_back(blockout::section_material(block.owner ? *block.owner : dest, slot));
        continue;
      }
      auto i = std::find_if(previous.begin(), previous.end(), [&](const MaterialPtr &m) {
        return m && m->asset_path == slot;
      });
      renderer->materials.push_back(slot.empty() ? nullptr : i == previous.end() ? material_asset(slot) : *i);
    }
    if (update) block.slots_set = true;
  }
};

bool isolate_piece(GameObject &owner, GameObject &part, Surface &out, std::string &error) {
  // Snapshot just this component. Temporarily suppressing sibling contributions also keeps
  // generated architectural parts and modifier stack indices in the same order.
  std::vector<const GameObject *> items;
  blockout_piece_objects(owner, items);
  std::vector<BlockoutPiece *> hidden;
  for (auto *item : items) {
    if (item != &part) {
      auto *piece = owner.scene->find(item->id)->get<BlockoutPiece>();
      piece->enabled = false;
      hidden.push_back(piece);
    }
  }
  blockout_snapshot(owner, out.pieces, out.settings, &out.notes);
  for (auto *piece : hidden) piece->enabled = true;
  auto *bp = part.get<BlockoutPiece>();
  const bool negative = bp->opening || (!bp->is_room() && bp->operation != 0);
  if (negative) {
    for (auto &p : out.pieces) p.op = blockout::Op::Add;
    for (auto &s : out.notes.surface.pieces)
      if (!s.materials[kClassCut].empty()) s.materials[kClassSolid] = s.materials[kClassCut];
  }
  if (!out.build(owner, error)) return false;
  if (!out.mesh->face_count()) return error = path(part) + " has no extractable surface.", false;

  // The build uses host-space thickness and UVs. Store its result in the piece's own
  // frame so the mesh can be a sibling even when a rotated parent has non-uniform scale.
  const Mat4 matrix = blockout_piece_matrix(part, owner);
  const auto *m = matrix.m;
  const float det = m[0] * (m[5]*m[10] - m[6]*m[9]) - m[4] * (m[1]*m[10] - m[2]*m[9]) +
                    m[8] * (m[1]*m[6] - m[2]*m[5]);
  if (!finite_bits(det) || std::fabs(det) < 1e-30f) return error = path(part) + " has a singular transform.", false;
  const Mat4 inverse = matrix.inverse();
  for (auto &v : out.mesh->positions) {
    v = inverse.point(v);
    if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return error = path(part) + " has invalid coordinates.", false;
  }
  if (det < 0) meshops::flip_normals(*out.mesh);
  out.mesh->touch();
  return true;
}

GameObject *extract_one(Scene &scene, GameObject &part, GameObject &owner, bool keep_cutting,
                        std::vector<std::string> &details, std::string &error) {
  auto *bp = part.get<BlockoutPiece>();
  if (!bp->enabled || !part.active_in_hierarchy() || part.blockout_peer || owner.blockout_peer ||
      bp->mesh_object == "<Linked cutter>" || !owner.get<Blockout>() || !owner.get<Blockout>()->enabled ||
      part.mesh_filter()) {
    error = path(part) + " - select an active, unlinked Blockout piece.";
    return nullptr;
  }
  Surface surface;
  if (!isolate_piece(owner, part, surface, error)) return nullptr;
  GameObject *mesh = scene.create(part.name + " Mesh", part.parent);
  mesh->set_local(part.local());
  if (owner.mesh_renderer()) {
    auto *copy = static_cast<MeshRenderer *>(mesh->add_component(owner.mesh_renderer()->clone()));
    copy->mesh_maps.clear();
    copy->mesh_maps_key.clear();
  }
  surface.assign(*mesh, *owner.get<Blockout>(), false);
  part.blockout_peer = mesh->id;
  mesh->blockout_peer = part.id;
  if (!blockout_pair::show(scene, part, false)) {
    error = path(part) + " could not switch to its editable mesh.";
    return nullptr;
  }
  if (part.children.empty()) {
    if (auto *collider = part.get<ColliderComponent>()) {
      auto *copy = static_cast<ColliderComponent *>(mesh->add_component(collider->clone()));
      if (copy->prior_shape == -2) copy->prior_shape = -1;
    }
  }
  // Put a live cutter at its old position in the ordered CSG sequence.
  auto &siblings = part.parent->children;
  auto place = std::find(siblings.begin(), siblings.end(), &part);
  scene.set_parent(mesh, part.parent, int(place - siblings.begin()), false);
  const bool cutter = bp->opening || (!bp->is_room() && bp->operation == 1);
  if (keep_cutting && cutter) {
    // Child placement follows the edited mesh. The source lookup is by parent, so
    // renaming the mesh or giving another object the same name cannot redirect the cut.
    auto *proxy = scene.create("Live cut", mesh)->add<BlockoutPiece>();
    proxy->shape = int(blockout::Shape::Mesh);
    proxy->operation = int(blockout::Op::Subtract);
    proxy->mesh_object = "<Linked cutter>";
    proxy->material[kClassCut] = bp->material[kClassCut];
    proxy->texture_scale = bp->texture_scale;
    details.push_back(path(part) + " continues cutting " + path(owner));
  } else {
    details.push_back(path(part) + (cutter ? " becomes a solid. The opening may close." : " becomes a linked mesh."));
  }
  return mesh;
}

// The linked mesh sits directly under its evaluator. Keep the source at its
// original position in the ordered CSG walk, even below a transformed parent.
GameObject *link_surface_group(Scene &scene, GameObject &owner, const std::vector<GameObject *> &pieces,
                       std::vector<std::string> &details, std::string &error) {
  auto *parent = pieces.front()->parent;
  for (auto *part : pieces) {
    if (part->blockout_peer || part->mesh_filter() || !part->active_in_hierarchy() ||
        !part->get<BlockoutPiece>()->enabled || part->get<Camera>() || part->get<Light>())
      return error = path(*part) + " - select an active, unlinked piece without attached lights or cameras.", nullptr;
    std::vector<GameObject *> nested = part->children;
    while (!nested.empty()) {
      auto *child = nested.back();
      nested.pop_back();
      if (child->blockout_peer)
        return error = path(*child) + " already belongs to a linked mesh.", nullptr;
      if (!child->active) continue;
      if ((!child->get<BlockoutLeaf>() && !child->get<BlockoutPiece>()) || child->get<Camera>() || child->get<Light>())
        return error = path(*child) + " - move this attachment outside the piece before conversion.", nullptr;
      nested.insert(nested.end(), child->children.begin(), child->children.end());
    }
    for (auto *a = part->parent; a && a != &owner; a = a->parent)
      if (a->blockout_peer) return error = path(*a) + " already has a linked mesh.", nullptr;
  }
  const auto &siblings = parent->children;
  const int index = int(std::find(siblings.begin(), siblings.end(), pieces.front()) - siblings.begin());
  const auto name = pieces.size() == 1 ? pieces.front()->name : parent == &owner ? "Joined Pieces" : parent->name;
  auto *group = scene.create(name + " Source", parent);
  scene.set_parent(group, parent, index, false);
  for (auto *part : pieces) scene.set_parent(part, group, -1, false);
  auto *peer = scene.create(name + " Mesh", &owner);
  peer->add<MeshFilter>()->mesh.reset();
  if (auto *renderer = owner.mesh_renderer()) {
    auto *copy = static_cast<MeshRenderer *>(peer->add_component(renderer->clone()));
    copy->mesh_maps.clear();
    copy->mesh_maps_key.clear();
  } else peer->add<MeshRenderer>();
  // Only an explicit mesh collider follows the triangles. A primitive or
  // compound stays on its original owner so its volume is never duplicated.
  const auto *collider = owner.get<ColliderComponent>();
  if (collider && collider->enabled && collider->shape == int(ColliderShape::Mesh)) {
    auto *copy = static_cast<ColliderComponent *>(peer->add_component(collider->clone()));
    copy->prior_shape = -1;
  }
  peer->blockout_peer = group->id;
  group->blockout_peer = peer->id;
  group->active = false;
  details.push_back(path(*peer) + " shares the finished surface with " + path(owner));
  return peer;
}

GameObject *finish_surfaces(Scene &scene, const std::vector<GameObject *> &pieces,
                          std::vector<std::string> &details, std::string &error) {
  std::unordered_set<GameObject *> selected(pieces.begin(), pieces.end()), parents;
  std::vector<GameObject *> owners, ordered_parents;
  GameObject *first = nullptr;
  for (auto *part : pieces) {
    auto *owner = blockout_of_piece(*part);
    if (!owner || owner->blockout_peer || !owner->active_in_hierarchy() || !owner->get<Blockout>()->enabled)
      return error = path(*part) + " needs an active, unlinked Blockout.", nullptr;
    if (!parents.insert(part->parent).second) continue;
    if (std::find(owners.begin(), owners.end(), owner) == owners.end()) owners.push_back(owner);
    ordered_parents.push_back(part->parent);
  }
  // Never move a selected piece across an intervening CSG operation.
  for (auto *parent : ordered_parents) {
    auto *owner = parent->get<Blockout>() ? parent : blockout_of_piece(*parent);
    const auto siblings = parent->children;
    std::vector<GameObject *> run;
    for (size_t i = 0; i <= siblings.size(); ++i) {
      if (i < siblings.size() && selected.count(siblings[i])) { run.push_back(siblings[i]); continue; }
      if (run.empty()) continue;
      auto *peer = link_surface_group(scene, *owner, run, details, error);
      if (!peer) return nullptr;
      if (!first) first = peer;
      run.clear();
    }
  }
  for (auto *owner : owners)
    if (!rebuild_blockout_preview(*owner, error)) return nullptr;
  return first;
}

bool collect_partitions(GameObject &parent, GameObject &owner, std::vector<blockout_pair::Pair> &pairs,
                        std::unordered_map<uint64_t, int> &routes, std::string &error) {
  for (auto *child : parent.children) {
    if (child->get<Blockout>()) continue;
    if (!blockout_partition_group(*child)) {
      if (child->active && !child->children.empty() && !collect_partitions(*child, owner, pairs, routes, error)) return false;
      continue;
    }
    auto pair = blockout_pair::resolve(*owner.scene, *child);
    if (!pair.mesh || pair.mesh->parent != &owner)
      return error = path(*child) + " - restore the linked mesh under " + path(owner), false;
    if (!pair.mesh->active) continue;
    const auto matrix = pair.mesh->local_matrix();
    const auto id = Mat4::identity();
    for (int k = 0; k < 16; ++k)
      if (matrix.m[k] != id.m[k]) return error = path(*pair.mesh) + " - restore the linked mesh transform before updating.", false;
    pairs.push_back(pair);
    std::vector<const GameObject *> pieces;
    blockout_piece_objects(*child, pieces);
    for (const auto *piece : pieces) routes.emplace(piece->id, int(pairs.size()));
  }
  return true;
}
}  // namespace

bool partition_blockout_surface(GameObject &owner, MeshPtr &mesh, blockout::Faces &faces,
                                const std::vector<std::string> &slots, std::string &error) {
  std::vector<blockout_pair::Pair> pairs;
  std::unordered_map<uint64_t, int> routes;
  if (!collect_partitions(owner, owner, pairs, routes, error)) return false;
  if (pairs.empty()) return true;

  const size_t n = mesh->face_count();
  if (n != faces.piece.size() || n != faces.side.size() || n != faces.flat.size())
    return error = path(owner) + " cannot identify every shared face.", false;
  // Partition the final polygons once. Running the boolean twice would close
  // openings where another room or a cutter crosses the selection boundary.
  std::vector<int> parts(n);
  std::vector<blockout::Faces> origins(pairs.size()+1);
  std::vector<size_t> offset(n);
  for (size_t f = 0; f < n; ++f) {
    const auto piece = blockout_piece_owner(faces.piece[f]);
    const auto route = routes.find(piece);
    if (route == routes.end()) {
      auto *source = owner.scene->find(piece);
      if (!source || !source->get<BlockoutPiece>() || blockout_of_piece(*source) != &owner)
        return error = path(owner) + " cannot identify the source of a shared face.", false;
      routes.emplace(piece, 0);
    } else parts[f] = route->second;
    auto &out = origins[parts[f]];
    offset[f] = out.piece.size();
    out.piece.push_back(faces.piece[f]);
    out.side.push_back(faces.side[f]);
    out.flat.push_back(faces.flat[f]);
  }
  for (const auto &r : faces.field_operands) {
    if (!r.count) continue;
    if (r.first >= n || r.count > n - r.first) return error = path(owner) + " has invalid operand ranges.", false;
    const auto end = r.first + r.count - 1;
    if (parts[r.first] != parts[end] || offset[end] != offset[r.first]+r.count-1)
      return error = path(owner) + " cannot split a shared field operand.", false;
    origins[parts[r.first]].field_operands.push_back({r.piece, offset[r.first], r.count});
  }
  auto split = meshops::split_by_part(*mesh, parts, origins.size());
  std::vector<MeshPtr> candidates;
  for (size_t i = 0; i < pairs.size(); ++i) {
    auto &pair = pairs[i];
    if (!split[i+1].face_count()) return error = path(*pair.source) + " has no identifiable finished faces.", false;
    const auto &labels = origins[i+1];
    // A topology-changing section modifier can substitute one fallback ID
    // for every face. Curved unsectioned pieces may legitimately have no flat sides.
    if (std::all_of(labels.side.begin(), labels.side.end(), [](uint32_t side) { return side == blockout::kSideBlend; })) {
      for (auto *a = pair.source->parent; a && a != &owner; a = a->parent)
        if (a->get<BlockoutSection>()) return error = path(*a) + " has no reliable side labels. Check its modifiers.", false;
    }
    auto candidate = std::make_shared<Mesh>(std::move(split[i+1]));
    const bool initial = !pair.mesh->mesh_filter()->mesh;
    if (!seam::stage_partition(*pair.source, *pair.mesh, candidate, origins[i+1], initial, error)) return false;
    candidates.push_back(std::move(candidate));
  }
  // Publish only when every adjacent section accepts the same revision.
  for (size_t i = 0; i < pairs.size(); ++i) {
    auto &peer = *pairs[i].mesh;
    // Keep inherited slot lists in step with the evaluator. Artist overrides
    // belong to the editable mesh and must not be replaced on a rebuild.
    auto *renderer = peer.mesh_renderer();
    auto *source = owner.mesh_renderer();
    const bool inherited = renderer && source && renderer->materials == source->materials;
    if (!peer.mesh_filter()->mesh || inherited) {
      Surface initial;
      initial.slots = slots;
      initial.mesh = candidates[i];
      initial.assign(peer, *owner.get<Blockout>(), false);
    } else peer.mesh_filter()->mesh = candidates[i];
    seam::accept_partition(peer, candidates[i]);
  }
  mesh = std::make_shared<Mesh>(std::move(split.front()));
  faces = std::move(origins.front());
  return true;
}

bool rebuild_blockout_preview(GameObject &owner, std::string &error) {
  auto *block = owner.get<Blockout>();
  if (!block || !block->enabled || !owner.scene) return error = path(owner) + " is not an editable Blockout.", false;
  Surface surface;
  blockout_snapshot(owner, surface.pieces, surface.settings, &surface.notes);
  if (!surface.build(owner, error)) return false;
  if (!partition_blockout_surface(owner, surface.mesh, surface.faces, surface.slots, error)) return false;
  surface.assign(owner, *block, true);
  blockout::land_section_colliders(owner, surface.pieces);
  auto &state = block->state;
  state.hash = state.faces_hash = surface.hash;
  state.hash_valid = true;
  state.faces = std::move(surface.faces);
  state.faces_mesh = surface.mesh.get();
  state.faces_version = surface.mesh->version;
  state.status = {};
  state.status.built = true;
  state.status.faces = surface.mesh->face_count();
  state.status.used = state.status.pieces = blockout_user_piece_count(surface.pieces);
  state.status.clusters = surface.report.clusters.size();
  state.refused.clear();
  state.window_fits = std::move(surface.notes.window_fits);
  state.swing_cuts = std::move(surface.notes.swing_cuts);
  state.cache.reset();
  return true;
}

GameObject *extract_blockout_pieces(Scene &scene, const std::vector<uint64_t> &selected,
                                    bool finished, bool keep_cutting,
                                    std::vector<std::string> &details, std::string &error) {
  error.clear();
  GameObject *first = nullptr;
  std::vector<uint64_t> whole;
  std::vector<GameObject *> individual;
  std::vector<uint64_t> expanded = selected;
  std::unordered_set<uint64_t> groups;
  for (size_t i = 0; i < expanded.size(); ++i) {
    auto *g = scene.find(expanded[i]);
    if (!g) continue;
    if (g->get<BlockoutLeaf>() && g->parent && g->parent->get<BlockoutPiece>()) expanded[i] = g->parent->id;
    if (g->components.empty() && !g->children.empty() && groups.insert(g->id).second)
      for (auto *child : g->children) {
        if (child->get<BlockoutPiece>() || child->get<Blockout>() || (child->components.empty() && !child->children.empty()))
          expanded.push_back(child->id);
        else details.push_back("Excluded " + path(*child));
      }
  }
  std::unordered_set<uint64_t> ids(expanded.begin(), expanded.end()), seen;
  for (auto id : expanded) {
    if (groups.count(id)) continue;
    if (!seen.insert(id).second) continue;
    auto *g = scene.find(id);
    if (!g) return error = "Selection changed. Preview again.", nullptr;
    auto *nearest = g->get<BlockoutPiece>() ? blockout_of_piece(*g) : nullptr;
    if (nearest && ids.count(nearest->id)) continue;
    // Showing the source exposes its handles, not a second conversion target.
    for (auto *a = g->parent; nearest && a && a != nearest; a = a->parent)
      if (blockout_partition_group(*a))
        return error = path(*g) + " already belongs to " + path(*a) + ". Show its editable mesh.", nullptr;
    if (!finished && g->get<BlockoutPiece>()) individual.push_back(g);
    else whole.push_back(id);
  }
  if (finished && !whole.empty()) {
    std::vector<GameObject *> pieces;
    for (auto id : whole) {
      auto *g = scene.find(id);
      auto *piece = g->get<BlockoutPiece>();
      if (piece && !piece->opening && (piece->is_room() || piece->operation == int(blockout::Op::Add)))
        pieces.push_back(g);
    }
    if (!pieces.empty()) {
      // Subtractive inputs keep cutting the common surface. They have no
      // independent positive output to publish alongside the selected rooms.
      for (auto id : whole) {
        auto *g = scene.find(id);
        auto *piece = g->get<BlockoutPiece>();
        if (!piece) return error = path(*g) + " - convert whole Blockouts separately from individual pieces.", nullptr;
        if (piece->opening || (!piece->is_room() && piece->operation != int(blockout::Op::Add)))
          details.push_back(path(*g) + " remains a shared cutting input.");
      }
      // A selected parent already owns its nested pieces. Never create a
      // second hidden pair for one of its children.
      pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [&](const GameObject *piece) {
        for (auto *a = piece->parent; a && !a->get<Blockout>(); a = a->parent)
          if (a->get<BlockoutPiece>() && ids.count(a->id)) return true;
        return false;
      }), pieces.end());
      return finish_surfaces(scene, pieces, details, error);
    }
  }
  std::unordered_set<GameObject *> rebuild;
  for (auto *piece : individual) {
    auto *owner = blockout_of_piece(*piece);
    if (!owner) return error = path(*piece) + " has no editable Blockout.", nullptr;
    auto *mesh = extract_one(scene, *piece, *owner, keep_cutting, details, error);
    if (!mesh) return nullptr;
    if (!first) first = mesh;
    rebuild.insert(owner);
  }
  for (auto *owner : rebuild)
    if (!rebuild_blockout_preview(*owner, error)) return nullptr;
  if (!whole.empty()) {
    auto chosen = prepare_blockout_selection(scene, whole, false, true, true);
    details.insert(details.end(), chosen.details.begin(), chosen.details.end());
    if (!chosen.conflicts.empty()) return error = chosen.conflicts.front(), nullptr;
    for (auto id : chosen.remaining) {
      auto *remaining = scene.find(id);
      if (!remaining || !rebuild_blockout_preview(*remaining, error)) return nullptr;
    }
    for (auto id : chosen.owners) {
      auto *root = scene.find(id);
      if (!root || !rebuild_blockout_preview(*root, error)) return nullptr;
      auto *mesh = blockout_pair::convert(scene, *root);
      if (!mesh) return error = path(*root) + " cannot produce a complete linked surface.", nullptr;
      if (!first) first = mesh;
      details.push_back(path(*root) + " becomes a linked mesh with its finished surface.");
    }
  }
  if (!first) error = "Select at least one editable Blockout or piece.";
  return first;
}
}  // namespace bl
