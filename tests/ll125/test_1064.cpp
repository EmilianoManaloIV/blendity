// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_identity.h"

namespace {
using namespace bl::ll125;

void check_binding(const IdentityStore &store, const IdentityUpdate &expected,
                   const std::string &native_override)
{
  const IdentityRecord *record = store.find(expected.key);
  CHECK(record != nullptr);
  if (!record) return;
  CHECK(identity_key(record->update.key) == identity_key(expected.key));
  CHECK(record->update.owner == expected.owner);
  CHECK(record->update.asset == expected.asset);
  CHECK(record->update.revision == expected.revision);
  CHECK(record->update.tombstone == expected.tombstone);
  CHECK(record->native_override == native_override);
}
}  // namespace

void run_ll125_1064_tests()
{
  using namespace bl::ll125;
  using Result = IdentityResult;

  test("1064: duplicate room names and relinks preserve each native override", [] {
    Scene scene;
    auto *east = scene.create("East Wing");
    auto *west = scene.create("West Wing");
    auto *first_room = scene.create("Room", east);
    auto *second_room = scene.create("Room", west);
    CHECK(first_room->name == second_room->name);

    // This contract receives persistent IDs. The producer that attaches them to Scene is a later integration.
    IdentityStore store("house", "blendity");
    IdentityUpdate first{{"house", "room", "i1", "wall"}, "blendity", "mesh7", 1, false};
    IdentityUpdate second = first;
    second.key.instance = "i2";
    CHECK(store.apply(first) == Result::Applied);
    CHECK(store.apply(second) == Result::Applied);
    CHECK(store.set_override(first.key, "native_i1"));
    CHECK(store.set_override(second.key, "native_i2"));

    auto *copy_room = scene.duplicate(first_room);
    CHECK(copy_room && copy_room != first_room);
    if (!copy_room) return;
    copy_room->name = second_room->name;
    IdentityUpdate copy = first;
    copy.key.instance = "i3";
    CHECK(store.apply(copy) == Result::Applied);
    check_binding(store, copy, "");

    first_room->name = "Drawing Room";
    scene.set_parent(first_room, west);
    CHECK(first_room->parent == west && first_room->name != copy_room->name);
    ++first.revision;
    ++second.revision;
    first.asset = "mesh8";
    second.asset = "mesh9";
    CHECK(store.apply(first) == Result::Applied);
    CHECK(store.apply(second) == Result::Applied);
    check_binding(store, first, "native_i1");
    check_binding(store, second, "native_i2");
    check_binding(store, copy, "");
  });

  test("1064: scene, source, placement, submesh and asset keep distinct keys", [] {
    const IdentityKey binding{"house", "room", "i1", "wall"};
    const auto key = identity_key(binding);
    CHECK(key == "v1/house/room/i1/wall");
    CHECK(asset_key("house", "mesh7") == "v1/house/asset/mesh7");
    CHECK(asset_key("other_house", "mesh7") != asset_key("house", "mesh7"));
    for (const IdentityKey &other : {IdentityKey{"House", "room", "i1", "wall"},
                                    IdentityKey{"house", "hall", "i1", "wall"},
                                    IdentityKey{"house", "room", "i2", "wall"},
                                    IdentityKey{"house", "room", "i1", "floor"}}) {
      CHECK(!identity_key(other).empty() && identity_key(other) != key);
    }
    const std::string limit(128, 'A');
    CHECK(!identity_key({limit, limit, limit, limit}).empty());
    CHECK(!asset_key(limit, limit).empty());
    IdentityStore long_ids(limit, limit);
    const IdentityUpdate longest{{limit, limit, limit, limit}, limit, limit, 1, false};
    CHECK(long_ids.apply(longest) == Result::Applied);
    CHECK(long_ids.set_override(longest.key, limit));
    IdentityStore reopened(limit, limit);
    CHECK(reopened.load(long_ids.save()));
    check_binding(reopened, longest, limit);

    const std::array<std::string, 9> malformed{
        "", "Room 1", "../wall", "x/y", "x\\y", "x|y", "x\ny", std::string("x\0y", 3), limit + "A"};
    for (const auto &bad : malformed) {
      CHECK(identity_key({bad, "room", "i1", "wall"}).empty());
      CHECK(identity_key({"house", bad, "i1", "wall"}).empty());
      CHECK(identity_key({"house", "room", bad, "wall"}).empty());
      CHECK(identity_key({"house", "room", "i1", bad}).empty());
      CHECK(asset_key("house", bad).empty());
      CHECK(asset_key(bad, "mesh7").empty());
    }
  });

  test("1064: rejected and repeated updates leave the receiver binding intact", [] {
    IdentityStore store("house", "blendity");
    const IdentityUpdate valid{{"house", "room", "i1", "wall"}, "blendity", "mesh7", 4, false};
    CHECK(store.apply(valid) == Result::Applied);
    CHECK(store.set_override(valid.key, "native_i1"));
    const std::string accepted = store.save();
    CHECK(store.apply(valid) == Result::Replay);
    CHECK(store.save() == accepted);

    auto wrong_scene = valid;
    wrong_scene.key.scene = "other_house";
    auto wrong_owner = valid;
    wrong_owner.owner = "another_sender";
    auto stale = valid;
    --stale.revision;
    auto conflict = valid;
    conflict.asset = "mesh8";
    auto conflicting_delete = valid;
    conflicting_delete.tombstone = true;
    auto bad_key = valid;
    bad_key.key.submesh = "../wall";
    auto bad_asset = valid;
    bad_asset.asset = "other_house/mesh7";
    auto zero_revision = valid;
    zero_revision.revision = 0;
    for (const auto &bad : {wrong_scene, wrong_owner, stale, conflict, conflicting_delete, bad_key,
                            bad_asset, zero_revision}) {
      CHECK(store.apply(bad) == Result::Rejected);
      CHECK(store.save() == accepted);
    }
    CHECK(!store.find(wrong_scene.key));
    CHECK(!store.set_override(valid.key, "../local"));
    CHECK(store.save() == accepted);
    check_binding(store, valid, "native_i1");
    CHECK(store.set_override(valid.key, ""));
    check_binding(store, valid, "");
  });

  test("1064: reopen preserves overrides and requires a newer explicit restore", [] {
    IdentityStore original("house", "blendity");
    const IdentityUpdate live{{"house", "room", "i1", "wall"}, "blendity", "mesh7", 7, false};
    auto removed = live;
    removed.key.instance = "i2";
    CHECK(original.apply(live) == Result::Applied);
    CHECK(original.apply(removed) == Result::Applied);
    CHECK(original.set_override(live.key, "native_i1"));
    CHECK(original.set_override(removed.key, "native_i2"));

    auto wrong_delete = removed;
    ++wrong_delete.revision;
    wrong_delete.tombstone = true;
    wrong_delete.asset = "wrong_mesh";
    const std::string before_delete = original.save();
    CHECK(original.apply(wrong_delete) == Result::Rejected);
    CHECK(original.save() == before_delete);

    IdentityUpdate tombstone = removed;
    ++tombstone.revision;
    tombstone.tombstone = true;
    CHECK(original.apply(tombstone) == Result::Applied);
    const std::string saved = original.save();
    IdentityStore reopened("house", "blendity");
    CHECK(reopened.load(saved));
    CHECK(reopened.save() == saved);
    check_binding(reopened, live, "native_i1");
    check_binding(reopened, tombstone, "native_i2");

    CHECK(reopened.apply(tombstone) == Result::Replay);
    CHECK(!reopened.set_override(removed.key, ""));
    CHECK(reopened.apply(removed, true) == Result::Rejected);
    removed.revision = tombstone.revision;
    CHECK(reopened.apply(removed, true) == Result::Rejected);
    removed.revision = std::numeric_limits<std::uint64_t>::max();
    CHECK(reopened.apply(removed) == Result::Rejected);
    auto foreign_restore = removed;
    foreign_restore.owner = "another_sender";
    CHECK(reopened.apply(foreign_restore, true) == Result::Rejected);
    CHECK(reopened.save() == saved);
    CHECK(reopened.apply(removed, true) == Result::Applied);
    CHECK(reopened.apply(removed, true) == Result::Replay);
    check_binding(reopened, removed, "native_i2");
    check_binding(reopened, live, "native_i1");
    IdentityStore restored("house", "blendity");
    CHECK(restored.load(reopened.save()));
    check_binding(restored, removed, "native_i2");
  });

  test("1064: corrupt or duplicate saved records never activate partial bindings", [] {
    const IdentityKey first{"house", "room", "i1", "wall"};
    const IdentityKey second{"house", "room", "i2", "wall"};
    // Both fixtures have valid v1 checksums. The second repeats a complete tombstone row.
    const std::string valid =
        "2543717127266400374\nLLID1|house|blendity\n"
        "room|i1|wall|mesh7|1|0|native_i1\nroom|i2|wall|mesh7|2|1|native_i2\n";
    const std::string duplicate =
        "12218056470940276606\nLLID1|house|blendity\n"
        "room|i1|wall|mesh7|1|0|native_i1\nroom|i2|wall|mesh7|2|1|native_i2\n"
        "room|i2|wall|mesh7|2|1|native_i2\n";

    IdentityStore store("house", "blendity");
    const std::string empty = store.save();
    std::string corrupt = valid;
    corrupt[corrupt.size() - 2] = '3';
    for (const auto &bad : {std::string(), valid.substr(0, valid.size() - 1), corrupt, duplicate}) {
      CHECK(!store.load(bad));
      CHECK(!store.find(first) && !store.find(second));
      CHECK(store.save() == empty);
    }

    IdentityStore another_scene("other_house", "blendity");
    IdentityStore another_owner("house", "another_sender");
    CHECK(!another_scene.load(valid));
    CHECK(!another_owner.load(valid));
    CHECK(store.load(valid));
    check_binding(store, {first, "blendity", "mesh7", 1, false}, "native_i1");
    check_binding(store, {second, "blendity", "mesh7", 2, true}, "native_i2");

    const IdentityUpdate newer{first, "blendity", "mesh8", 3, false};
    CHECK(store.apply(newer) == Result::Applied);
    const std::string newer_state = store.save();
    CHECK(!store.load(valid));
    CHECK(store.save() == newer_state);
    check_binding(store, newer, "native_i1");
  });
}
