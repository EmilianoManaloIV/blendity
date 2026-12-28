// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/assets/a126_assets_service.h"

namespace {
using namespace bl::artist126::assets;

Asset generated(const std::string &id, const std::string &path) {
  return {id, "source-" + id, "guid-" + id, path, "bytes-" + id, 3,
          Kind::TextureColor, {}, {}, 0};
}

Evidence intact(const Asset &asset) {
  return {asset.engineId, asset.fingerprint, true, true, false, false};
}

void wrong_branch_snapshot() {
  Catalog current("project", "unity", "main");
  Asset oak = generated("oak", "Old/Oak.png");
  oak.users = {{"hall", "door"}, {"room", "stairs"}};
  CHECK(current.put(oak));
  const auto expectedUsers = oak.users;
  oak.path = "Blendity/Textures/Color/Dark Oak.png";
  oak.revision = 4;
  oak.users.clear();
  CHECK(current.put(oak));
  std::string latest, wrongBranch;
  CHECK(current.save(latest));
  Catalog other("project", "unity", "experiment");
  oak.revision = 99;
  CHECK(other.put(oak));
  CHECK(other.save(wrongBranch));

  Catalog reopened("project", "unity", "main");
  CHECK(reopened.load(latest));
  CHECK(!reopened.load(wrongBranch));
  const Asset *stored = reopened.find("oak");
  CHECK(stored && stored->revision == 4 && stored->path == oak.path);
  CHECK(stored && stored->users == expectedUsers && stored->origin == oak.origin);
}

void native_name_reservations() {
  Catalog catalog("project", "unity", "main");
  const auto oak = generated("oak", "Legacy/Oak.png");
  CHECK(catalog.put(oak));
  // The native inventory reserves Oak.png because its detached metadata exists.
  std::vector<LayoutEntry> files{{oak.path}, {"blendity/Textures/Color/OAK.PNG"},
                                 {"blendity/Textures/Color/Oak_2.png", true}};
  LayoutPreview preview, repeat;
  CHECK(preview_layout(catalog, files, preview));
  std::reverse(files.begin(), files.end());
  CHECK(preview_layout(catalog, files, repeat));
  CHECK(preview.moves().size() == 1 && repeat.moves().size() == 1);
  if (preview.moves().size() != 1 || repeat.moves().size() != 1) return;
  CHECK(preview.moves().front().path == "blendity/Textures/Color/Oak_3.png");
  CHECK(repeat.moves().front().path == preview.moves().front().path);

  files.push_back({"blendity/Textures/Color/oak_3.png"});
  int commits = 0;
  const Commit commit = [&](const Asset &, const Catalog &) {
    ++commits;
    return false;
  };
  CHECK(apply_layout(catalog, files, preview, commit).status == LayoutStatus::Stale);
  CHECK(commits == 0);
  const Asset *stored = catalog.find(oak.id);
  CHECK(stored && stored->path == oak.path && stored->engineId == oak.engineId);
}

void interrupted_cleanup_retry() {
  Catalog catalog("project", "unity", "main");
  const auto oak = generated("oak", "Legacy/Oak.png");
  const auto pine = generated("pine", "Legacy/Pine.png");
  CHECK(catalog.put(oak));
  CHECK(catalog.put(pine));
  const Sync receipt{"project", "unity", "main", 9, true};
  bool pineWritable = false;
  std::string persisted;
  const Commit commit = [&](const Asset &before, const Catalog &staged) {
    if (before.id == pine.id && !pineWritable) return false;
    return staged.save(persisted);
  };

  const auto interrupted = cleanup(catalog, receipt, 9, 100, intact, commit);
  CHECK(interrupted.admitted && interrupted.items.size() == 2);
  if (interrupted.items.size() != 2) return;
  CHECK(interrupted.items[0].id == oak.id && interrupted.items[0].reason == CleanupReason::Moved);
  CHECK(interrupted.items[1].id == pine.id && interrupted.items[1].reason == CleanupReason::CommitDeclined);

  Catalog reopened("project", "unity", "main");
  CHECK(reopened.load(persisted));
  const auto *stillActive = reopened.find(pine.id);
  CHECK(stillActive && stillActive->recoveredAt == 0 && stillActive->path == pine.path);
  pineWritable = true;
  const auto resumed = cleanup(reopened, receipt, 9, 110, intact, commit);
  CHECK(resumed.admitted && resumed.items.size() == 2);
  if (resumed.items.size() != 2) return;
  CHECK(resumed.items[0].reason == CleanupReason::AlreadyRecovered);
  CHECK(resumed.items[1].reason == CleanupReason::Moved);
  const auto *first = reopened.find(oak.id);
  const auto *second = reopened.find(pine.id);
  CHECK(first && first->recoveredAt == 100 && first->engineId == oak.engineId);
  CHECK(second && second->recoveredAt == 110 && second->originalPath == pine.path);
}

void restart_after_clock_rollback() {
  Catalog previous("project", "unity", "main");
  const auto oak = generated("oak", "Legacy/Oak.png");
  const auto pine = generated("pine", "Legacy/Pine.png");
  CHECK(previous.put(oak));
  CHECK(previous.relocate(oak, oak.path, 200));
  CHECK(previous.put(pine));
  std::string snapshot;
  CHECK(previous.save(snapshot));

  Catalog reopened("project", "unity", "main");
  CHECK(reopened.load(snapshot));
  int writes = 0;
  Endpoint endpoint{reopened, {"project", "unity", "main", 9, true}, [] { return uint64_t{9}; },
                    intact, [&](const Asset &, const Catalog &staged) {
                      ++writes;
                      return staged.save(snapshot);
                    }, {}, {}, 0, 0};
  const Maintenance rolledBack = finish_sync(endpoint, 199, "1");
  CHECK(!rolledBack.recovery.admitted && !rolledBack.expiry.admitted);
  CHECK(writes == 0);
  const auto *active = reopened.find(pine.id);
  CHECK(active && active->recoveredAt == 0);

  const Maintenance caughtUp = finish_sync(endpoint, 200, "1");
  CHECK(caughtUp.recovery.admitted && caughtUp.expiry.admitted);
  CHECK(writes == 1);
  const auto *retired = reopened.find(pine.id);
  CHECK(retired && retired->recoveredAt == 200);
}

void stale_proof_cannot_commit() {
  Catalog catalog("project", "unity", "main");
  const auto oak = generated("oak", "Legacy/Oak.png");
  CHECK(catalog.put(oak));
  uint64_t epoch = 9;
  int proofs = 0, writes = 0;
  Endpoint endpoint{catalog, {"project", "unity", "main", epoch, true}, [&] { return epoch; },
                    [&](const Asset &asset) {
                      ++proofs;
                      epoch = 0;
                      return intact(asset);
                    },
                    [&](const Asset &, const Catalog &) {
                      ++writes;
                      return true;
                    }, {}, {}, 0, 0};
  const Maintenance interrupted = finish_sync(endpoint, 100, "7");
  CHECK(interrupted.recovery.admitted && !interrupted.expiry.admitted);
  CHECK(proofs == 1 && writes == 0);
  const auto *active = catalog.find(oak.id);
  CHECK(active && active->recoveredAt == 0 && active->path == oak.path);
}

void latest_receipt_needs_latest_preview() {
  Catalog catalog("project", "unity", "main");
  const auto oak = generated("oak", "Legacy/Oak.png");
  CHECK(catalog.put(oak));
  uint64_t epoch = 9;
  int commits = 0;
  auto endpoint = std::make_shared<Endpoint>(Endpoint{
      catalog, {"project", "unity", "main", epoch, true}, [&] { return epoch; }, intact,
      [&](const Asset &, const Catalog &staged) {
        ++commits;
        std::string snapshot;
        return staged.save(snapshot);
      },
      [&](std::vector<LayoutEntry> &files) {
        const auto *active = catalog.find(oak.id);
        if (!active) return false;
        files.push_back({active->path});
        return true;
      }, {}, 0, 0});
  const std::weak_ptr<Endpoint> selected = endpoint;
  const std::vector<std::string> preview{"livelink", "assets", "preview"};
  const std::vector<std::string> apply{"livelink", "assets", "apply"};
  CHECK(asset_command(preview, selected, {}).find("1 proposed move") != std::string::npos);
  endpoint->receipt.epoch = ++epoch;
  // The first command after rebind sees a complete matching receipt already.
  CHECK(asset_command(apply, selected, {}).find("Preview") != std::string::npos);
  CHECK(commits == 0);
  CHECK(asset_command(preview, selected, {}).find("1 proposed move") != std::string::npos);
  CHECK(asset_command(apply, selected, {}).find("1 file") != std::string::npos);
  CHECK(commits == 1);
}
}  // namespace

void test_asset_independent() {
  test("artist126 a valid snapshot from another branch cannot replace a renamed shared texture", wrong_branch_snapshot);
  test("artist126 migration rechecks native metadata and folder name reservations", native_name_reservations);
  test("artist126 cleanup resumes after a partial success and catalog restart", interrupted_cleanup_retry);
  test("artist126 maintenance waits for the clock to catch up after catalog restart", restart_after_clock_rollback);
  test("artist126 a matching receipt on a new epoch still needs a fresh migration preview", latest_receipt_needs_latest_preview);
  test("artist126 cleanup cannot commit after losing its connection during the ownership check", stale_proof_cannot_commit);
}
