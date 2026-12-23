// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/vg124/regenerate.h"
#include "../../../src/editor/vg124/remap.h"
#include "../../../src/scene/ac123/save.h"
#include "../../../src/scene/blockout_object.h"
#include "../../../src/scene/vg124/baked.h"
#include "../../../src/scene/vg124/inference.h"
#include "../../../src/scene/vg124/save.h"

namespace {
using namespace bl::vg124;

void append_cuboid(Mesh &mesh, const InferenceBox &box) {
  const auto base = static_cast<uint32_t>(mesh.positions.size());
  for (unsigned i = 0; i < 8; ++i)
    mesh.positions.push_back({i & 1 ? box.hi.x : box.lo.x,
                              i & 2 ? box.hi.y : box.lo.y,
                              i & 4 ? box.hi.z : box.lo.z});
  const uint32_t faces[][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
                                {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
  const Vec2 uv0[] = {{0, 0}, {1, 0}, {1, 1}}, uv1[] = {{0, 0}, {1, 1}, {0, 1}};
  for (const auto &face : faces) {
    const uint32_t first[] = {base + face[0], base + face[1], base + face[2]};
    const uint32_t second[] = {base + face[0], base + face[2], base + face[3]};
    mesh.add_face(first, 3, uv0, 1);
    mesh.add_face(second, 3, uv1, 2);
  }
}

// The cuboids, openings and seeds come from the 1009 mansion recipe. Build the
// imported triangle layout with independent vertex indices for each solid.
const InferenceBox mansion_solids[] = {
    {{0, -.25f, 0}, {12.5f, 0, 4}}, {{0, 4, 0}, {12.5f, 4.25f, 4}},
    {{-.25f, 0, 0}, {0, 4, 4}}, {{12.5f, 0, 0}, {12.75f, 4, 4}},
    {{0, 0, -.25f}, {12.5f, 4, 0}}, {{0, 0, 4}, {12.5f, 4, 4.25f}},
    {{4, 0, 0}, {4.25f, 4, 1}}, {{4, 0, 3}, {4.25f, 4, 4}},
    {{4, 3, 1}, {4.25f, 4, 3}}, {{8.25f, 0, 0}, {8.5f, 4, 4}},
    {{16, -.25f, 0}, {20, 0, 4}}, {{16, 4, 0}, {20, 4.25f, 4}},
    {{15.75f, 0, 0}, {16, 4, 4}}, {{20, 0, 0}, {20.25f, 4, 4}},
    {{16, 0, -.25f}, {20, 2, 0}}, {{16, 3, -.25f}, {20, 4, 0}},
    {{16, 2, -.25f}, {17, 3, 0}}, {{19, 2, -.25f}, {20, 3, 0}},
    {{16, 0, 4}, {20, 4, 4.25f}}};
const InferenceBox room_a{{0, 0, 0}, {4, 4, 4}}, door_a{{4, 0, 1}, {4, 3, 3}};
const InferenceBox room_b{{4.25f, 0, 0}, {8.25f, 4, 4}}, door_b{{4.25f, 0, 1}, {4.25f, 3, 3}};
const InferenceBox room_c{{8.5f, 0, 0}, {12.5f, 4, 4}};
const InferenceBox room_d{{16, 0, 0}, {20, 4, 4}}, window_d{{17, 2, 0}, {19, 3, 0}};

MeshPtr mansion_mesh(bool combined, int removed = -1) {
  auto mesh = std::make_shared<Mesh>();
  const int count = combined ? static_cast<int>(std::size(mansion_solids)) : 10;
  for (int i = 0; i < count; ++i)
    if (i != removed) append_cuboid(*mesh, mansion_solids[i]);
  return mesh;
}

InferenceRequest request_for(const GameObject &owner, Vec3 seed, std::vector<InferenceBox> cuts = {}) {
  InferenceRequest request;
  request.owner = owner.id;
  request.revision = blockout_mesh_hash(*owner.get<MeshFilter>()->mesh);
  request.seed = seed;
  request.cuts = std::move(cuts);
  return request;
}

void near_point(Vec3 actual, Vec3 expected, float tolerance = 0.001f) {
  CHECK_NEAR(actual.x, expected.x, tolerance);
  CHECK_NEAR(actual.y, expected.y, tolerance);
  CHECK_NEAR(actual.z, expected.z, tolerance);
}

bool interiors_overlap(const InferenceBox &a, const InferenceBox &b) {
  for (int i = 0; i < 3; ++i)
    if (a.hi[i] <= b.lo[i] || b.hi[i] <= a.lo[i]) return false;
  return true;
}

void enclosed(const GameObject &owner, Vec3 seed, const InferenceBox &expected,
              const std::vector<InferenceBox> &cuts) {
  auto request = request_for(owner, seed, cuts);
  const auto result = infer_region(*owner.get<MeshFilter>()->mesh, request);
  if (result.state != InferenceState::Inferred) std::printf("    %s\n", result.reason.c_str());
  CHECK(result.state == InferenceState::Inferred && !result.boxes.empty());
  CHECK(result.owner == owner.id && result.revision == request.revision);
  float volume = 0;
  for (size_t index = 0; index < result.boxes.size(); ++index) {
    const auto &box = result.boxes[index];
    const Vec3 size = box.hi - box.lo;
    CHECK(size.x > 0 && size.y > 0 && size.z > 0);
    for (int i = 0; i < 3; ++i) CHECK(box.lo[i] >= expected.lo[i] && box.hi[i] <= expected.hi[i]);
    for (size_t previous = 0; previous < index; ++previous)
      CHECK(!interiors_overlap(box, result.boxes[previous]));
    volume += size.x * size.y * size.z;
  }
  const Vec3 size = expected.hi - expected.lo;
  CHECK_NEAR(volume, size.x * size.y * size.z, 1e-4f);
  CHECK(blockout_mesh_hash(*owner.get<MeshFilter>()->mesh) == request.revision);
}

void source_free() {
  Scene scene;
  auto *owner = scene.create("Imported mansion");
  auto *filter = owner->add<MeshFilter>();
  filter->mesh = mansion_mesh(false);
  CHECK(recover_baked_rooms(*owner).rooms.empty());
  CHECK(filter->mesh->face_count() == 120 && filter->mesh->has_uvs());
  CHECK(filter->mesh->face_material.size() == 120);
  enclosed(*owner, {2, 2, 2}, room_a, {door_a});
  enclosed(*owner, {6, 2, 2}, room_b, {door_b});
  enclosed(*owner, {10, 2, 2}, room_c, {});

  filter->mesh = mansion_mesh(true);
  CHECK(recover_baked_rooms(*owner).rooms.empty());
  CHECK(filter->mesh->face_count() == 228 && filter->mesh->has_uvs());
  enclosed(*owner, {2, 2, 2}, room_a, {door_a});
  enclosed(*owner, {10, 2, 2}, room_c, {});
  const auto window_leak = infer_region(*filter->mesh, request_for(*owner, {18, 2, 2}));
  CHECK(window_leak.state == InferenceState::Uncertain && window_leak.boxes.empty());
  enclosed(*owner, {18, 2, 2}, room_d, {window_d});
  CHECK(scene.volume_groups.members.empty() && scene.volume_groups.groups.empty());
}

void stacked_floors() {
  Scene scene;
  auto *owner = scene.create("Imported stacked rooms");
  auto mesh = std::make_shared<Mesh>();
  owner->add<MeshFilter>()->mesh = mesh;
  // Round 1009 floors uses a common slab between otherwise identical rooms.
  for (float y : {-.25f, 4.f, 8.25f}) append_cuboid(*mesh, {{0, y, 0}, {4, y + .25f, 4}});
  for (float y : {0.f, 4.25f}) {
    append_cuboid(*mesh, {{-.25f, y, 0}, {0, y + 4, 4}});
    append_cuboid(*mesh, {{4, y, 0}, {4.25f, y + 4, 4}});
    append_cuboid(*mesh, {{0, y, -.25f}, {4, y + 4, 0}});
    append_cuboid(*mesh, {{0, y, 4}, {4, y + 4, 4.25f}});
  }
  enclosed(*owner, {2, 2, 2}, room_a, {});
  enclosed(*owner, {2, 6, 2}, {{0, 4.25f, 0}, {4, 8.25f, 4}}, {});
}

std::string attach_original_collider(GameObject &owner, Id mesh_revision) {
  ac123::Compound compound;
  compound.owner = owner.id;
  compound.source = mesh_revision;
  compound.high_water = 81;
  ac123::Part part;
  part.id = 81;
  part.size = {4, .25f, 4};
  compound.parts.push_back(part);
  std::string data;
  CHECK(ac123::encode_compound(compound, data) && !data.empty());
  owner.add<CompoundColliderComponent>()->data = data;
  return data;
}

void manual_after_leak() {
  Scene scene;
  auto *owner = scene.create("Combined mansion with missing west wall");
  auto *filter = owner->add<MeshFilter>();
  filter->mesh = mansion_mesh(true, 2);
  const auto request = request_for(*owner, {2, 2, 2}, {door_a});
  const auto original = attach_original_collider(*owner, request.revision);
  const auto leak = infer_region(*filter->mesh, request);
  CHECK(leak.state == InferenceState::Uncertain && leak.boxes.empty());
  CHECK(leak.owner == owner->id && leak.revision == request.revision && !leak.reason.empty());
  const auto empty = infer_region(Mesh{}, request);
  CHECK(empty.state == InferenceState::Unresolved && empty.boxes.empty());
  auto stop = request;
  stop.cancelled = [] { return true; };
  const auto cancelled = infer_region(*filter->mesh, stop);
  CHECK(cancelled.state == InferenceState::Cancelled && cancelled.boxes.empty());
  CHECK(scene.volume_groups.members.empty() && scene.volume_groups.groups.empty());

  Group group;
  group.id = 100;
  group.label = "Manually assigned A";
  auto &model = scene.volume_groups;
  model.groups.push_back(group);
  Member manual;
  manual.owner = owner->id;
  manual.label = "A";
  manual.local = Mat4::translate({2, 2, 2});
  manual.half_extents = {2, 2, 2};
  manual.provenance = "manual/A/air";
  const auto plan = preview_regeneration(model, group.id, "manual/A/", {manual}, request.revision);
  CHECK(plan.valid && plan.added.size() == 1 && model.members.empty());
  CHECK(apply_regeneration(model, plan, request.revision));
  CHECK(model.members.size() == 1 && model.groups[0].members.size() == 1);
  if (!model.members.empty()) {
    const auto &member = model.members.front();
    CHECK(member.owner == owner->id && member.shape == Shape::Box && !member.part);
    near_point(member.local.translation(), {2, 2, 2});
  }
  CHECK(blockout_mesh_hash(*filter->mesh) == request.revision);
  const auto *collider = owner->get<CompoundColliderComponent>();
  CHECK(collider && collider->data == original);
}

void remap_world() {
  Scene scene;
  auto *source = scene.create("Source floor");
  source->set_local_position({-4, 2, 10});
  source->set_local_rotation(Quat::euler({15, 40, -30}));
  source->set_local_scale({2, 0.75f, 1.25f});
  auto *destination = scene.create("Combined holding floor");
  destination->set_local_position({9, 5, -1});
  destination->set_local_rotation(Quat::euler({-35, 20, 15}));
  destination->set_local_scale({.75f, 2, 1.5f});
  auto *filter = destination->add<MeshFilter>();
  filter->mesh = mansion_mesh(true);
  const auto mesh_hash = blockout_mesh_hash(*filter->mesh);
  const auto original = attach_original_collider(*destination, mesh_hash);
  const Id old_owner = source->id;

  Member region;
  region.id = 7;
  region.owner = old_owner;
  region.label = "A";
  region.provenance = "manual/A/air";
  region.local = Mat4::trs({2, 2, 2}, Quat::euler({10, 0, 20}), {1, 1, 1});
  region.half_extents = {2, 1, .5f};
  Member trigger;
  trigger.id = 8;
  trigger.owner = old_owner;
  trigger.part = 82;
  trigger.shape = Shape::TriggerPart;
  Group group;
  group.id = 100;
  group.members = {region.id, trigger.id};
  auto &model = scene.volume_groups;
  model.members = {region, trigger};
  model.groups = {group};
  CHECK(valid_model(model));
  const Mat4 before = source->world_matrix_uncached() * region.local;
  const VolumeRemap remap(scene, {source});
  scene.destroy(source);
  remap.apply(scene, *destination);
  const auto *moved = find_member(model, region.id);
  const auto *retained = find_member(model, trigger.id);
  CHECK(moved && retained && model.revision == 1 && valid_model(model));
  if (!moved || !retained) return;
  CHECK(moved->owner == destination->id && moved->label == region.label);
  CHECK(moved->shape == region.shape && moved->provenance == region.provenance);
  CHECK(retained->owner == old_owner && retained->part == trigger.part && retained->shape == trigger.shape);
  CHECK(!scene.find(old_owner) && model.groups[0].members == group.members);
  near_point(moved->half_extents, region.half_extents);
  const Mat4 after = destination->world_matrix_uncached() * moved->local;
  for (float x : {-2.f, 2.f})
    for (float y : {-1.f, 1.f})
      for (float z : {-.5f, .5f}) near_point(after.point({x, y, z}), before.point({x, y, z}));
  CHECK(blockout_mesh_hash(*filter->mesh) == mesh_hash);
  const auto *collider = destination->get<CompoundColliderComponent>();
  CHECK(collider && collider->data == original);
}

void legacy_load() {
  Scene source;
  auto *owner = source.create("Original mesh without volume records");
  auto *filter = owner->add<MeshFilter>();
  filter->mesh = mansion_mesh(false);
  const auto mesh_hash = blockout_mesh_hash(*filter->mesh);
  const auto original = attach_original_collider(*owner, mesh_hash);
  const auto old_text = save_scene_text(source);
  CHECK(!old_text.empty() && old_text.find("\nvolume_groups ") == std::string::npos);
  Scene loaded;
  std::string error;
  CHECK(load_scene_text(old_text, loaded, error));
  auto *root = loaded.find(owner->id);
  CHECK(root && save_volumes(loaded).empty());
  if (!root) return;
  auto *copied_filter = root->get<MeshFilter>();
  auto *copied_collider = root->get<CompoundColliderComponent>();
  CHECK(copied_filter && copied_filter->mesh && blockout_mesh_hash(*copied_filter->mesh) == mesh_hash);
  CHECK(copied_collider && copied_collider->data == original);
  CHECK(recover_baked_rooms(*root).rooms.empty());
  const auto before_invalid = save_scene_text(loaded);
  CHECK(!load_scene_text("blendity_scene 1\nvolume_groups malformed\n", loaded, error));
  CHECK(save_scene_text(loaded) == before_invalid);
}
} // namespace

void run_baked_mesh_1058_tests() {
  test("1058: imported and combined triangle meshes recover individual mansion rooms", source_free);
  test("1058: duplicate rooms above one another recover as separate floors", stacked_floors);
  test("1058: an exterior leak refuses inference but preserves a manual room assignment", manual_after_leak);
  test("1058: joining transformed owners preserves every analytic box corner and trigger identity", remap_world);
  test("1058: legacy mesh and original collider load with no volume registry", legacy_load);
}
