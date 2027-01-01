// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../scene/blockout_extract.h"
#include "../scene/blockout_sections.h"
#include "../scene/material.h"
#include "../core/hash.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_set>

namespace bl {
namespace blockout_repair {

inline bool same_frame(const Mat4 &a, const Mat4 &b) {
  for (int i = 0; i < 16; ++i)
    if (!finite_bits(a.m[i]) || !finite_bits(b.m[i]) || std::fabs(a.m[i] - b.m[i]) > 0.00002f) return false;
  return true;
}

inline bool editable(const GameObject &g) {
  const auto *b = g.get<Blockout>();
  return b && b->enabled && g.active_in_hierarchy() && !g.blockout_peer && !g.get<BlockoutBaked>();
}

// Extraction names a section "owner / piece". A slash alone is insufficient:
// require generated section snapshots and surviving editable pieces as well.
inline std::string source_hint(const GameObject &g) {
  if (!editable(g) || g.children.size() < 2) return {};
  std::string hint;
  for (const auto *child : g.children) {
    const auto *section = child->get<BlockoutSection>();
    if (!section || !section->original || !section->original->face_count()) return {};
    const auto slash = child->name.rfind(" / ");
    if (slash == std::string::npos || !slash) return {};
    const auto prefix = child->name.substr(0, slash);
    if (!hint.empty() && hint != prefix) return {};
    hint = prefix;
    std::vector<const GameObject *> parts;
    blockout_piece_objects(*child, parts);
    if (parts.empty()) return {};
  }
  return hint;
}

inline bool eligible(const GameObject &candidate, const GameObject &source) {
  if (&candidate == &source || !editable(candidate)) return false;
  for (auto *p = candidate.parent; p; p = p->parent)
    if (p == &source) return false;
  for (auto *p = source.parent; p; p = p->parent)
    if (p == &candidate) return false;
  return true;
}

inline bool shared_frame(const GameObject &source, const GameObject &candidate) {
  const Mat4 frame = candidate.world_matrix();
  for (const auto *section : source.children)
    if (!same_frame(section->world_matrix(), frame)) return false;
  return true;
}

inline bool validate_inputs(Scene &scene, GameObject &source, GameObject &target, std::string &error) {
  const auto *filter = source.mesh_filter();
  const auto *renderer = source.mesh_renderer();
  if (!filter || !filter->enabled || !renderer || !renderer->enabled || source.components.size() != 3 ||
      !renderer->mesh_maps.empty() || !renderer->shape_weights.empty() || !renderer->edit_shape.empty()) {
    error = source.name + " has extra components or mesh edits. Review them before repairing.";
    return false;
  }
  for (auto *section : source.children) {
    if (section->components.size() != 1 || !section->active || section->blockout_peer ||
        !section->get<BlockoutSection>()->enabled) {
      error = section->name + " has attached data or is disabled. Review it before repairing.";
      return false;
    }
  }
  std::vector<GameObject *> pending = source.children;
  while (!pending.empty()) {
    auto *part = pending.back();
    pending.pop_back();
    const auto *piece = part->get<BlockoutPiece>();
    if (part->blockout_peer || part->get<Blockout>() || part->get<BlockoutBaked>() ||
        (piece && (!piece->cut_sections.empty() || piece->mesh_object == "<Linked cutter>"))) {
      error = part->name + " has a linked mesh, nested Blockout or explicit cut targets. Resolve those first.";
      return false;
    }
    pending.insert(pending.end(), part->children.begin(), part->children.end());
  }
  scene.for_each([&](GameObject &g) {
    const auto *part = g.get<BlockoutPiece>();
    const auto *modifier = g.get<BooleanModifier>();
    if ((part && part->mesh_object == source.name) || (modifier && modifier->object == source.name))
      error = g.name + " uses the detached mesh. Reassign its source before repairing.";
  });
  if (!error.empty()) return false;
  const auto *target_renderer = target.mesh_renderer();
  if (!target_renderer || !target_renderer->enabled || !target.mesh_filter() || !target.mesh_filter()->enabled) {
    error = target.name + " needs an enabled mesh and renderer.";
    return false;
  }
  // A group inherits the destination renderer. Do not silently change visibility or the bake.
  const auto &a = *renderer, &b = *target_renderer;
  if (a.cast_shadows != b.cast_shadows || a.receive_shadows != b.receive_shadows ||
      a.show_wireframe != b.show_wireframe || a.display_as != b.display_as ||
      a.show_in_renders != b.show_in_renders || a.contribute_gi != b.contribute_gi ||
      a.scale_in_lightmap != b.scale_in_lightmap || a.generate_lightmap_uvs != b.generate_lightmap_uvs ||
      a.receive_gi != b.receive_gi) {
    error = "Match the visibility, shadow and lighting settings of " + source.name + " and " + target.name + " before repair.";
    return false;
  }
  return true;
}

inline bool matches_rebuild(const Mesh &saved, const Mesh &generated) {
  if (blockout_mesh_hash(saved) == blockout_mesh_hash(generated)) return true;
  if (saved.positions.size() != generated.positions.size() || saved.uvs.size() != generated.uvs.size()) return false;
  // Centering an old join translates its finished vertices. Reassembling
  // the same sections after a reload can round that translation differently.
  for (size_t i = 0; i < saved.positions.size(); ++i)
    if (!(length(saved.positions[i] - generated.positions[i]) <= 0.00001f)) return false;
  for (size_t i = 0; i < saved.uvs.size(); ++i)
    if (!(std::fabs(saved.uvs[i].x - generated.uvs[i].x) <= 0.00001f &&
          std::fabs(saved.uvs[i].y - generated.uvs[i].y) <= 0.00001f)) return false;
  Mesh copy(saved);
  copy.positions = generated.positions;
  copy.uvs = generated.uvs;
  return blockout_mesh_hash(copy) == blockout_mesh_hash(generated);
}

inline bool rebuild_original(GameObject &g, std::string &error) {
  if (!g.mesh_filter() || !g.mesh_renderer()) {
    error = g.name + " needs a mesh filter and renderer.";
    return false;
  }
  const auto before = g.mesh_filter()->mesh;
  // Generated Blockouts do not reproduce custom vertex paint on rebuild.
  if (before && (!before->color_attributes.empty() || before->active_color >= 0 || before->render_color >= 0)) {
    error = g.name + " has vertex paint. Preserve the painted mesh separately before rebuilding.";
    return false;
  }
  const auto &state = g.get<Blockout>()->state;
  const bool edited = before && state.faces_mesh == before.get() && state.faces_version != before->version;
  if (edited) {
    error = g.name + " has manual mesh edits. Save them separately before rebuilding.";
    return false;
  }
  if (!rebuild_blockout_preview(g, error)) return false;
  const auto &after = g.mesh_filter()->mesh;
  if (before && before->face_count() && !matches_rebuild(*before, *after)) {
    error = g.name + " differs from its generated surface. Review or rebuild it before repairing.";
    return false;
  }
  return true;
}

struct Surface {
  AABB bounds;
  size_t faces = 0;
  std::unordered_set<MaterialPtr> materials;
  std::vector<uint64_t> polygons;
};

// Face indices and material slots are local to each renderer. Compare the
// pieces that contributed the faces, using world positions and material identity.
inline bool collect_surface(GameObject &owner, std::map<uint64_t, Surface> &out) {
  const auto &mesh = *owner.mesh_filter()->mesh;
  const auto &origins = owner.get<Blockout>()->state.faces.piece;
  const auto frame = owner.world_matrix();
  if (origins.size() != mesh.face_count()) return false;
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    auto &surface = out[blockout_piece_owner(origins[f])];
    surface.faces++;
    const auto &material = owner.mesh_renderer()->material(mesh.material_of(f));
    surface.materials.insert(material);
    // Compare individual faces as well as the bounds. A moved door can
    // leave the overall dimensions and polygon count exactly the same.
    auto key = hash_mix(kFnvBasis, mesh.face_size(f));
    key = hash_mix(key, mesh.smooth_of(f));
    key = fnv1a_str(material->asset_path.c_str(), key);
    for (size_t i = mesh.face_offsets[f]; i < mesh.face_offsets[f+1]; ++i) {
      const auto p = frame.point(mesh.positions[mesh.corner_verts[i]]);
      surface.bounds.add(p);
      key = mix_bytes(key, &p, sizeof(p));
      if (mesh.has_uvs()) key = mix_bytes(key, &mesh.uvs[i], sizeof(Vec2));
    }
    surface.polygons.push_back(key);
  }
  return true;
}

inline bool check_surface(Scene &scene, const std::map<uint64_t, Surface> &before,
                          const std::map<uint64_t, Surface> &after, std::vector<std::string> &details,
                          std::string &error) {
  for (const auto &[id, from] : before) {
    const auto it = after.find(id);
    const auto *g = scene.find(id);
    const auto name = g ? g->name : std::to_string(id);
    if (it == after.end() || it->second.materials != from.materials) {
      error = name + " would lose a surface or material. Check the destination and its cuts.";
      return false;
    }
    const auto &to = it->second;
    if (from.faces != to.faces || length(to.bounds.min - from.bounds.min) > .00002f ||
        length(to.bounds.max - from.bounds.max) > .00002f)
      details.push_back(name + " changes shape or face count. Check the preview for affected openings.");
    else if (from.polygons != to.polygons)
      details.push_back(name + " has different surface coordinates, UVs or face order. Review the preview.");
  }
  return true;
}

inline bool place(Scene &scene, GameObject &source, GameObject &target, std::string &error) {
  const auto &mesh = *source.mesh_filter()->mesh;
  const auto frame = source.world_matrix();
  const auto parent = target.world_matrix();
  const auto inverse = parent.inverse();
  AABB bounds;
  for (auto corner : mesh.corner_verts) bounds.add(frame.point(mesh.positions[corner]));
  if (!bounds.valid() || !same_frame(inverse * parent, Mat4::identity())) {
    error = "The repair needs a visible surface and an invertible destination transform.";
    return false;
  }
  const auto center = inverse.point(bounds.center());
  std::vector<Transform> frames;
  for (auto *section : source.children) {
    // A centered transform-only group preserves section IDs and any object
    // references. Reject a frame that would require dropping shear.
    const auto world = section->world_matrix();
    const auto local = inverse * world;
    auto t = transform_from_matrix(local);
    t.position = t.position - center;
    const auto rebuilt = Mat4::trs(t.position + center, t.rotation, t.scale);
    if (!same_frame(parent * rebuilt, world)) {
      error = section->name + " cannot keep its placement under this destination.";
      return false;
    }
    frames.push_back(t);
  }
  scene.set_parent(&source, &target, -1, false);
  Transform group;
  group.position = center;
  source.set_local(group);
  for (size_t i = 0; i < source.children.size(); ++i) {
    auto *section = source.children[i];
    section->set_local(frames[i]);
    section->remove_component(section->get<BlockoutSection>());
  }
  source.remove_component(source.mesh_renderer());
  source.remove_component(source.mesh_filter());
  source.remove_component(source.get<Blockout>());
  return true;
}

}  // namespace blockout_repair

inline bool detached_join(const GameObject &g) {
  return !blockout_repair::source_hint(g).empty();
}

inline std::vector<uint64_t> repair_targets(Scene &scene, GameObject &detached, std::string &reason) {
  using namespace blockout_repair;
  reason.clear();
  const auto hint = source_hint(detached);
  if (hint.empty()) return {};
  std::vector<std::pair<int, uint64_t>> ranked;
  scene.for_each([&](GameObject &g) {
    if (!eligible(g, detached)) return;
    const bool name = hint == g.name;
    const bool frame = shared_frame(detached, g);
    ranked.emplace_back(int(name) * 2 + int(frame), g.id);
  });
  std::stable_sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  if (!ranked.empty() && (ranked.size() == 1 || ranked[0].first > ranked[1].first)) {
    if (ranked.front().first == 3) reason = "The section names and their original frames match this Blockout.";
    if (ranked.front().first == 2) reason = "The section names suggest this Blockout. Check its placement.";
    if (ranked.front().first == 1) reason = "The section frames match this Blockout. Check its name.";
  }
  std::vector<uint64_t> ids;
  for (const auto &entry : ranked) ids.push_back(entry.second);
  return ids;
}

// Preview only. The caller discards the entire scene if validation fails.
inline GameObject *repair_join(Scene &copy, GameObject &detached, GameObject &target,
                               std::vector<std::string> &details, std::string &error) {
  using namespace blockout_repair;
  error.clear();
  if (detached.scene != &copy || target.scene != &copy || !detached_join(detached) || !eligible(target, detached)) {
    error = "Select a detached join and a separate editable destination Blockout.";
    return nullptr;
  }
  if (!validate_inputs(copy, detached, target, error)) return nullptr;
  if (!rebuild_original(detached, error) || !rebuild_original(target, error)) return nullptr;
  std::map<uint64_t, Surface> before, after;
  if (!collect_surface(detached, before) || !collect_surface(target, before)) {
    error = "The saved pieces do not have complete face origins.";
    return nullptr;
  }
  details.push_back(detached.name + " moves inside " + target.name + " as an editable group.");
  details.push_back("The destination will rebuild shared walls and openings. Review the highlighted surface.");
  if (!place(copy, detached, target, error) || !rebuild_blockout_preview(target, error)) return nullptr;
  if (!collect_surface(target, after)) {
    error = "The destination has incomplete face origins.";
    return nullptr;
  }
  if (!check_surface(copy, before, after, details, error)) return nullptr;
  return &detached;
}

}  // namespace bl
