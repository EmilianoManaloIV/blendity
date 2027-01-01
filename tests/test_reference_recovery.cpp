// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/reference_recovery.h"
#include "../src/scene/reference_exclusion.h"

#include <filesystem>

namespace {
namespace disk = std::filesystem;
using reference_recovery::Entry;
using reference_recovery::State;
using reference_inventory::Result;
constexpr uint64_t start_time = 1000000;
constexpr uint64_t day_seconds = 86400;

struct RecoveryRoom {
  const link_identity::Scope scope{"artist", "main", "room"};
  const link_identity::Target target{scope, "wall", "renderer", "panel"};
  const reference_inventory::Source sender{"Unity", scope, 1};
  Scene scene;
  reference_apply::References refs{scene};
  project_settings::Store settings;
  reference_geometry::Geometry geometry;
  ChangeRecord source;
  std::string folder;
  std::vector<Entry> entries;

  bool open()
  {
    auto dir = disk::temp_directory_path() / ("blendity-r7-" + std::to_string(std::random_device{}()));
    if (!disk::create_directory(dir)) return false;
    folder = dir.u8string();
    Mat4 world;
    world.at(0, 3) = 17;
    const auto placement = reference_identity::identify("Unity", scope, target, reference_identity::Origin::Native, world);
    if (!placement) return false;
    auto mesh = std::make_shared<Mesh>();
    mesh->positions = {{0, 0, 0}, {2, 0, 0}, {0, 1, 0}};
    mesh->corner_verts = {0, 1, 2};
    mesh->face_offsets = {0, 3};
    geometry = {*placement, mesh};
    source = {placement->placement, 1, "panel-triangle"};
    return refs.apply(source, geometry) == RevisionResult::Applied;
  }

  bool deleted(reference_recovery::Store &store)
  {
    reference_inventory::Inventory batch(sender, reference_inventory::Coverage::Partial, 1);
    batch.confirm_deleted(target);
    const auto result = batch.evaluate(sender, target, refs.record(source.stream), 2);
    return store.confirm(result, source, geometry, 2, settings, start_time);
  }

  ~RecoveryRoom()
  {
    if (folder.empty()) return;
    std::error_code error;
    for (const auto &file : fs::list(folder))
      if (!file.is_dir && fs::extension(file.name) == ".blref") fs::remove_file(fs::join(folder, file.name));
    disk::remove(disk::u8path(folder), error);
  }
};
}  // namespace

void tests_reference_recovery()
{
  using reference_recovery::Store;
  test("R7 confirmed deletion restores once after reload and stays out of outbound inventory", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    const auto &key = room.source.stream;
    CHECK(room.deleted(store));
    CHECK(!room.refs.find(key) && room.scene.object_count() == 0);
    CHECK(!room.deleted(store));
    const auto *checkpoint = room.refs.record(key);
    CHECK(checkpoint && checkpoint->confirmed.revision == 2);
    if (!checkpoint) return;
    Scene reopened;
    auto *artist = reopened.create("Wall");
    reference_apply::References refs(reopened);
    CHECK(refs.load(0, *checkpoint, true));
    Store saved(refs, room.folder);
    const auto last = start_time + 7 * day_seconds - 1;
    CHECK(saved.list(last, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    const Entry copy = room.entries.front();
    CHECK(copy.state == State::Recoverable && copy.expires == last + 1);
    const auto files = fs::list(room.folder);
    CHECK(files.size() == 1 && saved.bytes(copy) == files.front().size);
    CHECK(saved.restore(copy, last));
    CHECK(!saved.bytes(copy));
    CHECK(!saved.restore(copy, last));
    auto *wall = refs.find(key);
    CHECK(wall && wall->mesh_filter() && wall->mesh_filter()->mesh);
    if (!wall || !wall->mesh_filter() || !wall->mesh_filter()->mesh) return;
    const auto mesh = wall->mesh_filter()->mesh;
    CHECK(mesh->positions.size() == 3 && mesh->positions[1].x == 2);
    CHECK(mesh->corner_verts == room.geometry.mesh->corner_verts && wall->world_position().x == 17);
    std::set<uint64_t> outbound;
    CHECK(reference_exclusion::inventory(reopened, outbound));
    CHECK(outbound.size() == 1 && outbound.count(artist->id) && !outbound.count(wall->id));
    CHECK(refs.apply(room.source, room.geometry) == RevisionResult::Stale);
    CHECK(saved.list(last, room.entries) && room.entries.size() == 1 && room.entries[0].state == State::Missing);
    CHECK(refs.apply({key, 3, "returned"}, room.geometry) == RevisionResult::Applied);
    CHECK(refs.find(key) == wall && reopened.object_count() == 2);
    CHECK(saved.expire(last) && fs::list(room.folder).empty());
  });

  test("R7 custom retention ends at the exact deadline and never extends on a repeat", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    CHECK(room.settings.set("reference_retention_days", "2"));
    CHECK(room.deleted(store));
    const auto deadline = start_time + 2 * day_seconds;
    CHECK(store.list(deadline - 1, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    const Entry copy = room.entries[0];
    CHECK(copy.expires == deadline && !store.restore(copy, deadline));
    CHECK(store.list(deadline, room.entries) && room.entries.empty());
    CHECK(store.expire(deadline) && fs::list(room.folder).empty());
    CHECK(!store.restore(copy, deadline - 1));
  });

  test("R7 keep missing and review wait for an explicit decision", [] {
    for (const std::string policy : {"keep", "review"}) {
      RecoveryRoom room;
      const bool opened = room.open();
      CHECK(opened);
      if (!opened) return;
      Store store(room.refs, room.folder);
      CHECK(room.settings.set("reference_deletion", policy));
      CHECK(room.deleted(store));
      const auto later = start_time + 60 * day_seconds;
      CHECK(store.expire(later));
      CHECK(store.list(later, room.entries) && room.entries.size() == 1);
      if (room.entries.empty()) continue;
      const Entry entry = room.entries.front();
      CHECK(entry.state == (policy == "keep" ? State::Missing : State::Review));
      auto *object = room.refs.find(room.source.stream);
      CHECK(object && reference_exclusion::excluded(*object));
      CHECK(!store.restore(entry, later));
      CHECK(store.remove(entry, room.settings, later));
      CHECK(!store.remove(entry, room.settings, later));
      CHECK(!room.refs.find(room.source.stream));
      CHECK(store.list(later, room.entries) && room.entries.size() == 1 &&
            room.entries[0].expires == later + 7 * day_seconds);
    }
  });

  test("R7 a kept review and a returning source invalidate old removal actions", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    CHECK(room.settings.set("reference_deletion", "review") && room.deleted(store));
    CHECK(store.list(start_time, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    const Entry review = room.entries.front();
    CHECK(store.keep(review) && !store.remove(review, room.settings, start_time));
    CHECK(store.list(start_time, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    const Entry kept = room.entries.front();
    CHECK(kept.state == State::Missing);
    CHECK(room.refs.apply({room.source.stream, 3, "returned"}, room.geometry) == RevisionResult::Applied);
    CHECK(!store.remove(kept, room.settings, start_time));
    CHECK(room.scene.object_count() == 1);
  });

  test("R7 no deletion on absence, stale input, failed storage or a child owned by the artist", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    for (auto evidence : {Result::Keep, Result::Hide, Result::Present})
      CHECK(!store.confirm(evidence, room.source, room.geometry, 2, room.settings, start_time));
    CHECK(!store.confirm(Result::Deleted, room.source, room.geometry, 1, room.settings, start_time));
    const auto blocked = fs::join(room.folder, "blocked");
    CHECK(fs::write_file(blocked, "keep"));
    Store unwritable(room.refs, blocked);
    CHECK(!room.deleted(unwritable));
    std::string original;
    CHECK(fs::read_file(blocked, original) && original == "keep");
    CHECK(fs::remove_file(blocked));
    auto *wall = room.refs.find(room.source.stream);
    CHECK(wall);
    if (!wall) return;
    room.scene.create("Artist child", wall);
    CHECK(!room.deleted(store));
    CHECK(room.scene.object_count() == 2 && fs::list(room.folder).empty());
    const auto *record = room.refs.record(room.source.stream);
    CHECK(record && record->confirmed.revision == 1);
  });

  test("R7 review uses retention at removal and zero days leaves no recoverable copy", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    CHECK(room.settings.set("reference_deletion", "review") && room.deleted(store));
    CHECK(store.list(start_time, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    const Entry review = room.entries.front();
    CHECK(room.settings.set("reference_retention_days", "0"));
    CHECK(store.remove(review, room.settings, start_time + day_seconds));
    CHECK(!room.refs.find(room.source.stream) && fs::list(room.folder).empty());
    CHECK(!store.keep(review) && !store.remove(review, room.settings, start_time + day_seconds));
    CHECK(store.list(start_time + day_seconds, room.entries) && room.entries.empty());
    CHECK(room.refs.apply(room.source, room.geometry) == RevisionResult::Stale);
  });

  test("R7 stale recovery cannot overwrite a returning wall or remove an unrelated file", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    CHECK(room.deleted(store));
    CHECK(store.list(start_time, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    const Entry saved = room.entries.front();
    const auto unrelated = fs::join(room.folder, "notes.txt");
    CHECK(fs::write_file(unrelated, "keep"));
    room.geometry.placement.world.at(0, 3) = 42;
    CHECK(room.refs.apply({room.source.stream, 3, "new-wall"}, room.geometry) == RevisionResult::Applied);
    CHECK(!store.restore(saved, start_time + 1));
    CHECK(store.expire(start_time + 1));
    auto *wall = room.refs.find(room.source.stream);
    CHECK(wall && wall->world_position().x == 42 && room.scene.object_count() == 1);
    std::string text;
    CHECK(fs::read_file(unrelated, text) && text == "keep");
    CHECK(fs::remove_file(unrelated));
  });

  test("R7 unsaved restore and zero-day removal cannot consume the saved deletion checkpoint", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    CHECK(room.deleted(store));
    const auto *record = room.refs.record(room.source.stream);
    if (!record || !store.list(start_time, room.entries) || room.entries.size() != 1) { CHECK(false); return; }
    const auto saved = *record;
    const Entry copy = room.entries.front();
    CHECK(store.restore(copy, start_time));
    CHECK(store.list(start_time, room.entries) && room.entries.size() == 1);
    if (room.entries.empty()) return;
    CHECK(room.settings.set("reference_retention_days", "0"));
    CHECK(store.remove(room.entries.front(), room.settings, start_time + 1));
    CHECK(store.list(start_time + 1, room.entries) && room.entries.empty());
    CHECK(!store.restore(copy, start_time + 1));
    CHECK(room.refs.apply({room.source.stream, 3, "returned"}, room.geometry) == RevisionResult::Applied);
    CHECK(store.expire(start_time + 1, false));
    Scene reopened;
    reference_apply::References refs(reopened);
    CHECK(refs.load(0, saved, true));
    Store retry(refs, room.folder);
    CHECK(retry.load(copy, room.geometry.placement.mesh));
    CHECK(retry.restore(copy, start_time + 2) && !retry.restore(copy, start_time + 2));
    CHECK(reopened.object_count() == 1 && reference_exclusion::excluded(*reopened.roots.front()));
  });

  test("R7 damaged recovery bytes cannot introduce a partial object", [] {
    RecoveryRoom room;
    const bool opened = room.open();
    CHECK(opened);
    if (!opened) return;
    Store store(room.refs, room.folder);
    CHECK(room.deleted(store));
    CHECK(store.list(start_time, room.entries) && room.entries.size() == 1);
    const auto files = fs::list(room.folder);
    if (files.size() != 1 || room.entries.empty()) return;
    const auto path = fs::join(room.folder, files.front().name);
    CHECK(fs::write_file(path, "truncated"));
    CHECK(!store.restore(room.entries[0], start_time));
    CHECK(!store.expire(start_time + 10 * day_seconds));
    CHECK(room.scene.object_count() == 0 && fs::exists(path));
  });
}
