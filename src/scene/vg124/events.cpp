// SPDX-License-Identifier: GPL-2.0-or-later
#include "events.h"

namespace bl::vg124 {
namespace {

bool valid_target(Target target) {
  switch (target) {
    case Target::Actor:
    case Target::Camera:
    case Target::Listener:
      return true;
  }
  return false;
}

} // namespace

Event OccupancyReducer::make_event(const Visit &visit, EventKind kind, Id step) {
  const auto &[group, actor, target] = visit;
  return {group, actor, kind, step, target};
}

std::vector<Event> OccupancyReducer::advance(
    Id step, const std::vector<OccupancyContact> &contacts, bool restoring) {
  if (latest_step_ && (step < *latest_step_ ||
                       (step == *latest_step_ && sampled_at_latest_step_))) {
    return {};
  }

  Visits current;
  for (const OccupancyContact &contact : contacts) {
    if (!contact.group || !contact.actor || !contact.member || !valid_target(contact.target)) {
      continue;
    }
    current[{contact.group, contact.actor, contact.target}].insert(contact.member);
  }

  std::vector<Event> events;
  auto previous = visits_.begin();
  auto next = current.begin();
  while (previous != visits_.end() || next != current.end()) {
    if (next == current.end() ||
        (previous != visits_.end() && previous->first < next->first)) {
      events.push_back(make_event(previous->first, restoring ? EventKind::Cancel : EventKind::Exit,
                                  step));
      ++previous;
      continue;
    }

    const bool retained = previous != visits_.end() && previous->first == next->first;
    const EventKind kind = retained || restoring ? EventKind::Stay : EventKind::Enter;
    events.push_back(make_event(next->first, kind, step));
    if (retained) ++previous;
    ++next;
  }

  visits_.swap(current);
  latest_step_ = step;
  sampled_at_latest_step_ = true;
  return events;
}

template<typename Predicate>
std::vector<Event> OccupancyReducer::cancel_visits(Id step, Predicate matches) {
  if (latest_step_ && step < *latest_step_) return {};

  std::vector<Event> events;
  for (const auto &[visit, members] : visits_) {
    if (matches(visit, members)) events.push_back(make_event(visit, EventKind::Cancel, step));
  }
  for (const Event &event : events) {
    visits_.erase({event.group, event.actor, event.target});
  }

  if (!latest_step_ || step > *latest_step_) {
    latest_step_ = step;
    sampled_at_latest_step_ = false;
  }
  return events;
}

std::vector<Event> OccupancyReducer::cancel_actor(Id step, ActorId actor) {
  if (!actor) return {};
  return cancel_visits(step, [actor](const Visit &visit, const auto &) {
    return std::get<1>(visit) == actor;
  });
}

std::vector<Event> OccupancyReducer::cancel_group(Id step, GroupId group) {
  if (!group) return {};
  return cancel_visits(step, [group](const Visit &visit, const auto &) {
    return std::get<0>(visit) == group;
  });
}

std::vector<Event> OccupancyReducer::cancel_member(Id step, MemberId member) {
  if (!member || (latest_step_ && step < *latest_step_)) return {};

  auto events = cancel_visits(step, [member](const Visit &, const auto &members) {
    return members.size() == 1 && *members.begin() == member;
  });
  for (auto &visit : visits_) {
    visit.second.erase(member);
  }
  return events;
}

std::vector<Event> OccupancyReducer::cancel_all(Id step) {
  if (latest_step_ && step < *latest_step_) return {};

  auto events = cancel_visits(step, [](const Visit &, const auto &) { return true; });
  latest_step_.reset();
  sampled_at_latest_step_ = false;
  return events;
}

} // namespace bl::vg124
