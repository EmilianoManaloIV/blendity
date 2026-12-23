// SPDX-License-Identifier: GPL-2.0-or-later
#include "volume_audio_output.h"

#include "../../core/core.h"
#include "../../core/json.h"
#include "../../scene/scene.h"
#include "../../scene/vg124/runtime.h"

#include <algorithm>
#include <filesystem>
#include <set>

namespace bl::vg124 {
namespace {
namespace disk = std::filesystem;
constexpr int rate = 48000;

// Only an explicit project mapping supplies filenames. Follow links before
// checking the project boundary, including a redirected Assets directory.
bool local_file(const disk::path &root, const char *dir, const std::string &relative, std::string &out) {
  if (relative.empty() || relative.find('\0') != std::string::npos ||
      relative.find_first_of(":\\") != std::string::npos) return false;
  const auto path = disk::u8path(relative);
  if (path.has_root_path() || path.begin() == path.end() || *path.begin() != dir) return false;
  for (const auto &part : path)
    if (part == "..") return false;
  std::error_code ec;
  const auto resolved = disk::canonical(root / path, ec);
  if (ec || !disk::is_regular_file(resolved, ec)) return false;
  const auto inside = resolved.lexically_relative(root);
  if (inside.empty() || *inside.begin() != dir) return false;
  out = resolved.u8string();
  return true;
}

bool mapping(const Json &j, const disk::path &root, AudioProject &project) {
  std::set<std::string> sections;
  if (j.type != Json::Obj) return false;
  for (const auto &[name, section] : j.obj) {
    if (section.type != Json::Obj || !sections.insert(name).second ||
        (name != "clips" && name != "buses" && name != "reverbs")) return false;
    for (const auto &[key, entry] : section.obj) {
      if (key.empty() || key.find('\0') != std::string::npos) return false;
      if (name == "buses") {
        if (entry.type != Json::Num || !(entry.num >= 0 && entry.num <= 1) ||
            !project.buses.emplace(key, entry.num).second) return false;
        continue;
      }
      std::string file;
      if (entry.type != Json::Str || !local_file(root, "Assets", entry.str, file)) return false;
      auto clip = audio_asset(file);
      if (!clip) return false;
      if (name == "reverbs") {
        if (clip->rate != rate || clip->frames() > 1024 ||
            !project.reverbs.emplace(key, clip).second) return false;
      } else if (!project.clips.emplace(key, clip).second) return false;
    }
  }
  return !project.clips.empty();
}
}  // namespace

bool load_volume_audio(const std::string &root, AudioProject &out, std::string &why) {
  out = {};
  why.clear();
  if (root.empty()) return false;
  std::error_code ec;
  const auto base = disk::canonical(disk::u8path(root), ec);
  constexpr auto config = "ProjectSettings/VolumeAudio.json";
  if (ec || !disk::exists(base / config, ec)) return false;
  why = "Check ProjectSettings/VolumeAudio.json and its project WAV files.";
  std::string file, bytes;
  if (!local_file(base, "ProjectSettings", config, file) || !fs::read_file(file, bytes)) return false;
  JsonParser parser{bytes.data(), bytes.data() + bytes.size()};
  const auto j = parser.value();
  if (!parser.ok || parser.p == bytes.data() || parser.p[-1] != '}') return false;
  parser.ws();
  AudioProject project;
  if (parser.p != parser.e) return false;
  try {
    if (!mapping(j, base, project)) return false;
  } catch (const std::filesystem::filesystem_error &) {
    return false;
  }
  out = std::move(project);
  why.clear();
  return true;
}

size_t VolumePcm::available() {
  std::lock_guard<std::mutex> lock(mutex_);
  return frames - used_ / 2;
}

void VolumePcm::append(const std::vector<float> &samples) {
  std::lock_guard<std::mutex> lock(mutex_);
  const size_t count = std::min(samples.size() / 2 * 2, samples_.size() - used_);
  for (size_t i = 0; i < count; ++i)
    samples_[(start_ + used_ + i) % samples_.size()] = samples[i];
  used_ += count;
}

void VolumePcm::read(float *out, size_t count) {
  std::fill_n(out, count * 2, 0.0f);
  std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
  if (!lock) return;
  const size_t take = std::min(used_, count * 2);
  for (size_t i = 0; i < take; ++i) out[i] = samples_[(start_ + i) % samples_.size()];
  start_ = (start_ + take) % samples_.size();
  used_ -= take;
}

void VolumePcm::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  start_ = used_ = 0;
}

AudioMix preview_volume_audio(const Scene &scene, const AudioProject &project, const Point &listener) {
  auto scratch = scene.clone();
  sample_volumes(*scratch, {listener}, 0);
  AudioState state;
  return mix_listener_audio(state, project, *scratch, listener, rate, rate);
}

bool VolumeAudioOutput::audition(const Scene &scene, const Point &listener, std::string &why) {
  auto mix = preview_volume_audio(scene, project, listener);
  if (mix.gains.empty()) {
    why = "No audible volume at the active camera. Check listener coverage and local audio bindings.";
    return false;
  }
  preview = audition_audio(stream_, std::move(mix), rate, why);
  if (preview) deadline = now_seconds() + 1.1;
  return preview;
}

void VolumeAudioOutput::silence() {
  stream_.close();
  state_ = {};
  pcm_.clear();
  preview = false;
  deadline = 0;
}

void VolumeAudioOutput::tick(const Scene &scene, bool paused) {
  if (preview || failed_) return;
  const auto &runtime = scene.volume_runtime;
  if (paused || !runtime || !runtime->listener.actor) {
    if (state_.listener) silence();
    return;
  }
  if (state_.listener && state_.listener != runtime->listener.actor) silence();
  for (const auto &event : runtime->events)
    if (event.target == Target::Listener && event.kind == EventKind::Cancel) {
      pcm_.clear();
      break;
    }
  if (runtime->listener_depths.empty() && state_.layers.empty()) {
    if (stream_.is_open() && now_seconds() >= deadline) silence();
    return;
  }
  auto mix = mix_listener_audio(state_, project, scene, runtime->listener, pcm_.available(), rate);
  if (state_.layers.empty() && mix.gains.empty() && !stream_.is_open()) return;
  // Let the final fade drain from both the FIFO and the device before closing.
  deadline = now_seconds() + .15;
  pcm_.append(mix.stereo);
  if (stream_.is_open()) return;
  std::string why;
  if (!stream_.open(rate, [this](float *out, size_t n) { pcm_.read(out, n); }, &why)) {
    Log::warn("Volume audio output unavailable: %s", why.c_str());
    failed_ = true;
    silence();
  }
}

}  // namespace bl::vg124
