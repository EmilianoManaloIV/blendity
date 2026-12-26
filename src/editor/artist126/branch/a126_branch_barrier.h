// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace bl::artist126::branch {

using Ticket = uint64_t;
enum class State { Live, Draining, Checkout, AwaitingSync, Paused };

struct AssetDelta {
  std::vector<std::string> additions, changes, deletions;
};

// A single instance gates every sender serving this editor. The transport stops
// admitting new sends at begin(), then finishes or discards its queued work before
// calling drained(). A sender keeps its original ticket through all async work.
class Barrier {
 public:
  Ticket epoch() const;
  bool allows(Ticket ticket) const;
  Ticket begin();
  bool drained(Ticket ticket);
  bool ready(Ticket ticket, AssetDelta delta);
  bool fail(Ticket ticket);
  bool rollback(Ticket ticket, bool verified);
  bool sync(Ticket ticket);
  State state() const;
  AssetDelta preview() const;
  std::shared_ptr<const AssetDelta> preview_view() const;

 private:
  bool advance(Ticket ticket, State from, State to);

  mutable std::mutex mutex_;
  Ticket epoch_ = 1;
  State state_ = State::Live;
  std::shared_ptr<const AssetDelta> delta_;
};

}  // namespace bl::artist126::branch
