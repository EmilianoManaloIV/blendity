// SPDX-License-Identifier: GPL-2.0-or-later
#include "dispatch.h"

#include <algorithm>
#include <set>
#include <unordered_map>
#include <utility>

namespace bl::vg124 {
namespace {

bool valid_kind(EventKind kind) {
  switch (kind) {
    case EventKind::Enter:
    case EventKind::Stay:
    case EventKind::Exit: return true;
    default: return false;
  }
}

bool valid_target(Target target) {
  switch (target) {
    case Target::Actor:
    case Target::Camera:
    case Target::Listener: return true;
    default: return false;
  }
}

bool valid_seconds(double value) {
  return bl::finite_bits(value) && value >= 0.0;
}

struct GroupLookup {
  const Group *group = nullptr;
  ActionStatus status = ActionStatus::Missing;
};

using GroupIndex = std::unordered_map<GroupId, const Group *>;

GroupLookup lookup_group(const Model &model, std::optional<GroupIndex> &index,
                         GroupId id, Target target) {
  if (!index) {
    auto &groups = index.emplace();
    groups.reserve(model.groups.size());
    for (const auto &group : model.groups) {
      auto [entry, inserted] = groups.emplace(group.id, &group);
      if (!inserted) entry->second = nullptr;
    }
  }
  const auto entry = index->find(id);
  if (entry == index->end()) return {};
  const Group *result = entry->second;
  if (!result) return {nullptr, ActionStatus::Invalid};
  const bool target_enabled = target == Target::Actor ? result->actors :
                              target == Target::Camera ? result->cameras : result->listeners;
  if (!result->enabled || !target_enabled) return {nullptr, ActionStatus::Disabled};
  return {result, ActionStatus::Invoked};
}

const char *trigger_flag(EventKind kind) {
  switch (kind) {
    case EventKind::Enter: return "enter";
    case EventKind::Stay: return "stay";
    default: return "exit";
  }
}

} // namespace

ActionDispatcher::Identity ActionDispatcher::identity_key(const Profile &profile) {
  return {profile.purpose, profile.key, profile.version};
}

bool ActionDispatcher::bind(const Profile &identity, ActionPolicy policy, ActionHandler handler) {
  if (!handler || identity.key.empty() || !valid_kind(policy.kind) ||
      !valid_seconds(policy.cadence_seconds) || !valid_seconds(policy.cooldown_seconds)) return false;
  Profile probe;
  probe.id = 1;
  probe.purpose = identity.purpose;
  probe.key = identity.key;
  probe.version = identity.version;
  if (profile_support(probe, ProfileTarget::Blendity) != BindingStatus::Unbound) return false;
  registrations_[identity_key(identity)] =
      std::make_shared<Registration>(Registration{policy, std::move(handler)});
  return true;
}

bool ActionDispatcher::unbind(const Profile &identity) {
  return registrations_.erase(identity_key(identity)) != 0;
}

ActionStatus ActionDispatcher::invoke(const ProfileCatalog &catalog, const Event &event, Visit &visit,
                                      const std::string &key, double now_seconds) {
  auto resolved = resolve_binding(catalog, event.group, key, ProfileTarget::Blendity);
  switch (resolved.status) {
    case BindingStatus::Disabled: return ActionStatus::Disabled;
    case BindingStatus::Missing: return ActionStatus::Missing;
    case BindingStatus::Invalid: return ActionStatus::Invalid;
    case BindingStatus::Unsupported: return ActionStatus::Unsupported;
    case BindingStatus::Unbound:
    case BindingStatus::Ready: break;
  }

  const auto &profile = resolved.profile;
  auto found = registrations_.find(identity_key(profile));
  if (found == registrations_.end()) return ActionStatus::Unbound;
  // Keep the actual callable alive if it unregisters or replaces itself.
  const auto registration = found->second;
  auto policy = registration->policy;
  const bool followup_stay = policy.include_stay && policy.kind == EventKind::Enter &&
                             event.kind == EventKind::Stay;
  if (event.kind != policy.kind && !followup_stay) return ActionStatus::Suppressed;

  if (profile.purpose == "trigger") {
    if (!std::get<bool>(profile.fields.at(trigger_flag(event.kind)))) return ActionStatus::Disabled;
    policy.cooldown_seconds = std::max(policy.cooldown_seconds,
                                       std::get<double>(profile.fields.at("cooldown")));
    policy.once_per_visit = policy.once_per_visit ||
                            std::get<bool>(profile.fields.at("once_per_visit"));
  }
  if (profile.purpose == "checkpoint") {
    policy.once_per_session = policy.once_per_session ||
                              std::get<bool>(profile.fields.at("once_per_session"));
  }

  if (visit.restored && (event.kind != EventKind::Stay ||
                         policy.once_per_visit || policy.once_per_session)) {
    return ActionStatus::Restoring;
  }
  auto &state = visit.actions[key];
  if (state.last_fired) {
    const bool same_visit = state.fired_visit == visit.number;
    const double elapsed = now_seconds - *state.last_fired;
    if (policy.once_per_session || elapsed < policy.cooldown_seconds ||
        (same_visit && policy.once_per_visit) ||
        (same_visit && event.kind == EventKind::Stay && elapsed < policy.cadence_seconds)) {
      return ActionStatus::Suppressed;
    }
  }

  // Claim before calling. A nested dispatch observes the consumed action.
  state.last_fired = now_seconds;
  state.fired_visit = visit.number;
  registration->handler(event, profile);
  return ActionStatus::Invoked;
}

std::vector<ActionReport> ActionDispatcher::dispatch(const Model &model, const ProfileCatalog &catalog,
                                                      const std::vector<Event> &events,
                                                      double now_seconds, bool restoring) {
  std::vector<ActionReport> reports;
  const Id session = session_;
  const Id batch_start = change_;
  // A handler can mutate the caller's event buffer. Hold no borrowed event or profile
  // key storage across an invocation.
  const auto batch = events;
  std::optional<GroupIndex> groups;
  for (const auto &event : batch) {
    if (session_ != session) break;
    if (!event.group || !event.actor || !valid_target(event.target) ||
        (!valid_kind(event.kind) && event.kind != EventKind::Cancel)) {
      reports.push_back({event, {}, ActionStatus::Invalid});
      continue;
    }
    if (event.step < last_step_) {
      reports.push_back({event, {}, ActionStatus::Suppressed});
      continue;
    }

    const Occupant occupant{event.group, event.actor, event.target};
    const auto group = lookup_group(model, groups, event.group, event.target);
    const bool cancel = event.kind == EventKind::Cancel || !group.group;
    // Teardown also clears occupancy when the caller's clock cannot run actions.
    const bool valid_clock = valid_seconds(now_seconds) && (!last_time_ || now_seconds >= *last_time_);
    if (!cancel && !valid_clock) {
      reports.push_back({event, {}, ActionStatus::Invalid});
      continue;
    }

    // Keep empty terminal visits until same-step events can no longer refer to them.
    if (event.step > last_step_) {
      for (const auto &candidate : pending_cleanup_) {
        const auto found = visits_.find(candidate);
        if (found != visits_.end() && !found->second.active && found->second.actions.empty())
          visits_.erase(found);
      }
      pending_cleanup_.clear();
      last_step_ = event.step;
    }
    if (valid_clock) last_time_ = now_seconds;
    auto &visit = visits_[occupant];
    if (cancel) {
      visit.step = event.step;
      visit.kind = EventKind::Cancel;
      visit.change = ++change_;
      visit.active = false;
      visit.restored = false;
      if (visit.actions.empty()) pending_cleanup_.insert(occupant);
      reports.push_back({event, {}, event.kind == EventKind::Cancel ? ActionStatus::Suppressed
                                                                   : group.status});
      continue;
    }
    // Teardown before this batch permits a fresh snapshot at the same step.
    // Teardown during this batch invalidates pending events from its snapshot.
    if (visit.change && visit.step == event.step &&
        (visit.kind != EventKind::Cancel || visit.change > batch_start)) {
      reports.push_back({event, {}, ActionStatus::Suppressed});
      continue;
    }
    if ((event.kind == EventKind::Enter && visit.active && !restoring) ||
        (event.kind == EventKind::Exit && !visit.active)) {
      reports.push_back({event, {}, ActionStatus::Suppressed});
      continue;
    }

    visit.step = event.step;
    visit.kind = event.kind;
    const Id change = visit.change = ++change_;
    if (!visit.active) {
      visit.number = change;
      visit.restored = restoring || event.kind == EventKind::Stay;
    }
    if (restoring) visit.restored = true;
    visit.active = event.kind != EventKind::Exit;
    if (!visit.active && visit.actions.empty()) pending_cleanup_.insert(occupant);

    const auto keys = group.group->profile_keys;
    std::set<std::string> seen;
    for (const auto &key : keys) {
      if (!seen.insert(key).second) continue;
      if (restoring) {
        reports.push_back({event, key, ActionStatus::Restoring});
        continue;
      }
      // A nested callback can stop the session, advance the reducer, cancel this
      // visit or edit the group and profiles before any remaining action runs.
      if (session_ != session || event.step < last_step_ || *last_time_ != now_seconds) break;
      if (visit.change != change) break;
      const auto current = lookup_group(model, groups, event.group, event.target);
      if (!current.group) {
        visit.active = false;
        visit.restored = false;
        if (visit.actions.empty()) pending_cleanup_.insert(occupant);
        reports.push_back({event, key, current.status});
        break;
      }
      const auto &current_keys = current.group->profile_keys;
      if (std::find(current_keys.begin(), current_keys.end(), key) == current_keys.end()) {
        reports.push_back({event, key, ActionStatus::Missing});
        continue;
      }
      const ActionStatus status = invoke(catalog, event, visit, key, now_seconds);
      reports.push_back({event, key, status});
      // Any handler can replace the model or resize its groups.
      if (status == ActionStatus::Invoked) groups.reset();
    }
  }
  return reports;
}

void ActionDispatcher::stop() {
  ++session_;
  visits_.clear();
  pending_cleanup_.clear();
  last_time_.reset();
  last_step_ = 0;
  change_ = 0;
}

} // namespace bl::vg124
