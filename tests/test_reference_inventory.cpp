// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/json.h"
#include "../src/scene/reference_apply.h"
#include "../src/scene/reference_inventory.h"

void tests_reference_inventory()
{
  using namespace reference_inventory;
  using reference_filters::Decision;
  const Source source{"Unity", {"artist", "main", "room"}, 9};
  const link_identity::Target wall{source.scope, "wall", "renderer", "mesh_panel"};
  const link_identity::Target door{source.scope, "door", "renderer", "mesh_panel"};
  const auto id = reference_identity::identify(source.engine, source.scope, wall,
                                                reference_identity::Origin::Native, Mat4::identity());
  const RecoveryRecord checkpoint{{id ? id->placement : "", 5, "wall5"}, std::nullopt};
  const auto result = [&](const Inventory &batch) {
    return batch.evaluate(source, wall, &checkpoint, 6);
  };

  test("R6 disconnect, scene unload and partial snapshots retain missing references", [&] {
    for (auto coverage : {Coverage::Disconnected, Coverage::Unloaded, Coverage::Partial}) {
      Inventory batch(source, coverage, 1);
      batch.observe(door, Decision::Include);
      CHECK(result(batch) == Result::Keep);
    }
    for (auto coverage : {Coverage::Disconnected, Coverage::Unloaded}) {
      Inventory batch(source, coverage, 1);
      batch.confirm_deleted(wall);
      CHECK(result(batch) == Result::Keep);
    }
  });

  test("R6 hiding and showing a layer preserves the same placement across a mesh change", [&] {
    CHECK(id.has_value());
    if (!id) return;
    project_settings::Store settings;
    const reference_filters::Capabilities caps{true, false, false, false};
    reference_filters::Metadata metadata;
    metadata.layers = {"Walls"};
    CHECK(reference_filters::edit(settings, caps, "reference_layer", "Doors"));
    Inventory hidden(source, Coverage::Complete, 1);
    hidden.observe(wall, reference_filters::Filters(settings, caps).evaluate(*id, metadata));
    CHECK(result(hidden) == Result::Hide);
    CHECK(reference_filters::edit(settings, caps, "reference_layer", "Walls"));
    Inventory shown(source, Coverage::Complete, 1);
    auto replaced = wall;
    replaced.asset = "mesh_brick";
    shown.observe(replaced, reference_filters::Filters(settings, caps).evaluate(*id, metadata));
    CHECK(result(shown) == Result::Present);
    CHECK(checkpoint.confirmed.stream == id->placement && checkpoint.confirmed.revision == 5);
  });

  test("R6 only exact deletion or complete absence reaches recovery once per accepted revision", [&] {
    Inventory partial(source, Coverage::Partial, 1);
    partial.confirm_deleted(door);
    CHECK(result(partial) == Result::Keep);
    Inventory removed(source, Coverage::Partial, 1);
    removed.confirm_deleted(wall);
    CHECK(result(removed) == Result::Deleted);
    Inventory complete(source, Coverage::Complete, 1);
    complete.observe(door, Decision::Include);
    CHECK(result(complete) == Result::Deleted);
    CHECK(result(Inventory(source, Coverage::Complete, 0)) == Result::Deleted);
    auto accepted = checkpoint;
    accepted.confirmed.revision = 6;
    CHECK(removed.evaluate(source, wall, &accepted, 6) == Result::Keep);
    CHECK(complete.evaluate(source, wall, &accepted, 5) == Result::Keep);
    CHECK(complete.evaluate(source, wall, nullptr, 7) == Result::Keep);
    CHECK(complete.evaluate(source, door, &checkpoint, 7) == Result::Keep);
  });

  test("R6 an interrupted inventory keeps the live R4 object and its deletion barrier", [&] {
    CHECK(id.has_value());
    if (!id) return;
    const std::string text = R"({"world":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1],"positions":[0,0,0,1,0,0,0,1,0],"triangles":[0,1,2]})";
    JsonParser parser{text.data(), text.data() + text.size()};
    const auto geometry = reference_geometry::extract(*id, parser.value());
    CHECK(parser.ok && geometry);
    if (!geometry) return;
    Scene scene;
    reference_apply::References refs(scene);
    const auto &key = id->placement;
    CHECK(refs.apply(checkpoint.confirmed, *geometry) == RevisionResult::Applied);
    const auto *original = refs.find(key);
    CHECK(original != nullptr);
    Inventory interrupted(source, Coverage::Complete, 1);
    CHECK(interrupted.evaluate(source, wall, refs.record(key), 6) == Result::Keep);
    CHECK(refs.find(key) == original);
    Inventory confirmed(source, Coverage::Partial, 1);
    confirmed.confirm_deleted(wall);
    const auto decision = confirmed.evaluate(source, wall, refs.record(key), 6);
    CHECK(decision == Result::Deleted);
    if (decision != Result::Deleted) return;
    CHECK(refs.confirm_deleted({key, 6, "removed6"}, false) == RevisionResult::Applied);
    CHECK(confirmed.evaluate(source, wall, refs.record(key), 6) == Result::Keep);
    CHECK(refs.find(key) == original);
  });

  test("R6 old sessions and unrelated scene inventories cannot remove a reference", [&] {
    const Inventory batch(source, Coverage::Complete, 0);
    auto active = source;
    for (auto *field : {&active.engine, &active.scope.project, &active.scope.branch, &active.scope.scene}) {
      *field = "Godot";
      CHECK(batch.evaluate(active, wall, &checkpoint, 6) == Result::Keep);
      active = source;
    }
    ++active.session;
    CHECK(batch.evaluate(active, wall, &checkpoint, 6) == Result::Keep);
    active.session = 0;
    CHECK(Inventory(active, Coverage::Complete, 0).evaluate(active, wall, &checkpoint, 6) == Result::Keep);
  });

  test("R6 a filtered duplicate with a changed mesh invalidates explicit deletion for the whole batch", [&] {
    Inventory batch(source, Coverage::Complete, 3);
    batch.confirm_deleted(wall);
    batch.observe(door, Decision::Include);
    auto replacement = door;
    replacement.asset = "other_mesh";
    batch.observe(replacement, Decision::Filtered);
    CHECK(result(batch) == Result::Keep);
    CHECK(result(batch) == Result::Keep);
    Inventory fresh(source, Coverage::Complete, 2);
    fresh.confirm_deleted(wall);
    fresh.observe(replacement, Decision::Filtered);
    CHECK(result(fresh) == Result::Deleted);
    CHECK(checkpoint.confirmed.revision == 5 && checkpoint.confirmed.content_id == "wall5");
  });

  test("R6 incomplete, invalid and contradictory rows invalidate deletion evidence", [&] {
    Inventory batch(source, Coverage::Complete, 2);
    batch.observe(door, Decision::Include);
    CHECK(result(batch) == Result::Keep);
    batch.observe(door, Decision::Include);
    CHECK(result(batch) == Result::Keep);
    Inventory skipped(source, Coverage::Complete, 1);
    skipped.observe(door, Decision::Skip);
    CHECK(result(skipped) == Result::Keep);
    Inventory conflict(source, Coverage::Complete, 2);
    conflict.confirm_deleted(wall);
    conflict.observe(wall, Decision::Filtered);
    CHECK(result(conflict) == Result::Keep);
    Inventory malformed(source, Coverage::Complete, 1);
    auto foreign = door;
    foreign.scope.scene = "outside";
    malformed.observe(foreign, Decision::Include);
    CHECK(result(malformed) == Result::Keep);
    Inventory excess(source, Coverage::Complete, 0);
    excess.confirm_deleted(wall);
    CHECK(result(excess) == Result::Keep);
  });
}
