// SPDX-License-Identifier: GPL-2.0-or-later
#include "decal_attachment.h"
#include <algorithm>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace bl::decal {
namespace {
struct Anchor {
  uint64_t id = 0, topology = 0;
  uint32_t face = 0, corners[3]{};
  Vec3 weights;
  Mat4 authored, frame, local, last;
  float span = 0;
};

bool finite(Vec3 p) {
  return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z);
}

bool valid(const Mat4 &m) {
  for (float x : m.m)
    if (!finite_bits(x)) return false;
  const float det = dot(cross(m.column(0), m.column(1)), m.column(2));
  return finite_bits(det) && std::fabs(det) > 1e-30f;
}

bool valid(const Mesh &m) {
  if (m.face_offsets.size() < 2 || m.face_offsets.front() || m.face_offsets.back() != m.corner_count() ||
      !std::is_sorted(m.face_offsets.begin(), m.face_offsets.end())) return false;
  for (uint32_t v : m.corner_verts)
    if (v >= m.vert_count() || !finite(m.positions[v])) return false;
  return true;
}

std::string encode(const Anchor &a) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(std::numeric_limits<float>::max_digits10);
  out << "v1 " << a.id << ' ' << a.topology << ' ' << a.face;
  for (uint32_t c : a.corners) out << ' ' << c;
  out << ' ' << a.weights.x << ' ' << a.weights.y << ' ' << a.weights.z << ' ' << a.span;
  for (const auto *m : {&a.authored, &a.frame, &a.local, &a.last})
    for (float x : m->m) out << ' ' << x;
  return out.str();
}

bool decode(const std::string &text, Anchor &a) {
  if (text.size() > 2048) return false;
  std::istringstream in(text);
  in.imbue(std::locale::classic());
  std::string tag;
  in >> tag >> a.id >> a.topology >> a.face;
  for (auto &c : a.corners) in >> c;
  in >> a.weights.x >> a.weights.y >> a.weights.z >> a.span;
  for (auto *m : {&a.authored, &a.frame, &a.local, &a.last})
    for (float &x : m->m) in >> x;
  return in && tag == "v1" && finite(a.weights) && a.weights.x >= 0 && a.weights.y >= 0 && a.weights.z >= 0 &&
         std::fabs(a.weights.x + a.weights.y + a.weights.z - 1) < 1e-4f &&
         finite_bits(a.span) && a.span > 0 && valid(a.authored) && valid(a.frame) && valid(a.local) && valid(a.last);
}

struct Triangle {
  Vec3 p[3], normal;
  float span = 0;
  bool read(const Mesh &m, uint32_t face, const uint32_t *corners) {
    if (face >= m.face_count() || m.face_hidden(face)) return false;
    for (int i = 0; i < 3; ++i) {
      if (corners[i] < m.face_offsets[face] || corners[i] >= m.face_offsets[face + 1]) return false;
      p[i] = m.positions[m.corner_verts[corners[i]]];
    }
    const Vec3 ab = p[1] - p[0], ac = p[2] - p[0];
    span = std::max({length(ab), length(ac), length(p[2] - p[1])});
    if (!finite_bits(span) || span < 1e-19f) return false;
    normal = normalize(cross(ab / span, ac / span));
    return finite(normal) && length_sq(normal) > .9f;
  }

  Vec3 point(Vec3 weights) const {
    return p[0] * weights.x + p[1] * weights.y + p[2] * weights.z;
  }

  Mat4 frame(Vec3 weights) const {
    const Vec3 x = normalize(p[1] - p[0]), y = cross(normal, x);
    const Vec3 origin = point(weights);
    Mat4 out;
    for (int i = 0; i < 3; ++i) {
      out.m[i] = x[i];
      out.m[4 + i] = y[i];
      out.m[8 + i] = normal[i];
      out.m[12 + i] = origin[i];
    }
    return out;
  }

  Vec3 nearest(Vec3 q) const {
    // Use the interior projection when possible. A mark centered beyond an
    // open boundary still follows the closest edge and keeps its offset.
    const Vec3 ab = (p[1] - p[0]) / span, ac = (p[2] - p[0]) / span;
    const Vec3 delta = (q - p[0]) / span;
    const float area = dot(cross(ab, ac), normal);
    const float b = dot(cross(delta, ac), normal) / area;
    const float c = dot(cross(ab, delta), normal) / area;
    if (b >= 0 && c >= 0 && b + c <= 1) return {1 - (b + c), b, c};
    Vec3 best;
    float distance = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
      const int j = (i + 1) % 3;
      const Vec3 edge = (p[j] - p[i]) / span;
      const float t = saturate(dot((q - p[i]) / span, edge) / length_sq(edge));
      const float d = length_sq(p[i] + (p[j] - p[i]) * t - q);
      if (d >= distance) continue;
      best = {};
      best[i] = 1 - t;
      best[j] = t;
      distance = d;
    }
    return best;
  }
};

bool adjacent(const Mesh &m, const uint32_t *a, const uint32_t *b) {
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      if (m.corner_verts[a[i]] == m.corner_verts[b[j]]) return true;
  return false;
}

bool find_surface(const Mesh &m, Vec3 point, Vec3 normal, bool reconstruct, Anchor &out, bool two_sided = false) {
  const auto &tess = m.tessellation();
  float best = std::numeric_limits<float>::max();
  bool ambiguous = false;
  for (size_t i = 0; i + 3 < tess.size(); i += 4) {
    const uint32_t *corners = &tess[i];
    Triangle tri;
    if (!tri.read(m, corners[3], corners)) continue;
    if (!two_sided && dot(tri.normal, normal) < (reconstruct ? .85f : 0.f)) continue;
    const Vec3 weights = tri.nearest(point);
    const float distance = length(tri.point(weights) - point);
    if (!finite_bits(distance) || (reconstruct && distance > out.span * .08f)) continue;
    // A shared edge has two valid triangles. Equally close disconnected
    // sheets have no reliable correspondence after a topology change.
    const float tolerance = (reconstruct ? out.span : tri.span) * 1e-5f;
    if (distance > best + tolerance) continue;
    if (distance < best - tolerance) ambiguous = false;
    else if (reconstruct && !adjacent(m, corners, out.corners)) ambiguous = true;
    if (distance >= best) continue;
    best = distance;
    out.face = corners[3];
    std::copy_n(corners, 3, out.corners);
    out.weights = weights;
    out.frame = tri.frame(weights);
    if (!reconstruct) out.span = tri.span;
  }
  return !ambiguous && best < std::numeric_limits<float>::max() && valid(out.frame);
}

bool reconstruct(const Mesh &m, Anchor &a) {
  // Rebuild from the latest observed pose, even after a large edit. Keep
  // the original frame for ordinary deformation so scrubbing never drifts.
  const Mat4 old = a.last;
  const Mat4 at_edit = old * a.frame.inverse() * a.local;
  if (!find_surface(m, old.translation(), old.column(2), true, a)) return false;
  // New triangulation can rotate or reverse the first edge. Carry the old
  // tangent onto the new plane so the graphic keeps its authored direction.
  const Vec3 z = a.frame.column(2);
  const Vec3 x = normalize(old.column(0) - z * dot(old.column(0), z));
  const Vec3 y = cross(z, x);
  Mat4 aligned = a.frame;
  for (int i = 0; i < 3; ++i) {
    aligned.m[i] = x[i];
    aligned.m[4 + i] = y[i];
  }
  a.local = aligned * old.inverse() * at_edit;
  a.topology = meshops::topology_key(m);
  return valid(a.local);
}
}  // namespace

bool attach(const Target &target, Mat4 &projector, std::string &anchor, std::string &warning, bool two_sided) {
  warning = "Surface attachment is uncertain. Pick the surface again to restore the decal.";
  if (!target.mesh || !valid(*target.mesh) || !valid(target.world) || !valid(projector)) return false;
  const Mesh &m = *target.mesh;
  Anchor a;
  if (!anchor.empty() && !decode(anchor, a)) return false;
  if (!anchor.empty() && a.id != target.id) return false;
  if (anchor.empty() || !std::equal(std::begin(a.authored.m), std::end(a.authored.m), projector.m)) {
    a = {};
    a.id = target.id;
    a.authored = projector;
    a.local = target.world.inverse() * projector;
    if (!valid(a.local)) return false;
    if (!find_surface(m, a.local.translation(), normalize(a.local.column(2)), false, a, two_sided)) return false;
    a.topology = meshops::topology_key(m);
    a.last = a.frame;
    anchor = encode(a);
    warning.clear();
    return true;
  }
  const bool changed = a.topology != meshops::topology_key(m);
  if (changed && !reconstruct(m, a)) return false;
  Triangle tri;
  if (!tri.read(m, a.face, a.corners)) return false;
  const Mat4 current = tri.frame(a.weights);
  const Mat4 pose = target.world * current * a.frame.inverse() * a.local;
  if (!valid(pose)) return false;
  if (changed || !std::equal(std::begin(a.last.m), std::end(a.last.m), current.m)) {
    a.last = current;
    anchor = encode(a);
  }
  projector = pose;
  warning.clear();
  return true;
}
}  // namespace bl::decal
