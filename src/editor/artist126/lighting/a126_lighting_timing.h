// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_lighting_binding.h"

#include <map>
#include <vector>

namespace bl::artist126::lighting {

enum class BakeTiming { SmartAutomatic = 0, FullyAutomatic = 1, Manual = 2 };
enum class BakeCost { Cheap, Affected, FullScene };

std::optional<BakeTiming> parse_bake_timing(std::string_view value);

struct DirtyLighting {
  LightingTarget target;
  uint64_t revision = 0;
  BakeCost cost = BakeCost::Cheap;
};

struct BakeOffer {
  uint64_t ticket = 0;
  BakeCost cost = BakeCost::Cheap;
  bool needs_approval = false;
  std::vector<DirtyLighting> changes;
};

// One queue per open project/branch/scene. Call on the editor thread. A worker
// receives an immutable offer and returns its ticket to finish on that thread.
class BakeQueue {
 public:
  void set_timing(BakeTiming timing);
  bool mark_dirty(const DirtyLighting &change);
  bool dirty() const { return !pending_.empty(); }

  // Call once per editor tick or for an explicit Bake Changes command. Offers
  // stay stable until the selected work, settings or edit state changes.
  std::optional<BakeOffer> next(bool editing, bool bake_changes = false);
  bool start(uint64_t ticket, bool approved = false);
  bool cancel(uint64_t ticket);
  // Returns true only for a successful current batch; the caller may land it.
  bool finish(uint64_t ticket, bool success);

 private:
  bool current(const BakeOffer &offer) const;

  std::map<LightingTarget, DirtyLighting> pending_;
  std::map<LightingTarget, uint64_t> seen_;
  std::optional<BakeOffer> offered_, active_;
  BakeTiming timing_ = BakeTiming::SmartAutomatic;
  uint64_t last_ticket_ = 0;
  bool paused_ = false, edited_while_running_ = false;
};

}  // namespace bl::artist126::lighting
