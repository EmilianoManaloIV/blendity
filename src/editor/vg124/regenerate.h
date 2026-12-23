// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/model.h"
#include <map>
#include <utility>

namespace bl::vg124 {

struct Regeneration {
  bool valid = false;
  std::string error;
  Model before, after;
  Id geometry_revision = 0;
  std::vector<MemberId> added, updated, retired;
};

// Supply a complete region. Empty means confirmed deletion, never a failed fit.
// Each generated box has provenance prefix + one stable leaf (no slash).
Regeneration preview_regeneration(const Model &model, GroupId group, const std::string &prefix,
                                  const std::vector<Member> &generated, Id geometry_revision);
bool apply_regeneration(Model &model, const Regeneration &preview, Id current_geometry_revision);

// Editor-thread queue. Send only the popped value to a worker. Call finish
// before accepting its result. Replacing or cancelling invalidates older jobs.
struct RegenerationJob {
  GroupId group = 0;
  std::string prefix;
  Id geometry_revision = 0;
  Id ticket = 0;
};

class RegenerationQueue {
 public:
  void request(GroupId group, const std::string &prefix, Id geometry_revision);
  bool pop(RegenerationJob &job);
  bool finish(const RegenerationJob &job, Id current_geometry_revision);
  void cancel();

 private:
  using Key = std::pair<GroupId, std::string>;
  std::map<Key, RegenerationJob> pending_, running_;
  Id serial_ = 0;
};

} // namespace bl::vg124
