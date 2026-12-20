// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../core/collab_succession_codec.h"
#include <algorithm>
#include <deque>
#include <string>

namespace bl::collab::voter_queue {
constexpr size_t queue_budget = 2 * succession_wire::packet_limit;
constexpr size_t max_queued_per_peer = 16;
inline char message_kind(const std::string &s) { return s.size() >= 69 ? s[68] : 0; }
inline bool status(char k) { return k == 'S' || k == 'Q'; }
inline bool retryable(char k) { return status(k) || k == 'A' || k == 'a' || k == 'W' || k == 'B'; }

// Only unsent frames are coalesced. Fail the association if a non-retryable
// message cannot fit. The byte budget covers all peers of this session.
inline bool enqueue(std::deque<std::string> &queue, size_t &queued_bytes, const std::string &s) {
  const auto kind = message_kind(s);
  if ((kind == 'W' || kind == 'B') && std::find(queue.begin(), queue.end(), s) != queue.end()) return true;
  if (status(kind) || kind == 'A' || kind == 'a') {
    for (auto q = queue.begin(); q != queue.end(); ++q) {
      const auto old = message_kind(*q);
      if (old != kind && !(status(old) && status(kind))) continue;
      // Keep the original turn. Moving the pending append behind each new
      // status can starve replication when only one frame drains per heartbeat.
      const size_t other = queued_bytes - q->size();
      if (s.size() > queue_budget - other) {
        queue.erase(q);
        queued_bytes = other;
      } else {
        *q = s;
        queued_bytes = other + s.size();
      }
      return true;
    }
  }
  if (s.size() > queue_budget - queued_bytes || queue.size() >= max_queued_per_peer) return retryable(kind);
  queue.push_back(s);
  queued_bytes += s.size();
  return true;
}
} // namespace bl::collab::voter_queue
