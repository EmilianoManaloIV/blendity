// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_apply.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace bl::reference_apply {
namespace {

bool matches(const GameObject *object, const std::string &key)
{
  const auto *marker = object ? object->get<Marker>() : nullptr;
  return marker && marker->placement == key;
}

bool representable(const Mat4 &world, const Transform &t)
{
  const Mat4 trs = Mat4::trs(t.position, t.rotation, t.scale);
  for (int col = 0; col < 3; ++col) {
    const Vec3 axis = world.column(col);
    const float tolerance = 1e-6f * std::max({std::fabs(axis.x), std::fabs(axis.y), std::fabs(axis.z)});
    for (int row = 0; row < 3; ++row) {
      const float value = trs.at(row, col);
      if (!finite_bits(value) || std::fabs(value - world.at(row, col)) > tolerance) return false;
    }
  }
  return true;
}

// R2 has validated triangle indices and placed vertices. Preserve the local mesh for
// ordinary TRS. A rotated child of a nonuniform parent may require a sheared copy.
bool prepare(const reference_geometry::Geometry &geometry, MeshPtr &mesh, Transform &transform)
{
  mesh = geometry.mesh;
  if (!mesh || mesh->positions.empty() || mesh->face_offsets.size() < 2 ||
      geometry.placement.mesh.empty()) return false;
  const auto &world = geometry.placement.world;
  for (float value : world.m)
    if (!finite_bits(value)) return false;
  if (world.m[3] || world.m[7] || world.m[11] || world.m[15] != 1) return false;
  transform = transform_from_matrix(world);
  if (representable(world, transform)) return true;

  transform = Transform{};
  transform.position = world.translation();
  mesh_make_mutable(mesh);
  for (auto &point : mesh->positions) {
    point = world.dir(point);
    if (!finite_bits(point.x) || !finite_bits(point.y) || !finite_bits(point.z)) return false;
  }
  mesh->touch();
  return true;
}

}  // namespace

bool is_reference(const GameObject &object)
{
  return object.get<Marker>() != nullptr;
}

References::References(Scene &scene) : scene_(scene)
{
  // Reserve saved keys before loading checkpoints. Missing or ambiguous bindings
  // must never cause a second object to appear on the first reconnect.
  for (const auto &object : scene.objects()) {
    const auto *marker = object->get<Marker>();
    if (!marker || marker->placement.empty()) continue;
    auto [it, added] = bindings_.try_emplace(marker->placement, marker->placement);
    it->second.id = added ? object->id : 0;
  }
}

GameObject *References::find(const std::string &placement) const
{
  const auto it = bindings_.find(placement);
  if (it == bindings_.end() || !it->second.id) return nullptr;
  auto *object = scene_.find(it->second.id);
  return matches(object, placement) ? object : nullptr;
}

const RecoveryRecord *References::record(const std::string &placement) const
{
  const auto it = bindings_.find(placement);
  if (it == bindings_.end()) return nullptr;
  const auto &checkpoint = it->second.journal.record();
  return checkpoint ? &*checkpoint : nullptr;
}

bool References::load(uint64_t object_id, const RecoveryRecord &checkpoint, bool deleted)
{
  const auto &key = checkpoint.confirmed.stream;
  if (object_id) {
    auto *object = find(key);
    if (!object || object->id != object_id) return false;
  }
  else if (!deleted || bindings_.count(key)) return false;

  auto [it, added] = bindings_.try_emplace(key, key);
  if (!it->second.journal.load(checkpoint)) {
    if (added) bindings_.erase(it);
    return false;
  }
  it->second.deleted = deleted;
  return true;
}

bool References::write(Binding &binding, const reference_geometry::Geometry &geometry)
{
  const auto &key = geometry.placement.placement;
  auto *object = find(key);
  if (binding.id && (!object || object->parent || !object->mesh_filter() || !object->mesh_renderer()))
    return false;

  MeshPtr mesh;
  Transform transform;
  if (!prepare(geometry, mesh, transform)) return false;
  if (!object) {
    object = scene_.create("Engine Reference");
    object->add<Marker>()->placement = key;
    object->add<MeshFilter>();
    object->add<MeshRenderer>();
    binding.id = object->id;
  }
  object->mesh_filter()->mesh = std::move(mesh);
  object->set_local(transform);
  return true;
}

RevisionResult References::apply(const ChangeRecord &change, const reference_geometry::Geometry &geometry)
{
  const auto &key = geometry.placement.placement;
  if (change.stream != key) return RevisionResult::Invalid;
  auto [it, added] = bindings_.try_emplace(key, key);
  auto &binding = it->second;
  if (!added && (!binding.journal.record() || (binding.id && !find(key)))) return RevisionResult::Failed;
  const auto result = binding.journal.apply(change, [&](const RecoveryRecord &) {
    if (!write(binding, geometry)) return false;
    binding.deleted = false;
    return true;
  });
  if (added && result != RevisionResult::Applied) bindings_.erase(it);
  return result;
}

bool References::set_visible(const std::string &placement, uint64_t revision, bool visible)
{
  auto *object = find(placement);
  const auto *last = record(placement);
  if (!object || !last || object->active == visible) return false;
  auto &binding = bindings_.at(placement);
  if (binding.deleted) return false;
  const ChangeRecord change{placement, revision, last->confirmed.content_id};
  return binding.journal.apply(change, [&](const RecoveryRecord &) {
    object->active = visible;
    return true;
  }) == RevisionResult::Applied;
}

bool References::remove_object(Binding &binding, const std::string &placement)
{
  auto *object = find(placement);
  // Scene::destroy also destroys children. Never take an artist's subtree with us.
  if (!object || !object->children.empty()) return false;
  scene_.destroy(object);
  binding.id = 0;
  return true;
}

RevisionResult References::confirm_deleted(const ChangeRecord &deletion, bool remove)
{
  auto it = bindings_.find(deletion.stream);
  if (it == bindings_.end() || !it->second.journal.record()) return RevisionResult::Invalid;
  auto &binding = it->second;
  return binding.journal.apply(deletion, [&](const RecoveryRecord &) {
    if (binding.id && !find(deletion.stream)) return false;
    if (remove && binding.id && !remove_object(binding, deletion.stream)) return false;
    binding.deleted = true;
    return true;
  });
}

References::Binding *References::deletion_at(const std::string &placement, uint64_t revision)
{
  const auto *checkpoint = record(placement);
  if (!checkpoint || checkpoint->confirmed.revision != revision) return nullptr;
  auto &binding = bindings_.at(placement);
  return binding.deleted ? &binding : nullptr;
}

bool References::detach(const std::string &placement, uint64_t deletion_revision)
{
  auto *binding = deletion_at(placement, deletion_revision);
  return binding && remove_object(*binding, placement);
}

bool References::restore(const std::string &placement, uint64_t deletion_revision,
                         const reference_geometry::Geometry &geometry)
{
  if (geometry.placement.placement != placement) return false;
  auto *binding = deletion_at(placement, deletion_revision);
  return binding && !binding->id && write(*binding, geometry);
}

}  // namespace bl::reference_apply
