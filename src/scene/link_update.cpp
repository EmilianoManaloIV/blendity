// SPDX-License-Identifier: GPL-2.0-or-later
#include "link_update.h"
#include "blockout_pair.h"
#include "blockout_partition.h"
#include "lod.h"

#include <algorithm>
#include <cstring>
#include <map>

#include "../editor/artist126/mesh/a126_mesh_changes.h"
#include "../editor/artist126/mesh/a126_mesh_channels.h"

namespace bl::link_update {

std::string source(uint64_t owner) {
  // Same persistent token as ll125's IdentityUpdate. A Mesh::uid changes on copy.
  return owner && owner <= 9007199254740991ULL ? "mesh_" + std::to_string(owner) : std::string{};
}

uint64_t placement(const GameObject &member) {
  // Hidden input pieces still participate in CSG, but must never be detached
  // into live root objects when their carrier is represented by its mesh.
  // A protected destination retains omitted nodes. Keep real attachments in
  // the inventory so capture() explicitly deactivates them on a side switch.
  const bool marker = member.components.empty() ||
                      (member.components.size() == 1 && member.get<BlockoutPiece>());
  for (auto *p = marker ? member.parent : nullptr; p; p = p->parent)
    if (p->blockout_peer && (blockout_partition_group(*p) || p->get<Blockout>()) &&
        (!p->active || (p->scene && !blockout_pair::export_owner(*p->scene, *p)))) return 0;
  if (!member.blockout_peer || !member.scene) return member.id;
  const auto *owner = blockout_pair::export_owner(*member.scene, member);
  return owner ? owner->id : 0;
}

GameObject *visible(const Scene &scene, uint64_t id) {
  GameObject *member = scene.find(id);
  if (!member) return nullptr;
  if (placement(*member) == id) return member;
  if (!member->blockout_peer) return nullptr;
  auto *peer = scene.find(member->blockout_peer);
  return peer && placement(*peer) == id ? peer : nullptr;
}

Routes routes(const Scene &scene, const artist126::settings::Store &settings,
              const link_identity::Scope &scope, const Routes &previous) {
  Routes result;
  // Placement-specific lightmap attachments, rigs and evaluated modifiers
  // cannot safely borrow the source's static resource.
  using Group = std::pair<int, uint32_t>;
  std::unordered_map<const Mesh *, std::map<Group, std::vector<uint64_t>>> groups;
  scene.for_each_ordered([&](GameObject &g, int) {
    const auto *filter = g.mesh_filter();
    if (!filter || !filter->mesh) return;
    const uint64_t id = placement(g);
    if (!id) return;
    const auto mode = link_instances::requested(settings, scope, {scope, std::to_string(id), "mesh", source(id)});
    if (!mode) return;
    Route &route = result[id];
    route.member = g.id;
    route.mode = *mode;
    route.owners.fill(id);
    const auto *renderer = g.mesh_renderer();
    const auto *mesh = filter->mesh.get();
    if (!renderer || renderer->contribute_gi || !mesh->shape_keys.empty() || lod_deforms(g) ||
        g.evaluated_mesh(0) != mesh || mesh->face_offsets.size() < 2) return;
    groups[mesh][{0, 0}].push_back(id);
    const auto *lod = g.get<LODGroupComponent>();
    if (!lod || !lod->enabled) return;
    for (int level = 1; level < std::min(lod->levels, int(LODGroupComponent::kMax)); ++level) {
      uint32_t bits;
      std::memcpy(&bits, &lod->ratio[level], sizeof(bits));
      groups[mesh][{level, bits}].push_back(id);
    }
  });
  for (const auto &entry : groups) {
    for (const auto &[key, ids] : entry.second) {
      uint64_t owner = 0;
      for (uint64_t id : ids)
        if (result.at(id).mode == link_instances::Mode::Follow && (!owner || id < owner)) owner = id;
      for (uint64_t id : ids) {
        auto &route = result.at(id);
        const auto old = previous.find(id);
        // Detach from the actual old binding before a new owner can write.
        if (route.mode != link_instances::Mode::Follow && old != previous.end() &&
            result.count(old->second.owners[key.first]))
          route.owners[key.first] = old->second.owners[key.first];
        else if (owner) route.owners[key.first] = owner;
      }
    }
  }
  return result;
}

std::string frame(const std::string &line, const Route &route, int level) {
  if (level < 0 || size_t(level) >= route.owners.size()) return {};
  const auto token = source(route.owners[level]);
  if (token.empty() || line.size() < 3 || line.back() != '}') return {};
  return line.substr(0, line.size() - 1) + R"(,"meshSource":")" + token +
         R"(","instanceMode":")" + link_instances::name(route.mode) + R"("})";
}

bool valid_geometry(const Mesh &mesh) {
  return artist126::mesh::valid_geometry(mesh) && mesh.face_count() &&
         artist126::mesh::valid_corner_uv(mesh, nullptr) &&
         (mesh.face_smooth.empty() || mesh.face_smooth.size() == mesh.face_count());
}

namespace {

// A static import must not silently discard an edit, a rig or custom layers.
bool static_resource(const Mesh &m) {
  return !m.skin_pose && m.vertex_groups.empty() && m.shape_keys.empty() && m.edit_basis.empty() &&
         m.edit_shape.empty() && m.sculpt_mask.empty() && m.color_attributes.empty() &&
         m.loose_edges.empty() && m.seams.empty() && m.sharp_edges.empty() && m.face_group.empty();
}

void commit(Mesh &live, Mesh &next) {
  // Swap only decoded channels. Assignment of Mesh would replace its uid.
  live.positions.swap(next.positions);
  live.face_offsets.swap(next.face_offsets);
  live.corner_verts.swap(next.corner_verts);
  live.uvs.swap(next.uvs);
  live.face_material.swap(next.face_material);
  live.custom_normals.swap(next.custom_normals);
  live.face_smooth.swap(next.face_smooth);
  live.smooth = next.smooth;
  live.smooth_angle = next.smooth_angle;
  live.touch();
}

}  // namespace

RevisionResult upsert(Destination destination, const link_identity::Scope &trusted,
                      const link_identity::Target &target, int level, const ChangeRecord &change,
                      const Mesh &incoming, const std::vector<Vec2> *uv1) {
  const auto keys = link_identity::keys(trusted, target, level);
  if (!keys || keys->level_mesh != change.stream || target.component != "mesh" ||
      target.asset.size() <= 5 || target.asset.compare(0, 5, "mesh_") != 0)
    return RevisionResult::Invalid;

  return destination.journal.apply(change, [&](const RecoveryRecord &) {
    Mesh &live = destination.mesh;
    if (!valid_geometry(incoming) || !static_resource(incoming) || !static_resource(live) ||
        &destination.uv1 == &live.uvs || !destination.slots) return false;
    for (int32_t slot : incoming.face_material)
      if (size_t(slot) >= destination.slots) return false;

    const bool keep_uv0 = incoming.uvs.empty() && !live.uvs.empty();
    const bool keep_uv1 = !uv1 && !destination.uv1.empty();
    if ((keep_uv0 || keep_uv1) && (incoming.face_offsets != live.face_offsets ||
                                   incoming.corner_verts != live.corner_verts)) return false;
    MeshCopyBare bare;
    Mesh next(incoming);
    if (keep_uv0) next.uvs = live.uvs;
    std::vector<Vec2> secondary = uv1 ? *uv1 : destination.uv1;
    if (!artist126::mesh::valid_corner_uv(next, uv1 || keep_uv1 ? &secondary : nullptr)) return false;

    commit(live, next);
    destination.uv1.swap(secondary);
    return true;
  });
}

}  // namespace bl::link_update
