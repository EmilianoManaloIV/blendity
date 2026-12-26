// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_protocol.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bl::ui {
class Context;
struct Layout;
}

namespace bl::ll125::monitor {

enum class Action { None, Pause, Resume, Retry };

// One immutable inventory from the asset writer. IDs are canonical, project-local
// persistent identifiers. Unchecked evidence must retain its false default.
struct Asset {
  std::string project, id;
  std::uint64_t bytes = 0;
  bool owned = false, unchanged = false;
  bool live_complete = false, offline_complete = false;
  bool live_referenced = false, offline_referenced = false;
};

struct Preview {
  std::vector<std::string> candidates;
  std::uint64_t generated_bytes = 0, reclaimable_bytes = 0;
  bool overflow = false;
};

// Compute off the frame path. Never use a preview as deletion authorization.
Preview preview(const std::string &project, const std::vector<Asset> &assets);

// Cumulative session counters. Sample at most once per elapsed millisecond,
// including idle time. Sent bytes measure throughput, not receiver application.
struct Snapshot {
  std::uint64_t elapsed_ms = 0, sent_bytes = 0, depth = 0, dropped = 0;
  // Report false between failures. Polling a failure cannot re-arm retry.
  bool failed = false;
};

// One per negotiated connection, serialized by the sender. Destroy on rebind.
// Pause gates new pump calls only. Existing queued data stays with the transport.
class Monitor {
 public:
  explicit Monitor(const Binding &binding);
  const Binding &binding() const { return binding_; }
  bool paused() const { return paused_; }
  bool can_retry() const { return current_.failed && !retried_ && !paused_; }
  bool observe(const Binding &source, const Snapshot &next);
  bool pause(const Binding &target);
  bool resume(const Binding &target);
  bool can_pump(const Binding &target) const;
  // Synchronous sender callback, must not re-enter. False leaves retry available.
  bool retry(const Binding &target, const std::function<bool()> &requeue);
  std::vector<std::string> rows() const;
  std::vector<std::string> rows(const Preview &storage) const;

 private:
  Binding binding_;
  Snapshot current_;
  bool observed_ = false, paused_ = false, retried_ = false;
};

// Draw a read-only copy. Dispatch the action against that copy's binding.
Action draw_monitor(ui::Context &u, ui::Layout &lay, const Monitor *selected = nullptr,
                    const Preview *storage = nullptr, bool retry_supported = true);

}  // namespace bl::ll125::monitor
