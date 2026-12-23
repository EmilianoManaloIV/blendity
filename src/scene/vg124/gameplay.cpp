// SPDX-License-Identifier: GPL-2.0-or-later
#include "gameplay.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace bl::vg124 {

bool GameplayActions::bind(const Profile &p, ActionPolicy policy) {
  if (!finite_bits(policy.cooldown_seconds) || !finite_bits(policy.cadence_seconds)) return false;
  if (p.version != 1 || p.key.empty() || !valid_profile(p)) return false;
  if (p.purpose == "damage" || p.purpose == "healing") {
    // Integrate every occupied step. The effective interval controls tick counts.
    policy = {};
    policy.include_stay = true;
  } else if (p.purpose == "checkpoint" || p.purpose == "interaction") {
    policy.kind = EventKind::Enter;
    policy.include_stay = false;
  } else if (p.purpose != "trigger" && p.purpose != "custom") {
    return false;
  }
  // Prompt limits must be claimed only after the local targets match. The
  // dispatcher records an invocation before calling the handler.
  const auto limits = policy;
  if (p.purpose == "interaction") {
    if (policy.cooldown_seconds < 0) return false;
    policy.cooldown_seconds = 0;
    policy.once_per_session = false;
  }
  if (!dispatcher_.bind(p, policy, [this, limits](const Event &event, const Profile &effective) {
        if (effective.purpose == "interaction") {
          if (!eligible(event, effective)) return;
          auto &history = last_prompt_[{event.actor, event.group}];
          auto last = history.find(effective.id);
          if (last != history.end() && (limits.once_per_session ||
              now_ - last->second < limits.cooldown_seconds)) return;
          history[effective.id] = now_;
        }
        apply(event, effective);
      })) return false;
  active_ = true;
  return true;
}

void GameplayActions::set_actor_key(ActorId actor, std::string key) {
  actors_[actor] = std::move(key);
}

void GameplayActions::set_object_key(GroupId group, std::string key) {
  objects_[group] = std::move(key);
}

bool GameplayActions::eligible(const Event &event, const Profile &p) const {
  auto matches = [&](const char *name, const auto &keys, Id id) {
    const auto &required = std::get<std::string>(p.fields.at(name));
    auto it = keys.find(id);
    return required.empty() || (it != keys.end() && it->second == required);
  };
  return matches("actor", actors_, event.actor) && matches("object", objects_, event.group);
}

void GameplayActions::apply(const Event &event, const Profile &p) {

  auto &actor = samples_.actors[event.actor];
  Visit visit{event.actor, event.group};
  if (p.purpose == "trigger") {
    ++actor.collisions;
  } else if (p.purpose == "custom") {
    ++actor.custom;
  } else if (p.purpose == "checkpoint") {
    actor.checkpoint = event.group;
    ++actor.checkpoints;
  } else if (p.purpose == "interaction") {
    prompts_[visit] = p;
    actor.prompts[event.group] = std::get<std::string>(p.fields.at("prompt"));
  } else {
    const bool damage = p.purpose == "damage";
    auto &total = damage ? actor.damage : actor.healing;
    auto &ticks = damage ? actor.damage_ticks : actor.healing_ticks;
    const double rate = std::get<double>(p.fields.at("rate"));
    const double interval = std::get<double>(p.fields.at("interval"));
    auto &exposure = exposures_[visit][p.id];
    if (exposure.key != p.key) exposure = {p.key, 0};
    if (!finite_bits(rate) || !finite_bits(interval) || interval <= 0 || rate < 0) return;
    const double next = total + dt_ * rate;
    const double adjusted = dt_ - exposure.correction;
    const double elapsed = std::max(0.0, exposure.elapsed + adjusted);
    // Round a boundary reached through repeated fractional steps (e.g. ten 0.1s).
    const double units = elapsed / interval;
    const double count = std::floor(units + 8 * std::numeric_limits<double>::epsilon());
    if (!finite_bits(next) || !finite_bits(count) || count >= static_cast<double>(std::numeric_limits<Id>::max() - ticks))
      return;
    ticks += static_cast<Id>(count);
    exposure.correction = (elapsed - exposure.elapsed) - adjusted;
    exposure.elapsed = std::max(0.0, elapsed - count * interval);
    total = next;
  }
}

std::vector<ActionReport> GameplayActions::advance(const Model &model, const ProfileCatalog &catalog,
                                                   const std::vector<Event> &events, double dt,
                                                   bool restoring) {
  if (!finite_bits(dt) || dt < 0 || !finite_bits(now_ + dt)) return {};
  now_ += dt;
  dt_ = dt;
  if (restoring) {
    exposures_.clear();
    prompts_.clear();
    for (auto &entry : samples_.actors) entry.second.prompts.clear();
  }
  std::vector<Event> batch;
  for (const auto &event : events) {
    if (event.target != Target::Actor || !event.actor || !event.group) continue;
    batch.push_back(event);
    Visit visit{event.actor, event.group};
    if (event.kind == EventKind::Enter) continue;
    if (event.kind != EventKind::Stay) exposures_.erase(visit);
    auto current = prompts_.find(visit);
    if (current == prompts_.end()) continue;
    // A live edit can revoke eligibility without an Exit from the volume.
    if (event.kind == EventKind::Stay) {
      const auto *group = find_group(model, event.group);
      const auto key = std::to_string(current->second.id);
      if (group && group->enabled && group->actors &&
          std::find(group->profile_keys.begin(), group->profile_keys.end(), key) != group->profile_keys.end()) {
        auto result = resolve_binding(catalog, event.group, key, ProfileTarget::Blendity, true);
        const auto &p = result.profile;
        if (result.status == BindingStatus::Ready && p.purpose == "interaction" &&
            p.key == current->second.key && eligible(event, p)) {
          samples_.actors[event.actor].prompts[event.group] = std::get<std::string>(p.fields.at("prompt"));
          continue;
        }
      }
    }
    prompts_.erase(current);
    samples_.actors[event.actor].prompts.erase(event.group);
  }
  return dispatcher_.dispatch(model, catalog, batch, now_, restoring);
}

void GameplayActions::stop() {
  dispatcher_.stop();
  samples_ = {};
  exposures_.clear();
  prompts_.clear();
  actors_.clear();
  objects_.clear();
  last_prompt_.clear();
  now_ = dt_ = 0;
}

} // namespace bl::vg124
