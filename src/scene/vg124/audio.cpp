// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio.h"

#include "blend.h"
#include "query.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace bl::vg124 {
namespace {

constexpr std::size_t max_impulse_frames = 1024;

struct Zone {
  BindingStatus status = BindingStatus::Missing;
  const AudioClipPtr *clip = nullptr;
  const AudioClipPtr *impulse = nullptr;
  AudioState::Layer layer;
  bool relevant = false;
};

struct VoiceRun {
  AudioState::Voice *voice = nullptr;
  AudioClipPtr impulse;
  double dry = 0, wet = 0;
  bool retain = false;
};

struct LayerRun {
  AudioState::Layer *layer;
  VoiceRun *voice;
  GroupId id;
};

bool valid_listener(const Point &listener) {
  return listener.target == Target::Listener && listener.actor && listener.layer < 32 &&
         finite_bits(listener.position.x) && finite_bits(listener.position.y) &&
         finite_bits(listener.position.z);
}

bool valid_clip(const AudioClip &clip) {
  return clip.rate > 0 && clip.frames() && clip.stereo.size() % 2 == 0;
}

bool valid_impulse(const AudioClip &clip, int rate) {
  return valid_clip(clip) && clip.rate == rate && clip.frames() <= max_impulse_frames &&
         std::all_of(clip.stereo.begin(), clip.stereo.end(),
                     [](float sample) { return finite_bits(sample); });
}

struct ProfileRef {
  const Profile *profile = nullptr;
  bool duplicate = false;
};

using ProfileIndex = std::map<Id, ProfileRef>;
using GroupIndex = std::map<GroupId, const Group *>;

ProfileIndex index_profiles(const ProfileCatalog &catalog, const GroupIndex &groups) {
  ProfileIndex profiles;
  for (const auto &entry : groups) {
    if (!entry.second) continue;
    for (const auto &key : entry.second->profile_keys) {
      Id id = 0;
      if (parse_id(key, id)) profiles.try_emplace(id);
    }
  }
  if (profiles.empty()) return profiles;
  for (const auto &profile : catalog.profiles) {
    const auto found = profiles.find(profile.id);
    if (found == profiles.end()) continue;
    auto &ref = found->second;
    ref.duplicate = ref.profile != nullptr;
    // Keep an audio match so mixed-purpose duplicates cannot mask an audio binding.
    if (!ref.profile || profile.purpose == "audio") ref.profile = &profile;
  }
  return profiles;
}

ProfileRef source_profile(const ProfileIndex &profiles, const std::string &key) {
  Id id = 0;
  if (!parse_id(key, id)) return {};
  const auto found = profiles.find(id);
  return found != profiles.end() ? found->second : ProfileRef{};
}

double fade_seconds(const Profile &source, const Binding *binding, const Profile &resolved,
                    const char *name, double fallback) {
  if (source.fields.count(name) || (binding && binding->overrides.count(name)))
    return std::get<double>(resolved.fields.at(name));
  return fallback;
}

BindingStatus bind_zone(Zone &zone, const AudioProject &project, const Profile &source,
                        const Binding *binding, const Profile &profile, const Group &group,
                        const AudioState &state, int rate) {
  const auto &fields = profile.fields;
  if (!std::get<bool>(fields.at("loop"))) return BindingStatus::Unsupported;

  const auto clip = project.clips.find(profile.key);
  if (profile.key.empty() || clip == project.clips.end() || !clip->second)
    return BindingStatus::Unbound;
  if (!valid_clip(*clip->second)) return BindingStatus::Unsupported;

  double gain = std::get<double>(fields.at("gain"));
  if (!finite_bits(gain)) return BindingStatus::Invalid;
  const auto &bus_key = std::get<std::string>(fields.at("bus"));
  if (!bus_key.empty()) {
    const auto bus = project.buses.find(bus_key);
    if (bus == project.buses.end()) return BindingStatus::Unbound;
    if (!finite_bits(bus->second) || bus->second < 0 || bus->second > 1)
      return BindingStatus::Invalid;
    gain *= bus->second;
  }

  const double wet = std::get<double>(fields.at("reverb"));
  if (!finite_bits(wet)) return BindingStatus::Invalid;
  if (wet > 0) {
    const auto impulse = project.reverbs.find(profile.key);
    if (impulse == project.reverbs.end() || !impulse->second) return BindingStatus::Unbound;
    const auto voice = state.voices.find(profile.key);
    const bool prepared = voice != state.voices.end() && voice->second.impulse == impulse->second;
    if (!prepared && !valid_impulse(*impulse->second, rate)) return BindingStatus::Unsupported;
    zone.impulse = &impulse->second;
  }

  auto &layer = zone.layer;
  layer.enter_seconds = fade_seconds(source, binding, profile, "fade_in", group.transition_seconds);
  layer.exit_seconds = fade_seconds(source, binding, profile, "fade_out", group.transition_seconds);
  if (!finite_bits(layer.enter_seconds) || !finite_bits(layer.exit_seconds) ||
      layer.enter_seconds < 0 || layer.exit_seconds < 0 || !finite_bits(group.weight) ||
      !finite_bits(group.blend_distance) || group.blend_distance < 0)
    return BindingStatus::Invalid;

  zone.clip = &clip->second;
  layer.key = profile.key;
  layer.profile = profile.id;
  layer.priority = group.priority;
  layer.gain = gain;
  layer.wet = wet;
  return BindingStatus::Ready;
}

Zone resolve_zone(const AudioProject &project, const ProfileCatalog &catalog,
                  const ProfileIndex &profiles, const Group &group, const AudioState &state,
                  bool eligible, int rate) {
  Zone zone;
  bool disabled = false;
  const auto row = catalog.bindings.find(group.id);
  for (const auto &key : group.profile_keys) {
    const auto entry = source_profile(profiles, key);
    const Profile *source = entry.profile;
    if (!source) {
      zone.relevant = true;
      continue;
    }
    if (source->purpose != "audio") continue;
    zone.relevant = true;
    if (!eligible) {
      zone.status = BindingStatus::Disabled;
      return zone;
    }

    const Binding implicit{source->id, true, {}};
    const Binding *binding = nullptr;
    if (row != catalog.bindings.end()) {
      const auto found = row->second.find(key);
      if (found != row->second.end()) binding = &found->second;
    }
    const Binding &effective = binding ? *binding : implicit;
    if (entry.duplicate || effective.profile_id != source->id) {
      zone.status = BindingStatus::Invalid;
      return zone;
    }
    if (!effective.enabled) {
      disabled = true;
      continue;
    }

    const auto resolved = resolve_binding(std::vector<Profile>{*source}, effective,
                                          ProfileTarget::Blendity);
    zone.status = resolved.status;
    if (resolved.status == BindingStatus::Unbound)
      zone.status = bind_zone(zone, project, *source, binding, resolved.profile, group, state, rate);
    return zone;
  }
  zone.status = !eligible || disabled ? BindingStatus::Disabled : BindingStatus::Missing;
  return zone;
}

void prepare_voice(AudioState::Voice &voice, const AudioClipPtr &clip, const AudioClipPtr &impulse) {
  if (voice.clip != clip) {
    voice = {};
    voice.clip = clip;
  }
  if (voice.impulse == impulse) return;
  voice.impulse = impulse;
  voice.history_next = 0;
  voice.kernel.clear();
  voice.history.clear();
  if (!impulse) return;

  // Normalize each channel's absolute tap sum so wet and dry share the same peak bound.
  std::array<double, 2> norms{};
  for (std::size_t i = 0; i < impulse->stereo.size(); ++i)
    norms[i % 2] += std::abs(double(impulse->stereo[i]));
  voice.kernel.reserve(impulse->stereo.size());
  for (std::size_t i = 0; i < impulse->stereo.size(); ++i)
    voice.kernel.push_back(float(impulse->stereo[i] / std::max(1.0, norms[i % 2])));
  voice.history.assign(voice.kernel.size(), 0.0f);
}

float pcm(float sample) {
  return finite_bits(sample) ? std::clamp(sample, -1.0f, 1.0f) : 0.0f;
}

std::array<float, 2> next_sample(AudioState::Voice &voice, int rate) {
  const auto &clip = *voice.clip;
  const auto first = std::size_t(voice.cursor);
  const auto next = first + 1 == clip.frames() ? 0 : first + 1;
  const float fraction = float(voice.cursor - double(first));
  std::array<float, 2> sample;
  for (std::size_t channel = 0; channel < sample.size(); ++channel) {
    const float a = pcm(clip.stereo[first * 2 + channel]);
    const float b = pcm(clip.stereo[next * 2 + channel]);
    sample[channel] = a * (1 - fraction) + b * fraction;
  }
  voice.cursor += double(clip.rate) / rate;
  // The step may span several repeats when the source rate exceeds the output rate.
  if (voice.cursor >= double(clip.frames()))
    voice.cursor = std::fmod(voice.cursor, double(clip.frames()));
  return sample;
}

void render_voice(VoiceRun &run, int rate, float *out) {
  auto &voice = *run.voice;
  const auto sample = next_sample(voice, rate);
  out[0] += float(run.dry * sample[0]);
  out[1] += float(run.dry * sample[1]);
  if (voice.kernel.empty()) return;

  const std::size_t head = voice.history_next;
  voice.history[head] = sample[0];
  voice.history[head + 1] = sample[1];
  voice.history_next = head + 2 < voice.history.size() ? head + 2 : 0;
  if (run.wet == 0) return;

  double left = 0, right = 0;
  std::size_t pos = head;
  for (std::size_t tap = 0; tap < voice.kernel.size(); tap += 2) {
    left += double(voice.kernel[tap]) * voice.history[pos];
    right += double(voice.kernel[tap + 1]) * voice.history[pos + 1];
    pos = pos ? pos - 2 : voice.history.size() - 2;
  }
  out[0] += float(run.wet * left);
  out[1] += float(run.wet * right);
}

void mix_gains(const std::vector<LayerRun> &layers, double dt) {
  double remaining = 1;
  for (const auto &run : layers) {
    auto &layer = *run.layer;
    const double seconds = layer.inside ? layer.enter_seconds : layer.exit_seconds;
    if (seconds == 0) layer.progress = layer.inside ? 1 : 0;
    else {
      const double step = (layer.inside ? dt : -dt) / seconds;
      layer.progress = std::clamp(layer.progress + step, 0.0, 1.0);
      if (layer.inside && 1 - layer.progress < 1e-12) layer.progress = 1;
      if (!layer.inside && layer.progress < 1e-12) layer.progress = 0;
    }
    const double alpha = layer.progress * layer.spatial;
    const double gain = remaining * alpha * layer.gain;
    remaining *= 1 - alpha;
    run.voice->dry += gain * (1 - layer.wet);
    run.voice->wet += gain * layer.wet;
  }
}

} // namespace

void AudioState::cancel_retired(const std::vector<Event> &events,
                                const std::map<GroupId, double> &depths) {
  for (const auto &event : events) {
    if (event.kind == EventKind::Cancel && event.target == Target::Listener &&
        event.actor == listener && !depths.count(event.group))
      layers.erase(event.group);
  }
}

AudioMix mix_audio_zones(AudioState &state, const AudioProject &project, const ProfileCatalog &catalog,
                         const Model &model, const Point &listener,
                         const std::map<GroupId, double> &depths, std::size_t frames, int rate) {
  AudioMix out;
  if (rate <= 0 || frames > out.stereo.max_size() / 2) {
    state = {};
    return out;
  }
  out.stereo.resize(frames * 2, 0.0f);
  if (!valid_listener(listener)) {
    state = {};
    return out;
  }
  if (state.listener != listener.actor || state.sample_rate != rate) state = {};
  state.listener = listener.actor;
  state.sample_rate = rate;

  if (depths.empty() && state.layers.empty()) {
    state.voices.clear();
    return out;
  }

  GroupIndex groups;
  for (const auto &group : model.groups) {
    if (!depths.count(group.id) && !state.layers.count(group.id)) continue;
    auto [it, unique] = groups.emplace(group.id, &group);
    if (!unique) it->second = nullptr;
  }
  const auto profiles = index_profiles(catalog, groups);

  std::map<std::string, VoiceRun> voices;
  std::set<GroupId> active;
  for (const auto &[id, group] : groups) {
    if (!group || !id) {
      out.status[id] = BindingStatus::Invalid;
      continue;
    }
    const bool eligible = accepts_target(*group, listener);
    auto zone = resolve_zone(project, catalog, profiles, *group, state, eligible, rate);
    if (!zone.relevant) continue;
    const auto depth = depths.find(id);
    const bool inside = depth != depths.end() && finite_bits(depth->second) && depth->second >= 0;
    out.status[id] = zone.status;
    if (!zone.clip) continue;

    auto previous = state.layers.find(id);
    const bool same = previous != state.layers.end() && previous->second.profile == zone.layer.profile &&
                      previous->second.key == zone.layer.key;
    if (!inside && !same) continue;
    zone.layer.inside = inside;
    zone.layer.spatial = inside ? blend_weight(*group, depth->second) : previous->second.spatial;
    if (same) zone.layer.progress = previous->second.progress;

    auto &voice = state.voices[zone.layer.key];
    if (voice.clip != *zone.clip) prepare_voice(voice, *zone.clip, {});
    auto &run = voices[zone.layer.key];
    run.voice = &voice;
    if (zone.impulse) run.impulse = *zone.impulse;
    state.layers[id] = std::move(zone.layer);
    active.insert(id);
  }

  std::vector<LayerRun> layers;
  layers.reserve(state.layers.size());
  for (auto it = state.layers.begin(); it != state.layers.end();) {
    if (!active.count(it->first)) {
      it = state.layers.erase(it);
      continue;
    }
    layers.push_back({&it->second, &voices.at(it->second.key), it->first});
    ++it;
  }
  for (auto &entry : voices) {
    auto &run = entry.second;
    prepare_voice(*run.voice, run.voice->clip, run.impulse);
  }
  std::sort(layers.begin(), layers.end(), [](const LayerRun &a, const LayerRun &b) {
    if (a.layer->priority != b.layer->priority) return a.layer->priority > b.layer->priority;
    return a.id < b.id;
  });

  const double dt = 1.0 / rate;
  for (std::size_t frame = 0; frame < frames && !voices.empty(); ++frame) {
    for (auto &entry : voices) entry.second.dry = entry.second.wet = 0;
    mix_gains(layers, dt);
    float *sample = out.stereo.data() + frame * 2;
    for (auto &entry : voices) render_voice(entry.second, rate, sample);
    sample[0] = std::clamp(sample[0], -1.0f, 1.0f);
    sample[1] = std::clamp(sample[1], -1.0f, 1.0f);
  }
  if (!frames) mix_gains(layers, 0);
  for (const auto &[key, run] : voices)
    if (run.dry + run.wet > 0) out.gains.emplace(key, run.dry + run.wet);

  for (const auto &run : layers) {
    if (run.layer->inside || run.layer->progress > 0) run.voice->retain = true;
    else state.layers.erase(run.id);
  }
  for (auto it = state.voices.begin(); it != state.voices.end();) {
    const auto voice = voices.find(it->first);
    if (voice == voices.end() || !voice->second.retain) it = state.voices.erase(it);
    else ++it;
  }
  return out;
}

} // namespace bl::vg124
