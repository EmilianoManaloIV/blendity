// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

namespace bl::vg124 {

struct OccupancyContact {
  GroupId group = 0;
  ActorId actor = 0;
  MemberId member = 0;
  Target target = Target::Actor;
};

class OccupancyReducer {
public:
  // Supply all live contacts after membership and target filtering.
  // The returned events are ordered by group, actor and target.
  std::vector<Event> advance(Id step, const std::vector<OccupancyContact> &contacts,
                             bool restoring = false);

  // Teardown permits a snapshot at the same step if it has yet to be sampled.
  std::vector<Event> cancel_actor(Id step, ActorId actor);
  std::vector<Event> cancel_group(Id step, GroupId group);
  std::vector<Event> cancel_member(Id step, MemberId member);
  // A successful reset clears the step clock for a new session.
  std::vector<Event> cancel_all(Id step);

private:
  using Visit = std::tuple<GroupId, ActorId, Target>;
  using Visits = std::map<Visit, std::set<MemberId>>;

  static Event make_event(const Visit &visit, EventKind kind, Id step);

  template<typename Predicate>
  std::vector<Event> cancel_visits(Id step, Predicate matches);

  Visits visits_;
  std::optional<Id> latest_step_;
  bool sampled_at_latest_step_ = false;
};

} // namespace bl::vg124
