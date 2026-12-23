// SPDX-License-Identifier: GPL-2.0-or-later
#include "environment.h"
#include <cmath>

namespace bl::vg124 {
namespace {
using Hook = EnvironmentHook;

template<typename T> T field(const Profile &profile, const char *name, T fallback) {
  auto it = profile.fields.find(name);
  return it == profile.fields.end() ? fallback : std::get<T>(it->second);
}

struct Choice {
  const Group *group = nullptr;
  Profile profile;

  void offer(const Group &candidate, const Profile &value) {
    if (group && (group->priority > candidate.priority ||
                  (group->priority == candidate.priority && group->id <= candidate.id))) return;
    group = &candidate;
    profile = value;
  }
};

struct Inputs {
  std::array<std::vector<BlendInput>, 5> channels;
  std::map<Hook, Choice> choices;

  void environment(const Group &group, double depth, const Profile &profile,
                   const ProfileCatalog &catalog, const std::string &key) {
    if (!profile.key.empty()) {
      choices[Hook::Weather].offer(group, profile);
      return;
    }
    // Resolution fills schema defaults. A light-only layer must leave fog alone.
    const Fields *authored = nullptr, *overrides = nullptr;
    for (const auto &source : catalog.profiles)
      if (source.id == profile.id) authored = &source.fields;
    auto row = catalog.bindings.find(group.id);
    if (row != catalog.bindings.end() && row->second.count(key))
      overrides = &row->second.at(key).overrides;
    constexpr const char *names[] = {"fog_density", "fog_r", "fog_g", "fog_b", "light"};
    for (size_t i = 0; i < channels.size(); ++i) {
      if (!(authored && authored->count(names[i])) && !(overrides && overrides->count(names[i])))
        continue;
      auto &channel = channels[i];
      if (!channel.empty() && channel.back().group == &group) continue;
      auto it = profile.fields.find(names[i]);
      if (it != profile.fields.end())
        channel.push_back({&group, depth, std::get<double>(it->second)});
    }
  }

  void water(const Group &group, const Profile &profile, bool eye, bool body,
             double eye_y, double body_y) {
    eye = eye && field(profile, "camera", true);
    body = body && field(profile, "body", true);
    if (eye || body) choices[Hook::Surface].offer(group, profile);
    double surface = field(profile, "surface", 0.0);
    if (eye && eye_y < surface) choices[Hook::Underwater].offer(group, profile);
    if (body && body_y < surface) {
      choices[Hook::Buoyancy].offer(group, profile);
      choices[Hook::Swim].offer(group, profile);
    }
  }
};

bool eligible(const Group &group, double depth, double y) {
  return std::isfinite(y) && std::isfinite(depth) && depth >= 0 && blend_weight(group, depth) > 0;
}
} // namespace

bool EnvironmentMixer::bind(Hook hook, const Profile &identity, EnvironmentHandler handler) {
  if (!handler || identity.key.empty() || identity.version != 1 || !valid_profile(identity) ||
      identity.purpose != (hook == Hook::Weather ? "environment" : "water")) return false;
  Key key{hook, identity.key};
  auto active = active_.find(hook);
  if (active != active_.end() && active->second == identity.key) {
    handlers_.at(key)(nullptr);
    active_.erase(active);
  }
  handlers_.insert_or_assign(key, std::move(handler));
  return true;
}

void EnvironmentMixer::reset() {
  for (const auto &[hook, key] : active_) handlers_.at({hook, key})(nullptr);
  active_.clear();
  channels_ = {};
}

EnvironmentFrame EnvironmentMixer::step(const Model &model, const ProfileCatalog &catalog,
                                       const std::vector<EnvironmentSample> &samples,
                                       double eye_y, double body_y, double dt,
                                       const EnvironmentSettings &baseline) {
  Inputs inputs;
  std::map<GroupId, const EnvironmentSample *> unique;
  for (const auto &sample : samples) {
    if (sample.eye_depth < 0 && sample.body_depth < 0) continue;
    if (!unique.emplace(sample.group, &sample).second) unique[sample.group] = nullptr;
  }
  std::map<GroupId, const Group *> groups;
  for (const auto &group : model.groups)
    if (unique.count(group.id) && !groups.emplace(group.id, &group).second) groups[group.id] = nullptr;

  for (const auto &[id, group] : groups) {
    const auto *sample = unique.at(id);
    if (!group || !id || !sample || !group->enabled) continue;
    // Keep zero-weight camera samples so the native blend updates its spatial
    // weight at a boundary instead of fading from the previous interior value.
    bool camera = group->cameras && std::isfinite(eye_y) &&
                  std::isfinite(sample->eye_depth) && sample->eye_depth >= 0;
    bool eye = camera && eligible(*group, sample->eye_depth, eye_y);
    bool body = group->actors && eligible(*group, sample->body_depth, body_y);
    if (!camera && !body) continue;
    for (const auto &key : group->profile_keys) {
      auto binding = resolve_binding(catalog, id, key, ProfileTarget::Blendity);
      if (binding.status != BindingStatus::Ready && binding.status != BindingStatus::Unbound) continue;
      const auto &profile = binding.profile;
      if (profile.version != 1) continue;
      if (camera && profile.purpose == "environment" && (eye || profile.key.empty()))
        inputs.environment(*group, sample->eye_depth, profile, catalog, key);
      if (profile.purpose == "water") inputs.water(*group, profile, eye, body, eye_y, body_y);
    }
  }

  EnvironmentFrame frame;
  auto &env = frame.settings;
  env = baseline;
  auto mix = [&](size_t index, float base) {
    return float(blend_channel(channels_[index], base, inputs.channels[index], dt));
  };
  float density = mix(0, baseline.fog ? baseline.fog_density : 0.0f);
  bool density_active = false;
  for (const auto &entry : channels_[0].layers)
    if (entry.second.progress > 0 && entry.second.spatial > 0) density_active = true;
  if (density_active) {
    env.fog_density = density;
    env.fog_mode = 1;
    env.fog = density > 0;
  }
  env.fog_color = {mix(1, baseline.fog_color.x), mix(2, baseline.fog_color.y),
                   mix(3, baseline.fog_color.z)};
  env.strength = mix(4, baseline.strength);
  frame.underwater = inputs.choices.count(Hook::Underwater) != 0;
  frame.submerged = inputs.choices.count(Hook::Buoyancy) != 0;

  std::map<Hook, std::string> next;
  for (const auto &[hook, choice] : inputs.choices) {
    const auto &key = choice.profile.key;
    bool bound = handlers_.count({hook, key}) != 0;
    frame.hooks[hook] = bound ? BindingStatus::Ready : BindingStatus::Unbound;
    if (bound) next.emplace(hook, key);
  }
  for (const auto &[hook, key] : active_)
    if (!next.count(hook) || next.at(hook) != key) handlers_.at({hook, key})(nullptr);
  active_ = std::move(next);
  for (const auto &[hook, key] : active_)
    handlers_.at({hook, key})(&inputs.choices.at(hook).profile);
  return frame;
}

} // namespace bl::vg124
