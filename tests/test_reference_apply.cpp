// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/json.h"
#include "../src/scene/reference_apply.h"

void tests_reference_apply()
{
  using reference_apply::References;
  using Result = RevisionResult;
  const std::string text = R"({
    "world":[1,0,0,0, 0,1,0,0, 0,0,1,0, 2,3,4,1],
    "positions":[0,0,0, 1,0,0, 0,1,0], "triangles":[0,1,2]
  })";
  JsonParser parser{text.data(), text.data() + text.size()};
  const Json row = parser.value();
  const link_identity::Scope scope{"artist", "main", "room"};
  const link_identity::Target target{scope, "wall", "renderer", "mesh_panel"};
  const auto world = reference_geometry::read_world(row);
  const auto placement = reference_identity::identify("Unity", scope, target,
      reference_identity::Origin::Native, world.value_or(Mat4{}));
  const auto source = placement ? reference_geometry::extract(*placement, row) : std::nullopt;
  test("R4 accepts an evaluated engine placement", [&] { CHECK(parser.ok && world && source); });
  if (!source) return;
  const auto &key = source->placement.placement;
  const ChangeRecord first{key, 1, "original"};

  test("R4 moving, replacing and reloading a reference preserves its scene object", [&] {
    Scene scene;
    auto *artist = scene.create("Engine Reference");
    References refs(scene);
    CHECK(refs.apply(first, *source) == Result::Applied);
    auto *object = refs.find(key);
    CHECK(object && object != artist && !reference_apply::is_reference(*artist));
    if (!object) return;
    CHECK(object->mesh_renderer() && object->mesh_renderer()->materials.empty());
    object->name = "Panel";
    auto moved = *source;
    moved.placement.world = Mat4::trs({8, 1, 2}, Quat::euler({0, 90, 0}), {-2, 1, 1});
    CHECK(refs.apply({key, 2, "move"}, moved) == Result::Applied);
    CHECK(object->world_position().x == 8 && object->local().scale.x < 0);
    auto replacement = moved;
    replacement.placement.mesh = "other";
    mesh_make_mutable(replacement.mesh);
    replacement.mesh->positions[1].x = 5;
    replacement.mesh->touch();
    const ChangeRecord latest{key, 3, "replacement"};
    CHECK(refs.apply(latest, replacement) == Result::Applied);
    const auto version = object->transform_version;
    CHECK(refs.apply(first, *source) == Result::Stale);
    CHECK(refs.apply({key, 3, "conflict"}, moved) == Result::Conflict);
    CHECK(refs.apply(latest, replacement) == Result::Replay);
    CHECK(object->transform_version == version && object->name == "Panel");
    CHECK(object->mesh_filter()->mesh->positions[1].x == 5);
    CHECK(refs.find(key) == object && scene.object_count() == 2);
    CHECK(artist->components.empty() && artist->world_position().x == 0);

    auto snapshot = scene.clone();
    References reopened(*snapshot);
    CHECK(reopened.apply(latest, replacement) == Result::Failed);
    CHECK(!reopened.load(artist->id, *refs.record(key)));
    CHECK(reopened.load(object->id, *refs.record(key)));
    CHECK(reopened.apply(latest, replacement) == Result::Replay);
    CHECK(reopened.apply(first, *source) == Result::Stale);
    CHECK(reopened.apply({key, 4, "reload"}, *source) == Result::Applied);
    CHECK(reopened.find(key) == snapshot->find(object->id) && snapshot->object_count() == 2);
    CHECK(snapshot->find(object->id)->world_position().x == 2);
  });

  test("R4 saved references retain provenance and accept the matching checkpoint after reopen", [&] {
    Scene scene;
    References refs(scene);
    CHECK(refs.apply(first, *source) == Result::Applied);
    const auto *object = refs.find(key);
    if (!object || !refs.record(key)) return;
    Scene loaded;
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), loaded, error));
    References reopened(loaded);
    CHECK(reopened.load(object->id, *refs.record(key)));
    CHECK(reopened.find(key) && reference_apply::is_reference(*reopened.find(key)));
    CHECK(reopened.apply(first, *source) == Result::Replay);
    CHECK(loaded.object_count() == 1);
  });

  test("R4 nested shear preserves the placed surface without changing another instance", [&] {
    Scene scene;
    References refs(scene);
    auto other = *source;
    other.placement.placement = "other";
    other.placement.world.at(0, 1) = 0.75f;
    CHECK(refs.apply(first, *source) == Result::Applied);
    CHECK(refs.apply({"other", 1, "shear"}, other) == Result::Applied);
    auto *object = refs.find("other");
    CHECK(object && object != refs.find(key) && scene.object_count() == 2);
    if (!object) return;
    const Vec3 point = object->world_matrix().point(object->mesh_filter()->mesh->positions[2]);
    CHECK_NEAR(point.x, 2.75f, 1e-6f);
    CHECK_NEAR(point.y, 4, 1e-6f);
    CHECK(source->mesh->positions[2].x == 0 && refs.find(key)->mesh_filter()->mesh == source->mesh);
  });

  test("R4 failed deliveries leave the previous reference and revision available for retry", [&] {
    Scene scene;
    References refs(scene);
    auto broken = *source;
    broken.mesh.reset();
    CHECK(refs.apply(first, broken) == Result::Failed);
    CHECK(refs.apply({"wrong", 1, "original"}, *source) == Result::Invalid);
    CHECK(!refs.record(key) && !scene.object_count());
    CHECK(refs.apply(first, *source) == Result::Applied);
    const ChangeRecord next{key, 2, "new"};
    CHECK(refs.apply(next, broken) == Result::Failed);
    CHECK(refs.record(key)->confirmed.revision == 1 && scene.object_count() == 1);
    CHECK(refs.apply(next, *source) == Result::Applied);
    scene.clear();
    auto *artist = scene.create("Engine Reference");
    CHECK(refs.apply(next, *source) == Result::Failed);
    CHECK(refs.apply({key, 3, "later"}, *source) == Result::Failed);
    CHECK(!refs.find(key) && artist->components.empty() && scene.object_count() == 1);
  });

  test("R4 a confirmed removal protects children and recovery cannot replay older data", [&] {
    Scene scene;
    References refs(scene);
    CHECK(refs.apply(first, *source) == Result::Applied);
    auto *child = scene.create("Artist", refs.find(key));
    const ChangeRecord deletion{key, 2, "delete"};
    CHECK(refs.confirm_deleted(deletion, true) == Result::Failed);
    CHECK(scene.object_count() == 2 && refs.record(key)->confirmed.revision == 1);
    scene.set_parent(child, nullptr);
    CHECK(refs.confirm_deleted(deletion, false) == Result::Applied);
    CHECK(!refs.detach(key, 1) && refs.detach(key, 2));
    CHECK(scene.object_count() == 1 && !refs.find(key));
    References reopened(scene);
    CHECK(reopened.load(0, *refs.record(key), true));
    CHECK(reopened.apply(first, *source) == Result::Stale);
    CHECK(reopened.restore(key, 2, *source));
    CHECK(!reopened.restore(key, 2, *source));
    auto *restored = reopened.find(key);
    CHECK(restored && reference_apply::is_reference(*restored));
    CHECK(reopened.confirm_deleted(deletion, true) == Result::Replay);
    CHECK(reopened.apply({key, 3, "return"}, *source) == Result::Applied);
    CHECK(!reopened.detach(key, 2));
    CHECK(reopened.find(key) == restored && scene.object_count() == 2);
  });
}
