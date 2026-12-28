// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_assets_retention.h"

#include <memory>
#include <optional>

namespace bl::artist126::assets {

// One per negotiated destination. The receiver owns the service and serializes
// access, including its callbacks. Invalidate the epoch on disconnect or pause.
struct Endpoint {
  Catalog &catalog;
  Sync receipt;
  std::function<uint64_t()> currentEpoch;
  Probe probe;
  Commit commit;
  std::function<bool(std::vector<LayoutEntry> &)> inventory;
  std::optional<LayoutPreview> preview;
  uint64_t previewEpoch = 0;
  uint64_t lastUtc = 0;
};

struct Maintenance {
  CleanupReport recovery;
  ExpiryReport expiry;
};

// Invoke on the receiver job when a complete inventory commits. Supply the
// current project setting each time. A rollback suppresses both operations.
Maintenance finish_sync(Endpoint &endpoint, uint64_t utcNow, std::string_view retentionDays);

// Jobs hold only a weak reference to the selected destination. Closing a
// receiver must never leave an actionable migration or recovery command behind.
std::string asset_command(const std::vector<std::string> &tokens,
                          const std::weak_ptr<Endpoint> &selected,
                          std::string_view retentionDays);

// Immutable submission handle for one sync epoch. The receiver owns both
// objects. enqueue must post to its serialized worker and never invoke inline.
// Only the worker reads Endpoint. Results may use the thread-safe console log.
struct Dispatch {
  uint64_t epoch = 0;
  std::weak_ptr<Endpoint> endpoint;
  std::function<bool(std::function<void()>)> enqueue;
};
using Output = std::function<void(const std::string &)>;
bool queue_command(const std::weak_ptr<const Dispatch> &selected, std::vector<std::string> tokens,
                   std::string days, Output output);
bool queue_maintenance(const std::weak_ptr<const Dispatch> &selected, uint64_t utcNow,
                       std::string days, std::function<void(const Maintenance &)> complete);

}  // namespace bl::artist126::assets
