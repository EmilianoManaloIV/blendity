// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_assets_layout.h"

#include <vector>

namespace bl::artist126::assets {

// Receiver-issued after a complete, committed sync. The current epoch must advance
// whenever the sync is invalidated, such as a reconnect, branch change or restore.
struct Sync {
  std::string project, destination, branch;
  uint64_t epoch = 0;
  bool complete = false;
};

bool matches_sync(const Catalog &catalog, const Sync &sync, uint64_t currentEpoch);

struct Evidence {
  std::string engineId, fingerprint;
  bool uniqueOwnership = false;
  bool referencesComplete = false;  // Includes live and offline project data and pending work.
  bool externalUsers = false;
  bool pendingDelete = false;
};

// Read fresh native evidence about the expected asset in its current root. Missing
// or unreadable evidence must use the default fields for the facts it cannot prove.
using Probe = std::function<Evidence(const Asset &)>;

enum class CleanupReason {
  Eligible, Moved, AlreadyRecovered, CatalogUsers, MissingProof, Ownership,
  Changed, PendingDelete, ExternalUsers, PathConflict, CommitDeclined,
};

struct CleanupItem {
  std::string id;
  CleanupReason reason;
};

struct CleanupReport {
  bool admitted = false;
  std::vector<CleanupItem> items;
};

// Shared disuse check for moving and expiring generated assets.
CleanupReason removal_reason(const Asset &asset, const Probe &probe);

// Run on the catalog's owning job with a current receiver epoch and trusted UTC
// seconds. The native adapter must serialize changes and recheck the epoch, scope and
// evidence inside each transaction. Callbacks must not throw, re-enter or mutate catalog.
CleanupReport cleanup(Catalog &catalog, const Sync &sync, uint64_t currentEpoch,
                      uint64_t utcNow, const Probe &probe, const Commit &commit);

}  // namespace bl::artist126::assets
