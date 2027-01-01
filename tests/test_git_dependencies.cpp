// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/colliders.h"
#include "../src/scene/git_dependencies.h"

namespace {
using bl::git_dependencies::Review;

bool needs(const Review &result, uint64_t id, const char *component, const char *reason) {
  for (const auto &item : result.required)
    if (item.change.object_id == id && item.change.component == component &&
        item.reason.find(reason) != std::string::npos) return true;
  return false;
}
}  // namespace

void tests_git_dependencies() {
  using bl::git_dependencies::review;
  using bl::scene_git_diff::Change;
  using bl::scene_git_diff::Kind;

  test("Git dependencies: staging a box collider leaves lighting alone and refuses stale rows", [] {
    Scene scene;
    auto *go = scene.create("Stairs");
    auto *box = go->add<ColliderComponent>();
    auto *lamp = go->add<Light>();
    const auto index = save_scene_text(scene);
    box->size.x = 4;
    lamp->intensity = 17;
    const auto saved = save_scene_text(scene);
    Change pick{go->id, "Collider", Kind::Modified, "Stairs", "Stairs"};
    CHECK(review(index, saved, {pick}).ready());
    CHECK(!review(index, saved, {}).ready());
    CHECK(!review(index, saved, {pick, pick}).ready());
    CHECK(!review(index, index, {pick}).error.empty());
    CHECK(!review(index, "broken", {pick}).error.empty());
    pick.after_name = "Stale";
    CHECK(!review(index, saved, {pick}).error.empty());
    CHECK(save_scene_text(scene) == saved);
  });

  test("Git dependencies: review parent placement and object metadata before inclusion", [] {
    Scene scene;
    auto *parent = scene.create("Room");
    auto *go = scene.create("Door", parent);
    auto *box = go->add<ColliderComponent>();
    const auto index = save_scene_text(scene);
    parent->set_local_position({1, 2, 3});
    go->active = false;
    box->size.x = 5;
    const auto saved = save_scene_text(scene);
    std::vector<Change> picks{{go->id, "Collider", Kind::Modified, "Door", "Door"}};
    const auto result = review(index, saved, picks);
    CHECK(result.error.empty() && !result.ready() && result.required.size() == 2);
    CHECK(needs(result, parent->id, "$transform", "parent"));
    CHECK(needs(result, go->id, "", "metadata"));
    CHECK(picks.size() == 1);
    for (const auto &dep : result.required) picks.push_back(dep.change);
    CHECK(review(index, saved, picks).ready());
  });

  test("Git dependencies: mesh collider reaches shared geometry and material users once", [] {
    Scene scene;
    auto *a = scene.create("A");
    auto *b = scene.create("B");
    auto *c = scene.create("C");
    auto *collider = a->add<ColliderComponent>();
    auto *first = a->add<MeshFilter>();
    auto *second = b->add<MeshFilter>();
    first->mesh = second->mesh = primitives::cube();
    auto mat = std::make_shared<Material>();
    b->add<MeshRenderer>()->materials = {mat};
    c->add<MeshRenderer>()->materials = {mat};
    const auto index = save_scene_text(scene);
    collider->shape = int(ColliderShape::Mesh);
    first->mesh = second->mesh = primitives::cube(3);
    mat->name = "Plaster";
    const auto saved = save_scene_text(scene);
    std::vector<Change> picks{{a->id, "Collider", Kind::Modified, "A", "A"}};
    const auto result = review(index, saved, picks);
    CHECK(result.error.empty() && !result.ready() && result.required.size() == 4);
    CHECK(needs(result, a->id, "MeshFilter", "geometry"));
    CHECK(needs(result, b->id, "MeshFilter", "share geometry"));
    CHECK(needs(result, b->id, "MeshRenderer", "material slots"));
    CHECK(needs(result, c->id, "MeshRenderer", "share a material"));
    for (const auto &dep : result.required) picks.push_back(dep.change);
    CHECK(review(index, saved, picks).ready());
  });

  test("Git dependencies: splitting shared geometry still shows the other index user", [] {
    Scene scene;
    auto *a = scene.create("A");
    auto *b = scene.create("B");
    auto *first = a->add<MeshFilter>();
    first->mesh = b->add<MeshFilter>()->mesh = primitives::cube();
    const auto index = save_scene_text(scene);
    mesh_make_mutable(first->mesh);
    const auto saved = save_scene_text(scene);
    const auto result = review(index, saved, {{a->id, "MeshFilter", Kind::Modified, "A", "A"}});
    CHECK(result.error.empty() && result.required.size() == 1);
    CHECK(needs(result, b->id, "MeshFilter", "share geometry"));
  });

  test("Git dependencies: two siblings need one explicit review of a moved grandparent", [] {
    Scene scene;
    auto *root = scene.create("Room");
    auto *frame = scene.create("Frame", root);
    auto *a = scene.create("Left", frame);
    auto *b = scene.create("Right", frame);
    auto *left = a->add<ColliderComponent>();
    auto *right = b->add<ColliderComponent>();
    auto *light = root->add<Light>();
    const auto index = save_scene_text(scene);
    root->set_local_position({5, 2, 0});
    left->size.x = right->size.x = 6;
    light->intensity = 19;
    const auto saved = save_scene_text(scene);
    std::vector<Change> picks{{a->id, "Collider", Kind::Modified, "Left", "Left"},
                              {b->id, "Collider", Kind::Modified, "Right", "Right"}};
    const auto result = review(index, saved, picks);
    CHECK(!result.ready() && result.error.empty() && result.required.size() == 1);
    CHECK(needs(result, root->id, "$transform", "parent"));
    picks.push_back({root->id, "$transform", Kind::Modified, "Room", "Room"});
    CHECK(review(index, saved, picks).ready());
    CHECK(save_scene_text(scene) == saved);
  });

  test("Git dependencies: deleting a parent also requires its descendants", [] {
    Scene scene;
    auto *parent = scene.create("Room");
    auto *child = scene.create("Window", parent);
    const auto leaf = scene.create("Glass", child)->id;
    const auto index = save_scene_text(scene);
    Change pick{parent->id, "", Kind::Removed, "Room", ""};
    scene.destroy(parent);
    const auto result = review(index, save_scene_text(scene), {pick});
    CHECK(result.error.empty() && result.required.size() == 2);
    CHECK(needs(result, leaf, "", "parent"));
  });

  test("Git dependencies: a mesh collider without geometry cannot be staged", [] {
    Scene scene;
    auto *go = scene.create("Door");
    const auto index = save_scene_text(scene);
    go->add<ColliderComponent>()->shape = int(ColliderShape::Mesh);
    const auto result = review(index, save_scene_text(scene), {{go->id, "Collider", Kind::Added, "Door", "Door"}});
    CHECK(!result.ready() && result.error.find("needs a mesh") != std::string::npos);
  });
}
