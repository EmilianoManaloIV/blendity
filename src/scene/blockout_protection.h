// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "blockout_object.h"
#include "../core/hash.h"
#include <algorithm>
#include <set>
#include <cstring>
#include <sstream>

namespace bl::seam {

enum Mode { Smart, Automatic, Manual };
struct Review {
  MeshPtr generated, proposal, original;
  uint64_t fingerprint = 0, owner_hash = 0;
  std::string reason;
  bool approved = false;
};

// The generator's baseline is distinct from the editable copy. Never serialize
// approval of a proposal, or carry it across an undo, duplicate or scene load.
struct Protection : ComponentBase<Protection> {
  static constexpr const char *kName = "BlockoutSeams";
  int mode = Smart;
  std::string locks, approved_pieces;
  MeshPtr baseline;
  KeptCache<Review> review;
  KeptCache<std::string> status;
  void reflect(Reflector &r) override {
    r.field("Sync", mode, Smart, Manual);
    r.text("Protected", locks);
    r.mesh("Generated", baseline);
    r.text("Approved pieces", approved_pieces);
  }
};

inline Protection &settings(GameObject &g) {
  if (auto *p = g.get<Protection>()) return *p;
  return *g.add<Protection>();
}

inline uint64_t mix(uint64_t key, uint64_t value) {
  return (key ^ value) * 1099511628211ULL;
}
inline uint64_t position(Vec3 v) {
  auto h = [](float x) {
    uint32_t bits = 0;
    if (x != 0) std::memcpy(&bits, &x, sizeof(bits));
    return bits;
  };
  const uint32_t xyz[] = {h(v.x), h(v.y), h(v.z)};
  return xxh64(xyz, sizeof(xyz));
}
inline uint64_t edge(uint64_t a, uint64_t b) {
  const uint64_t ends[] = {std::min(a, b), std::max(a, b)};
  return xxh64(ends, sizeof(ends));
}

inline bool readable(const Mesh &m) {
  if (m.face_offsets.empty() || m.face_offsets.front() != 0 ||
      m.face_offsets.back() != m.corner_verts.size()) return false;
  for (size_t i = 1; i < m.face_offsets.size(); ++i)
    if (m.face_offsets[i] < m.face_offsets[i - 1] + 3) return false;
  for (auto v : m.corner_verts) if (v >= m.positions.size()) return false;
  return true;
}

// A cyclic shift or a renumbered vertex must not unlock an artist's selection.
inline uint64_t point(const Mesh &m, size_t c, bool attributes) {
  uint64_t key = position(m.positions[m.corner_verts[c]]);
  if (attributes && c < m.uvs.size()) key = mix(key, position(Vec3(m.uvs[c].x, m.uvs[c].y, 0)));
  return key;
}
inline uint64_t face(const Mesh &m, size_t f, bool attributes = true) {
  const size_t start = m.face_offsets[f], end = m.face_offsets[f+1];
  uint64_t key = mix(2, attributes && f < m.face_material.size() ? m.face_material[f] : 0);
  for (size_t c = start; c < end; ++c)
    key += edge(point(m, c, attributes), point(m, c+1 == end ? start : c+1, attributes));
  return key;
}

inline uint64_t fingerprint(const Mesh &m) {
  uint64_t key = blockout_mesh_hash(m);
  for (const auto &layer : m.color_attributes) {
    key = mix(key, static_cast<uint64_t>(layer.domain));
    key = mix(key, fnv1a(layer.name.data(),layer.name.size()));
    key = mix(key, fnv1a(layer.rgba.data(),layer.rgba.size() * sizeof(Vec4)));
  }
  return key;
}

inline std::set<uint64_t> decode(const std::string &s) {
  std::set<uint64_t> out;
  std::istringstream in(s);
  for (uint64_t k; in >> k;) out.insert(k);
  return out;
}
inline bool preserves(const Mesh &m, const std::string &locks) {
  if (locks.empty()) return true;
  if (!readable(m)) return false;
  auto keys = decode(locks);
  if (keys.empty()) return false;
  for (size_t f = 0; f < m.face_count() && !keys.empty(); ++f) {
    keys.erase(face(m, f));
    const size_t start = m.face_offsets[f], end = m.face_offsets[f+1];
    for (size_t c = start; c < end; ++c)
      keys.erase(edge(point(m, c, true), point(m, c+1 == end ? start : c+1, true)));
  }
  return keys.empty();
}

bool stage_partition(GameObject &group, GameObject &peer, MeshPtr &candidate,
                     const blockout::Faces &faces, bool initial, std::string &error);
bool cancel_partition(GameObject &owner);
void accept_partition(GameObject &peer, const MeshPtr &candidate);

}  // namespace bl::seam
