// SPDX-License-Identifier: GPL-2.0-or-later
#include "decal_projection.h"

#include <algorithm>

#include <cmath>
#include <limits>
#include <unordered_set>

namespace bl::decal {
namespace {

bool finite(Vec3 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z);
}

bool usable(const Mat4 &transform) {
  for (float value : transform.m)
    if (!finite_bits(value)) return false;
  const float det = dot(cross(transform.column(0), transform.column(1)), transform.column(2));
  return finite_bits(det) && std::fabs(det) > 1e-30f;
}

bool usable(const Mesh &mesh) {
  if (mesh.face_offsets.empty() || mesh.face_offsets.front() ||
      mesh.face_offsets.back() != mesh.corner_count() ||
      !std::is_sorted(mesh.face_offsets.begin(), mesh.face_offsets.end())) return false;
  for (uint32_t index : mesh.corner_verts)
    if (index >= mesh.vert_count() || !finite(mesh.positions[index])) return false;
  return true;
}

bool usable_uv(const Mesh &mesh) {
  if (!mesh.has_uvs()) return false;
  for (Vec2 uv : mesh.uvs)
    if (!finite_bits(uv.x) || !finite_bits(uv.y)) return false;
  return true;
}

bool usable(const Projector &p) {
  return usable(p.world) && p.mode >= 0 && p.mode <= 3 &&
         finite_bits(p.width) && p.width > 0 && finite_bits(p.height) && p.height > 0 &&
         finite_bits(p.depth) && p.depth > 0 && finite_bits(p.offset) && finite_bits(p.angle);
}

struct Vertex {
  Vec3 local, normal;
  Vec2 host, uv;
  float depth = 0;
};
using Polygon = std::vector<Vertex>;

Vertex interpolate(const Vertex &a, const Vertex &b, float t) {
  return {lerp(a.local, b.local, t), lerp(a.normal, b.normal, t),
          a.host + (b.host - a.host) * t, a.uv + (b.uv - a.uv) * t,
          lerpf(a.depth, b.depth, t)};
}

// Carry all corner data through each cut. This keeps an island boundary on
// its original face even where two neighboring faces use different UVs.
template<class Distance>
Polygon clip(const Polygon &input, Distance distance) {
  Polygon result;
  if (input.empty()) return result;
  result.reserve(input.size() + 1);
  const Vertex *a = &input.back();
  float da = distance(*a);
  for (const Vertex &b : input) {
    const float db = distance(b);
    if ((da > 0 && db < 0) || (da < 0 && db > 0))
      result.push_back(interpolate(*a, b, da / (da - db)));
    if (db >= 0) result.push_back(b);
    a = &b;
    da = db;
  }
  return result;
}

float cross2(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }

float area(const Polygon &poly) {
  float result = 0;
  for (size_t i = 2; i < poly.size(); ++i)
    result += cross2(poly[i - 1].uv - poly[0].uv, poly[i].uv - poly[0].uv);
  return result;
}

Polygon crop(Polygon poly) {
  for (int axis = 0; axis < 2; ++axis) {
    auto coord = [axis](const Vertex &v) { return axis ? v.uv.y : v.uv.x; };
    poly = clip(poly, [&](const Vertex &v) { return coord(v); });
    poly = clip(poly, [&](const Vertex &v) { return 1 - coord(v); });
  }
  return poly;
}

struct Surface {
  size_t target;
  int slot;
  Polygon poly;
  AABB bounds;
  Vec2 gradient;
  bool receives = true;
  float depth_at(Vec2 uv) const {
    return poly[0].depth + dot(uv - poly[0].uv, gradient);
  }
};

void register_surface(std::vector<Surface> &surfaces, size_t index, int slot, Polygon poly, bool receives) {
  if (std::fabs(area(poly)) <= 1e-12f) return;
  Surface surface{index, slot, std::move(poly), {}, {}, receives};
  for (const Vertex &v : surface.poly) {
    if (!finite(v.local) || !finite_bits(v.uv.x) || !finite_bits(v.uv.y) || !finite_bits(v.depth)) return;
    surface.bounds.add(Vec3(v.uv.x, v.uv.y, v.depth));
  }
  // Use the widest triangle to avoid dividing by a nearly collinear cut edge.
  const Vertex &origin = surface.poly[0];
  float best = 0;
  for (size_t i = 2; i < surface.poly.size(); ++i) {
    const Vertex &a = surface.poly[i - 1], &b = surface.poly[i];
    const Vec2 x = a.uv - origin.uv, y = b.uv - origin.uv;
    const float det = cross2(x, y);
    if (std::fabs(det) <= best) continue;
    best = std::fabs(det);
    float da = a.depth - origin.depth, db = b.depth - origin.depth;
    surface.gradient = Vec2(da * y.y - db * x.y, db * x.x - da * y.x) / det;
  }
  if (finite_bits(surface.gradient.x) && finite_bits(surface.gradient.y))
    surfaces.push_back(std::move(surface));
}

float radial(Vec3 v, int mode) {
  return mode == 2 ? std::hypot(v.x, v.z) : length(v);
}

float radius_of(const std::vector<Target> &targets, const Mat4 &inverse, int mode) {
  std::vector<float> radii;
  for (const auto &target : targets) {
    if (!target.mesh || !usable(*target.mesh) || !usable(target.world)) continue;
    const Mat4 local = inverse * target.world;
    for (Vec3 p : target.mesh->positions) {
      float r = radial(local.point(p), mode);
      if (finite_bits(r) && r > 1e-12f) radii.push_back(r);
    }
  }
  if (radii.empty()) return 0;
  auto middle = radii.begin() + radii.size() / 2;
  std::nth_element(radii.begin(), middle, radii.end());
  return *middle;
}

void angular_uv(Polygon &triangle, const Projector &p, float radius) {
  // Unwrap each triangle about its first nonpolar corner. A pole takes
  // the longitude midway between its two neighbors.
  const float width = std::min(p.width / radius, 2 * kPi);
  const float height = std::min(p.height / radius, kPi);
  float reference = 0, total = 0;
  int count = 0;
  for (Vertex &v : triangle) {
    const float horizontal = std::hypot(v.local.x, v.local.z);
    v.depth = radial(v.local, p.mode) - radius;
    v.uv.y = 0.5f + (p.mode == 2 ? v.local.y / p.height : std::atan2(v.local.y, horizontal) / height);
    if (horizontal <= radius * 1e-6f) continue;
    float angle = std::atan2(v.local.x, v.local.z);
    if (!count) reference = angle;
    angle = reference + std::remainder(angle - reference, 2 * kPi);
    v.uv.x = 0.5f + angle / width;
    total += v.uv.x;
    ++count;
  }
  if (count)
    for (Vertex &v : triangle)
      if (std::hypot(v.local.x, v.local.z) <= radius * 1e-6f) v.uv.x = total / count;
}

void project_triangle(std::vector<Surface> &surfaces, const Projector &p, float radius,
                      size_t target, int slot, Polygon triangle) {
  const Vec3 a = triangle[0].local, b = triangle[1].local, c = triangle[2].local;
  if (!finite(a) || !finite(b) || !finite(c)) return;
  const Vec3 center = (a + b + c) / 3.0f;
  Vec3 outward{0, 0, 1};
  if (p.mode >= 2) outward = normalize(p.mode == 2 ? Vec3(center.x, 0, center.z) : center);
  const Vec3 world_normal = normalize(cross(p.world.dir(b - a), p.world.dir(c - a)));
  const bool mirrored = dot(cross(p.world.column(0), p.world.column(1)), p.world.column(2)) < 0;
  float facing = dot(mirrored ? -world_normal : world_normal, normalize(p.world.dir(outward)));
  if (p.backfaces) facing = std::fabs(facing);
  if (!finite_bits(facing) || facing <= 1e-6f) return;
  // Grazing faces still block first-hit rays, even outside the paint angle.
  const bool receives = facing >= std::cos(clampf(p.angle, 0, 90) * kDeg2Rad) - 1e-6f;
  if (!receives && !p.first) return;
  if (p.mode >= 2) angular_uv(triangle, p, radius);
  else {
    for (Vertex &v : triangle) {
      v.uv = {0.5f + v.local.x / p.width, 0.5f + v.local.y / p.height};
      v.depth = v.local.z;
    }
  }
  for (const Vertex &v : triangle)
    if (!finite_bits(v.uv.x) || !finite_bits(v.uv.y) || !finite_bits(v.depth)) return;
  triangle = clip(triangle, [&](const Vertex &v) { return p.depth * 0.5f - v.depth; });
  triangle = clip(triangle, [&](const Vertex &v) { return p.depth * 0.5f + v.depth; });
  if (triangle.size() < 3) return;
  if (p.mode < 2) {
    register_surface(surfaces, target, slot, crop(std::move(triangle)), receives);
    return;
  }
  // Only the two copies adjacent to the seam can fall inside the image.
  const float period = std::max(1.0f, 2 * kPi * radius / p.width);
  if (!finite_bits(period)) return;
  for (int shift : {-1, 0, 1}) {
    Polygon copy = triangle;
    for (Vertex &v : copy) v.uv.x += shift * period;
    register_surface(surfaces, target, slot, crop(std::move(copy)), receives);
  }
}

Vec3 world_normal(const Mat4 &inverse, Vec3 local) {
  return normalize({dot(inverse.column(0), local), dot(inverse.column(1), local),
                    dot(inverse.column(2), local)});
}

void gather(std::vector<Surface> &surfaces, const std::vector<Target> &targets,
            const Projector &p, const Mat4 &inverse, float radius) {
  std::unordered_set<uint64_t> seen;
  for (size_t index = 0; index < targets.size(); ++index) {
    const Target &t = targets[index];
    if (!t.mesh || !usable(*t.mesh) || !usable(t.world) || !seen.insert(t.id).second) continue;
    const Mesh &mesh = *t.mesh;
    const Mat4 local = inverse * t.world;
    const Mat4 normal_matrix = t.world.inverse();
    const bool mirror = dot(cross(local.column(0), local.column(1)), local.column(2)) < 0;
    // Read the same triangles and split normals that the viewport draws.
    const bool host_uv = usable_uv(mesh);
    const RenderMesh &render = mesh.render_mesh();
    for (size_t f = 0; f < render.tri_count(); ++f) {
      if (mesh.face_hidden(render.tri_face[f])) continue;
      Vec3 points[3];
      for (size_t i = 0; i < 3; ++i)
        points[i] = local.point(render.positions[render.indices[3 * f + i]]);
      // Reject only a common outside half-space. A large triangle may
      // cover the entire decal without any of its corners lying inside.
      if (p.mode < 2) {
        auto missed = [](float a, float b, float c, float size) {
          const float half = size * .5f;
          return (a > half && b > half && c > half) || (a < -half && b < -half && c < -half);
        };
        if (missed(points[0].x, points[1].x, points[2].x, p.width) ||
            missed(points[0].y, points[1].y, points[2].y, p.height) ||
            missed(points[0].z, points[1].z, points[2].z, p.depth)) continue;
      }
      Polygon triangle(3);
      for (int i = 0; i < 3; ++i) {
        const uint32_t vertex = render.indices[3 * f + i];
        Vertex &v = triangle[i];
        v.local = points[i];
        v.normal = world_normal(normal_matrix, render.normals[vertex]);
        if (host_uv) v.host = mesh.uvs[render.tri_corner[3 * f + i]];
      }
      if (mirror) std::swap(triangle[1], triangle[2]);
      project_triangle(surfaces, p, radius, index, mesh.material_of(render.tri_face[f]), std::move(triangle));
    }
  }
}

// Split off the visible part at each half-plane. The intersection that
// remains after the final depth cut is the only part behind the blocker.
void subtract(const Polygon &input, const Surface &blocker, float bias, std::vector<Polygon> &visible) {
  Polygon inside = input;
  const float winding = area(blocker.poly) < 0 ? -1.0f : 1.0f;
  for (size_t edge = 0; edge <= blocker.poly.size(); ++edge) {
    auto distance = [&](const Vertex &v) {
      if (edge == blocker.poly.size()) return blocker.depth_at(v.uv) - v.depth + bias;
      Vec2 start = blocker.poly[edge].uv, end = blocker.poly[(edge + 1) % blocker.poly.size()].uv;
      return winding * cross2(end - start, v.uv - start);
    };
    Polygon outside = clip(inside, [&](const Vertex &v) { return -distance(v); });
    if (std::fabs(area(outside)) > 1e-12f) visible.push_back(std::move(outside));
    inside = clip(inside, distance);
    if (std::fabs(area(inside)) <= 1e-12f) return;
  }
}

struct Coverage {
  int side;
  std::vector<std::vector<size_t>> bins;

  explicit Coverage(const std::vector<Surface> &surfaces)
      : side(std::max(1, std::min(128, int(std::sqrt(double(surfaces.size())))))),
        bins(size_t(side) * side) {
    for (size_t i = 0; i < surfaces.size(); ++i)
      visit(surfaces[i].bounds, [&](auto &bin) { bin.push_back(i); });
  }

  template<class Visitor>
  void visit(const AABB &bounds, Visitor visitor) {
    auto cell = [&](float v) { return std::min(side - 1, int(saturate(v) * side)); };
    for (int y = cell(bounds.min.y); y <= cell(bounds.max.y); ++y)
      for (int x = cell(bounds.min.x); x <= cell(bounds.max.x); ++x)
        visitor(bins[size_t(y) * side + x]);
  }
};

std::vector<Polygon> first_hit(const std::vector<Surface> &surfaces, size_t index,
                               Coverage &coverage, float epsilon) {
  const Surface &subject = surfaces[index];
  const AABB &bounds = subject.bounds;
  std::vector<size_t> neighbors;
  coverage.visit(bounds, [&](const auto &bin) { neighbors.insert(neighbors.end(), bin.begin(), bin.end()); });
  std::sort(neighbors.begin(), neighbors.end());
  neighbors.erase(std::unique(neighbors.begin(), neighbors.end()), neighbors.end());
  std::vector<Polygon> visible{subject.poly};
  for (size_t other : neighbors) {
    if (other == index || visible.empty()) continue;
    const Surface &blocker = surfaces[other];
    const AABB &box = blocker.bounds;
    if (box.min.x >= bounds.max.x || box.max.x <= bounds.min.x ||
        box.min.y >= bounds.max.y || box.max.y <= bounds.min.y ||
        box.max.z < bounds.min.z - epsilon) continue;
    // Stable priority for identical surfaces, including duplicated targets.
    const float bias = other < index ? epsilon : -epsilon;
    bool nearer = false;
    for (const Vertex &v : subject.poly)
      if (blocker.depth_at(v.uv) - v.depth + bias > 0) nearer = true;
    if (!nearer) continue;
    std::vector<Polygon> next;
    for (const Polygon &part : visible) subtract(part, blocker, bias, next);
    visible.swap(next);
  }
  return visible;
}

// Approximate the surface distance from the projector center with the
// arc tangent to the image plane through that point. On a cylinder this
// recovers the arc instead of stretching the image along its sides.
void conform(Polygon &poly, const Projector &p, float anchor) {
  for (Vertex &v : poly) {
    const float r = std::hypot(v.local.x, v.local.y);
    const float z = std::fabs(v.depth - anchor);
    if (r <= 1e-12f || z <= 1e-12f) continue;
    const float ratio = z / r;
    const float stretch = (1 + ratio * ratio) * std::atan(ratio) / ratio;
    v.uv = Vec2(0.5f, 0.5f) + (v.uv - Vec2(0.5f, 0.5f)) * stretch;
  }
}

float center_depth(const std::vector<Surface> &surfaces) {
  const Vec2 center{0.5f, 0.5f};
  float depth = -std::numeric_limits<float>::infinity();
  for (const Surface &surface : surfaces) {
    const Polygon &poly = surface.poly;
    const float winding = area(poly) > 0 ? 1.0f : -1.0f;
    bool inside = true;
    for (size_t i = 0; i < poly.size(); ++i) {
      Vec2 a = poly[i].uv, b = poly[(i + 1) % poly.size()].uv;
      if (cross2(b - a, center - a) * winding < -1e-7f) inside = false;
    }
    if (inside) depth = std::max(depth, surface.depth_at(center));
  }
  return finite_bits(depth) ? depth : 0.0f;
}

void emit(Patch &out, const Projector &p, const Polygon &poly, int slot, bool host_uv) {
  for (size_t i = 2; i < poly.size(); ++i) {
    const Vertex *corners[] = {&poly[0], &poly[i - 1], &poly[i]};
    Vec3 positions[3], normals[3];
    Vec2 uvs[3];
    for (int j = 0; j < 3; ++j) {
      const Vertex &v = *corners[j];
      normals[j] = normalize(v.normal);
      // A shared projection direction keeps adjacent hard faces joined at their edges.
      Vec3 direction{0, 0, 1};
      if (p.mode >= 2) direction = p.mode == 2 ? Vec3(v.local.x, 0, v.local.z) : v.local;
      direction = normalize(p.world.dir(direction));
      if (dot(direction, normals[j]) < 0) direction = -direction;
      positions[j] = p.world.point(v.local) + direction * p.offset;
      uvs[j] = {saturate(v.uv.x), saturate(v.uv.y)};
    }
    Vec3 face = normalize(cross(positions[1] - positions[0], positions[2] - positions[0]));
    if (!finite(positions[0]) || !finite(positions[1]) || !finite(positions[2]) ||
        !finite(face) || length_sq(face) < 0.5f ||
        std::fabs(cross2(uvs[1] - uvs[0], uvs[2] - uvs[0])) < 1e-12f) continue;
    if (dot(face, normals[0] + normals[1] + normals[2]) < 0) {
      std::swap(corners[1], corners[2]);
      std::swap(positions[1], positions[2]);
      std::swap(normals[1], normals[2]);
      std::swap(uvs[1], uvs[2]);
      face = -face;
    }
    uint32_t indices[3];
    for (int j = 0; j < 3; ++j) {
      indices[j] = out.mesh.add_vert(positions[j]);
      out.mesh.custom_normals.push_back(length_sq(normals[j]) > 0.5f ? normals[j] : face);
      if (host_uv) out.host_uv.push_back(corners[j]->host);
    }
    out.mesh.add_face(indices, 3, uvs, slot);
  }
}
}  // namespace

std::vector<Patch> project(const Projector &p, const std::vector<Target> &targets) {
  if (!usable(p)) return {};
  const Mat4 inverse = p.world.inverse();
  if (!usable(inverse)) return {};
  const float radius = p.mode >= 2 ? radius_of(targets, inverse, p.mode) : 1.0f;
  if (radius <= 0) return {};
  std::vector<Surface> surfaces;
  gather(surfaces, targets, p, inverse, radius);
  const float anchor = p.mode == 1 ? center_depth(surfaces) : 0;
  Coverage coverage(surfaces);
  std::vector<Patch> result(targets.size());
  std::vector<int> host_uv(targets.size(), -1);
  for (size_t i = 0; i < surfaces.size(); ++i) {
    const Surface &surface = surfaces[i];
    if (!surface.receives) continue;
    const Target &target = targets[surface.target];
    int &has_uv = host_uv[surface.target];
    if (has_uv < 0) has_uv = usable_uv(*target.mesh);
    Patch &out = result[surface.target];
    out.id = target.id;
    auto parts = p.first ? first_hit(surfaces, i, coverage, p.depth * 1e-6f)
                         : std::vector<Polygon>{surface.poly};
    for (Polygon &part : parts) {
      if (p.mode == 1) {
        conform(part, p, anchor);
        part = crop(std::move(part));
      }
      emit(out, p, part, surface.slot, has_uv != 0);
    }
  }
  result.erase(std::remove_if(result.begin(), result.end(), [](const Patch &p) {
    return !p.mesh.face_count();
  }), result.end());
  return result;
}

int recommend(const Target &target) {
  if (!target.mesh || !usable(*target.mesh) || !usable(target.world)) return 0;
  const Mesh &mesh = *target.mesh;
  AABB bounds;
  for (uint32_t i : mesh.corner_verts) bounds.add(mesh.positions[i]);
  if (!bounds.valid()) return 0;
  const Vec3 center = bounds.center(), extent = bounds.extent();
  const float radius = std::max(extent.x, extent.z);
  if (radius <= 0 || std::min({extent.x, extent.y, extent.z}) < radius * 1e-5f) return 0;
  float min_sphere = std::numeric_limits<float>::max(), max_sphere = 0;
  float min_ring = min_sphere, max_ring = 0;
  for (uint32_t i : mesh.corner_verts) {
    Vec3 point = mesh.positions[i] - center;
    const float sphere = length(point), ring = std::hypot(point.x, point.z);
    min_sphere = std::min(min_sphere, sphere);
    max_sphere = std::max(max_sphere, sphere);
    if (ring > radius * 1e-5f) min_ring = std::min(min_ring, ring);
    max_ring = std::max(max_ring, ring);
  }
  // Equal-height cylinders also have equidistant rim vertices. Check the rings first.
  if (min_ring > max_ring * 0.95f && mesh.vert_count() > 8) return 2;
  if (min_sphere > max_sphere * 0.95f && std::fabs(extent.y - radius) < radius * 0.1f &&
      mesh.vert_count() > 8) return 3;
  return 1;
}
}  // namespace bl::decal
