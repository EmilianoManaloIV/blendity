// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "revision_journal.h"

#include <vector>

namespace bl {

struct LinkHistoryEntry {
  ChangeRecord change;
  std::string sha256;
  std::uint64_t bytes = 0;
  std::uint64_t last_used = 0;  // Access order within this cache.
};

// Serialize operations per dedicated absolute cache root on a worker. The host
// supplies completed snapshots and selects eligible entries for expiry.
class LinkHistory {
 public:
  explicit LinkHistory(const std::string &cache_root) : root_(cache_root) {}

  bool store(const ChangeRecord &completed, const std::string &payload);
  bool list(std::vector<LinkHistoryEntry> &out) const;
  bool distinct_cache(const LinkHistory &other) const;
  bool read(const ChangeRecord &change, std::string &out);
  bool erase(const ChangeRecord &change);
  static bool verify(const LinkHistoryEntry &entry, const std::string &payload);

 private:
  std::string root_;
};

}  // namespace bl
