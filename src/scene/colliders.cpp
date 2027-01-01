// SPDX-License-Identifier: GPL-2.0-or-later
// Colliders for worlds (round 362, task 0339): see colliders.h.
#include "colliders.h"
#include "ac123/fit.h"
#include "blockout_object.h"

#include "mesh.h"
#include "scene.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <tuple>
#include <cmath>
#include <map>
#include <set>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <locale>

namespace bl {

namespace {
bool has_floor_face(const Mesh &m) {
  if (m.face_offsets.empty() || m.face_offsets.front() || m.face_offsets.back() != m.corner_verts.size())
    return false;
  for (auto vertex : m.corner_verts)
    if (vertex >= m.positions.size()) return false;
  bool area = false;
  for (size_t f = 0; f < m.face_count(); ++f) {
    if (m.face_offsets[f + 1] > m.corner_verts.size() || m.face_offsets[f + 1] < m.face_offsets[f] ||
        m.face_size(f) < 3) return false;
    if (!area) area = std::fabs(m.face_normal(f).y) > 0;
  }
  return area;
}
}  // namespace

void fit_collider(ColliderComponent &c, const Mesh &m) {
  if (m.positions.empty()) return;
  AABB b;
  b.min = b.max = m.positions.front();
  for (Vec3 p : m.positions) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return;
    b.add(p);
  }
  if (!b.valid()) return;
  Vec3 size = b.max - b.min;
  if (!std::isfinite(std::max({size.x, size.y, size.z}))) return;
  Vec3 center = b.min + size * 0.5f;
  if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z)) return;
  if (c.shape == (int)ColliderShape::Box && size.y == 0 && size.x > 0 && size.z > 0) {
    if (!has_floor_face(m)) return;
    // Keep the walking surface flush with the plane, including when it is above the origin.
    center.y = b.max.y - 0.05f;
    if (center.y >= b.max.y) return;
    size.y = 2 * (b.max.y - center.y);
  }
  c.center = center;
  c.size = size;
  c.radius = std::max({size.x, size.y, size.z}) * 0.5f;
  if (c.shape == (int)ColliderShape::Capsule) c.radius = std::max(size.x, size.z) * 0.5f;
  c.height = size.y;
}

std::shared_ptr<Mesh> collider_mesh(const ColliderComponent &c, const Mesh &m) {
  std::shared_ptr<Mesh> out;
  switch ((ColliderShape)c.shape) {
    case ColliderShape::Mesh: {
      auto copy = std::make_shared<Mesh>(m);
      copy->shape_keys.clear();  // (review 362: a collider with morph targets came into Unity as a skinned mesh)
      return copy;
    }
    case ColliderShape::Sphere: {
      out = std::make_shared<Mesh>(*primitives::uv_sphere(std::max(1e-4f, c.radius), 16, 8));
      break;
    }
    case ColliderShape::Capsule: {
      /* A sphere split at its equator, each half moved out to the cylinder's ends. */
      const float r = std::max(1e-4f, c.radius), half = std::max(0.0f, c.height * 0.5f - r);
      out = std::make_shared<Mesh>(*primitives::uv_sphere(r, 16, 8));
      for (Vec3 &p : out->positions) p.y += p.y > 1e-6f ? half : p.y < -1e-6f ? -half : 0.0f;
      break;
    }
    default: {  // Box, and Convex's bounds (scanned for Convex only - review 362)
      const bool convex = (ColliderShape)c.shape == ColliderShape::Convex;
      const AABB b = convex ? m.bounds() : AABB();
      const Vec3 size = !convex ? c.size : (b.valid() ? b.max - b.min : Vec3(1.0f));
      out = std::make_shared<Mesh>(*primitives::cube(1.0f));
      for (Vec3 &p : out->positions) p = p * size;
      if ((ColliderShape)c.shape == ColliderShape::Convex && b.valid())
        for (Vec3 &p : out->positions) p += (b.min + b.max) * 0.5f - c.center;
      break;
    }
  }
  for (Vec3 &p : out->positions) p += c.center;
  out->touch();
  return out;
}

std::string collider_export_name(int engine, int shape, const std::string &object) {
  if (engine == 1) return object + (shape == (int)ColliderShape::Mesh ? "_MeshCollider" : "_Collider");  // (the bridge's postprocessor: convex, or the triangles)
  if (engine == 2) return shape == (int)ColliderShape::Mesh ? "" : "UCX_" + object + "_00";
  if (engine == 3) return object + (shape == (int)ColliderShape::Mesh ? "-colonly" : "-convcolonly");  // (review 362: a convex shape, not a trimesh)
  return "";
}

// ADR 0196. Fit disconnected closed shells separately. Exact axis cuts retain narrow
// architectural openings. Other shapes get a bounded, explicitly sampled approximation.
namespace {
bool bounded(Vec3 v) { return std::fabs(v.x) <= 1e6f && std::fabs(v.y) <= 1e6f && std::fabs(v.z) <= 1e6f; }
bool valid_part(const ColliderPart &p) {
  const Quat q = p.rotation;
  const float norm = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
  if (!p.id || !bounded(p.center) || !bounded(p.size) || !(std::fabs(norm - 1) < 1e-4f) ||
      !(p.radius >= 0 && p.radius <= 1e6f && p.height >= 0 && p.height <= 1e6f))
    return false;
  if (p.shape == 0) return std::min({p.size.x, p.size.y, p.size.z}) >= 0.002f;
  return p.radius >= 0.001f && (p.shape == 1 || (p.shape == 2 && p.height > 2 * p.radius));
}
void mix_word(uint64_t &key, uint32_t n) { key = (key ^ n) * 1099511628211ull; }
void mix_point(uint64_t &key, Vec3 v) {
  for (float n : {v.x, v.y, v.z}) {
    uint32_t bits = 0;
    if (n != 0) std::memcpy(&bits, &n, sizeof(bits));
    mix_word(key, bits);
  }
}
uint64_t fingerprint(const Mesh &m) {
  if (m.positions.empty() || m.positions.size() > 65536 || m.face_offsets.size() < 5 || m.face_offsets.size() > 65537 ||
      m.corner_verts.size() > 262144 || m.face_offsets.front() || m.face_offsets.back() != m.corner_verts.size())
    return 0;
  uint64_t key = 14695981039346656037ull;
  mix_word(key, (uint32_t)m.positions.size());
  for (auto v : m.positions) {
    if (!bounded(v)) return 0;
    mix_point(key, v);
  }
  for (size_t f = 0; f < m.face_count(); f++) {
    const auto a = m.face_offsets[f], b = m.face_offsets[f + 1];
    if (b < a + 3 || b - a > 256 || b > m.corner_verts.size()) return 0;
    mix_word(key, b - a);
  }
  for (auto i : m.corner_verts) {
    if (i >= m.positions.size()) return 0;
    mix_word(key, i);
  }
  return key;
}
// The exact and fallback Blockout evaluators can emit identical oriented
// polygons in different orders. Do not weld coincident vertices or accept
// a winding change. Keep the strict legacy binding for ambiguous meshes.
uint64_t fit_source(const GameObject &g, const Mesh &m) {
  const auto raw = fingerprint(m);
  if (!raw || (!g.get<Blockout>() && !g.get<BlockoutBaked>())) return raw;
  std::vector<uint32_t> vertices(m.positions.size()), rank(m.positions.size());
  std::iota(vertices.begin(), vertices.end(), 0u);
  auto point = [&](uint32_t i) {
    const auto &p = m.positions[i];
    return std::make_tuple(p.x, p.y, p.z);
  };
  std::sort(vertices.begin(), vertices.end(), [&](uint32_t a, uint32_t b) { return point(a) < point(b); });
  uint64_t key = 14695981039346656037ull;
  mix_word(key, 0x424f5831u);
  mix_word(key, uint32_t(vertices.size()));
  for (uint32_t i = 0; i < vertices.size(); ++i) {
    if (i && point(vertices[i]) == point(vertices[i - 1])) return raw;
    rank[vertices[i]] = i;
    mix_point(key, m.positions[vertices[i]]);
  }
  std::vector<std::vector<uint32_t>> faces(m.face_count());
  for (size_t f = 0; f < faces.size(); ++f) {
    auto &face = faces[f];
    face.reserve(m.face_offsets[f + 1] - m.face_offsets[f]);
    for (auto j = m.face_offsets[f]; j < m.face_offsets[f + 1]; ++j)
      face.push_back(rank[m.corner_verts[j]]);
    std::rotate(face.begin(), std::min_element(face.begin(), face.end()), face.end());
  }
  std::sort(faces.begin(), faces.end());
  for (const auto &face : faces) {
    mix_word(key, uint32_t(face.size()));
    for (auto vertex : face) mix_word(key, vertex);
  }
  return key;
}
bool source_matches(const GameObject &g, const Mesh &m, uint64_t source) {
  return fingerprint(m) == source || ((g.get<Blockout>() || g.get<BlockoutBaked>()) && fit_source(g, m) == source);
}

std::string encode_fit(const ColliderFit &fit) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(9) << "cc1 " << fit.source << ' ' << fit.limit << ' ' << fit.padding << ' ' << fit.sampled << ' ' << fit.parts.size();
  for (const auto &p : fit.parts) {
    out << ' ' << p.id << ' ' << p.manual << ' ' << p.shape;
    for (auto a : {p.center, p.size}) out << ' ' << a.x << ' ' << a.y << ' ' << a.z;
    out << ' ' << p.rotation.x << ' ' << p.rotation.y << ' ' << p.rotation.z << ' ' << p.rotation.w << ' ' << p.radius << ' ' << p.height;
  }
  return out.str();
}
bool decode_fit(const std::string &data, ColliderFit &fit) {
  if (data.size() > CompoundColliderComponent::kMaxDataBytes) return false;
  std::istringstream in(data);
  in.imbue(std::locale::classic());
  std::string tag;
  int count = 0;
  if (!(in >> tag >> fit.source >> fit.limit >> fit.padding >> fit.sampled >> count) || tag != "cc1" || !fit.source || count < 1 ||
      size_t(count) > data.size() / 29 || count > fit.limit || !(fit.padding >= 0 && fit.padding <= 1))
    return false;
  std::set<uint64_t> ids;
  fit.parts.resize((size_t)count);
  for (auto &p : fit.parts) {
    in >> p.id >> p.manual >> p.shape;
    for (auto a : {&p.center, &p.size}) in >> a->x >> a->y >> a->z;
    in >> p.rotation.x >> p.rotation.y >> p.rotation.z >> p.rotation.w >> p.radius >> p.height;
    if (!in || !valid_part(p) || !ids.insert(p.id).second) return false;
  }
  in >> std::ws;
  return in.eof();
}

struct CutTriangle {
  Vec3 a, b, c;
};
constexpr const char *kPartLimitAdvice = "Part limit reached. Raise it or split the mesh. Merging could close an opening.";
// A thin room with a curved opening can fall entirely between the coarse
// sample centers. Only a current, generated room can opt into the retry.
bool generated_gallery(const GameObject &g, const Mesh &m) {
  const auto *live = g.get<Blockout>();
  const auto *baked = g.get<BlockoutBaked>();
  const GameObject *holder = nullptr;
  if (live && live->state.faces_mesh == &m && live->state.faces_version == m.version)
    holder = &g;
  else if (baked && baked->mesh_hash == std::to_string(blockout_mesh_hash(m)))
    holder = blockout_pieces_holder(g);
  if (!holder) return false;
  bool room = false, opening = false;
  std::vector<const GameObject *> pieces;
  blockout_piece_objects(*holder, pieces);
  for (const auto *child : pieces) {
    const auto *piece = child->get<BlockoutPiece>();
    room |= piece->is_room();
    opening |= piece->is_styled_opening();
  }
  return room && opening;
}

// An opening's cap may split a straight edge into two. Its zero-area
// triangle closes the topology but contributes no crossings to the fit.
bool edge_subdivision(const CutTriangle &t) {
  if (t.a == t.b || t.a == t.c || t.b == t.c) return false;
  for (int i = 0; i < 3; ++i) {
    const int j = (i + 1) % 3;
    if ((double(t.b[i]) - t.a[i]) * (double(t.c[j]) - t.a[j]) !=
        (double(t.b[j]) - t.a[j]) * (double(t.c[i]) - t.a[i])) return false;
  }
  return true;
}

enum class ShellGrid { Standard, Refined };

bool fit_shell(const Mesh &m, const std::vector<size_t> &faces, ColliderFit &fit, std::set<uint64_t> &ids, int64_t &work, std::string &error,
               bool optimize, bool room_boundary = false, const GameObject *retry_owner = nullptr,
               ShellGrid grid = ShellGrid::Standard) {
  std::vector<Vec3> points;
  std::vector<CutTriangle> tris;
  AABB bounds;
  bool aligned = true, subdivision = false;
  const bool refined = grid == ShellGrid::Refined;
  // A refused candidate returns immediately. Cache the successful provenance
  // check for all subdivisions and the retry, including baked mesh hashing.
  bool verified_gallery = refined;
  auto gallery = [&]() {
    if (!verified_gallery && retry_owner) verified_gallery = generated_gallery(*retry_owner, m);
    return verified_gallery;
  };
  for (size_t f : faces) {
    std::vector<uint32_t> local;
    meshops::triangulate_face_local(m, f, local);
    const uint32_t *v = m.face_verts(f);
    for (size_t k = 0; k + 2 < local.size(); k += 3) {
      CutTriangle t{m.positions[v[local[k]]], m.positions[v[local[k + 1]]], m.positions[v[local[k + 2]]]};
      const Vec3 n = cross(t.b - t.a, t.c - t.a);
      if (!(length_sq(n) > 1e-20f)) {
        if (m.face_size(f) != 3 || !edge_subdivision(t) || !gallery()) return false;
        subdivision = true;
        continue;
      }
      if ((n.x != 0) + (n.y != 0) + (n.z != 0) != 1) aligned = false;
      tris.push_back(t);
    }
    for (auto k = m.face_offsets[f]; k < m.face_offsets[f + 1]; ++k) {
      Vec3 p = m.positions[m.corner_verts[k]];
      points.push_back(p);
      bounds.add(p);
    }
  }
  const Vec3 span = bounds.max - bounds.min;
  if (subdivision && (aligned || tris.empty())) return false;
  if (room_boundary && !aligned) {
    error = "Sloped room shells need Advanced Preview or Mesh collision.";
    return false;
  }
  if (std::min({span.x, span.y, span.z}) < 0.002f) return false;
  auto add = [&](Vec3 low, Vec3 high, int shape, int axis, bool emit = true) {
    ColliderPart p;
    p.shape = shape;
    p.id = 14695981039346656037ull;
    mix_point(p.id, low);
    mix_point(p.id, high);
    mix_word(p.id, (uint32_t)shape);
    p.center = (low + high) * 0.5f;
    p.size = high - low + Vec3(2 * fit.padding);
    if (shape) {
      p.radius = p.size[(axis + 1) % 3] * 0.5f;
      p.height = p.size[axis];
      if (axis == 0) p.rotation = Quat::euler({0, 0, -90});
      if (axis == 2) p.rotation = Quat::euler({90, 0, 0});
    }
    if (!emit) return valid_part(p);
    if ((int)fit.parts.size() >= fit.limit) {
      error = kPartLimitAdvice;
      return false;
    }
    if (!valid_part(p)) return false;
    if (!ids.insert(p.id).second) return false;
    fit.parts.push_back(p);
    return true;
  };
  // Only classify a round shell if the vertices and the face interiors agree.
  if (!aligned && !subdivision && tris.size() >= 32) {
    const int axis = span.x > span.y && span.x > span.z ? 0 : span.z > span.y ? 2 : 1;
    const float r = span[(axis + 1) % 3] * 0.5f, half = std::max(0.f, span[axis] * 0.5f - r);
    auto radius = [&](Vec3 v) {
      v = v - bounds.center();
      v[axis] -= std::clamp(v[axis], -half, half);
      return length(v);
    };
    bool round = std::fabs(span[(axis + 2) % 3] - 2 * r) < 0.001f * r;
    for (auto v : points)
      if (std::fabs(radius(v) - r) > 0.002f * r) round = false;
    for (const auto &t : tris)
      if (radius((t.a + t.b + t.c) / 3) < 0.90f * r) round = false;
    if (round) return add(bounds.min, bounds.max, half < 0.001f * r ? 1 : 2, axis);
  }
  std::vector<float> cuts[3];
  int n[3];
  for (int a = 0; a < 3; a++) {
    auto &v = cuts[a];
    if (aligned || refined) {
      for (auto p : points) v.push_back(p[a]);
      std::sort(v.begin(), v.end());
      if (refined) {
        // Repeated projections of a single plane can differ by a few ULPs.
        // Only fold numerical noise, never a distinct narrow opening.
        size_t count = 1;
        for (size_t i = 1; i < v.size(); ++i)
          if (v[i] - v[count - 1] > 1e-5f) v[count++] = v[i];
        v.resize(count);
      } else {
        v.erase(std::unique(v.begin(), v.end()), v.end());
      }
      if (v.size() < 2 || v.size() > size_t(kCompoundLimit)) return false;
    } else {
      fit.sampled = true;
      for (int j = 0; j <= 8; j++) v.push_back(bounds.min[a] + span[a] * (j / 8.f));
    }
    n[a] = (int)v.size() - 1;
  }
  const int nx = n[0], ny = n[1], nz = n[2];
  const int64_t row_work = (int64_t)tris.size() + (refined ? 7 : 1) * int64_t(nx);
  if (nx <= 0 || ny <= 0 || nz <= 0 || (int64_t)ny * nz > work / row_work) {
    error = "Fit too complex. Split the mesh first.";
    return false;
  }
  work -= (int64_t)ny * nz * row_work;
  std::vector<unsigned char> filled((size_t)nx * ny * nz);
  auto cell = [&](int x, int y, int z) -> unsigned char & { return filled[(z * ny + y) * nx + x]; };
  std::vector<std::pair<double, bool>> hits;
  int entrance = -1;
  for (int z = 0; z < nz; z++)
    for (int y = 0; y < ny; y++) {
      hits.clear();
      // A refined cell's midpoint can coincide with a diagonal across the
      // opening's reveal. Stay just inside one side of that shared edge.
      const double py = (double(cuts[1][y]) + cuts[1][y + 1]) * 0.5 +
                        (refined ? 0.001 * (double(cuts[1][y + 1]) - cuts[1][y]) : 0.0);
      const double pz = (double(cuts[2][z]) + cuts[2][z + 1]) * 0.5;
      // Half-open YZ projection assigns hits on a shared diagonal to exactly one triangle.
      for (auto t : tris) {
        auto side = [&](Vec3 a, Vec3 b) { return (a.y - py) * (b.z - pz) - (a.z - pz) * (b.y - py); };
        double a = side(t.b, t.c), b = side(t.c, t.a), c = side(t.a, t.b), d = a + b + c;
        if (!d) continue;
        const bool direction = d > 0;
        if (d < 0) {
          std::swap(t.b, t.c);
          a = -a;
          b = -b;
          c = -c;
          std::swap(b, c);
          d = -d;
        }
        auto inside = [](double area, Vec3 u, Vec3 v) { return area > 0 || (area == 0 && (u.y < v.y || (u.y == v.y && u.z < v.z))); };
        if (inside(a, t.b, t.c) && inside(b, t.c, t.a) && inside(c, t.a, t.b))
          hits.emplace_back(room_boundary ? (double)t.a.x : (a * t.a.x + b * t.b.x + c * t.c.x) / d, direction);
      }
      if (hits.size() % 2) return false;
      std::sort(hits.begin(), hits.end());
      // A closed room has an outer wall and an oppositely oriented inner boundary.
      // Ambiguous crossings must not cancel solid walls by parity.
      if ((room_boundary || refined) && !hits.empty()) {
        if (entrance < 0) entrance = hits.front().second;
        for (size_t i = 0; i < hits.size(); ++i)
          if (hits[i].second != (entrance ^ (int)(i & 1)) || (i && hits[i].first == hits[i - 1].first)) {
            error = "Conflicting room boundaries. Check overlapping walls.";
            return false;
          }
      }
      size_t k = 0;
      for (int x = 0; x < nx; x++) {
        const double px = (double(cuts[0][x]) + cuts[0][x + 1]) * 0.5;
        while (k < hits.size() && hits[k].first <= px) ++k;
        cell(x, y, z) = (unsigned char)(k % 2);
      }
    }
  if (!aligned && retry_owner &&
      std::none_of(filled.begin(), filled.end(), [](unsigned char v) { return v != 0; }) &&
      gallery()) {
    // No part has been emitted. Charge the refined pass to the same remaining
    // work budget and keep the sampled flag set for its curved boundaries.
    return fit_shell(m, faces, fit, ids, work, error, optimize, false, nullptr, ShellGrid::Refined);
  }
  if (subdivision && !refined) return false;
  // Scan order decides which walls own the corners. Count several exact
  // partitions before emitting any IDs. Keep the historic layout on ties.
  using Order = std::array<int, 3>;
  Order best{1, 2, 0};
  auto partition = [&](Order order, bool emit, size_t stop) -> size_t {
    size_t count = 0;
    int xyz[3]{};
    int &a = xyz[order[0]], &b = xyz[order[1]], &c = xyz[order[2]];
    for (a = 0; a < n[order[0]]; ++a)
      for (b = 0; b < n[order[1]]; ++b)
        for (c = 0; c < n[order[2]]; ++c) {
          const int x = xyz[0], y = xyz[1], z = xyz[2];
          if (!cell(x, y, z)) continue;
          if (++count >= stop) return count;
          int x1 = x + 1, y1 = y + 1, z1 = z + 1;
          while (x1 < nx && cell(x1, y, z)) ++x1;
          auto row = [&](int j, int k) {
            for (int i = x; i < x1; i++)
              if (!cell(i, j, k)) return false;
            return true;
          };
          while (z1 < nz && row(y, z1)) ++z1;
          while (y1 < ny) {
            int k = z;
            while (k < z1 && row(y1, k)) ++k;
            if (k < z1) break;
            ++y1;
          }
          for (int j = y; j < y1; j++)
            for (int k = z; k < z1; k++)
              for (int i = x; i < x1; i++) cell(i, j, k) = 0;
          if (!add({cuts[0][x], cuts[1][y], cuts[2][z]},
                   {cuts[0][x1], cuts[1][y1], cuts[2][z1]}, 0, 1, emit))
            return emit ? 0 : filled.size() + 1;
        }
    return count;
  };
  const size_t no_stop = filled.size() + 1;
  if (optimize && (aligned || refined) && filled.size() > 1 && filled.size() <= 250000) {
    const auto original = filled;
    size_t fewest = no_stop;
    for (Order order : {best, Order{0, 2, 1}, Order{2, 0, 1}, Order{1, 0, 2}, Order{0, 1, 2}, Order{2, 1, 0}}) {
      const auto count = partition(order, false, fewest);
      filled = original;
      if (count < fewest) {
        best = order;
        fewest = count;
      }
      if (fewest <= 1) break;
    }
  }
  return partition(best, true, no_stop) != 0;
}
}  // namespace
bool collider_contains(const ColliderPart &p, Vec3 local) {
  Vec3 q = p.rotation.conjugate().rotate(local - p.center);
  if (!p.shape) {
    for (int axis = 0; axis < 3; axis++)
      if (std::fabs(q[axis]) > p.size[axis] * 0.5f + 1e-5f) return false;
    return true;
  }
  if (p.shape == 2) {
    const float half = std::max(0.f, p.height * 0.5f - p.radius);
    q.y -= std::clamp(q.y, -half, half);
  }
  return length(q) <= p.radius + 1e-5f;
}

bool collider_world_part(const Mat4 &matrix, const ColliderPart &local, ColliderPart &world) {
  if (!valid_part(local)) return false;
  Vec3 axes[3], scale;
  for (int i = 0; i < 3; i++) {
    Vec3 unit;
    unit[i] = 1;
    axes[i] = matrix.dir(local.rotation.rotate(unit));
    scale[i] = length(axes[i]);
    if (!(scale[i] > 1e-6f)) return false;
    axes[i] = axes[i] / scale[i];
    for (int j = 0; j < i; j++)
      if (!(std::fabs(dot(axes[i], axes[j])) < 1e-4f)) return false;
  }
  if (dot(cross(axes[0], axes[1]), axes[2]) < 0) axes[2] = -axes[2];
  world = local;
  world.rotation = quat_from_axes(axes[0], axes[1], axes[2]);
  world.center = matrix.point(local.center);
  world.size = local.size * scale;
  // An anisotropically scaled sphere is an ellipsoid. Keep the triangle fallback
  // instead of expanding a primitive across a gap.
  if (local.shape) {
    if (std::max({scale.x, scale.y, scale.z}) > 1.0001f * std::min({scale.x, scale.y, scale.z})) return false;
    world.radius *= scale.x;
    world.height *= scale.y;
  }
  return valid_part(world);
}

bool ac123::decode_legacy_fit(const std::string &data, ColliderFit &out) {
  ColliderFit decoded;
  if (!decode_fit(data, decoded)) return false;
  out = std::move(decoded);
  return true;
}

static bool eligible(const GameObject &g) {
  const auto *rb = g.get<Rigidbody>();
  return !g.get<ColliderComponent>() && (!rb || !rb->enabled);
}

bool compound_parts(const GameObject &g, std::vector<ColliderPart> &out, const Mesh *export_mesh) {
  out.clear();
  const auto *c = g.get<CompoundColliderComponent>();
  if (!c || !c->enabled || !eligible(g)) return false;
  ColliderFit fit;
  if (!decode_fit(c->data, fit)) return false;
  auto *m = g.evaluated_mesh();
  if (!m || g.evaluation_pending(0) || !source_matches(g, *m, fit.source)) return false;
  if (export_mesh && export_mesh != m && !source_matches(g, *export_mesh, fit.source)) return false;
  ColliderPart world;
  for (const auto &p : fit.parts)
    if (!collider_world_part(g.world_matrix(), p, world)) return false;
  out = std::move(fit.parts);
  return true;
}

bool collider_source_current(const GameObject &g) {
  const auto *live = g.get<Blockout>();
  if (!live) return true;
  const auto &state = live->state;
  const auto *mf = g.get<MeshFilter>();
  if (!state.hash_valid || state.hash != state.faces_hash || !mf || !mf->mesh ||
      state.faces_mesh != mf->mesh.get() || state.faces_version != mf->mesh->version) return false;
  // A refused build can retain a perfectly valid but obsolete mesh. Also catch
  // edits made since the last frame, before the new snapshot has been queued.
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(g, pieces, settings, &notes);
  return state.faces_hash == blockout_snapshot_hash(pieces, settings, &notes);
}

// Use the kernel's expanded solids, including its actual landing overlaps and
// tread heights. Never substitute authored stairs for a cut or modified mesh.
static bool stair_boxes(const GameObject &g, const Mesh *m, ColliderFit &fit) {
  const auto *live = g.get<Blockout>();
  if (!live || live->state.faces_mesh != m) return false;
  const GameObject *child = nullptr;
  for (const auto *item : g.children) {
    const auto *cc = item->get<CompoundColliderComponent>();
    if (cc && cc->managed_trigger && !item->get<BlockoutPiece>() && item->children.empty()) continue;
    if (child) return false;
    child = item;
  }
  if (!child) return false;
  const auto *bp = child->get<BlockoutPiece>();
  if (!bp || !bp->is_preset() || !child->children.empty() || !bp->enabled || !child->active_in_hierarchy()) return false;
  const bool spiral = bp->preset == kPresetSpiral;
  if (!spiral && bp->preset != kPresetStairsL) return false;
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(g, pieces, settings, &notes);
  if (!notes.surface.stacks.empty() || live->state.status.path != "exact") return false;
  using blockout::Shape;
  std::vector<ColliderPart> boxes;
  std::set<uint64_t> ids;
  auto box = [&](const Mat4 &space, Vec3 center, Vec3 size, Quat rotation = {}) {
    ColliderPart local, p;
    local.id = 1;
    local.center = center;
    local.size = size;
    local.rotation = rotation;
    if (!collider_world_part(space, local, p)) return false;
    p.id = 14695981039346656037ull;
    mix_point(p.id, p.center);
    mix_point(p.id, p.size);
    mix_point(p.id, p.rotation.rotate({1, 0, 0}));
    mix_point(p.id, p.rotation.rotate({0, 1, 0}));
    p.size += Vec3(2 * fit.padding);
    if (!valid_part(p) || !ids.insert(p.id).second) return false;
    boxes.push_back(p);
    return true;
  };
  for (const auto &p : pieces)
    if (p.op != blockout::Op::Add || p.room || p.blend > 0) return false;
  if (!spiral) {
    if (pieces.size() != 3 || pieces[1].shape != Shape::Box) return false;
    const auto &landing = pieces[1];
    if (!box(landing.to_blockout, {}, landing.size)) return false;
    for (int flight : {0, 2}) {
      const auto &p = pieces[flight];
      if (p.shape != Shape::Stairs || !p.fill_under || p.steps < 1) return false;
      const float depth = p.size.z / p.steps;
      // The landing includes the last lower tread and the upper foundation.
      for (int i = 0; i < p.steps - (flight == 0); ++i) {
        const float top = p.size.y * (i + 1) / p.steps;
        const float base = flight ? landing.size.y * 0.25f / p.steps : 0;
        if (!box(p.to_blockout, {0, (top + base - p.size.y) * .5f, (i + .5f) * depth - .5f * p.size.z},
                 {p.size.x, top - base, depth})) return false;
      }
    }
  } else {
    if (pieces.size() < 2 || pieces.front().shape != Shape::Cylinder) return false;
    const auto &post = pieces.front();
    if (!box(post.to_blockout, {}, {2 * post.radius, post.height, 2 * post.radius})) return false;
    for (size_t i = 1; i < pieces.size(); ++i) {
      const auto &p = pieces[i];
      if (p.shape != Shape::Convex || p.points.size() != 8) return false;
      const auto &v = p.points;
      const float mid = std::atan2(v[1].z + v[3].z, v[1].x + v[3].x);
      const Quat yaw = Quat::axis_angle({0, 1, 0}, -mid);
      const Vec3 outer = yaw.conjugate().rotate(v[1]);
      const float start = yaw.conjugate().rotate(v[0]).x;
      if (!(outer.x > 1.414214f * post.radius && start > 0 && std::abs(outer.z) <= .414214f * outer.x)) return false;
      // Enclose each radial third at its widest chord. Narrower strips
      // near the post keep corner overhang off the walking line.
      const float dr = (outer.x - start) / 3;
      for (int band = 0; band < 3; ++band) {
        const float edge = start + (band + 1) * dr;
        const Vec3 center = yaw.rotate({edge - dr * .5f, (v[0].y + v[4].y) * .5f, 0});
        if (!box(p.to_blockout, center, {dr, v[4].y - v[0].y, 2 * edge * std::abs(outer.z) / outer.x}, yaw)) return false;
      }
    }
  }
  fit.sampled = spiral;
  fit.parts = std::move(boxes);
  return true;
}

static bool fit_shells(const GameObject &g, const Mesh *m, ColliderFit &fit, bool optimize, std::string &error) {
  const int limit = fit.limit;
  // Closed, consistently oriented edges. Group faces by shared topology,
  // not proximity, so two nearby posts never weld together.
  struct Edge {
    size_t face;
    uint32_t start;
    bool paired = false;
  };
  std::map<std::pair<uint32_t, uint32_t>, Edge> edges;
  std::vector<size_t> parent(m->face_count());
  auto root = [&](size_t f) {
    while (parent[f] != f) {
      parent[f] = parent[parent[f]];
      f = parent[f];
    }
    return f;
  };
  for (size_t f = 0; f < m->face_count(); ++f) {
    parent[f] = f;
    auto begin = m->face_offsets[f], end = m->face_offsets[f + 1];
    for (auto i = begin; i < end; i++) {
      auto a = m->corner_verts[i], b = m->corner_verts[i + 1 == end ? begin : i + 1];
      if (a == b) return false;
      auto edge = edges.emplace(std::make_pair(std::min(a, b), std::max(a, b)), Edge{f, a});
      if (!edge.second) {
        auto &other = edge.first->second;
        if (other.paired || other.start == a) return false;
        other.paired = true;
        parent[root(f)] = root(other.face);
      }
    }
  }
  for (const auto &kv : edges)
    if (!kv.second.paired) return false;
  std::map<size_t, std::vector<size_t>> shells;
  for (size_t f = 0; f < m->face_count(); f++) shells[root(f)].push_back(f);
  std::set<uint64_t> ids;
  int64_t work = 8000000;
  bool overlap_found = false;
  std::vector<AABB> occupied;
  for (const auto &shell : shells) {
    // An inner shell may be a void. Never silently turn it into a second solid.
    AABB box;
    for (auto f : shell.second)
      for (auto j = m->face_offsets[f]; j < m->face_offsets[f + 1]; ++j) box.add(m->positions[m->corner_verts[j]]);
    if ((int64_t)occupied.size() > work) {
      error = "Too many shell comparisons. Split the mesh first.";
      return false;
    }
    work -= (int64_t)occupied.size();
    for (const auto &b : occupied) {
      const Vec3 overlap = vmin(box.max, b.max) - vmax(box.min, b.min);
      if (std::min({overlap.x, overlap.y, overlap.z}) > 0) overlap_found = true;
    }
    if (overlap_found) break;
    occupied.push_back(box);
    if ((int)occupied.size() > limit) {
      error = kPartLimitAdvice;
      return false;
    }
  }
  if (overlap_found) {
    // Room air and outside surfaces belong to one solid. Only combine boundaries
    // on known Blockout results. Keep the refusal for ambiguous imported shells.
    const auto *baked = g.get<BlockoutBaked>();
    const auto *live = g.get<Blockout>();
    if (!(live && live->state.faces_mesh == m && live->state.faces_version == m->version) &&
        !(baked && baked->mesh_hash == std::to_string(blockout_mesh_hash(*m)))) {
      error = "Shell bounds overlap. Split the mesh or use Mesh collision to retain cavities.";
      return false;
    }
    std::vector<size_t> boundary(m->face_count());
    for (size_t f = 0; f < boundary.size(); ++f) boundary[f] = f;
    if (!fit_shell(*m, boundary, fit, ids, work, error, optimize, true)) return false;
  } else for (const auto &shell : shells) {
    const auto *retry_owner = optimize && shells.size() == 1 ? &g : nullptr;
    if (!fit_shell(*m, shell.second, fit, ids, work, error, optimize, false, retry_owner)) return false;
  }
  return true;
}

static bool preview_impl(const GameObject &g, int limit, float padding, ColliderFit &preview, std::string &error, bool optimize) {
  preview = {};
  error = "Select a static mesh without a single Collider.";
  if (!eligible(g)) return false;
  error = "Wait for the Blockout rebuild or resolve the failed edit.";
  if (!collider_source_current(g)) return false;
  error = "Choose a positive part budget and padding between 0 and 1.";
  if (limit < 1 || limit > kCompoundLimit || !(padding >= 0 && padding <= 1)) return false;
  auto *c = g.get<CompoundColliderComponent>();
  ColliderFit previous;
  error = "Enable the compound or remove invalid saved parts first.";
  if (c && (!c->enabled || (!c->data.empty() && !decode_fit(c->data, previous)))) return false;
  const auto *m = g.evaluated_mesh();
  error = "Wait for modifiers to finish or select a mesh.";
  if (!m || g.evaluation_pending(0)) return false;
  ColliderFit fit;
  fit.owner = g.id;
  fit.mesh_uid = m->uid.v;
  fit.mesh_version = m->version;
  fit.source = fit_source(g, *m);
  fit.previous = c ? c->data : "";
  fit.limit = limit;
  fit.padding = padding;
  error = "Use a smaller closed mesh with nondegenerate faces.";
  if (!fit.source) return false;
  optimize = optimize && (g.get<Blockout>() || g.get<BlockoutBaked>());
  if (optimize && stair_boxes(g, m, fit)) {
    if ((int)fit.parts.size() > limit) {
      error = kPartLimitAdvice;
      return false;
    }
  } else if (!fit_shells(g, m, fit, optimize, error)) return false;
  for (const auto &p : previous.parts)
    if (p.manual) {
      auto where = std::find_if(fit.parts.begin(), fit.parts.end(), [&](const ColliderPart &candidate) { return candidate.id == p.id; });
      if (where == fit.parts.end()) {
        // Older scenes can have manual IDs tied to the original scan order.
        if (optimize) return preview_impl(g, limit, padding, preview, error, false);
        error = "A manual part lost its source. Undo the geometry change or explicitly remove the component.";
        return false;
      }
      *where = p;
    }
  ColliderPart world;
  error = "Apply scale first. Sheared, tiny or stretched round parts cannot be represented.";
  for (const auto &p : fit.parts)
    if (!collider_world_part(g.world_matrix(), p, world)) return false;
  preview = std::move(fit);
  error.clear();
  return true;
}

bool preview_compound(const GameObject &g, int limit, float padding, ColliderFit &preview, std::string &error) {
  return preview_impl(g, limit, padding, preview, error, true);
}

bool apply_compound(GameObject &g, const ColliderFit &fit, std::string &error) {
  auto *c = g.get<CompoundColliderComponent>();
  error = "The preview changed. Preview again.";
  if (!eligible(g) || !collider_source_current(g) || fit.owner != g.id || !fit.source || fit.parts.empty() || fit.parts.size() > kCompoundLimit || (c && !c->enabled) ||
      (c ? c->data : "") != fit.previous)
    return false;
  const auto *m = g.evaluated_mesh();
  if (!m || g.evaluation_pending(0) || m->uid.v != fit.mesh_uid || m->version != fit.mesh_version || !source_matches(g, *m, fit.source)) return false;
  std::string data = encode_fit(fit);
  if (data.size() > CompoundColliderComponent::kMaxDataBytes) {
    error = "Collider data exceeds the scene record size. Split the object first.";
    return false;
  }
  ColliderFit check;
  error = "Check positive dimensions, scale and orientation. Avoid shear.";
  if (!decode_fit(data, check)) return false;
  ColliderPart world;
  for (const auto &p : check.parts)
    if (!collider_world_part(g.world_matrix(), p, world)) return false;
  if (!c) c = g.add<CompoundColliderComponent>();
  c->data = std::move(data);
  error.clear();
  return true;
}
}  // namespace bl
