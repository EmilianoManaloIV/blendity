// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_geometry.h"

#include "../core/json.h"

#include <cfloat>
#include <utility>

namespace bl::reference_geometry {
namespace {

bool scalar(const Json &value, float &out)
{
  if (value.type != Json::Num || !finite_bits(value.num) || value.num < -FLT_MAX || value.num > FLT_MAX)
    return false;
  out = static_cast<float>(value.num);
  return true;
}

bool read_positions(const Json &values, const Mat4 &world, Mesh &mesh)
{
  if (values.size() < 9 || values.size() % 3 || values.size() / 3 > UINT32_MAX) return false;
  mesh.positions.reserve(values.size() / 3);
  for (size_t i = 0; i < values.size(); i += 3) {
    Vec3 p;
    if (!scalar(values[i], p.x) || !scalar(values[i + 1], p.y) || !scalar(values[i + 2], p.z)) return false;
    const Vec3 placed = world.point(p);
    if (!finite_bits(placed.x) || !finite_bits(placed.y) || !finite_bits(placed.z)) return false;
    mesh.positions.push_back(p);
  }
  return true;
}

bool read_triangles(const Json &values, Mesh &mesh)
{
  if (!values.size() || values.size() % 3 || values.size() > UINT32_MAX) return false;
  mesh.corner_verts.reserve(values.size());
  mesh.face_offsets.reserve(1 + values.size() / 3);
  for (const Json &value : values.arr) {
    if (value.type != Json::Num || !finite_bits(value.num) || value.num < 0 ||
        value.num >= static_cast<double>(mesh.positions.size())) return false;
    const auto index = static_cast<uint32_t>(value.num);
    if (index != value.num) return false;
    mesh.corner_verts.push_back(index);
    const auto count = static_cast<uint32_t>(mesh.corner_verts.size());
    if (count % 3 != 0) continue;
    const auto a = mesh.corner_verts[count - 3], b = mesh.corner_verts[count - 2];
    if (a == b || a == index || b == index) return false;
    mesh.face_offsets.push_back(count);
  }
  return true;
}

}  // namespace

std::optional<Mat4> read_world(const Json &row)
{
  const Json &values = row["world"];
  if (values.size() != 16) return std::nullopt;
  Mat4 world;
  for (size_t i = 0; i < 16; ++i)
    if (!scalar(values[i], world.m[i])) return std::nullopt;
  if (values[3].num != 0 || values[7].num != 0 || values[11].num != 0 || values[15].num != 1)
    return std::nullopt;
  return world;
}

std::optional<Geometry> extract(const reference_identity::Placement &placement, const Json &row)
{
  const auto world = read_world(row);
  if (!world || placement.placement.empty() || placement.mesh.empty()) return std::nullopt;
  for (size_t i = 0; i < 16; ++i)
    if (!finite_bits(placement.world.m[i]) || placement.world.m[i] != world->m[i]) return std::nullopt;

  // Build only the geometry domains. A snapshot import would also bring in engine attributes.
  auto mesh = std::make_shared<Mesh>();
  if (!read_positions(row["positions"], *world, *mesh) || !read_triangles(row["triangles"], *mesh))
    return std::nullopt;
  return Geometry{placement, std::move(mesh)};
}

}  // namespace bl::reference_geometry
