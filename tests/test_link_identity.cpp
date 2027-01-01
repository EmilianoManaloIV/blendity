// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"

#include "../src/scene/link_identity.h"

void tests_link_identity()
{
  using namespace bl::link_identity;

  test("C2 Live Link keeps two placements of one wall through rename and reconnect", [] {
    Scene scene;
    auto *wall = create_primitive(scene, "Cube");
    CHECK(wall && wall->get<MeshFilter>());
    if (!wall || !wall->get<MeshFilter>()) return;
    const Scope scope{"Project", "Main", "Room"};
    // The producer keeps the same mesh token with both placements.
    auto target = [&](const GameObject &object) {
      return Target{scope, std::to_string(object.id), MeshFilter::kName, "mesh_wall"};
    };
    PlacementIds ids(scope);
    CHECK(ids.register_existing(target(*wall).object));
    const auto first = keys(scope, target(*wall), 1);
    wall->name = "West wall";
    const auto renamed = keys(scope, target(*wall), 1);
    CHECK(first && renamed && first->binding == renamed->binding &&
          first->level_mesh == renamed->level_mesh);
    if (!first) return;

    auto *copy = scene.duplicate(wall);
    CHECK(copy && copy->get<MeshFilter>());
    if (!copy || !copy->get<MeshFilter>()) return;
    copy->name = wall->name;
    copy->get<MeshFilter>()->mesh = wall->get<MeshFilter>()->mesh;
    const auto duplicate = ids.duplicate(target(*wall), target(*copy).object);
    CHECK(duplicate.has_value());
    if (!duplicate) return;
    const auto second = keys(scope, *duplicate, 1);
    CHECK(second && second->binding != first->binding && second->placement != first->placement &&
          second->mesh == first->mesh && second->level_mesh == first->level_mesh);
    if (!second) return;

    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene, true), reopened, error));
    PlacementIds restored(scope);
    CHECK(restored.load(ids.save()));
    CHECK(!restored.duplicate(target(*wall), target(*copy).object));
    auto check_restored = [&](const GameObject &source, const Keys &expected) {
      auto *object = reopened.find(source.id);
      CHECK(object && object->name == source.name && object->get<MeshFilter>());
      if (!object) return;
      const auto actual = keys(scope, target(*object), 1);
      CHECK(actual && actual->binding == expected.binding && actual->level_mesh == expected.level_mesh);
    };
    check_restored(*wall, *first);
    check_restored(*copy, *second);
  });

  test("C2 Live Link separates component, mesh and each level of detail", [] {
    const Target wall{{"P", "B", "S"}, "O", "Filter", "mesh_1"};
    const auto base = keys(wall.scope, wall);
    CHECK(base && base->placement == "v126/binding/P/B/S/O/Filter" &&
          base->mesh == "v126/asset/P/B/S/mesh_1");
    if (!base) return;
    for (int level = 0; level < LODGroupComponent::kMax; ++level) {
      const auto lod = keys(wall.scope, wall, level);
      const auto suffix = "/lod/" + std::to_string(level);
      CHECK(lod && lod->binding == base->placement + suffix && lod->level_mesh == base->mesh + suffix);
    }
    Target other = wall;
    other.component = "filter";
    auto result = keys(wall.scope, other);
    CHECK(result && result->binding != base->binding && result->level_mesh == base->level_mesh);
    other = wall;
    other.asset = std::string(128, 'x');
    result = keys(wall.scope, other);
    CHECK(result && result->binding == base->binding && result->level_mesh != base->level_mesh);
  });

  test("C2 Live Link rejects stale scope, ambiguous IDs and invalid levels", [] {
    const Target wall{{"P", "B", "S"}, "O", "Filter", "mesh_1"};
    const auto base = keys(wall.scope, wall);
    CHECK(base.has_value());
    if (!base) return;
    for (const Scope &scope : {Scope{"p", "B", "S"}, Scope{"P", "b", "S"}, Scope{"P", "B", "s"}}) {
      CHECK(!keys(scope, wall));
      Target local = wall;
      local.scope = scope;
      const auto other = keys(scope, local);
      CHECK(other && other->binding != base->binding && other->level_mesh != base->level_mesh);
    }
    Target bad = wall;
    for (auto *field : {&bad.scope.project, &bad.scope.branch, &bad.scope.scene,
                        &bad.object, &bad.component, &bad.asset}) {
      const auto saved = *field;
      field->clear();
      CHECK(!keys(bad.scope, bad));
      *field = "bad/id";
      CHECK(!keys(bad.scope, bad));
      *field = saved;
    }
    CHECK(!keys(wall.scope, wall, -1));
    CHECK(!keys(wall.scope, wall, LODGroupComponent::kMax));
    const auto again = keys(wall.scope, wall);
    CHECK(again && again->binding == base->binding && again->level_mesh == base->level_mesh);
  });

  test("C2 Live Link keeps full length IDs distinct and rejects truncated aliases", [] {
    const std::string token(128, 'A');
    Target item{{token, token, token}, token, token, token};
    const auto before = keys(item.scope, item);
    CHECK(before.has_value());
    if (!before) return;
    item.object.back() = 'a';
    const auto other = keys(item.scope, item);
    CHECK(other && other->placement != before->placement && other->mesh == before->mesh);
    for (auto *field : {&item.scope.project, &item.scope.branch, &item.scope.scene,
                        &item.object, &item.component, &item.asset}) {
      const auto saved = *field;
      *field = saved + "Z";
      CHECK(!keys(item.scope, item));
      *field = std::string("A\0B", 3);
      CHECK(!keys(item.scope, item));
      *field = saved;
    }
    item.object = token;
    const auto after = keys(item.scope, item);
    CHECK(after && after->binding == before->binding && after->level_mesh == before->level_mesh);
  });
}
