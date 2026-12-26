// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/components/a126_components_picker.h"
#include "../../../src/scene/blockout_object.h"
#include "../../../src/scene/colliders.h"

using namespace bl::artist126::components;

namespace {

MeshFilter *door_mesh(GameObject &leaf) {
  auto *filter = leaf.add<MeshFilter>();
  filter->mesh = std::make_shared<Mesh>();
  filter->mesh->positions = {{0, -1, 2}, {2, 2, 2.5f}};
  leaf.add<BlockoutLeaf>();
  return filter;
}

}  // namespace

void test_a126_components_picker() {
  test("Inspector suggests optional Physics Door or Auto Colliders and searches both", [] {
    GameObject leaf, mesh, lamp;
    auto *filter = door_mesh(leaf);
    mesh.add<MeshFilter>()->mesh = filter->mesh;
    lamp.add<Light>();

    CHECK(picker_extras(leaf, "") == (std::vector<std::string>{"Physics Door", "Auto Colliders"}));
    CHECK(picker_extras(mesh, "") == (std::vector<std::string>{"Auto Colliders", "Physics Door"}));
    CHECK(picker_extras(lamp, "physics") == std::vector<std::string>{"Physics Door"});
    CHECK(picker_extras(leaf, "colliders") == std::vector<std::string>{"Auto Colliders"});
    CHECK(picker_extras(leaf, "unrelated").empty());
    CHECK(check_choice(lamp, "Physics Door", false).status == RuleStatus::Incompatible);
    CHECK(check_choice(lamp, "Auto Colliders", false).status == RuleStatus::MissingDependency);
    CHECK(check_choice(mesh, "Auto Colliders", true).status == RuleStatus::TargetLocked);
    CHECK(check_choice(mesh, "Auto Colliders", false).allowed());
    CHECK(!apply_choice(mesh, "Auto Colliders", false));
    CHECK(mesh.components.size() == 1);
  });

  test("Physics Door explicitly adds a fitted box and gravity-free kinematic body", [] {
    GameObject leaf;
    const auto *filter = door_mesh(leaf);
    const auto mesh = filter->mesh;
    CHECK(check_choice(leaf, "Physics Door", false).allowed());
    CHECK(!apply_choice(leaf, "Physics Door", true));
    CHECK(leaf.components.size() == 2);
    CHECK(apply_choice(leaf, "Physics Door", false));
    CHECK(leaf.components.size() == 4);
    CHECK(leaf.mesh_filter()->mesh == mesh);
    const auto *collider = leaf.get<ColliderComponent>();
    // The Inspector must not refit the preset against evaluated geometry on its next frame.
    CHECK(collider && collider->enabled && !collider->fit && collider->shape == int(ColliderShape::Box));
    if (collider) {
      CHECK(length(collider->center - Vec3{1, 0.5f, 2.25f}) < 1e-6f);
      CHECK(length(collider->size - Vec3{2, 3, 0.5f}) < 1e-6f);
    }
    const auto *body = leaf.get<Rigidbody>();
    CHECK(body && body->enabled && body->is_kinematic && !body->use_gravity);
    CHECK(check_choice(leaf, "Physics Door", false).status == RuleStatus::Duplicate);
    CHECK(!apply_choice(leaf, "Physics Door", false));
    CHECK(leaf.components.size() == 4);
  });

  test("Physics Door leaves legacy colliders and invalidated door meshes untouched", [] {
    GameObject old_leaf, stale_leaf, frame;
    door_mesh(old_leaf);
    auto *old_collider = old_leaf.add<ColliderComponent>();
    old_collider->enabled = false;
    old_collider->size = {4, 5, 6};
    CHECK(!apply_choice(old_leaf, "Physics Door", false));
    CHECK(!old_leaf.get<Rigidbody>());
    CHECK(old_leaf.get<ColliderComponent>() == old_collider);
    CHECK(!old_collider->enabled && old_collider->size.x == 4);

    auto *filter = door_mesh(stale_leaf);
    CHECK(check_choice(stale_leaf, "Physics Door", false).allowed());
    filter->mesh->positions[1].z = filter->mesh->positions[0].z;
    CHECK(check_choice(stale_leaf, "Physics Door", false).status == RuleStatus::Incompatible);
    CHECK(!apply_choice(stale_leaf, "Physics Door", false));
    CHECK(stale_leaf.components.size() == 2);
    filter->mesh->positions[1].z = kNaN;
    CHECK(check_choice(stale_leaf, "Physics Door", false).status == RuleStatus::Incompatible);
    CHECK(!apply_choice(stale_leaf, "Physics Door", false));
    CHECK(stale_leaf.components.size() == 2);
    filter->mesh.reset();
    CHECK(check_choice(stale_leaf, "Physics Door", false).status == RuleStatus::MissingDependency);

    door_mesh(frame);
    frame.get<BlockoutLeaf>()->kind = kPartKindFrame;
    CHECK(check_choice(frame, "Physics Door", false).status == RuleStatus::Incompatible);
  });

  test("Inspector choices share registry rules and still accept the legacy camera-filter alias", [] {
    GameObject camera, lamp;
    lamp.add<Light>();
    CHECK(check_choice(lamp, CameraFilters::kName, false).status == RuleStatus::MissingDependency);
    CHECK(check_choice(lamp, "Retro Console Filter", false).status == RuleStatus::MissingDependency);
    CHECK(!apply_choice(lamp, "Retro Console Filter", false));
    CHECK(lamp.components.size() == 1);
    CHECK(apply_choice(camera, Camera::kName, false));
    CHECK(!apply_choice(camera, Camera::kName, false));
    CHECK(!apply_choice(camera, "Retro Console Filter", true));
    CHECK(!camera.get<CameraFilters>());
    CHECK(apply_choice(camera, "Retro Console Filter", false));
    auto *stack = camera.get<CameraFilters>();
    CHECK(stack && stack->effects.size() == 1);
    CHECK(apply_choice(camera, "Retro Console Filter", false));
    CHECK(camera.get<CameraFilters>() == stack);
    CHECK(stack && stack->effects.size() == 2 &&
          std::string_view(stack->effects.back()->type_name()) == RetroConsoleFilter::kName);
  });
}
