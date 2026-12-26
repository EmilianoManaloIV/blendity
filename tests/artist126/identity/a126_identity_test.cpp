// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/identity/a126_identity.h"
#include "../../../src/scene/ll125/ll125_identity.h"

void test_a126_identity_model();
void test_a126_identity_revision();

void test_a126_identity()
{
  using namespace bl::artist126::identity;

  test("Live Link identity rejects ambiguous tokens and isolates project, branch and scene", [] {
    CHECK(valid_token("Az09_-"));
    CHECK(valid_token(std::string(128, 'x')));
    CHECK(!valid_token(std::string(129, 'x')));
    for (const char *invalid : {"", "a b", "a/b", "a\\b", "a.b", "a:b", "\xc3\xa9"})
      CHECK(!valid_token(invalid));

    const Target original{{"p1", "b1", "s1"}, "o1", "mesh", "mesh1"};
    CHECK(route_key(original) == "v126/binding/p1/b1/s1/o1/mesh");
    for (const Scope &foreign : {Scope{"p2", "b1", "s1"}, Scope{"p1", "B1", "s1"},
                                 Scope{"p1", "b1", "s2"}}) {
      Target other = original;
      other.scope = foreign;
      CHECK(route_key(other) != route_key(original));
      CHECK(asset_key(other.scope, other.asset) != asset_key(original.scope, original.asset));
    }
    Target other = original;
    other.component = "Mesh";
    CHECK(route_key(other) != route_key(original));
    other.object = "bad/id";
    CHECK(route_key(other).empty());
  });

  test("Live Link keeps existing placement through rename and shares assets across duplicates", [] {
    const Scope scope{"p1", "b1", "s1"};
    const bl::ll125::IdentityKey legacy{"s1", "source", "persisted_O1", "mesh"};
    auto original = from_legacy(scope, legacy, "mesh1");
    CHECK(original.has_value());
    if (!original) return;
    CHECK(bl::ll125::identity_key(legacy) == "v1/s1/source/persisted_O1/mesh");
    CHECK(!from_legacy({"p1", "b1", "s2"}, legacy, "mesh1"));
    CHECK(!from_legacy(scope, legacy, "bad/asset"));
    CHECK(original->object == legacy.instance);
    CHECK(original->component == legacy.submesh);

    const auto binding = route_key(*original);
    const auto resource = asset_key(scope, original->asset);
    PlacementIds ids(scope);
    CHECK(ids.register_existing(original->object));
    CHECK(!ids.register_existing(original->object));
    auto copy = ids.duplicate(*original, "persisted_O2");
    CHECK(copy.has_value());
    if (!copy) return;
    CHECK(route_key(*copy) != binding);
    CHECK(asset_key(copy->scope, copy->asset) == resource);
    CHECK(!ids.duplicate(*copy, original->object));

    // Display name is native metadata. Relinking the renamed placement changes its resource only.
    original->asset = "mesh2";
    CHECK(route_key(*original) == binding);
    CHECK(asset_key(scope, original->asset) != resource);

    PlacementIds reopened(scope);
    const auto saved = ids.save();
    CHECK(!reopened.load(saved.substr(0, saved.find("persisted_O2"))));
    CHECK(!reopened.load(saved + "invalid/id\n"));
    CHECK(reopened.load(ids.save()));
    CHECK(!reopened.duplicate(*original, copy->object));
    CHECK(reopened.duplicate(*original, "persisted_O3").has_value());
    CHECK(!reopened.load(ids.save()));
  });
  test("Live Link rejects damaged or foreign placement history before reserving IDs", [] {
    const Scope scope{"p1", "b1", "s1"};
    PlacementIds ids(scope);
    CHECK(ids.register_existing("o1"));
    CHECK(ids.register_existing("o2"));
    const auto snapshot = ids.save();
    auto dropped_record = snapshot;
    const auto record = dropped_record.find("\no2\n");
    CHECK(record != std::string::npos);
    if (record == std::string::npos) return;
    dropped_record.erase(record + 1, 3);
    auto changed_record = snapshot;
    changed_record[record + 2] = '3';

    PlacementIds other({scope.project, "other", scope.scene});
    CHECK(!other.load(snapshot));
    PlacementIds reopened(scope);
    CHECK(!reopened.load(dropped_record));
    CHECK(!reopened.load(changed_record));
    CHECK(reopened.load(snapshot));
    CHECK(!reopened.register_existing("o2"));
  });
  test_a126_identity_model();
  test_a126_identity_revision();
}
