// SPDX-License-Identifier: GPL-2.0-or-later
#include "world.h"

#include "../../core/math.h"

namespace bl::vg124 {

bool WorldHooks::bind(const Profile &p) {
  if (p.version != 1 || p.key.empty() || !valid_profile(p)) return false;
  if (p.purpose != "streaming" && p.purpose != "navigation" && p.purpose != "occlusion")
    return false;
  bindings_.emplace(p.purpose, p.key);
  return true;
}

std::vector<WorldChange> WorldHooks::update(const Model &model, const ProfileCatalog &catalog,
                                            const std::map<GroupId, double> &distances, double now) {
  if (bindings_.empty() || !finite_bits(now) || now < 0 || now < last_) return {};
  last_ = now;
  Requests next;
  std::map<GroupId, unsigned> counts;
  for (const auto &group : model.groups) ++counts[group.id];
  for (const auto &group : model.groups) {
    if (!group.enabled || !group.id || counts[group.id] != 1) continue;
    const auto it = distances.find(group.id);
    if (it == distances.end() || !finite_bits(it->second) || it->second < 0) continue;
    for (const auto &key : group.profile_keys) {
      auto resolved = resolve_binding(catalog, group.id, key, ProfileTarget::Blendity);
      auto &p = resolved.profile;
      if (resolved.status != BindingStatus::Unbound || p.version != 1 ||
          !bindings_.count({p.purpose, p.key})) continue;
      const double range = p.purpose == "streaming" ? std::get<double>(p.fields.at("preload")) : 0;
      if (it->second > range) continue;
      Owner owner{group.id, p.id, p.key, p.purpose};
      next.emplace(std::move(owner), Request{std::move(p)});
    }
  }

  // Keep the original exit time across empty ticks. A fresh sample cancels the timer.
  for (auto &[owner, request] : active_) {
    if (request.profile.purpose != "streaming" || next.count(owner)) continue;
    if (request.left < 0) request.left = now;
    if (now - request.left < std::get<double>(request.profile.fields.at("release_delay")))
      next.emplace(owner, request);
  }
  return reconcile(std::move(next));
}

std::vector<WorldChange> WorldHooks::reconcile(Requests next) {
  std::vector<WorldChange> changes;
  const auto unchanged = [](const Requests &requests, const Owner &owner, const Profile &p) {
    const auto it = requests.find(owner);
    return it != requests.end() &&
           it->second.profile.fields == p.fields;
  };
  for (const auto &[owner, request] : active_) {
    const auto &p = request.profile;
    if (p.purpose == "streaming" || unchanged(next, owner, p)) continue;
    const auto op = p.purpose == "navigation" ? WorldOp::ClearNavigation : WorldOp::ClearVisibility;
    changes.push_back({op, std::get<0>(owner), p});
  }

  // Aggregate before releasing so handoffs in the same snapshot never unload a live chunk.
  std::set<std::string> wanted;
  for (const auto &[owner, request] : next) {
    const auto &p = request.profile;
    if (p.purpose == "streaming") {
      wanted.insert(p.key);
      if (loaded_.try_emplace(p.key, p).second) changes.push_back({WorldOp::Load, 0, p});
    }
    else if (!unchanged(active_, owner, p)) {
      const auto op = p.purpose == "navigation" ? WorldOp::Navigation : WorldOp::Visibility;
      changes.push_back({op, std::get<0>(owner), p});
    }
  }
  for (auto it = loaded_.begin(); it != loaded_.end();) {
    if (wanted.count(it->first)) {
      ++it;
      continue;
    }
    changes.push_back({WorldOp::Unload, 0, it->second});
    it = loaded_.erase(it);
  }
  active_ = std::move(next);
  return changes;
}

std::vector<WorldChange> WorldHooks::stop() {
  last_ = -1;
  return reconcile({});
}

} // namespace bl::vg124
