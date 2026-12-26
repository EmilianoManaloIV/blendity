// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/assets/a126_assets_cleanup.h"

using namespace bl::artist126::assets;

namespace {

Asset texture(std::string id) {
  Asset asset;
  asset.id = id;
  asset.origin = id;
  asset.engineId = id + "-guid";
  asset.path = "Blendity/Textures/Color/" + id + ".png";
  asset.fingerprint = "bytes-v1";
  asset.revision = 4;
  asset.kind = Kind::TextureColor;
  return asset;
}

Evidence intact(const Asset &asset) {
  Evidence evidence;
  evidence.engineId = asset.engineId;
  evidence.fingerprint = asset.fingerprint;
  evidence.uniqueOwnership = true;
  evidence.referencesComplete = true;
  return evidence;
}

const Sync receipt{"project", "destination", "branch", 3, true};

}  // namespace

void test_asset_cleanup() {
  test("asset cleanup waits for a complete current sync on this branch", [] {
    Catalog catalog(receipt.project, receipt.destination, receipt.branch);
    CHECK(catalog.put(texture("oak")));
    int probes = 0, commits = 0;
    const Probe probe = [&](const Asset &asset) {
      ++probes;
      return intact(asset);
    };
    const Commit commit = [&](const Asset &, const Catalog &) {
      ++commits;
      return true;
    };

    for (const Sync &untrusted : {
            Sync{"project", "destination", "branch", 3, false},
            Sync{"different", "destination", "branch", 3, true},
            Sync{"project", "different", "branch", 3, true},
            Sync{"project", "destination", "different", 3, true},
            Sync{"project", "destination", "branch", 0, true},
            Sync{"project", "destination", "branch", 2, true},
            Sync{"project", "destination", "branch", 4, true},
         }) {
      const CleanupReport refused = cleanup(catalog, untrusted, 3, 100, probe, commit);
      CHECK(!refused.admitted);
      CHECK(refused.items.empty());
    }
    CHECK(!cleanup(catalog, receipt, 0, 100, probe, commit).admitted);
    CHECK(!cleanup(catalog, receipt, 3, 0, probe, commit).admitted);
    CHECK(probes == 0);
    CHECK(commits == 0);
    CHECK(catalog.find("oak")->recoveredAt == 0);
  });

  test("asset cleanup protects the other scene and rechecks native evidence after the last release", [] {
    Catalog catalog(receipt.project, receipt.destination, receipt.branch);
    const Asset asset = texture("oak");
    CHECK(catalog.put(asset));
    CHECK(catalog.add(asset.id, {"hall", "door"}));
    CHECK(catalog.add(asset.id, {"room", "stairs"}));
    CHECK(catalog.release(asset.id, {"room", "stairs"}));
    Evidence observed = intact(asset);
    int probes = 0, commits = 0;
    std::string persisted;
    const Probe probe = [&](const Asset &) {
      ++probes;
      return observed;
    };
    const Commit commit = [&](const Asset &before, const Catalog &staged) {
      ++commits;
      CHECK(before.recoveredAt == 0);
      CHECK(before.path == asset.path);
      CHECK(staged.find(asset.id)->path == asset.path);
      CHECK(staged.find(asset.id)->originalPath == asset.path);
      CHECK(staged.find(asset.id)->engineId == asset.engineId);
      CHECK(staged.find(asset.id)->revision == asset.revision);
      return staged.save(persisted);
    };
    auto reason = [&](uint64_t now) {
      const CleanupReport report = cleanup(catalog, receipt, 3, now, probe, commit);
      CHECK(report.admitted && report.items.size() == 1);
      return report.items.empty() ? CleanupReason::Eligible : report.items.front().reason;
    };
    CHECK(reason(100) == CleanupReason::CatalogUsers);
    CHECK(probes == 0);
    CHECK(catalog.find(asset.id)->users.count({"hall", "door"}) == 1);
    CHECK(catalog.release(asset.id, {"hall", "door"}));

    observed.engineId.clear();
    CHECK(reason(100) == CleanupReason::MissingProof);
    observed = intact(asset);
    observed.engineId = "replacement-guid";
    CHECK(reason(100) == CleanupReason::Ownership);
    observed = intact(asset);
    observed.uniqueOwnership = false;
    CHECK(reason(100) == CleanupReason::Ownership);
    observed = intact(asset);
    observed.fingerprint = "local-edit";
    CHECK(reason(100) == CleanupReason::Changed);
    observed = intact(asset);
    observed.pendingDelete = true;
    CHECK(reason(100) == CleanupReason::PendingDelete);
    observed = intact(asset);
    observed.externalUsers = true;
    CHECK(reason(100) == CleanupReason::ExternalUsers);
    observed = intact(asset);
    observed.referencesComplete = false;
    CHECK(reason(100) == CleanupReason::MissingProof);
    CHECK(commits == 0);
    CHECK(catalog.find(asset.id)->recoveredAt == 0);

    observed = intact(asset);
    CHECK(reason(100) == CleanupReason::Moved);
    CHECK(reason(200) == CleanupReason::AlreadyRecovered);
    CHECK(commits == 1);
    CHECK(probes == 8);
    Catalog reopened(receipt.project, receipt.destination, receipt.branch);
    CHECK(reopened.load(persisted));
    if (const Asset *stored = reopened.find(asset.id)) {
      CHECK(stored->recoveredAt == 100);
      CHECK(stored->fingerprint == asset.fingerprint);
      CHECK(stored->originalPath == asset.path);
    } else {
      CHECK(false);
    }
  });

  test("asset cleanup preserves the active entry after the adapter declines its move", [] {
    Catalog catalog(receipt.project, receipt.destination, receipt.branch);
    const Asset asset = texture("oak");
    CHECK(catalog.put(asset));
    std::string original;
    CHECK(catalog.save(original));
    const CleanupReport report = cleanup(catalog, receipt, 3, 100, intact,
      [&](const Asset &before, const Catalog &staged) {
        CHECK(before.id == asset.id);
        CHECK(staged.find(asset.id)->recoveredAt == 100);
        return false;
      });
    CHECK(report.admitted && report.items.size() == 1);
    CHECK(!report.items.empty() && report.items.front().reason == CleanupReason::CommitDeclined);
    std::string after;
    CHECK(catalog.save(after));
    CHECK(original == after);
    CHECK(catalog.add(asset.id, {"hall", "door"}));
  });

  test("asset cleanup keeps an active asset when its Recovery path belongs to another asset", [] {
    Catalog catalog(receipt.project, receipt.destination, receipt.branch);
    const Asset retired = texture("oak");
    CHECK(catalog.put(retired));
    CHECK(catalog.relocate(retired, retired.path, 99));
    Asset replacement = texture("walnut");
    replacement.path = retired.path;
    CHECK(catalog.put(replacement));

    int commits = 0;
    const CleanupReport report = cleanup(catalog, receipt, 3, 100, intact,
      [&](const Asset &, const Catalog &) {
        ++commits;
        return true;
      });
    CHECK(report.admitted && report.items.size() == 2);
    if (report.items.size() == 2) {
      CHECK(report.items[0].id == retired.id && report.items[0].reason == CleanupReason::AlreadyRecovered);
      CHECK(report.items[1].id == replacement.id && report.items[1].reason == CleanupReason::PathConflict);
    }
    CHECK(commits == 0);
    CHECK(catalog.find(retired.id)->recoveredAt == 99);
    CHECK(catalog.find(replacement.id)->recoveredAt == 0);
  });
}
