// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_assets_cleanup.h"

#include <utility>

namespace bl::artist126::assets {

bool matches_sync(const Catalog &catalog, const Sync &sync, uint64_t currentEpoch) {
  return sync.complete && currentEpoch != 0 && sync.epoch == currentEpoch &&
         !sync.project.empty() && !sync.destination.empty() && !sync.branch.empty() &&
         sync.project == catalog.project() && sync.destination == catalog.destination() &&
         sync.branch == catalog.branch();
}

CleanupReason removal_reason(const Asset &asset, const Probe &probe) {
  if (!asset.users.empty()) return CleanupReason::CatalogUsers;
  if (!probe) return CleanupReason::MissingProof;

  const Evidence evidence = probe(asset);
  if (evidence.engineId.empty() || evidence.fingerprint.empty())
    return CleanupReason::MissingProof;
  if (!evidence.uniqueOwnership || evidence.engineId != asset.engineId)
    return CleanupReason::Ownership;
  if (evidence.fingerprint != asset.fingerprint) return CleanupReason::Changed;
  if (evidence.pendingDelete) return CleanupReason::PendingDelete;
  if (evidence.externalUsers) return CleanupReason::ExternalUsers;
  if (!evidence.referencesComplete) return CleanupReason::MissingProof;
  return CleanupReason::Eligible;
}

static CleanupReason retire(Catalog &catalog, const Asset &asset, uint64_t utcNow,
                            const Probe &probe, const Commit &commit) {
  if (asset.recoveredAt != 0) return CleanupReason::AlreadyRecovered;
  const CleanupReason reason = removal_reason(asset, probe);
  if (reason != CleanupReason::Eligible) return reason;
  if (!commit) return CleanupReason::CommitDeclined;

  Catalog staged = catalog;
  // The adapter resolves the same relative path against the separate Recovery root.
  if (!staged.relocate(asset, asset.path, utcNow)) return CleanupReason::PathConflict;
  if (!commit(asset, staged)) return CleanupReason::CommitDeclined;
  catalog = std::move(staged);
  return CleanupReason::Moved;
}

CleanupReport cleanup(Catalog &catalog, const Sync &sync, uint64_t currentEpoch,
                      uint64_t utcNow, const Probe &probe, const Commit &commit) {
  CleanupReport report;
  if (utcNow == 0 || !matches_sync(catalog, sync, currentEpoch)) return report;
  report.admitted = true;
  report.items.reserve(catalog.entries().size());
  for (const auto &entry : catalog.entries())
    report.items.push_back({entry.first, CleanupReason::MissingProof});
  // Each successful transaction replaces the catalog's storage.
  for (CleanupItem &item : report.items)
    item.reason = retire(catalog, *catalog.find(item.id), utcNow, probe, commit);
  return report;
}

}  // namespace bl::artist126::assets
