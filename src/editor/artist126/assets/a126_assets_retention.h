// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_assets_cleanup.h"

namespace bl::artist126::assets {

enum class RestoreResult { Restored, Stale, NotRecovered, Unverified, PathConflict, CommitDeclined };

// Restore to the recorded content path, retaining renewed catalog users. The
// native transaction must refuse an occupied target or unverified native state.
RestoreResult restore(Catalog &catalog, const Sync &sync, uint64_t currentEpoch,
                      std::string_view id, const Probe &probe, const Commit &commit);

struct ExpiryReport {
  bool admitted = false;
  std::size_t expired = 0;
};

// An empty setting uses seven days. A malformed setting or a clock behind any
// stored recovery timestamp defers expiry. Use the current setting for each pass.
// The caller must also defer expiry when it detects a wall-clock rollback.
ExpiryReport expire(Catalog &catalog, const Sync &sync, uint64_t currentEpoch, uint64_t utcNow,
                    std::string_view retentionDays, const Probe &probe, const Commit &commit);

}  // namespace bl::artist126::assets
