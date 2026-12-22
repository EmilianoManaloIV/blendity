// SPDX-License-Identifier: GPL-2.0-or-later
#include "cache.h"

#include <algorithm>
#include <type_traits>
#include <unordered_set>

namespace bl::ac123 {
namespace {
// Exact process-local key. Never serialize struct padding, addresses or request identity.
struct Key {
  std::string bytes;

  template<typename T> void add(const T &value) {
    static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>);
    bytes.append(reinterpret_cast<const char *>(&value), sizeof(value));
  }
  void add(const std::string &s) {
    add(s.size());
    bytes += s;
  }
  void add(const Vec3 &v) { add(v.x); add(v.y); add(v.z); }
  void add(const Part &p) {
    add(p.id);
    add(p.shape);
    add(p.center);
    add(p.size);
    add(p.rotation.x);
    add(p.rotation.y);
    add(p.rotation.z);
    add(p.rotation.w);
    add(p.radius);
    add(p.height);
    add(p.manual);
    add(p.locked);
    add(p.trigger);
    add(p.material);
    add(p.layer.has_value());
    add(p.layer.value_or(0));
    add(p.mask.has_value());
    add(p.mask.value_or(0));
    add(p.hull.vertices);
    add(p.hull.triangles.size());
    for (const auto &triangle : p.hull.triangles)
      for (auto index : triangle) add(index);
  }
  template<typename T> void add(const std::vector<T> &values) {
    add(values.size());
    if constexpr (std::is_integral_v<T> || std::is_same_v<T, Vec3>) {
      static_assert(sizeof(Vec3) == 3 * sizeof(float) && std::is_trivially_copyable_v<Vec3>);
      if (!values.empty())
        bytes.append(reinterpret_cast<const char *>(values.data()), sizeof(T) * values.size());
    } else {
      for (const auto &value : values) add(value);
    }
  }
};

std::string fit_key(const FitInput &in, uint32_t revision, const std::string &extra) {
  Key key;
  key.add(revision);
  key.add(in.token.source);
  key.add(in.dependencies);
  key.add(in.options);
  key.add(in.capabilities);
  key.add(extra);
  key.add(in.seed);
  key.add(in.work_limit);
  key.add(in.byte_limit);
  key.add(in.allocation_floor);
  key.add(in.limit);
  key.add(in.padding);
  key.add(in.moving);
  for (float value : in.world.m) key.add(value);
  key.add(in.protected_volumes);
  key.add(in.selected_faces);
  key.add(in.excluded_faces);
  key.add(in.routes);
  key.add(in.positions);
  key.add(in.face_offsets);
  key.add(in.corner_verts);
  key.add(in.face_ids);
  return std::move(key.bytes);
}

bool edited(const std::vector<Part> &parts) {
  return std::any_of(parts.begin(), parts.end(), [](const Part &p) { return p.manual || p.locked; });
}
}  // namespace

bool FitCache::store(const FitInput &in, const FitResult &result, uint32_t revision,
                     const std::string &extra) {
  const auto &set = result.compound;
  if (!capacity_ || in.previous || edited(set.parts) || edited(result.protected_volumes) ||
      check_apply(in, result, in.token) != Status::Ready) return false;
  for (const auto &d : result.diagnostics)
    if (d.world_space || (d.owner && d.owner != set.owner)) return false;

  Entry next{fit_key(in, revision, extra), result, in.face_ids};
  if (next.faces.size() + 1 != in.face_offsets.size()) next.faces.clear();
  std::lock_guard<std::mutex> lock(mutex_);
  entries_.remove_if([&](const Entry &e) { return e.key == next.key; });
  entries_.push_front(std::move(next));
  if (entries_.size() > capacity_) entries_.pop_back();
  return true;
}

bool FitCache::lookup(const FitInput &in, FitResult &out, uint32_t revision,
                      const std::string &extra) {
  if (!capacity_ || in.previous || !in.token.owner || !in.token.source) return false;
  const auto key = fit_key(in, revision, extra);
  std::lock_guard<std::mutex> lock(mutex_);
  auto hit = std::find_if(entries_.begin(), entries_.end(),
                          [&](const Entry &e) { return e.key == key; });
  if (hit == entries_.end()) return false;
  entries_.splice(entries_.begin(), entries_, hit);
  out = hit->result;
  out.token = in.token;
  out.compound.owner = in.token.owner;
  for (auto &d : out.diagnostics)
    if (d.owner) d.owner = in.token.owner;
  return true;
}

void FitCache::invalidate(uint64_t source, const std::vector<uint64_t> &dirty_faces) {
  const std::unordered_set<uint64_t> dirty(dirty_faces.begin(), dirty_faces.end());
  std::lock_guard<std::mutex> lock(mutex_);
  entries_.remove_if([&](const Entry &e) {
    if (e.result.compound.source != source) return false;
    if (dirty.empty() || e.faces.empty()) return true;
    return std::any_of(e.faces.begin(), e.faces.end(), [&](uint64_t id) { return dirty.count(id); });
  });
}

void FitCache::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  entries_.clear();
}

std::size_t FitCache::size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return entries_.size();
}
}  // namespace bl::ac123
