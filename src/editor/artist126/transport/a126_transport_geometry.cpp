// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_transport_geometry.h"

#include "../../../scene/mesh.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bl::artist126::transport {
namespace {

struct Bounds {
  double low[3], high[3];
};

bool geometry_bounds(const Mesh &source, Bounds &bounds) {
  if (source.positions.empty() || source.face_offsets.size() < 2 || source.face_offsets.front() != 0 ||
      source.face_offsets.back() != source.corner_verts.size() ||
      source.corner_verts.size() >= std::numeric_limits<uint32_t>::max() ||
      source.positions.size() >= std::numeric_limits<uint32_t>::max()) return false;
  const size_t faces = source.face_count();
  if ((!source.uvs.empty() && source.uvs.size() != source.corner_verts.size()) ||
      (!source.face_material.empty() && source.face_material.size() != faces) ||
      (!source.face_group.empty() && source.face_group.size() != faces) ||
      (!source.face_smooth.empty() && source.face_smooth.size() != faces)) return false;
  for (int axis = 0; axis < 3; ++axis) {
    bounds.low[axis] = std::numeric_limits<double>::infinity();
    bounds.high[axis] = -bounds.low[axis];
  }
  for (const Vec3 &position : source.positions) {
    for (int axis = 0; axis < 3; ++axis) {
      const double value = position[axis];
      if (!std::isfinite(value)) return false;
      bounds.low[axis] = std::min(bounds.low[axis], value);
      bounds.high[axis] = std::max(bounds.high[axis], value);
    }
  }
  for (size_t face = 0; face < faces; ++face) {
    const size_t first = source.face_offsets[face], last = source.face_offsets[face + 1];
    if (first > last || last > source.corner_verts.size() || last - first < 3) return false;
  }
  for (uint32_t vertex : source.corner_verts) {
    if (vertex >= source.positions.size()) return false;
  }
  for (const Vec2 &uv : source.uvs) {
    if (!std::isfinite(uv.x) || !std::isfinite(uv.y)) return false;
  }
  return true;
}

uint32_t cell_key(const Vec3 &point, const Bounds &bounds, double grid_scale, uint32_t resolution) {
  uint32_t cell[3];
  for (int axis = 0; axis < 3; ++axis) {
    cell[axis] = std::min(static_cast<uint32_t>((point[axis] - bounds.low[axis]) * grid_scale), resolution - 1);
  }
  return (cell[2] * resolution + cell[1]) * resolution + cell[0];
}

bool has_area(const std::vector<Vec3> &positions, const std::vector<uint32_t> &cluster,
              const Mesh &source, const std::vector<uint32_t> &corners) {
  const auto position = [&](uint32_t c) -> const Vec3 & { return positions[cluster[source.corner_verts[c]]]; };
  const Vec3 &origin = position(corners.front());
  double sum[3] = {};
  for (size_t index = 1; index + 1 < corners.size(); ++index) {
    const Vec3 &a = position(corners[index]), &b = position(corners[index + 1]);
    for (int axis = 0; axis < 3; ++axis) {
      const int i = (axis + 1) % 3, j = (axis + 2) % 3;
      sum[axis] += (double(a[i]) - origin[i]) * (double(b[j]) - origin[j]) -
                   (double(a[j]) - origin[j]) * (double(b[i]) - origin[i]);
    }
  }
  return sum[0] != 0 || sum[1] != 0 || sum[2] != 0;
}

bool clustered_corners(const Mesh &source, const std::vector<uint32_t> &cluster,
                       size_t face, std::vector<size_t> &seen, std::vector<uint32_t> &corners) {
  corners.clear();
  const uint32_t first = source.face_offsets[face], last = source.face_offsets[face + 1];
  for (uint32_t corner = first; corner < last; ++corner) {
    const uint32_t cell = cluster[source.corner_verts[corner]];
    if (!corners.empty() && cell == cluster[source.corner_verts[corners.back()]]) continue;
    if (seen[cell] == face + 1) {
      if (cell == cluster[source.corner_verts[first]] && corner + 1 == last) continue;
      return false;
    }
    seen[cell] = face + 1;
    corners.push_back(corner);
  }
  return corners.size() >= 3;
}

std::unique_ptr<Mesh> cluster_mesh(const Mesh &source, const Bounds &bounds, double extent,
                                   uint32_t resolution, size_t face_target) {
  std::unordered_map<uint32_t, uint32_t> cells;
  std::vector<uint32_t> cluster(source.positions.size());
  std::vector<Vec3> representatives;
  const double scale = resolution / extent;
  for (size_t i = 0; i < source.positions.size(); ++i) {
    const auto result = cells.emplace(cell_key(source.positions[i], bounds, scale, resolution),
                                      static_cast<uint32_t>(representatives.size()));
    if (result.second) representatives.push_back(source.positions[i]);
    cluster[i] = result.first->second;
  }

  auto proxy = std::make_unique<Mesh>();
  proxy->name = source.name;
  proxy->smooth = source.smooth;
  proxy->smooth_angle = source.smooth_angle;
  proxy->seams_sharp = source.seams_sharp;

  constexpr auto missing = std::numeric_limits<uint32_t>::max();
  std::vector<uint32_t> vertices(representatives.size(), missing);
  std::vector<size_t> seen(representatives.size());
  std::vector<uint32_t> corners;
  std::unordered_set<int32_t> source_materials, retained_materials;
  for (size_t face = 0; face < source.face_count(); ++face) {
    if (!source.face_group.empty() && source.face_group[face] < 0) continue;
    const int32_t material = source.face_material.empty() ? 0 : source.face_material[face];
    source_materials.insert(material);
    if (!clustered_corners(source, cluster, face, seen, corners) ||
        !has_area(representatives, cluster, source, corners)) continue;
    if (proxy->face_count() == face_target) return {};
    retained_materials.insert(material);
    for (uint32_t corner : corners) {
      const uint32_t cell = cluster[source.corner_verts[corner]];
      if (vertices[cell] == missing) {
        vertices[cell] = static_cast<uint32_t>(proxy->positions.size());
        proxy->positions.push_back(representatives[cell]);
      }
      proxy->corner_verts.push_back(vertices[cell]);
      if (!source.uvs.empty()) proxy->uvs.push_back(source.uvs[corner]);
    }
    proxy->face_offsets.push_back(static_cast<uint32_t>(proxy->corner_verts.size()));
    if (!source.face_material.empty()) proxy->face_material.push_back(material);
    if (!source.face_smooth.empty()) proxy->face_smooth.push_back(source.face_smooth[face]);
  }
  if (!proxy->face_count() || source_materials.size() != retained_materials.size()) return {};

  const auto remap_edges = [&](const std::vector<uint64_t> &edges, std::vector<uint64_t> &out) {
    for (uint64_t edge : edges) {
      const auto first = static_cast<uint32_t>(edge >> 32), last = static_cast<uint32_t>(edge);
      if (first >= cluster.size() || last >= cluster.size()) continue;
      const uint32_t a = vertices[cluster[first]], b = vertices[cluster[last]];
      if (a == missing || b == missing || a == b) continue;
      out.push_back((uint64_t(std::min(a, b)) << 32) | std::max(a, b));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
  };
  remap_edges(source.seams, proxy->seams);
  remap_edges(source.sharp_edges, proxy->sharp_edges);
  return proxy;
}

}  // namespace

MeshDelivery mesh_delivery(MeshMode mode, bool editing, bool previews) {
  if (!editing) return MeshDelivery::Exact;
  if (!previews) return MeshDelivery::Skip;
  switch (mode) {
    case MeshMode::Simplified: return MeshDelivery::Proxy;
    case MeshMode::LastAccurate: return MeshDelivery::Skip;
    case MeshMode::Full: return MeshDelivery::AccuratePreview;
  }
  return MeshDelivery::Skip;
}

std::unique_ptr<Mesh> simplify_mesh(const Mesh &mesh, size_t face_target) {
  if (!face_target || mesh.face_offsets.empty() || mesh.face_count() <= face_target) return {};
  Bounds bounds{};
  if (!geometry_bounds(mesh, bounds)) return {};
  double extent = 0;
  for (int axis = 0; axis < 3; ++axis) extent = std::max(extent, bounds.high[axis] - bounds.low[axis]);
  if (extent <= 0) return {};

  // Two bounded retries cover dense surfaces and lighter, seam-heavy proxies.
  const auto start = static_cast<uint32_t>(std::clamp(std::sqrt(double(face_target) * 0.5), 2.0, 128.0));
  const uint32_t resolutions[] = {start, std::max(2u, start / 2), std::min(128u, start * 2)};
  uint32_t previous = 0;
  for (uint32_t resolution : resolutions) {
    if (resolution == previous) continue;
    previous = resolution;
    if (auto proxy = cluster_mesh(mesh, bounds, extent, resolution, face_target)) return proxy;
  }
  return {};
}

}  // namespace bl::artist126::transport
