// SPDX-License-Identifier: GPL-2.0-or-later
#include "save.h"
#include "../scene.h"
#include "api.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <utility>

namespace bl::ac123 {
namespace {
constexpr size_t kSettings = 256 * 1024, kReference = 4096, kFaces = 65536, kBoxes = 64;

bool valid_record(const Compound &set, const Exclusions &excluded) {
  if (set.options.size() > kSettings || set.dependencies.size() > kSettings || excluded.faces.size() > kFaces ||
      excluded.boxes.size() > kBoxes || !valid_compound(set))
    return false;
  std::set<uint64_t> ids_by_part;
  for (const auto &part : set.parts) {
    if (part.material.size() > kReference) return false;
    if (!excluded.provenance.empty()) ids_by_part.insert(part.id);
  }
  size_t remaining = kFaces;
  for (const auto &[id, ids] : excluded.provenance) {
    if (ids.size() > remaining || !ids_by_part.count(id))
      return false;
    remaining -= ids.size();
    auto sorted = ids;
    std::sort(sorted.begin(), sorted.end());
    if ((!sorted.empty() && !sorted.front()) || std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end()) return false;
  }
  auto faces = excluded.faces;
  std::sort(faces.begin(), faces.end());
  if (std::adjacent_find(faces.begin(), faces.end()) != faces.end()) return false;
  for (const auto &box : excluded.boxes) {
    Part probe;
    probe.id = 1;
    probe.center = box.center;
    probe.size = box.size;
    probe.rotation = box.rotation;
    if (!valid_part(probe)) return false;
  }
  return true;
}

// Fixed little-endian fields, with length-prefixed byte strings. Hex keeps arbitrary
// settings bytes out of scene quoting. The final FNV-1a checksum detects accidental damage.
uint32_t checksum(const std::string &bytes) {
  uint32_t hash = 2166136261u;
  for (unsigned char c : bytes) hash = (hash ^ c) * 16777619u;
  return hash;
}

struct Writer {
  std::string bytes;
  void u32(uint32_t v) {
    for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<char>((v >> (8 * i)) & 255));
  }
  void u64(uint64_t v) {
    u32(static_cast<uint32_t>(v));
    u32(static_cast<uint32_t>(v >> 32));
  }
  void number(float v) {
    uint32_t bits;
    static_assert(sizeof(bits) == sizeof(v));
    std::memcpy(&bits, &v, sizeof(bits));
    u32(bits);
  }
  void vec(Vec3 v) { number(v.x); number(v.y); number(v.z); }
  void quat(Quat q) { number(q.x); number(q.y); number(q.z); number(q.w); }
  void count(size_t n) { u32(static_cast<uint32_t>(n)); }
  void str(const std::string &s) { count(s.size()); bytes += s; }
};

struct Reader {
  const std::string &bytes;
  size_t at = 0;
  bool ok = true;

  uint32_t u32() {
    if (bytes.size() - at < 4) {
      ok = false;
      return 0;
    }
    uint32_t result = 0;
    for (int i = 0; i < 4; ++i) result |= uint32_t(static_cast<unsigned char>(bytes[at++])) << (8 * i);
    return result;
  }
  uint64_t u64() {
    uint64_t low = u32();
    return low | (uint64_t(u32()) << 32);
  }
  float number() {
    uint32_t bits = u32();
    float result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
  }
  Vec3 vec() { return {number(), number(), number()}; }
  Quat quat() { return {number(), number(), number(), number()}; }
  uint32_t bounded(size_t max_value) {
    uint32_t n = u32();
    if (n > max_value) ok = false;
    return ok ? n : 0;
  }
  // Counts in the record must fit the remaining payload before allocating.
  uint32_t count(size_t limit, size_t stride) {
    uint32_t n = bounded(limit);
    if (n > (bytes.size() - at) / stride) ok = false;
    return ok ? n : 0;
  }
  std::string str(size_t limit) {
    size_t n = bounded(limit);
    if (n > bytes.size() - at) {
      ok = false;
      return {};
    }
    at += n;
    return bytes.substr(at - n, n);
  }
};

int digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
}  // namespace

bool encode_compound(const Compound &set, std::string &data, const Exclusions &excluded) {
  if (!valid_record(set, excluded)) return false;
  Writer w;
  w.u32(set.version);
  w.u32(set.algorithm);
  w.u64(set.source);
  w.u64(set.high_water);
  w.u32(set.limit);
  w.number(set.padding);
  w.u32(set.sampled);
  w.u32(set.moving);
  w.str(set.dependencies);
  w.str(set.options);
  w.count(set.parts.size());
  for (const auto &p : set.parts) {
    w.u64(p.id);
    w.u32(static_cast<uint32_t>(p.shape));
    w.vec(p.center);
    w.vec(p.size);
    w.quat(p.rotation);
    w.number(p.radius);
    w.number(p.height);
    w.u32(p.manual);
    w.u32(p.locked);
    w.u32(p.trigger);
    w.str(p.material);
    w.u32(p.layer.has_value());
    if (p.layer) w.u32(*p.layer);
    w.u32(p.mask.has_value());
    if (p.mask) w.u32(*p.mask);
    w.count(p.hull.vertices.size());
    for (auto v : p.hull.vertices) w.vec(v);
    w.count(p.hull.triangles.size());
    for (const auto &t : p.hull.triangles)
      for (auto index : t) w.u32(index);
    if (w.bytes.size() > (CompoundColliderComponent::kMaxDataBytes - 4) / 2) return false;
  }
  w.count(excluded.faces.size());
  for (auto face : excluded.faces) w.u64(face);
  w.count(excluded.boxes.size());
  for (const auto &box : excluded.boxes) {
    w.vec(box.center);
    w.vec(box.size);
    w.quat(box.rotation);
  }
  w.count(excluded.provenance.size());
  for (const auto &[id, ids] : excluded.provenance) {
    w.u64(id);
    w.count(ids.size());
    for (auto face : ids) w.u64(face);
  }
  w.u32(checksum(w.bytes));
  if (w.bytes.size() > (CompoundColliderComponent::kMaxDataBytes - 4) / 2) return false;
  constexpr char hex[] = "0123456789abcdef";
  std::string result = "cc2 ";
  result.reserve(4 + 2 * w.bytes.size());
  for (unsigned char c : w.bytes) {
    result += hex[c >> 4];
    result += hex[c & 15];
  }
  data = std::move(result);
  return true;
}

bool decode_compound(const std::string &data, uint64_t owner, Compound &out, Exclusions *exclusions) {
  if (data.size() < 12 || data.size() > CompoundColliderComponent::kMaxDataBytes || data.size() % 2 || data.compare(0, 4, "cc2 ") != 0) return false;
  std::string bytes;
  bytes.reserve((data.size() - 4) / 2);
  for (size_t i = 4; i < data.size(); i += 2) {
    int hi = digit(data[i]), lo = digit(data[i + 1]);
    if (hi < 0 || lo < 0) return false;
    bytes.push_back(static_cast<char>(hi * 16 + lo));
  }
  size_t end = bytes.size() - 4;
  uint32_t stored = Reader{bytes, end}.u32();
  bytes.resize(end);
  if (checksum(bytes) != stored) return false;

  Reader r{bytes};
  Compound set;
  set.owner = owner;
  set.version = r.u32();
  set.algorithm = r.u32();
  set.source = r.u64();
  set.high_water = r.u64();
  set.limit = static_cast<int>(r.bounded(kMaxParts));
  set.padding = r.number();
  set.sampled = r.bounded(1) != 0;
  set.moving = r.bounded(1) != 0;
  set.dependencies = r.str(kSettings);
  set.options = r.str(kSettings);
  // A cc2 part has 23 mandatory 32-bit words even without overrides or hull data.
  set.parts.resize(r.count(set.limit, 92));
  for (auto &p : set.parts) {
    p.id = r.u64();
    p.shape = static_cast<Shape>(r.bounded(3));
    p.center = r.vec();
    p.size = r.vec();
    p.rotation = r.quat();
    p.radius = r.number();
    p.height = r.number();
    p.manual = r.bounded(1) != 0;
    p.locked = r.bounded(1) != 0;
    p.trigger = r.bounded(1) != 0;
    p.material = r.str(kReference);
    if (r.bounded(1)) p.layer = static_cast<int>(r.bounded(31));
    if (r.bounded(1)) p.mask = r.u32();
    p.hull.vertices.resize(r.count(kMaxHullVertices, 12));
    for (auto &v : p.hull.vertices) v = r.vec();
    p.hull.triangles.resize(r.count(kMaxHullTriangles, 12));
    for (auto &t : p.hull.triangles)
      for (auto &index : t) index = r.u32();
    if (!r.ok) return false;
  }
  Exclusions excluded;
  excluded.faces.resize(r.count(kFaces, 8));
  for (auto &face : excluded.faces) face = r.u64();
  excluded.boxes.resize(r.count(kBoxes, 40));
  for (auto &box : excluded.boxes) {
    box.center = r.vec();
    box.size = r.vec();
    box.rotation = r.quat();
  }
  size_t remaining = kFaces;
  for (auto count = r.count(set.parts.size(), 12); count; --count) {
    auto id = r.u64();
    size_t n = r.count(remaining, 8);
    if (!r.ok || excluded.provenance.count(id)) return false;
    remaining -= n;
    auto &ids = excluded.provenance[id];
    ids.resize(n);
    for (auto &face : ids) face = r.u64();
  }
  if (!r.ok || r.at != end || !valid_record(set, excluded)) return false;
  out = std::move(set);
  if (exclusions) *exclusions = std::move(excluded);
  return true;
}

bool installed_compound(const GameObject &owner, Compound &out, bool *inactive) {
  if (inactive) *inactive = false;
  const CompoundColliderComponent *component = nullptr;
  for (const auto &entry : owner.components) {
    if (auto *candidate = dynamic_cast<const CompoundColliderComponent *>(entry.get())) {
      if (component) return false;
      component = candidate;
    }
  }
  Compound set;
  if (!component || !component->enabled || owner.get<ColliderComponent>() || !decode_compound(component->data, owner.id, set))
    return false;
  auto *mesh = owner.evaluated_mesh();
  if (!mesh || owner.evaluation_pending(0)) return false;
  FitInput input;
  input.positions = mesh->positions;
  input.face_offsets = mesh->face_offsets;
  input.corner_verts = mesh->corner_verts;
  if (geometry_source(input) != set.source) return false;
  if (!component->solids_enabled || !component->triggers_enabled) {
    set.parts.erase(std::remove_if(set.parts.begin(), set.parts.end(), [&](const Part &part) {
      return !(part.trigger ? component->triggers_enabled : component->solids_enabled);
    }), set.parts.end());
    if (set.parts.empty()) {
      if (inactive) *inactive = true;
      return false;
    }
  }
  out = std::move(set);
  return true;
}
}  // namespace bl::ac123
