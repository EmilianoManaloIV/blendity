// SPDX-License-Identifier: GPL-2.0-or-later
#include "postfx.h"

#include <algorithm>
#include <cmath>

namespace bl::vg124 {
namespace {

struct Channel {
  const char *name;
  double PostFxFrame::*value;
  double low, high;
};

constexpr Channel channels[] = {
    {"exposure", &PostFxFrame::exposure, -16, 16},
    {"tint_r", &PostFxFrame::tint_r, 0, 1},
    {"tint_g", &PostFxFrame::tint_g, 0, 1},
    {"tint_b", &PostFxFrame::tint_b, 0, 1},
    {"contrast", &PostFxFrame::contrast, 0.01, 2},
    {"saturation", &PostFxFrame::saturation, 0, 2},
    {"bloom", &PostFxFrame::bloom, 0, 1},
    {"vignette", &PostFxFrame::vignette, 0, 1},
};

// Catalog edits can happen in place. Compare authored data, never object addresses.
bool unchanged(const ProfileCatalog &catalog, GroupId id, const PostFxState::Layer &layer) {
  const auto &source = layer.source;
  const Profile *found = nullptr;
  for (const auto &p : catalog.profiles) {
    if (p.id != source.id) continue;
    if (found) return false;
    found = &p;
  }
  if (!found || found->purpose != source.purpose || found->version != source.version ||
      found->key != source.key || found->fields != source.fields ||
      (found->label != source.label && !valid_profile(*found)))
    return false;
  auto row = catalog.bindings.find(id);
  if (row == catalog.bindings.end()) return layer.binding.overrides.empty();
  auto b = row->second.find(std::to_string(source.id));
  if (b == row->second.end()) return layer.binding.overrides.empty();
  return b->second.enabled && b->second.profile_id == source.id &&
         b->second.overrides == layer.binding.overrides;
}

const Fields *camera_fields(PostFxState &state, const ProfileCatalog &catalog,
                            const Group &group, PostFxFrame &frame) {
  auto cached = state.layers.find(group.id);
  for (const auto &key : group.profile_keys) {
    if (cached != state.layers.end() && key == std::to_string(cached->second.source.id))
      return &cached->second.fields;
    auto binding = resolve_binding(catalog, group.id, key, ProfileTarget::Blendity);
    if (binding.status == BindingStatus::Disabled) continue;
    if (binding.status == BindingStatus::Missing || binding.status == BindingStatus::Invalid) {
      frame.gaps.push_back("Missing or invalid profile " + key);
      continue;
    }
    if (binding.profile.purpose != "post_processing") continue;
    if (binding.status != BindingStatus::Ready) {
      frame.gaps.push_back("Unsupported or unbound camera profile " + key);
      continue;
    }
    auto &layer = state.layers[group.id];
    layer.source = *std::find_if(catalog.profiles.begin(), catalog.profiles.end(),
                                 [&](const Profile &p) { return p.id == binding.profile.id; });
    layer.binding = {};
    auto row = catalog.bindings.find(group.id);
    if (row != catalog.bindings.end() && row->second.count(key))
      layer.binding = row->second.at(key);
    layer.fields = std::move(binding.profile.fields);
    return &layer.fields;
  }
  return nullptr;
}

} // namespace

void cancel_postfx(PostFxState &state, GroupId group) {
  state.layers.erase(group);
  for (auto &channel : state.channels) channel.layers.erase(group);
}

PostFxFrame sample_postfx(PostFxState &state, const ProfileCatalog &catalog,
                          const std::vector<PostFxSample> &samples, double dt) {
  PostFxFrame frame;
  std::array<std::vector<BlendInput>, std::size(channels)> inputs;
  std::map<GroupId, unsigned> counts;
  for (const auto &s : samples)
    if (s.group) ++counts[s.group->id];

  // A departing camera may still be fading out when its asset is unloaded.
  for (auto it = state.layers.begin(); it != state.layers.end();) {
    const auto &entry = *it++;
    if (unchanged(catalog, entry.first, entry.second)) continue;
    if (counts.count(entry.first)) state.layers.erase(entry.first);
    else cancel_postfx(state, entry.first);
  }

  for (const auto &s : samples) {
    const Group *g = s.group;
    if (!g || !g->id) continue;
    if (!g->enabled || !g->cameras || !g->layer_mask || counts[g->id] != 1 ||
        !std::isfinite(s.depth)) {
      cancel_postfx(state, g->id);
      continue;
    }
    const auto *fields = camera_fields(state, catalog, *g, frame);
    if (!fields) {
      cancel_postfx(state, g->id);
      continue;
    }
    if (s.depth < 0) continue;
    BlendInput input;
    input.group = g;
    input.depth = s.depth;
    input.ease = std::get<bool>(fields->at("smooth")) ? BlendEase::Smooth : BlendEase::Linear;
    // The catalog fills omitted fields with typed v1 defaults.
    for (size_t i = 0; i < inputs.size(); ++i) {
      input.value = std::get<double>(fields->at(channels[i].name));
      inputs[i].push_back(input);
    }
  }

  // Clip only the final result so partial weights can bring authored extremes into range.
  for (size_t i = 0; i < inputs.size(); ++i) {
    const auto &c = channels[i];
    double &out = frame.*c.value;
    const double value = blend_channel(state.channels[i], out, inputs[i], dt);
    if (std::isfinite(value)) out = std::clamp(value, c.low, c.high);
    if (value != out) frame.gaps.push_back(std::string("Camera filter range exceeded: ") + c.name);
  }
  for (auto it = state.layers.begin(); it != state.layers.end();) {
    if (!state.channels.front().layers.count(it->first)) it = state.layers.erase(it);
    else ++it;
  }
  return frame;
}

} // namespace bl::vg124
