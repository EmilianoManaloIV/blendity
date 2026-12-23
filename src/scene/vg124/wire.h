// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "model.h"
#include "profiles.h"

namespace bl::vg124 {

enum class WireOp { Set, Remove, Unavailable };
struct WireEvent {
  Id group = 0, seq = 0;
  WireOp op = WireOp::Set;
  Group settings;
  std::vector<Member> members;
  std::vector<Profile> effects;
};

bool wire_offered(const std::string &hello);
// LF excluded. Empty result means send Unavailable instead of a partial set.
std::vector<std::string> wire_encode(const WireEvent &event);

enum class WireStatus { Rejected, Pending, Complete };
// One per group per connection. Cancel old actions when active becomes false.
// On Complete the caller must still check owner geometry and local bindings.
class WireReceiver {
 public:
  explicit WireReceiver(Id group) : group_(group) {}
  WireStatus accept(const std::string &line, WireEvent &out);
  void interrupt();
  bool active() const { return active_; }

 private:
  Id group_, seq_ = 0;
  bool active_ = false;
  size_t bytes_ = 0;
  int next_ = 0, count_ = 0;
  WireEvent pending_;
  std::string metadata_;
};

} // namespace bl::vg124
