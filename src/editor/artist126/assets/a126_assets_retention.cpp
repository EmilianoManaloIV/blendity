// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_assets_retention.h"

#include <charconv>
#include <utility>

namespace bl::artist126::assets {
namespace {

constexpr uint64_t secondsPerDay = 24 * 60 * 60;

bool retention_seconds(std::string_view setting, uint64_t &seconds) {
  if (setting.empty()) {
    seconds = 7 * secondsPerDay;
    return true;
  }
  if (setting.front() < '0' || setting.front() > '9') return false;
  int days = 0;
  const char *end = setting.data() + setting.size();
  const auto parsed = std::from_chars(setting.data(), end, days);
  if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
  seconds = static_cast<uint64_t>(days) * secondsPerDay;
  return true;
}

bool restore_verified(const Asset &asset, const Probe &probe) {
  if (!probe) return false;
  const Evidence evidence = probe(asset);
  return evidence.uniqueOwnership && evidence.engineId == asset.engineId &&
         evidence.fingerprint == asset.fingerprint && evidence.referencesComplete &&
         !evidence.pendingDelete;
}

}  // namespace

RestoreResult restore(Catalog &catalog, const Sync &sync, uint64_t currentEpoch,
                      std::string_view id, const Probe &probe, const Commit &commit) {
  if (!matches_sync(catalog, sync, currentEpoch)) return RestoreResult::Stale;
  const Asset *asset = catalog.find(id);
  if (!asset || !asset->recoveredAt) return RestoreResult::NotRecovered;
  if (!restore_verified(*asset, probe)) return RestoreResult::Unverified;

  Catalog staged = catalog;
  if (!staged.relocate(*asset, asset->originalPath, 0)) return RestoreResult::PathConflict;
  if (!commit || !commit(*asset, staged)) return RestoreResult::CommitDeclined;

  catalog = std::move(staged);
  return RestoreResult::Restored;
}

ExpiryReport expire(Catalog &catalog, const Sync &sync, uint64_t currentEpoch, uint64_t utcNow,
                    std::string_view retentionDays, const Probe &probe, const Commit &commit) {
  ExpiryReport report;
  uint64_t seconds = 0;
  if (utcNow == 0 || !matches_sync(catalog, sync, currentEpoch) ||
      !retention_seconds(retentionDays, seconds) || !probe || !commit)
    return report;

  // Scan all timestamps before changing anything. Catalog replacement after
  // a successful native transaction invalidates iterators, so keep IDs.
  std::vector<std::string> candidates;
  for (const auto &[id, asset] : catalog.entries()) {
    if (asset.recoveredAt > utcNow) return report;
    if (asset.recoveredAt && utcNow - asset.recoveredAt >= seconds)
      candidates.push_back(id);
  }

  report.admitted = true;
  for (const auto &id : candidates) {
    const Asset &asset = *catalog.find(id);
    if (removal_reason(asset, probe) != CleanupReason::Eligible) continue;
    Catalog staged = catalog;
    if (!staged.erase_recovered(asset) || !commit(asset, staged)) continue;
    catalog = std::move(staged);
    ++report.expired;
  }
  return report;
}

}  // namespace bl::artist126::assets
