// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ac123/wire.h"
#include <unordered_map>

namespace bl::ac123 {

// A complete owner update. Legacy holds the existing single, cc1 or bare clear.
struct SenderSnapshot {
  WireEvent event;
  std::string legacy;
  bool single = false, legacy_parts = false, conflict = false;
};
struct SenderUpdate {
  std::vector<std::string> lines;
  std::string status;
};

enum class SenderEvidence { Unknown, Stale, Conflict, Match, Duplicate };

// One instance per connection. Keep sequence tombstones until disconnect.
class ColliderSender {
 public:
  bool offer(const std::string &hello);
  SenderUpdate update(const SenderSnapshot &snapshot, bool recreate = false);
  // Compare an externally captured applied record. The current server has no ack channel.
  SenderEvidence compare_applied(const std::string &record);

 private:
  struct Owner {
    uint64_t seq = 0;
    std::string line, legacy, diagnosis;
    bool generated = false, active = false, matched = false;
  };
  WireCaps caps_;
  std::unordered_map<uint64_t, Owner> owners_;
};

}  // namespace bl::ac123
