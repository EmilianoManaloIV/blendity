// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/assets/a126_assets_retention.h"

using namespace bl::artist126::assets;

namespace {

constexpr uint64_t day = 86400;
constexpr uint64_t recoveryTime = 100;
const Sync receipt{"project", "unity", "main", 5, true};

Catalog catalog_for_receipt() {
  return Catalog(receipt.project, receipt.destination, receipt.branch);
}

Asset recover(Catalog &catalog, const std::string &id, uint64_t at = recoveryTime) {
  Asset asset;
  asset.id = asset.origin = id;
  asset.engineId = id + "-guid";
  asset.path = "Blendity/Textures/Color/" + id + ".png";
  asset.fingerprint = "original-bytes";
  asset.revision = 4;
  asset.kind = Kind::TextureColor;
  CHECK(catalog.put(asset));
  CHECK(catalog.relocate(asset, asset.path, at));
  return asset;
}

Evidence intact(const Asset &asset) {
  return {asset.engineId, asset.fingerprint, true, true, false, false};
}

}  // namespace

void test_asset_retention() {
  test("asset recovery restores the original path and renewed references after restart", [] {
    Catalog catalog = catalog_for_receipt();
    const Asset original = recover(catalog, "oak");
    const User first{"hall", "door"}, second{"room", "stairs"};
    CHECK(catalog.add(original.id, first));
    CHECK(catalog.add(original.id, second));
    std::string snapshot;
    CHECK(catalog.save(snapshot));
    Catalog reopened = catalog_for_receipt();
    CHECK(reopened.load(snapshot));

    int commits = 0;
    const Commit save = [&](const Asset &before, const Catalog &staged) {
      ++commits;
      CHECK(before.recoveredAt == recoveryTime);
      CHECK(before.originalPath == original.path);
      return staged.save(snapshot);
    };
    CHECK(restore(reopened, receipt, 4, original.id, intact, save) == RestoreResult::Stale);
    CHECK(restore(reopened, receipt, 5, original.id, intact, save) == RestoreResult::Restored);
    CHECK(restore(reopened, receipt, 5, original.id, intact, save) == RestoreResult::NotRecovered);
    CHECK(commits == 1);

    Catalog persisted = catalog_for_receipt();
    CHECK(persisted.load(snapshot));
    const Asset *restored = persisted.find(original.id);
    CHECK(restored != nullptr);
    if (!restored) return;
    CHECK(restored->recoveredAt == 0);
    CHECK(restored->originalPath.empty());
    CHECK(restored->path == original.path);
    CHECK(restored->engineId == original.engineId);
    CHECK(restored->fingerprint == original.fingerprint);
    CHECK(restored->revision == original.revision);
    CHECK(restored->users.size() == 2);
    CHECK(restored->users.count(first) == 1);
    CHECK(restored->users.count(second) == 1);
  });

  test("asset recovery leaves files in Recovery after edits, unknown ownership or a refused restore", [] {
    Catalog catalog = catalog_for_receipt();
    const Asset original = recover(catalog, "oak");
    const Evidence edited{original.engineId, "locally-edited", true, true, false, false};
    const Evidence unowned{original.engineId, original.fingerprint, false, true, false, false};
    const Evidence incomplete{original.engineId, original.fingerprint, true, false, false, false};
    const Evidence pending{original.engineId, original.fingerprint, true, true, false, true};
    int commits = 0;
    const Commit denied = [&](const Asset &, const Catalog &) {
      ++commits;
      return false;
    };
    for (const Evidence &observed : {edited, unowned, incomplete, pending, Evidence{}}) {
      CHECK(restore(catalog, receipt, 5, original.id, [&](const Asset &) { return observed; },
                    denied) == RestoreResult::Unverified);
    }
    CHECK(commits == 0);

    Asset conflicting = original;
    conflicting.id = conflicting.origin = "unrelated";
    conflicting.engineId = "different-guid";
    CHECK(catalog.put(conflicting));
    CHECK(restore(catalog, receipt, 5, original.id, intact, denied) == RestoreResult::PathConflict);
    CHECK(commits == 0);

    const Asset other = recover(catalog, "walnut");
    std::string before, after;
    CHECK(catalog.save(before));
    CHECK(restore(catalog, receipt, 5, other.id, intact, denied) == RestoreResult::CommitDeclined);
    CHECK(commits == 1);
    CHECK(catalog.save(after));
    CHECK(after == before);
  });

  test("asset expiry applies the current retention policy at the exact UTC boundary", [] {
    Catalog catalog = catalog_for_receipt();
    recover(catalog, "oak");
    Asset active = recover(catalog, "active");
    const Asset *recovered = catalog.find(active.id);
    CHECK(recovered != nullptr);
    if (!recovered) return;
    CHECK(catalog.relocate(*recovered, active.path, 0));

    int probes = 0, commits = 0;
    std::string snapshot;
    const Probe probe = [&](const Asset &asset) {
      ++probes;
      return intact(asset);
    };
    const Commit save = [&](const Asset &before, const Catalog &staged) {
      ++commits;
      CHECK(staged.find(before.id) == nullptr);
      return staged.save(snapshot);
    };
    CHECK(expire(catalog, receipt, 5, recoveryTime + 7 * day - 1, {}, probe, save).expired == 0);
    CHECK(expire(catalog, receipt, 5, recoveryTime + 7 * day, "8", probe, save).expired == 0);
    CHECK(probes == 0);
    const auto exact = expire(catalog, receipt, 5, recoveryTime + 7 * day, {}, probe, save);
    CHECK(exact.admitted && exact.expired == 1);
    CHECK(expire(catalog, receipt, 5, recoveryTime + 8 * day, {}, probe, save).expired == 0);
    CHECK(probes == 1 && commits == 1);
    Catalog reopened = catalog_for_receipt();
    CHECK(reopened.load(snapshot));
    CHECK(reopened.find("oak") == nullptr);
    CHECK(reopened.find("active") != nullptr);
  });

  test("asset expiry defers on backwards time, invalid settings and stale receipts", [] {
    Catalog catalog = catalog_for_receipt();
    recover(catalog, "older");
    recover(catalog, "newer", recoveryTime + 9 * day);
    int probes = 0, commits = 0;
    const Probe probe = [&](const Asset &asset) {
      ++probes;
      return intact(asset);
    };
    const Commit remove = [&](const Asset &, const Catalog &) {
      ++commits;
      return true;
    };
    const uint64_t now = recoveryTime + 9 * day;
    CHECK(!expire(catalog, receipt, 5, now - 1, "0", probe, remove).admitted);
    CHECK(!expire(catalog, receipt, 5, 0, "7", probe, remove).admitted);
    CHECK(!expire(catalog, receipt, 4, now, "7", probe, remove).admitted);
    CHECK(!expire(catalog, receipt, 5, now, "7", {}, remove).admitted);
    for (const auto *bad : {"-1", " 1", "1 ", "1.5", "+1", "2147483648", "abc"}) {
      CHECK(!expire(catalog, receipt, 5, now, bad, probe, remove).admitted);
    }
    CHECK(probes == 0 && commits == 0);
    const auto zero = expire(catalog, receipt, 5, now, "0", probe, remove);
    CHECK(zero.admitted && zero.expired == 2);
    CHECK(probes == 2 && commits == 2);
    CHECK(catalog.entries().empty());
  });

  test("asset expiry rechecks disuse and preserves the catalog when native removal fails", [] {
    Catalog catalog = catalog_for_receipt();
    const Asset original = recover(catalog, "oak");
    const User renewed{"hall", "door"};
    CHECK(catalog.add(original.id, renewed));
    Evidence observed = intact(original);
    int probes = 0, commits = 0;
    const Probe probe = [&](const Asset &) {
      ++probes;
      return observed;
    };
    const Commit denied = [&](const Asset &, const Catalog &) {
      ++commits;
      return false;
    };
    auto expire_now = [&] { return expire(catalog, receipt, 5, recoveryTime + day, "1", probe, denied); };
    CHECK(expire_now().expired == 0);
    CHECK(probes == 0);
    CHECK(catalog.release(original.id, renewed));
    observed.fingerprint = "edited";
    CHECK(expire_now().expired == 0);
    observed = intact(original);
    observed.externalUsers = true;
    CHECK(expire_now().expired == 0);
    observed = intact(original);
    observed.referencesComplete = false;
    CHECK(expire_now().expired == 0);
    CHECK(commits == 0);

    observed = intact(original);
    std::string before, after;
    CHECK(catalog.save(before));
    CHECK(expire_now().expired == 0);
    CHECK(commits == 1);
    CHECK(catalog.save(after));
    CHECK(after == before);
  });
}
