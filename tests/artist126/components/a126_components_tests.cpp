// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/components/a126_components_rules.h"
#include "../../../src/scene/blockout_object.h"
#include "../../../src/scene/colliders.h"

namespace rules = bl::artist126::components;

void test_a126_components_picker();

void test_a126_components_review();

void test_a126_components_acceptance();

void test_a126_components() {
  register_builtin_components();

  test("Add Component checks missing meshes, locked objects and unique components", [] {
    Scene scene;
    GameObject &mesh = *create_primitive(scene, "Cube");
    GameObject &light = *scene.create("Light");
    light.add<Light>();
    CHECK(rules::check_add(light, BevelModifier::kName, true).status == rules::RuleStatus::TargetLocked);
    CHECK(rules::check_add(light, BevelModifier::kName, false).status == rules::RuleStatus::Incompatible);
    CHECK(rules::check_add(light, "Unavailable", false).status == rules::RuleStatus::UnknownComponent);
    CHECK(rules::check_add(light, Light::kName, false).status == rules::RuleStatus::Duplicate);
    CHECK(!rules::add_component(light, Light::kName, false));
    CHECK(light.components.size() == 1);
    CHECK(rules::check_add(light, MirrorModifier::kName, false).allowed());

    GameObject &holder = *scene.create("Mesh holder");
    CHECK(rules::add_component(holder, MeshRenderer::kName, false));
    CHECK(holder.get<MeshFilter>() && holder.get<MeshRenderer>());
    CHECK(!holder.get<MeshFilter>()->mesh);
    CHECK(rules::check_add(holder, BevelModifier::kName, false).status == rules::RuleStatus::MissingDependency);
    CHECK(rules::add_component(mesh, BevelModifier::kName, false));
    CHECK(rules::add_component(mesh, BevelModifier::kName, false));  // Stacks can repeat a modifier.
    CHECK(!mesh.get<ColliderComponent>() && !mesh.get<Rigidbody>());
  });

  test("Copy checks the authored component and preserves its values", [] {
    Scene scene;
    GameObject &mesh = *create_primitive(scene, "Cube");
    GameObject &empty = *scene.create("Empty");
    ColliderComponent collider;
    collider.shape = int(ColliderShape::Mesh);
    collider.enabled = false;
    CHECK(rules::check_paste(empty, collider, false).status == rules::RuleStatus::MissingDependency);
    CHECK(!rules::paste_component(empty, collider, false));
    CHECK(empty.components.empty());
    CHECK(!rules::paste_component(mesh, collider, true));
    auto *pasted = dynamic_cast<ColliderComponent *>(rules::paste_component(mesh, collider, false));
    CHECK(pasted && pasted->owner == &mesh && pasted->shape == collider.shape && !pasted->enabled);
    CHECK(!rules::paste_component(mesh, collider, false));
    collider.shape = int(ColliderShape::Box);
    CHECK(rules::paste_component(empty, collider, false));
    CHECK(!empty.get<MeshFilter>() && !empty.get<Rigidbody>());
  });

  test("Preset validates each component before adding any", [] {
    Scene scene;
    GameObject &empty = *scene.create("Empty");
    std::vector<std::unique_ptr<Component>> batch;
    batch.push_back(std::make_unique<Rigidbody>());
    auto collider = std::make_unique<ColliderComponent>();
    collider->shape = int(ColliderShape::Mesh);
    batch.push_back(std::move(collider));
    CHECK(!rules::apply_preset(empty, std::move(batch), false));
    CHECK(empty.components.empty());

    const std::vector<std::string> types = {CameraFilters::kName, Camera::kName};
    CHECK(rules::check_preset(empty, types, false).allowed());
    batch.clear();
    batch.push_back(std::make_unique<CameraFilters>());
    batch.push_back(std::make_unique<Camera>());
    CHECK(rules::apply_preset(empty, std::move(batch), false));
    CHECK(empty.get<CameraFilters>() && empty.get<Camera>());
    CHECK(rules::check_preset(empty, types, false).status == rules::RuleStatus::Duplicate);
  });

  test("Existing scene components reopen without adding optional physics or replacing saved settings", [] {
    Scene scene;
    GameObject &mesh = *create_primitive(scene, "Cube");
    GameObject &old = *create_primitive(scene, "Cube");
    old.add<ColliderComponent>()->enabled = false;
    old.add<Rigidbody>()->mass = 5.5f;
    const auto mesh_id = mesh.id;
    const auto old_id = old.id;
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), reopened, error));
    const auto *reopened_mesh = reopened.find(mesh_id);
    const auto *reopened_old = reopened.find(old_id);
    CHECK(reopened_mesh && reopened_mesh->mesh_filter() && reopened_mesh->mesh_filter()->mesh);
    CHECK(reopened_mesh && !reopened_mesh->get<ColliderComponent>() && !reopened_mesh->get<Rigidbody>());
    CHECK(reopened_old && reopened_old->get<ColliderComponent>() && !reopened_old->get<ColliderComponent>()->enabled);
    CHECK(reopened_old && reopened_old->get<Rigidbody>() && reopened_old->get<Rigidbody>()->mass == 5.5f);
  });

  test("Adding a generic component preserves Auto Colliders and generated modifier ownership", [] {
    Scene scene;
    GameObject &wall = *create_primitive(scene, "Cube");
    CHECK(rules::check_add(wall, CompoundColliderComponent::kName, false).status == rules::RuleStatus::Incompatible);
    CHECK(!wall.get<CompoundColliderComponent>());
    wall.add<CompoundColliderComponent>()->data = "cc1";
    CHECK(!rules::add_component(wall, ColliderComponent::kName, false));
    CHECK(!rules::add_component(wall, Rigidbody::kName, false));
    CHECK(wall.get<CompoundColliderComponent>() && wall.get<CompoundColliderComponent>()->data == "cc1");

    GameObject *door = scene.create("Door");
    GameObject &leaf = *create_primitive(scene, "Cube", door);
    auto *generated = leaf.add<BlockoutLeaf>();
    generated->copy = 1;
    generated->made_by = std::to_string(door->id);
    CHECK(rules::check_add(leaf, BevelModifier::kName, false).status == rules::RuleStatus::Incompatible);
    CHECK(!rules::add_component(leaf, BevelModifier::kName, false));
    CHECK(!leaf.get<BevelModifier>());
  });
  test_a126_components_picker();
  test_a126_components_review();
  test_a126_components_acceptance();
}
