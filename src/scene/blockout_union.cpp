// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_union.h"
#include "blockout_compound.h"
#include "blockout_object.h"

#include <algorithm>
#include <unordered_map>
#include <utility>

namespace bl {

struct BlockoutUnion {
  struct Input {
    uint64_t id, hash, version, deform;
    Mat4 world;
    std::shared_ptr<const Mesh> mesh;
    std::vector<MaterialPtr> slots;
  };
  uint64_t serial;
  std::vector<uint64_t> selected;
  std::vector<Input> inputs;
  MeshPtr result;
  std::vector<MaterialPtr> materials;
};

namespace {

bool capture(const GameObject &g, BlockoutUnion::Input &input) {
  const Blockout &b = *g.get<Blockout>();
  const BlockoutState &s = b.state;
  const MeshFilter *mf = g.mesh_filter();
  const MeshRenderer *mr = g.mesh_renderer();
  if (!g.active_in_hierarchy() || !b.enabled || !mf || !mf->enabled || !mf->mesh || !mr || !mr->enabled ||
      !s.hash_valid || s.hash != s.faces_hash || s.faces_mesh != mf->mesh.get() || s.faces_version != mf->mesh->version ||
      !s.status.refusal.empty() || !s.status.skipped.empty() || !s.status.stack_failures.empty()) return false;

  // A piece can have changed since the last successful landing, even before the next job starts.
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(g, pieces, settings, &notes);
  if (pieces.empty() || !notes.refused.empty() || blockout_snapshot_hash(pieces, settings, &notes) != s.hash) return false;
  // Disabling the owner releases its piece-source suppression. An external
  // reference would suddenly appear beside the union on the next editor walk.
  if (!notes.sources.empty()) return false;
  auto mesh = g.evaluated_mesh_shared();
  if (!mesh || g.evaluation_pending(0)) return false;
  input = {g.id, s.hash, mesh->version, mesh->deform_version, g.world_matrix(), mesh, mr->materials};
  return true;
}

bool unchanged(const GameObject &g, const BlockoutUnion::Input &old) {
  BlockoutUnion::Input now;
  return capture(g, now) && now.id == old.id && now.hash == old.hash && now.mesh == old.mesh &&
         now.version == old.version && now.deform == old.deform && now.slots == old.slots &&
         std::equal(now.world.m, now.world.m + 16, old.world.m);
}

// Check offsets and indices before the solver triangulates. Check opposite edge uses
// as well as volume so a missing panel or a single reversed face cannot pass.
bool solid(const Mesh &m, size_t slots) {
  if (m.positions.empty() || m.face_offsets.size() < 2 || m.face_offsets.front() != 0 ||
      m.face_offsets.back() != m.corner_verts.size() || (!m.uvs.empty() && !m.has_uvs()) ||
      (!m.face_material.empty() && m.face_material.size() != m.face_count())) return false;
  for (Vec3 p : m.positions)
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return false;
  for (Vec2 t : m.uvs)
    if (!finite_bits(t.x) || !finite_bits(t.y)) return false;
  for (uint32_t v : m.corner_verts)
    if (v >= m.positions.size()) return false;

  std::unordered_map<uint64_t, int> directions;
  double volume = 0;
  const Vec3 origin = m.positions.front();
  for (size_t f = 0; f < m.face_count(); ++f) {
    const size_t start = m.face_offsets[f], end = m.face_offsets[f + 1];
    if (end < start + 3 || end > m.corner_verts.size() || size_t(m.material_of(f)) >= slots) return false;
    const Vec3 base = m.positions[m.corner_verts[start]];
    Vec3 area(0);
    for (size_t k = start; k < end; ++k) {
      const uint32_t a = m.corner_verts[k], b = m.corner_verts[k + 1 == end ? start : k + 1];
      if (a == b) return false;
      const int sign = a < b ? 1 : -1;
      auto entry = directions.emplace(Mesh::edge_key(a, b), sign);
      if (!entry.second && entry.first->second != -sign) return false;
      if (!entry.second) entry.first->second = 0;
      area += cross(m.positions[a] - base, m.positions[b] - base);
    }
    if (dot(area, area) == 0) return false;
    volume += dot(base - origin, area);
  }
  if (!finite_bits(volume) || volume <= 0) return false;
  for (const auto &edge : directions)
    if (edge.second != 0) return false;
  return true;
}

bool operand(const BlockoutUnion::Input &input, Vec3 origin, std::vector<MaterialPtr> &materials, Mesh &mesh) {
  const size_t first = materials.size();
  materials.insert(materials.end(), input.slots.begin(), input.slots.end());
  if (input.slots.empty()) materials.push_back(nullptr);
  mesh = *input.mesh;
  if (!solid(mesh, materials.size() - first)) return false;
  Mat4 frame = input.world;
  const float det = dot(frame.column(0), cross(frame.column(1), frame.column(2)));
  if (!finite_bits(det) || det == 0) return false;
  for (int i = 0; i < 3; ++i) frame.at(i, 3) -= origin[i];
  for (Vec3 &p : mesh.positions) p = frame.point(p);
  if (det < 0) meshops::flip_normals(mesh);
  mesh.face_material.resize(mesh.face_count());
  for (auto &slot : mesh.face_material) slot += (int32_t)first;
  mesh.touch();
  return solid(mesh, materials.size());
}

}  // namespace

std::shared_ptr<BlockoutUnion> blockout_union_prepare(const Scene &scene, const std::vector<uint64_t> &selected,
                                                      std::string &error) {
  std::vector<GameObject *> roots;
  if (!blockout_combine_selection(scene, selected, roots, error)) return nullptr;
  if (!meshops::boolean_available()) {
    error = "Boolean union needs Blender's libraries (Manifold).";
    return nullptr;
  }
  auto job = std::make_shared<BlockoutUnion>();
  job->serial = scene.serial;
  job->selected = selected;
  for (GameObject *root : roots) {
    if (!capture(*root, job->inputs.emplace_back())) {
      error = "Boolean union needs an active, up-to-date Blockout without skipped pieces or external mesh sources: " + root->name;
      return nullptr;
    }
  }
  return job;
}

bool blockout_union_build(BlockoutUnion &job, std::string &error) {
  error.clear();
  job.result.reset();
  job.materials.clear();
  const Vec3 origin = job.inputs.front().world.translation();
  MeshPtr result;
  MeshCopyBare bare;  // Render caches on the shared inputs belong to the editor thread.
  for (const auto &input : job.inputs) {
    Mesh next;
    if (!operand(input, origin, job.materials, next)) {
      error = "Boolean union needs closed, outward-facing solids with valid material slots.";
      return false;
    }
    if (!result) {
      result = std::make_shared<Mesh>(std::move(next));
      continue;
    }
    if (!meshops::boolean_op(*result, next, Mat4::identity(), meshops::BooleanOp::Union, &error)) return false;
    if (!solid(*result, job.materials.size())) {
      error = "Boolean union did not produce a closed solid.";
      return false;
    }
  }
  job.result = std::move(result);
  return true;
}

GameObject *blockout_union_apply(Scene &scene, BlockoutUnion &job, const std::string &name, std::string &error) {
  std::vector<GameObject *> roots;
  if (!job.result || scene.serial != job.serial || !blockout_combine_selection(scene, job.selected, roots, error) ||
      roots.size() != job.inputs.size()) {
    error = "Boolean union has no current result.";
    return nullptr;
  }
  for (size_t i = 0; i < roots.size(); ++i) {
    if (!unchanged(*roots[i], job.inputs[i])) {
      error = "A Blockout changed during Boolean union. Try again.";
      return nullptr;
    }
  }

  // All refusals precede the first scene change. Leave the backup hierarchy intact.
  GameObject *out = scene.create(name.empty() ? "Boolean Union" : name);
  out->set_local_position(job.inputs.front().world.translation());
  job.result->name = out->name;
  out->add<MeshFilter>()->mesh = std::move(job.result);
  out->add<MeshRenderer>()->materials = std::move(job.materials);
  for (GameObject *root : roots) root->active = false;
  return out;
}

}  // namespace bl
