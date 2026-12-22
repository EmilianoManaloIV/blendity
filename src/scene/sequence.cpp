// SPDX-License-Identifier: GPL-2.0-or-later
// Sequences of animation clips (task 0062, ADR 0030): Premiere's timeline for clips. Two instances overlapping on a
// track crossfade linearly over the overlap (a cross dissolve); a higher track's numbers replace the lower ones'.
// Triggers jump the playhead in Play and blend from the pose of the moment.
#include "sequence.h"

#include "material.h"
#include "body_physics.h"
#include "humanoid.h"

#include "../core/core.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace bl {

/* ---------------------------------------------------------------- the timeline */

float SeqInstance::clip_out(const AnimationClip *c) const {
  if (kind != (int)SeqKind::Clip) return trim_out > trim_in ? trim_out : trim_in + 60.0f;  // (a card: its own length, no clip's end)
  const float end = c ? c->end_frame() : 60.0f;
  return trim_out >= 0.0f ? std::min(trim_out, end) : end;
}

float SeqInstance::duration(const AnimationClip *c) const {
  const float s = kind != (int)SeqKind::Clip ? 1.0f : std::fabs(speed) > 1e-3f ? std::fabs(speed) : 1e-3f;  // (a card or a cut has no speed - review 364)
  return std::max(1.0f, (clip_out(c) - trim_in) / s);
}

float SeqInstance::clip_frame(float seq_frame) const { return trim_in + (seq_frame - start) * (kind != (int)SeqKind::Clip ? 1.0f : std::fabs(speed)); }

void SeqTrack::sort() {
  std::stable_sort(items.begin(), items.end(), [](const SeqInstance &a, const SeqInstance &b) { return a.start < b.start; });
}

float Sequence::end_frame() const {
  float end = 0.0f;
  for (const SeqTrack &t : tracks)
    for (const SeqInstance &i : t.items) end = std::max(end, i.start + i.duration(clip_asset(i.clip).get()));
  return end;
}

SeqInstance *Sequence::find(const std::string &n, int *track, int *index) {
  for (size_t t = 0; t < tracks.size(); t++)
    for (size_t i = 0; i < tracks[t].items.size(); i++) {
      if (tracks[t].items[i].name != n) continue;
      if (track) *track = (int)t;
      if (index) *index = (int)i;
      return &tracks[t].items[i];
    }
  return nullptr;
}

const SeqInstance *Sequence::find(const std::string &n) const { return const_cast<Sequence *>(this)->find(n); }

std::string Sequence::unique_name(const std::string &base) const {
  const std::string b = base.empty() ? "Clip" : base;
  if (!find(b)) return b;
  for (int n = 2;; n++) {
    const std::string name = b + " " + std::to_string(n);
    if (!find(name)) return name;
  }
}

/* ---------------------------------------------------------------- the file */

/* blendity_seq 1 / name / rate, then "track <name>" lines each followed by its
 * "clip <start> <in> <out> <speed><TAB><name><TAB><clip path>" lines, and "trigger <blend><TAB><key><TAB><instance>"
 * lines (tabs: names hold spaces). */
std::string save_sequence_text(const Sequence &s) {
  std::ostringstream os;
  os.precision(9);
  os << "blendity_seq 1\nname " << s.name << "\nrate " << s.frame_rate << "\n";
  for (const SeqTrack &t : s.tracks) {
    os << "track " << t.name << "\n";
    const auto &l = t.layer;
    if (l.mask) os << "layer " << l.mask << " " << l.custom << " " << l.additive << " " << l.mute << " "
                   << l.solo << " " << l.weight << " " << l.fade_in << " " << l.fade_out << "\n";
    for (const SeqInstance &i : t.items) {
      if (i.kind != (int)SeqKind::Clip) {  // (round 364: an older reader skips the line)
        os << "card " << i.kind << " " << i.start << " " << i.trim_in << " " << i.trim_out;
        if (i.kind == (int)SeqKind::Audio) os << " " << i.volume;  // (round 365; a round-364 reader skips kind 4)
        os << "\t" << i.name << "\t" << i.media << "\n";
        for (const SeqKey &k : i.keys) os << "key " << k.channel << " " << k.frame << " " << k.value << "\n";  // (round 391; an older reader skips them)
        continue;
      }
      os << "clip " << i.start << " " << i.trim_in << " " << i.trim_out << " " << i.speed << "\t" << i.name << "\t" << i.clip << (i.target.empty() ? "" : "\t" + i.target) << "\n";
    }
  }
  for (const SeqTrigger &g : s.triggers) os << "trigger " << g.blend << "\t" << g.key << "\t" << g.instance << "\n";
  return os.str();
}

namespace {

std::vector<std::string> tab_fields(const std::string &line) {
  std::vector<std::string> f;
  size_t s = 0;
  for (size_t e = line.find('\t');; e = line.find('\t', s)) {
    f.push_back(line.substr(s, e == std::string::npos ? std::string::npos : e - s));
    if (e == std::string::npos) break;
    s = e + 1;
  }
  return f;
}

bool finite_all(std::initializer_list<float> v) {
  return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); });
}

}  // namespace

bool load_sequence_text(const std::string &text, Sequence &s) {
  std::istringstream is(text);
  std::string line;
  if (!std::getline(is, line) || line.rfind("blendity_seq", 0) != 0) return false;
  s.tracks.clear(), s.triggers.clear();
  bool bar_read = false;  // (review 391: the last bar line was kept - a key line after a skipped one is skipped too)
  while (std::getline(is, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream ls(line);
    std::string word;
    ls >> word;
    if (word == "name") std::getline(ls >> std::ws, s.name);
    else if (word == "rate") ls >> s.frame_rate;
    else if (word == "track") {
      bar_read = false;
      s.tracks.emplace_back();
      std::getline(ls >> std::ws, s.tracks.back().name);
    }
    else if (word == "layer") {
      if (s.tracks.empty() || s.tracks.back().layer.mask || !s.tracks.back().items.empty()) return false;
      auto &l = s.tracks.back().layer;
      if (!(ls >> l.mask >> l.custom >> l.additive >> l.mute >> l.solo >> l.weight >> l.fade_in >> l.fade_out) ||
          l.mask < 1 || l.mask > 3 || l.custom >= (1u << humanoid::kParts) || (l.custom & 1u) ||
          !finite_all({l.weight,l.fade_in,l.fade_out}) || l.weight<0 || l.weight>1 ||
          l.fade_in<0 || l.fade_out<0 || l.fade_in>3600 || l.fade_out>3600) return false;
    }
    else if (word == "clip" && !s.tracks.empty()) {
      bar_read = false;
      const std::vector<std::string> f = tab_fields(line);
      SeqInstance i;
      std::istringstream nums(f[0].substr(4));
      if (f.size() < 3 || !(nums >> i.start >> i.trim_in >> i.trim_out >> i.speed)) continue;
      if (!finite_all({i.start, i.trim_in, i.trim_out, i.speed}) || f[2].empty()) continue;  // (a bad line: no instance)
      i.start = std::max(0.0f, i.start), i.trim_in = std::max(0.0f, i.trim_in);
      i.speed = std::fabs(i.speed) < 1e-3f ? 1.0f : std::min(10.0f, std::fabs(i.speed));  // (no reverse play: forwards)
      i.name = f[1], i.clip = f[2];
      if (f.size() > 3) i.target = f[3];  // (task 0070; older files: none)
      s.tracks.back().items.push_back(std::move(i));
      bar_read = true;
    }
    else if (word == "card" && !s.tracks.empty()) {  // (round 364: a picture or a camera cut)
      bar_read = false;
      const std::vector<std::string> f = tab_fields(line);
      SeqInstance i;
      std::istringstream nums(f[0].substr(4));
      if (f.size() < 3 || !(nums >> i.kind >> i.start >> i.trim_in >> i.trim_out)) continue;
      if (!finite_all({i.start, i.trim_in, i.trim_out}) || i.kind < 1 || i.kind > 5 || f[2].empty()) continue;  // (round 391: 5, footage)
      i.start = std::max(0.0f, i.start), i.trim_in = std::max(0.0f, i.trim_in);
      float volume = 1.0f;
      if (nums >> volume && std::isfinite(volume)) i.volume = std::clamp(volume, 0.0f, 4.0f);
      i.name = f[1], i.media = f[2];
      s.tracks.back().items.push_back(std::move(i));
      bar_read = true;
    }
    else if (word == "key" && bar_read && !s.tracks.empty() && !s.tracks.back().items.empty()) {  // (round 391: the last bar's)
      SeqKey k;
      if (!(ls >> k.channel >> k.frame >> k.value) || k.channel < 0 || k.channel >= kSeqChannels || !finite_all({k.frame, k.value})) continue;
      k.frame = std::max(0.0f, std::round(k.frame)), k.value = seq_channel_clamp(k.channel, k.value);
      s.tracks.back().items.back().keys.push_back(k);
    }
    else if (word == "trigger") {
      const std::vector<std::string> f = tab_fields(line);
      SeqTrigger g;
      std::istringstream nums(f[0].substr(7));
      if (f.size() < 3 || !(nums >> g.blend) || !std::isfinite(g.blend)) continue;
      g.blend = std::max(0.0f, std::min(10.0f, g.blend)), g.key = f[1], g.instance = f[2];
      s.triggers.push_back(std::move(g));
    }
  }
  if (!(s.frame_rate > 0.0f) || !std::isfinite(s.frame_rate)) s.frame_rate = 60.0f;
  for (SeqTrack &t : s.tracks) t.sort();
  s.touch();
  return true;
}

/* ---------------------------------------------------------------- the assets */

namespace {

struct SeqEntry {
  SequencePtr seq;
  uint64_t saved_version = 0;
};
std::unordered_map<std::string, SeqEntry> &seq_library() {
  static std::unordered_map<std::string, SeqEntry> lib;
  return lib;
}
std::string seq_key(std::string p) {
  std::replace(p.begin(), p.end(), '\\', '/');
  return p;
}
bool path_under(const std::string &p, const std::string &dir) {
  return p == dir || (p.size() > dir.size() && p.compare(0, dir.size(), dir) == 0 && p[dir.size()] == '/');
}

}  // namespace

SequencePtr sequence_asset(const std::string &path_in) {
  if (path_in.empty()) return nullptr;
  const std::string path = seq_key(path_in);
  auto &lib = seq_library();
  if (auto it = lib.find(path); it != lib.end()) return it->second.seq;
  static std::unordered_map<std::string, double> missing;  // (looked for again after a second, not every frame)
  if (auto m = missing.find(path); m != missing.end() && now_seconds() - m->second < 1.0) return nullptr;
  std::string text;
  if (!fs::read_file(resolve_asset_path(path), text)) {
    missing[path] = now_seconds();
    return nullptr;
  }
  missing.erase(path);
  auto s = std::make_shared<Sequence>();
  if (!load_sequence_text(text, *s)) {
    missing[path] = now_seconds();  // (not a sequence: not read again every frame)
    return nullptr;
  }
  s->asset_path = path;
  s->name = fs::stem(path);
  lib[path] = {s, s->version};
  return s;
}

SequencePtr create_sequence_asset(const std::string &path_in, const std::string &name) {
  const std::string path = seq_key(path_in);
  auto s = std::make_shared<Sequence>();
  s->name = name.empty() ? fs::stem(path) : name;
  s->asset_path = path;
  s->tracks.resize(2);
  s->tracks[0].name = "Track 1", s->tracks[1].name = "Track 2";
  const std::string file = resolve_asset_path(path);
  fs::make_dirs(fs::parent(file));
  if (!fs::write_file(file, save_sequence_text(*s))) return nullptr;
  seq_library()[path] = {s, s->version};
  return s;
}

size_t save_dirty_sequence_assets() {
  size_t n = 0;
  for (auto &kv : seq_library()) {
    SeqEntry &e = kv.second;
    if (!e.seq || e.seq->version == e.saved_version) continue;
    if (!fs::write_file(resolve_asset_path(kv.first), save_sequence_text(*e.seq))) continue;
    e.saved_version = e.seq->version;
    n++;
  }
  return n;
}

size_t retarget_sequence_assets(const std::string &from_in, const std::string &to_in) {
  const std::string from = seq_key(from_in), to = seq_key(to_in);
  auto &lib = seq_library();
  std::vector<std::pair<std::string, SeqEntry>> moved;
  for (auto it = lib.begin(); it != lib.end();) {
    if (!path_under(it->first, from)) {
      ++it;
      continue;
    }
    moved.push_back({to + it->first.substr(from.size()), it->second});
    it = lib.erase(it);
  }
  for (auto &kv : moved) {
    if (kv.second.seq) kv.second.seq->asset_path = kv.first, kv.second.seq->name = fs::stem(kv.first);
    lib[kv.first] = kv.second;
  }
  return moved.size();
}

size_t forget_sequence_assets(const std::string &path_in) {
  const std::string path = seq_key(path_in);
  auto &lib = seq_library();
  size_t n = 0;
  for (auto it = lib.begin(); it != lib.end();) {
    if (!path_under(it->first, path)) {
      ++it;
      continue;
    }
    it = lib.erase(it);
    n++;
  }
  return n;
}

void clear_sequence_assets() { seq_library().clear(); }

size_t retarget_sequence_clips(const std::string &from_in, const std::string &to_in) {
  const std::string from = seq_key(from_in), to = seq_key(to_in);
  size_t n = 0;
  for (auto &kv : seq_library()) {
    if (!kv.second.seq) continue;
    bool changed = false;
    for (SeqTrack &t : kv.second.seq->tracks)
      for (SeqInstance &i : t.items) {
        std::string p = seq_key(i.clip);
        if (!path_under(p, from)) continue;
        i.clip = to + p.substr(from.size());
        changed = true, n++;
      }
    if (changed) kv.second.seq->touch();
  }
  return n;
}

/* ---------------------------------------------------------------- sampling */

/* FNV-1a over the path, a separator, the property and the axis (a 64-bit clash between two numbers of one character is
 * not a worry). */
uint64_t anim_value_key(const std::string &path, const std::string &property, int axis) {
  uint64_t h = fnv1a(path.data(), path.size());
  auto mix = [&](unsigned char c) { h = (h ^ c) * kFnvPrime; };
  mix(0x1f);
  for (char c : property) mix((unsigned char)c);
  mix(0x1f);
  mix((unsigned char)('0' + axis));
  return h ? h : 1;  // (0 is no key)
}

void AnimValues::clear() {
  values.clear();
  std::fill(slots_.begin(), slots_.end(), 0u);
}

int AnimValues::find(uint64_t key) const {
  const size_t mask = slots_.size() - 1;
  for (size_t i = (size_t)(key ^ (key >> 29)) & mask;; i = (i + 1) & mask)
    if (!slots_[i] || values[slots_[i] - 1].key == key) return (int)i;
}

void AnimValues::set_key(uint64_t key, const AnimTrack *t, float value, GameObject *target) {
  if (slots_.size() < 2 * (values.size() + 1)) {  // (at most half full: the probes stay short)
    slots_.assign(std::max<size_t>(64, slots_.size() * 2), 0u);
    for (size_t i = 0; i < values.size(); i++) slots_[(size_t)find(values[i].key)] = (uint32_t)i + 1;
  }
  const int s = find(key);
  if (slots_[(size_t)s]) return (void)(values[slots_[(size_t)s] - 1].value = value);
  values.push_back({key, t, value, target});
  slots_[(size_t)s] = (uint32_t)values.size();
}

void AnimValues::set(const AnimTrack &t, float value) { set_key(anim_value_key(t.path, t.property, t.axis), &t, value); }

const float *AnimValues::get(uint64_t key) const {
  if (slots_.empty()) return nullptr;
  const int s = find(key);
  return slots_[(size_t)s] ? &values[slots_[(size_t)s] - 1].value : nullptr;
}

const float *AnimValues::get(const std::string &path, const std::string &property, int axis) const {
  return get(anim_value_key(path, property, axis));
}

float blend_anim_value(const std::string &property, float a, float b, float t) {
  if (property == "Rotation") b = a + (b - a - 360.0f * std::round((b - a) / 360.0f));  // (the shorter way round)
  return a + (b - a) * t;
}

namespace {

/* One instance's numbers at a sequence frame (its clip, trimmed, at its speed; a missing clip gives nothing), keyed by
 * its target too: the same bone path on two characters is two numbers. */
void sample_instance(const SeqInstance &i, float frame, AnimValues &out, const Scene *scene) {
  const AnimationClipPtr c = clip_asset(i.clip);
  if (!c) return;
  GameObject *target = scene && !i.target.empty() ? scene->find_by_name(i.target) : nullptr;
  if (scene && !i.target.empty() && !target) return;  // (its object is gone: nothing to move)
  const uint64_t salt = target ? target->id * 0x9E3779B97F4A7C15ull : 0;
  const float f = std::max(i.trim_in, std::min(i.clip_out(c.get()), i.clip_frame(frame)));
  for (const AnimTrack &t : c->tracks) {
    if (t.keys.empty()) continue;
    const float v = t.sample(f);
    if (std::isfinite(v)) out.set_key(anim_value_key(t.path, t.property, t.axis) ^ salt, &t, v, target);
  }
}


/* The bars of a track covering `frame`, per object: for each object, at most the last two that start before it (a cross
 * dissolve); bars on different objects play side by side. */
void covering(const SeqTrack &t, float frame, std::vector<std::pair<const SeqInstance *, const SeqInstance *>> &out) {
  out.clear();
  for (const SeqInstance &i : t.items) {
    if (i.start > frame) break;
    if (i.kind != (int)SeqKind::Clip) continue;  // (round 364: a card animates nothing)
    if (frame >= i.start + i.duration(clip_asset(i.clip).get())) continue;
    auto it = std::find_if(out.begin(), out.end(), [&](const auto &p) { return p.second->target == i.target; });
    if (it == out.end()) out.push_back({nullptr, &i});
    else it->first = it->second, it->second = &i;
  }
}

}  // namespace

static void sample_pair(const SeqInstance *a, const SeqInstance *b, float frame, AnimValues &out, const Scene *scene, AnimValues &va, AnimValues &vb);

/* The topmost track's bar of `kinds` covering `frame`. */
static const SeqInstance *top_bar_at(const Sequence &s, float frame, std::initializer_list<SeqKind> kinds) {
  for (auto t = s.tracks.rbegin(); t != s.tracks.rend(); ++t)
    for (const SeqInstance &i : t->items) {
      const bool kind = std::find(kinds.begin(), kinds.end(), (SeqKind)i.kind) != kinds.end();
      if (kind && frame >= i.start && frame < i.start + i.duration(nullptr)) return &i;
    }
  return nullptr;
}

const SeqInstance *sequence_card_at(const Sequence &s, float frame) { return top_bar_at(s, frame, {SeqKind::Image, SeqKind::Paper, SeqKind::Video}); }

/* ---------------------------------------------------------------- a card's keys (round 391) */

namespace {
const char *const kChannelNames[kSeqChannels] = {"opacity", "x", "y", "scale", "rotation"};
const float kChannelDefault[kSeqChannels] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f};

/* One channel's value at `frame`: its keys' line through it, the default with none. */
float channel_at(const std::vector<SeqKey> &keys, int c, float frame) {
  const SeqKey *before = nullptr, *after = nullptr;
  for (const SeqKey &k : keys) {
    if (k.channel != c) continue;
    if (k.frame <= frame) before = &k;
    if (k.frame > frame && !after) after = &k;
  }
  if (!before && !after) return kChannelDefault[c];
  if (!before) return after->value;
  if (!after) return before->value;
  const float t = (frame - before->frame) / std::max(1e-6f, after->frame - before->frame);
  return before->value + (after->value - before->value) * t;
}
}  // namespace

bool seq_is_video_file(const std::string &path) {
  static const char *const kVideoExts[] = {".mp4", ".mov", ".mkv", ".webm", ".avi", ".m4v"};
  const std::string ext = to_lower(fs::extension(path));
  return std::find(std::begin(kVideoExts), std::end(kVideoExts), ext) != std::end(kVideoExts);
}

int seq_channel_index(const std::string &name) {
  const std::string n = to_lower(name);
  for (int c = 0; c < kSeqChannels; c++)
    if (n == kChannelNames[c]) return c;
  return -1;
}

const char *seq_channel_name(int channel) { return channel >= 0 && channel < kSeqChannels ? kChannelNames[channel] : "?"; }

float seq_channel_clamp(int channel, float v) {
  if (channel == kSeqOpacity) return std::clamp(v, 0.0f, 1.0f);
  if (channel == kSeqScale) return std::clamp(v, 0.01f, 100.0f);
  if (channel == kSeqRotation) return std::clamp(v, -36000.0f, 36000.0f);
  return std::clamp(v, -10.0f, 10.0f);
}

SeqCardLook seq_card_look(const SeqInstance &i, float frame) {
  SeqCardLook l;
  if (i.keys.empty()) return l;
  l.opacity = channel_at(i.keys, kSeqOpacity, frame), l.x = channel_at(i.keys, kSeqX, frame), l.y = channel_at(i.keys, kSeqY, frame);
  l.scale = channel_at(i.keys, kSeqScale, frame), l.rotation = channel_at(i.keys, kSeqRotation, frame);
  return l;
}

void seq_split_bar(SeqInstance &i, float frame, float scale, const std::string &right_name, SeqInstance &right) {
  if (i.kind != (int)SeqKind::Clip && i.trim_out <= i.trim_in) i.trim_out = i.clip_out(nullptr);  // (review 391: a card's own length first - it had grown)
  const float d = frame - i.start;
  right = i;
  right.name = right_name, right.start = frame, right.trim_in = i.trim_in + d * scale, right.keys.clear();
  i.trim_out = i.trim_in + d * scale;
  std::vector<SeqKey> left;
  for (int c = 0; c < kSeqChannels; c++) {
    const bool keyed = std::any_of(i.keys.begin(), i.keys.end(), [&](const SeqKey &k) { return k.channel == c; });
    if (!keyed) continue;
    const float at_cut = channel_at(i.keys, c, d);
    for (const SeqKey &k : i.keys) {
      if (k.channel == c && k.frame < d) left.push_back(k);
      if (k.channel == c && k.frame > d) right.keys.push_back({c, k.frame - d, k.value});
    }
    left.push_back({c, d, at_cut});
    right.keys.insert(right.keys.begin(), SeqKey{c, 0.0f, at_cut});
  }
  i.keys = std::move(left);
  auto order = [](const SeqKey &a, const SeqKey &b) { return a.channel != b.channel ? a.channel < b.channel : a.frame < b.frame; };
  std::sort(i.keys.begin(), i.keys.end(), order);
  std::sort(right.keys.begin(), right.keys.end(), order);
}

std::string sequence_camera_at(const Sequence &s, float frame) {
  const SeqInstance *i = top_bar_at(s, frame, {SeqKind::Camera});
  return i ? i->media : std::string();
}

static float layer_gain(const MotionLayer &l, const SeqInstance &bar, float frame) {
  const float at = frame-bar.start;
  const float remaining = bar.duration(clip_asset(bar.clip).get())-at;
  return l.weight*std::clamp(std::min(l.fade_in>0 ? at/l.fade_in : 1.f,
                                      l.fade_out>0 ? remaining/l.fade_out : 1.f),0.f,1.f);
}

// rest_map builds a detached skeleton. Share it across layers only for this sample,
// so a new frame always sees edits to bones and manual part assignments.
using LayerRigs = std::unordered_map<const GameObject *, humanoid::Map>;

// Mix complete local rotations only. No overlay can introduce new channels, root travel
// or a sticky arm pose beyond a bar. In particular, no value depends on last frame's solve.
static void overlay(const MotionLayer &layer, float weight, const AnimValues &pose, AnimValues &base,
                    const Scene &scene, LayerRigs &rigs) {
  if (!(weight>0) || pose.values.empty()) return;
  auto *root = pose.values.front().target;
  if (!root) return;
  auto *arm = body::find_armature(*root);
  if (!arm) return;
  auto entry = rigs.try_emplace(arm);
  if (entry.second) entry.first->second = humanoid::rest_map(scene,*const_cast<GameObject *>(arm));
  const auto &rig = entry.first->second;
  if (!rig.valid()) return;
  const uint64_t salt = root->id * 0x9E3779B97F4A7C15ull;
  for (int part=humanoid::Spine;part<humanoid::kParts;++part) {
    auto *bone = rig.part[part];
    const bool upper = part<humanoid::LUpperLeg;
    if (!bone || bone==root || bone==rig.part[humanoid::Hips] ||
        !(layer.mask==1 ? upper : layer.mask==2 ? !upper : (layer.custom & (1u<<part))!=0)) continue;
    const auto *joint = bone->get<Bone>();
    if (!joint) continue;
    const auto path = anim_path(*root,*bone);
    if (path.empty() || anim_target(*root,path)!=bone) continue;
    Vec3 current, next;
    uint64_t keys[3];
    bool complete = true;
    for (int i=0;i<3;++i) {
      keys[i] = anim_value_key(path,"Rotation",i)^salt;
      const float *a = base.get(keys[i]), *b = pose.get(keys[i]);
      if (!a || !b) { complete=false; break; }
      current[i]=*a;
      next[i]=*b;
    }
    if (!complete) continue;
    const auto original = Quat::euler(current);
    Quat goal = Quat::euler(next);
    if (layer.additive) goal = normalize(original*joint->rest_rotation.conjugate()*goal);
    const auto mixed = slerp(original,goal,weight).to_euler();
    for (auto &value : base.values) {
      if (value.target!=root || value.track->property!="Rotation" || value.track->path!=path) continue;
      const int axis = value.track->axis;
      if (axis>=0 && axis<3 && keys[axis]==value.key)
        value.value=blend_anim_value("Rotation",current[axis],mixed[axis],1);
    }
  }
}

void sample_sequence(const Sequence &s, float frame, AnimValues &out, const Scene *scene) {
  static thread_local AnimValues va, vb, pose, combined;
  static thread_local std::vector<std::pair<const SeqInstance *, const SeqInstance *>> pairs;
  bool layered = false, solo = false;
  for (const auto &t : s.tracks) if (t.layer.mask) {
    layered = true;
    solo |= t.layer.solo && !t.layer.mute;
  }
  auto &base = layered ? combined : out;
  if (layered) base.clear();
  for (const SeqTrack &t : s.tracks) {
    if (t.layer.mask) continue;
    covering(t, frame, pairs);
    for (const auto &[a, b] : pairs) sample_pair(a, b, frame, base, scene, va, vb);
  }
  if (!layered) return;
  LayerRigs rigs;
  if (scene) for (const SeqTrack &t : s.tracks) {
    const auto &l = t.layer;
    if (!l.mask || l.mute || (solo && !l.solo) || !(l.weight>0)) continue;
    covering(t,frame,pairs);
    for (const auto &[a,b] : pairs) {
      pose.clear();
      sample_pair(a,b,frame,pose,scene,va,vb);
      const float gain = std::max(layer_gain(l,*b,frame),a ? layer_gain(l,*a,frame) : 0.f);
      overlay(l,gain,pose,base,*scene,rigs);
    }
  }
  for (const auto &v : base.values) out.set_key(v.key,v.track,v.value,v.target);
}

bool bake_motion_layers(const Sequence &s, const Scene &scene, const GameObject &target, AnimationClip &out, std::string &error) {
  error = "Choose a named character with a continuous base clip starting at frame zero.";
  if (target.name.empty() || scene.find_by_name(target.name)!=&target || !body::find_armature(target)) return false;
  float end = 0;
  for (const auto &t : s.tracks) if (!t.layer.mask)
    for (const auto &i : t.items) if (i.kind==(int)SeqKind::Clip && i.target==target.name)
      end = std::max(end,i.start+i.duration(clip_asset(i.clip).get()));
  if (!(end>0)) return false;
  if (end>1800) { error="Bake at most 1800 frames at once."; return false; }
  AnimationClip clip;
  clip.name="Layer Bake";
  clip.length=end;
  clip.frame_rate=s.frame_rate;
  clip.loop=false;
  AnimValues samples;
  for (int f=0;f<int(std::ceil(end));++f) {
    samples.clear();
    sample_sequence(s,float(f),samples,&scene);
    size_t count = 0;
    for (const auto &v : samples.values) {
      if (v.target!=&target) continue;
      const auto &t = *v.track;
      if (t.property!="Position" && t.property!="Rotation" && t.property!="Scale") {
        error="Bake supports Euler transform channels only.";
        return false;
      }
      if (t.axis<0 || t.axis>2 || !anim_target(*v.target,t.path) || !std::isfinite(v.value)) return false;
      auto &dst = clip.track(t.path,t.property,t.axis);
      if (dst.keys.size()!=size_t(f) || ++count>512) return false;
      float value=v.value;
      if (t.property=="Rotation" && !dst.keys.empty())
        value=blend_anim_value(t.property,dst.keys.back().value,value,1);
      dst.set_key(float(f),value,AnimLinear);
    }
    if (!count || count!=clip.tracks.size()) return false;
  }
  out=std::move(clip);
  error.clear();
  return true;
}

/* One object's bar at `frame` on a track, or two crossfading. */
static void sample_pair(const SeqInstance *a, const SeqInstance *b, float frame, AnimValues &out, const Scene *scene, AnimValues &va, AnimValues &vb) {
  // Only a dissolve needs temporary tables. Direct sampling uses the same
  // set_key replacement order when a later track overrides a channel.
  if (!a) return sample_instance(*b,frame,out,scene);
  vb.clear();
  sample_instance(*b, frame, vb, scene);
  va.clear();
  sample_instance(*a, frame, va, scene);
  /* The overlap: from b's start to a's end, b's weight rising from 0 to 1. A number only one of them has is its. */
  const float a_end = a->start + a->duration(clip_asset(a->clip).get()), b_end = b->start + b->duration(clip_asset(b->clip).get());
  const float w = std::max(0.0f, std::min(1.0f, (frame - b->start) / std::max(1e-3f, std::min(a_end, b_end) - b->start)));
  for (const AnimValue &v : va.values) {
    const float *other = vb.get(v.key);
    out.set_key(v.key, v.track, other ? blend_anim_value(v.track->property, v.value, *other, w) : v.value, v.target);
  }
  for (const AnimValue &v : vb.values)
    if (!va.get(v.key)) out.set_key(v.key, v.track, v.value, v.target);
}

namespace {
struct PathFrom {  // a track's path string and the object it starts from
  const std::string *path;
  GameObject *from;
  bool operator==(const PathFrom &o) const { return path == o.path && from == o.from; }
};
struct PathFromHash {
  size_t operator()(const PathFrom &k) const { return std::hash<const void *>()(k.path) * 31u ^ std::hash<const void *>()(k.from); }
};
}  // namespace

void apply_anim_values(const AnimValues &vals, GameObject *root) {
  /* Each object found once: by the track's path string and where it starts (tracks of one object share none, so a few
   * lookups more at worst). */
  std::unordered_map<PathFrom, GameObject *, PathFromHash> found;
  std::unordered_map<GameObject *, Transform> poses;
  for (const AnimValue &v : vals.values) {
    const AnimTrack &t = *v.track;
    GameObject *from = v.target ? v.target : root;
    if (!from) continue;
    const PathFrom key{&t.path, from};
    auto it = found.find(key);
    if (it == found.end()) it = found.emplace(key, anim_target(*from, t.path)).first;
    GameObject *g = it->second;
    if (!g || !std::isfinite(v.value)) continue;
    if (!is_transform_property(t.property)) {
      write_anim_value(*g, t.property, t.axis, v.value);
      continue;
    }
    auto p = poses.find(g);
    if (p == poses.end()) p = poses.emplace(g, g->local()).first;
    const int a = std::max(0, std::min(2, t.axis));
    if (t.property == "Position") p->second.position[a] = v.value;
    else if (t.property == "Scale") p->second.scale[a] = v.value;
    else p->second.euler_hint[a] = v.value;
  }
  for (auto &[g, pose] : poses) {
    pose.rotation = Quat::euler(pose.euler_hint);
    g->set_local(pose);
  }
}

void read_anim_values(const AnimValues &names, GameObject *root, AnimValues &out) {
  out.clear();
  for (const AnimValue &v : names.values) {
    GameObject *from = v.target ? v.target : root;
    GameObject *g = from ? anim_target(*from, v.track->path) : nullptr;
    float now = 0.0f;
    if (g && read_anim_value(*g, v.track->property, v.track->axis, now)) out.set_key(v.key, v.track, now, v.target);
  }
}

bool scene_sequence_drives(const Scene &scene, const GameObject &g) {
  const SequencePtr s = scene.sequence.empty() ? nullptr : sequence_asset(scene.sequence);
  if (!s) return false;
  for (const SeqTrack &t : s->tracks)
    for (const SeqInstance &i : t.items)
      if (!t.layer.mask && i.target == g.name) return true;
  return false;
}

int trigger_key_code(const std::string &name_in) {
  std::string n = name_in;
  for (char &c : n) c = (char)std::toupper((unsigned char)c);
  if (n.size() == 1 && ((n[0] >= 'A' && n[0] <= 'Z') || (n[0] >= '0' && n[0] <= '9'))) return n[0];
  if (n == "SPACE") return platform::KEY_SPACE;
  if (n.size() >= 2 && n.size() <= 3 && n[0] == 'F' && std::all_of(n.begin() + 1, n.end(), [](char c) { return c >= '0' && c <= '9'; })) {
    const int f = std::atoi(n.c_str() + 1);
    if (f >= 1 && f <= 12) return platform::KEY_F1 + f - 1;
  }
  return 0;
}

/* ---------------------------------------------------------------- the component */

void Sequencer::reflect(Reflector &r) {
  r.asset("Sequence", sequence, ".seq", "Sequence");
  r.help("The .seq sequence it plays (Assets/Animations). Lay clips out in the Sequencer window (Window > Sequencer).");
  r.field("Play Automatically", play_automatically);
  r.help("Starts the timeline when Play starts.");
  r.field("Speed", speed, 0.01f, 0.0f, 10.0f);
  static const char *kWrap[] = {"Loop", "Once"};
  r.enumeration("Wrap", wrap, kWrap, 2);
  r.help("At the timeline's end: start again, or hold the last frame. A trigger's key jumps to its clip either way.");
  static const char *kHold[] = {"1s", "2s", "3s", "4s"};
  int h = std::max(0, std::min(3, hold - 1));
  r.enumeration("Hold", h, kHold, 4);
  r.help("Animation on 2s or 3s (task 0149): the timeline's clips change pose every 2 or 3 frames, as hand-drawn\n"
         "animation is shot. Renders hold the same frames.");
  hold = h + 1;
}

void Sequencer::start(PlayContext &ctx) {
  scene_ = ctx.scene;  // (a jump before the first update finds the bars' objects)
  time = 0.0f;
  playing = play_automatically;
  blend_left = blend_total = 0.0f;
  blend_from.clear();
  was_down.clear();
  base_camera = ctx.scene ? ctx.scene->active_camera : 0;  // (round 364: given back when a cut ends)
  cut_on = false;
}

float Sequencer::frame() const {
  const SequencePtr s = sequence_asset(sequence);
  if (!s) return 0.0f;
  const float end = s->end_frame();
  return wrap_frame(time * s->frame_rate, wrap == 1 ? std::max(0.0f, end - 1e-3f) : end, wrap == 1 ? 1 : 0);  // (Once: just inside the end, so the last bar still covers it)
}

bool Sequencer::jump(const std::string &instance, float blend) {
  const SequencePtr s = sequence_asset(sequence);
  const SeqInstance *i = s ? s->find(instance) : nullptr;
  if (!i) return false;
  /* From the pose of the moment: the current numbers of what the sequence animates there and at the target. */
  AnimValues names;
  sample_sequence(*s, frame(), names, scene_);
  sample_sequence(*s, i->start, names, scene_);
  read_anim_values(names, owner, blend_from);
  blend_total = blend_left = std::max(0.0f, blend);
  time = i->start / s->frame_rate;
  playing = true;
  return true;
}

void Sequencer::update(PlayContext &ctx) {
  scene_ = ctx.scene;
  const SequencePtr s = sequence_asset(sequence);
  if (!s) return;
  was_down.resize(s->triggers.size(), 0);
  for (size_t k = 0; k < s->triggers.size(); k++) {  // a trigger fires on its key's press
    const int code = trigger_key_code(s->triggers[k].key);
    const bool down = code && ctx.key_down && ctx.key_down(code);
    if (down && !was_down[k]) jump(s->triggers[k].instance, s->triggers[k].blend);
    was_down[k] = down;
  }
  if (!playing) return;
  time += ctx.dt * speed;
  scratch.clear();
  sample_sequence(*s, hold_frame(frame(), hold), scratch, scene_);
  if (blend_left > 0.0f && blend_total > 0.0f) {
    blend_left = std::max(0.0f, blend_left - ctx.dt);
    const float t = 1.0f - blend_left / blend_total;
    for (AnimValue &v : scratch.values)
      if (const float *from = blend_from.get(v.key)) v.value = blend_anim_value(v.track->property, *from, v.value, t);
  }
  apply_anim_values(scratch, owner);
  /* Round 364: a camera cut - the scene's camera the one the cut names (Unreal's Camera Cut track). */
  const std::string cut = sequence_camera_at(*s, hold_frame(frame(), hold));
  GameObject *cam = cut.empty() || !scene_ ? nullptr : scene_->find_by_name(cut);
  if (cam && cam->get<Camera>()) {
    scene_->active_camera = cam->id;
    cut_on = true;
    return;
  }
  if (cut_on && scene_) scene_->active_camera = base_camera;  // (out of the cut: the camera before it - review 364)
  cut_on = false;
}

}  // namespace bl
