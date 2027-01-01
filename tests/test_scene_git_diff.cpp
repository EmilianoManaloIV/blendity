// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/scene_git_diff.h"

namespace {
using namespace bl::scene_git_diff;

bool has_change(const std::vector<Change> &rows, uint64_t id, const char *type, Kind kind) {
  for (const auto &row : rows)
    if (row.object_id == id && row.component == type && row.kind == kind) return true;
  return false;
}
}  // namespace

void tests_scene_git_diff() {
  using namespace bl::scene_git_diff;
  test("Scene Git: a staged collider stays separate from saved lighting and a rename", [] {
    Scene scene;
    auto *stairs = scene.create("Stairs");
    auto *collider = stairs->add<ColliderComponent>();
    auto *lamp = stairs->add<Light>();
    scene.create("Stairs");
    const auto head = save_scene_text(scene, true);
    collider->size.x = 3;
    const auto index = save_scene_text(scene, true);
    stairs->name = "Landing";
    lamp->intensity = 5;
    const auto saved = save_scene_text(scene, true);
    const auto diff = compare(head, index, saved);
    CHECK(diff.error.empty());
    CHECK(diff.staged.size() == 1);
    CHECK(has_change(diff.staged, stairs->id, "Collider", Kind::Modified));
    CHECK(diff.unstaged.size() == 2);
    CHECK(has_change(diff.unstaged, stairs->id, "Light", Kind::Modified));
    CHECK(has_change(diff.unstaged, stairs->id, "", Kind::Modified));
    for (const auto &row : diff.unstaged) {
      CHECK(row.before_name == "Stairs");
      CHECK(row.after_name == "Landing");
    }
    const auto reverted = compare(head, index, head);
    CHECK(reverted.error.empty());
    CHECK(has_change(reverted.unstaged, stairs->id, "Collider", Kind::Modified));
    CHECK(save_scene_text(scene, true) == saved);
  });

  test("Scene Git: six shared walls follow geometry, renumbering after deletion is silent", [] {
    Scene scene;
    auto *other = scene.create("Wall");
    const auto removed = other->id;
    other->add<MeshFilter>()->mesh = primitives::cube(2);
    std::vector<GameObject *> walls;
    auto shared = primitives::cube();
    for (int i = 0; i < 6; ++i) {
      auto *wall = scene.create("Wall");
      wall->add<MeshFilter>()->mesh = shared;
      walls.push_back(wall);
    }
    const auto head = save_scene_text(scene, true);
    scene.destroy(other);
    const auto index = save_scene_text(scene, true);
    auto edited = primitives::cube(3);
    for (auto *wall : walls) wall->get<MeshFilter>()->mesh = edited;
    const auto saved = save_scene_text(scene, true);
    const auto diff = compare(head, index, saved);
    CHECK(diff.error.empty());
    CHECK(diff.staged.size() == 1);
    CHECK(has_change(diff.staged, removed, "", Kind::Removed));
    CHECK(diff.unstaged.size() == 6);
    for (auto *wall : walls) CHECK(has_change(diff.unstaged, wall->id, "MeshFilter", Kind::Modified));
    mesh_make_mutable(walls.front()->get<MeshFilter>()->mesh);
    const auto split = save_scene_text(scene, true);
    const auto sharing = compare(saved, split, saved);
    CHECK(sharing.error.empty());
    CHECK(sharing.staged.size() == 6);
    CHECK(sharing.unstaged.size() == 6);
  });

  test("Scene Git: a large mesh and its material report against separate components", [] {
    Scene scene;
    auto *wall = scene.create("Wall");
    auto *filter = wall->add<MeshFilter>();
    filter->mesh = primitives::grid(1, 48, 48);
    auto material = std::make_shared<Material>();
    wall->add<MeshRenderer>()->materials.push_back(material);
    const auto head = save_scene_text(scene);
    if (mesh_saved_binary(*filter->mesh)) CHECK(!scene_binary_spans(head).empty());
    filter->mesh = primitives::grid(2, 48, 48);
    const auto index = save_scene_text(scene);
    material->name = "Plaster";
    const auto diff = compare(head, index, save_scene_text(scene));
    CHECK(diff.error.empty());
    CHECK(diff.staged.size() == 1 && diff.unstaged.size() == 1);
    CHECK(has_change(diff.staged, wall->id, "MeshFilter", Kind::Modified));
    CHECK(has_change(diff.unstaged, wall->id, "MeshRenderer", Kind::Modified));
  });

  test("Scene Git: a new object, a transform and a removed component retain their owners", [] {
    Scene scene;
    auto *wall = scene.create("Wall");
    auto *light = wall->add<Light>();
    const auto head = save_scene_text(scene);
    auto *added = scene.create("Wall");
    wall->set_local_position({2, 0, 1});
    const auto index = save_scene_text(scene);
    wall->remove_component(light);
    const auto diff = compare(head, index, save_scene_text(scene));
    CHECK(diff.error.empty());
    CHECK(diff.staged.size() == 2);
    CHECK(has_change(diff.staged, added->id, "", Kind::Added));
    CHECK(has_change(diff.staged, wall->id, "$transform", Kind::Modified));
    CHECK(diff.unstaged.size() == 1);
    CHECK(has_change(diff.unstaged, wall->id, "Light", Kind::Removed));
  });

  test("Scene Git: two distinct names cannot share an object ID in any snapshot", [] {
    Scene scene;
    auto *first = scene.create("Wall");
    auto *second = scene.create("Door");
    const auto head = save_scene_text(scene, true);
    first->name = "Panel";
    const auto saved = save_scene_text(scene, true);
    auto duplicate = saved;
    const auto token = "\nobject " + std::to_string(second->id) + " ";
    const auto pos = duplicate.find(token);
    CHECK(pos != std::string::npos);
    if (pos == std::string::npos) return;
    duplicate.replace(pos, token.size(), "\nobject " + std::to_string(first->id) + " ");
    for (const auto &result : {compare(duplicate, head, saved), compare(head, duplicate, saved),
                               compare(head, saved, duplicate)}) {
      CHECK(!result.error.empty());
      CHECK(result.staged.empty() && result.unstaged.empty());
    }
  });

  test("Scene Git: linked blockouts allow collider review but pairing changes need the whole file", [] {
    Scene scene;
    auto *source = scene.create("Wall \"A\"");
    auto *mesh = scene.create("Editable wall");
    auto *stairs = scene.create("Stairs");
    auto *box = stairs->add<ColliderComponent>();
    source->active = false;
    source->blockout_peer = mesh->id;
    mesh->blockout_peer = source->id;
    const auto index = save_scene_text(scene, true);
    box->size.x = 4;
    const auto saved = save_scene_text(scene, true);
    const auto diff = compare(index, index, saved);
    CHECK(diff.error.empty() && diff.staged.empty() && diff.unstaged.size() == 1);
    CHECK(has_change(diff.unstaged, stairs->id, "Collider", Kind::Modified));
    mesh->blockout_peer = 0;
    CHECK(!compare(index, index, save_scene_text(scene, true)).error.empty());
    source->blockout_peer = 0;
    const auto unlinked = save_scene_text(scene, true);
    CHECK(!compare(index, saved, unlinked).error.empty());
    const auto staged = compare(saved, unlinked, unlinked);
    CHECK(staged.error.empty() && staged.staged.size() == 2 && staged.unstaged.empty());
    auto malformed = saved;
    const auto line = malformed.find("\nobject ");
    CHECK(line != std::string::npos);
    if (line == std::string::npos) return;
    malformed.insert(malformed.find('\n', line + 1), "x");
    CHECK(!compare(index, index, malformed).error.empty());
  });

  test("Scene Git: invalid IDs, duplicate types and broken bindings block the entire comparison", [] {
    Scene scene;
    auto *wall = scene.create("Wall");
    wall->add<MeshFilter>()->mesh = primitives::cube();
    const auto head = save_scene_text(scene);
    wall->name = "Edited";
    const auto index = save_scene_text(scene);
    const auto object = index.find("\nobject ");
    const auto component = index.find("component MeshFilter");
    const auto mesh = index.find("  Mesh 0");
    CHECK(object != std::string::npos && component != std::string::npos && mesh != std::string::npos);
    if (object == std::string::npos || component == std::string::npos || mesh == std::string::npos) return;
    auto broken = index;
    broken.replace(mesh, 8, "  Mesh 7");
    auto duplicate = index;
    duplicate.insert(component, index.substr(component, index.find("end\n", component) + 4 - component));
    auto zero = index;
    zero.replace(object + 8, std::to_string(wall->id).size(), "0");
    for (const auto &bad : std::vector<std::string>{"", "not a scene", index + index.substr(object + 1),
                                                     duplicate, broken, zero, index.substr(0, index.size() - 4)}) {
      const auto diff = compare(head, index, bad);
      CHECK(!diff.error.empty());
      CHECK(diff.staged.empty() && diff.unstaged.empty());
    }
    CHECK(!compare(head, broken, index).error.empty());
    CHECK(!compare(broken, head, index).error.empty());
  });
}
