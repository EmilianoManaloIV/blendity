// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_changes.h"

#include <limits>

namespace bl::artist126::mesh {

bool Layout::matches(const Mesh &m) const {
  if (verts_ != m.vert_count() || faces_ != m.face_offsets || corners_ != m.corner_verts ||
      materials_ != m.face_material || groups_ != m.face_group || seams_ != m.seams ||
      sharp_edges_ != m.sharp_edges || loose_edges_ != m.loose_edges || face_smooth_ != m.face_smooth ||
      smooth_ != m.smooth || seams_sharp_ != m.seams_sharp || smooth_angle_ != m.smooth_angle ||
      !same_data(uv0_, m.uvs) || !same_data(normals_, m.custom_normals)) return false;

  const ColorAttribute *colors = m.render_colors();
  return colors ? color_domain_ == colors->domain && same_data(colors_, colors->rgba) : colors_.empty();
}

void Layout::capture(const Mesh &m) {
  verts_ = m.vert_count();
  faces_ = m.face_offsets;
  corners_ = m.corner_verts;
  materials_ = m.face_material;
  groups_ = m.face_group;
  seams_ = m.seams;
  sharp_edges_ = m.sharp_edges;
  loose_edges_ = m.loose_edges;
  face_smooth_ = m.face_smooth;
  smooth_ = m.smooth;
  seams_sharp_ = m.seams_sharp;
  smooth_angle_ = m.smooth_angle;
  uv0_ = m.uvs;
  normals_ = m.custom_normals;
  const ColorAttribute *colors = m.render_colors();
  if (colors) {
    color_domain_ = colors->domain;
    colors_ = colors->rgba;
  }
  else colors_.clear();
}

bool valid_geometry(const Mesh &m) {
  if (m.face_offsets.empty() || m.face_offsets.front() != 0 || m.face_offsets.back() != m.corner_count() ||
      !finite_bits(m.smooth_angle)) return false;

  for (size_t f = 0; f < m.face_count(); ++f) {
    const uint32_t first = m.face_offsets[f], end = m.face_offsets[f + 1];
    if (end < first || end - first < 3 || end > m.corner_count()) return false;
  }
  for (uint32_t v : m.corner_verts)
    if (v >= m.vert_count()) return false;

  for (const Vec3 &p : m.positions)
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return false;

  if (!m.face_material.empty() && m.face_material.size() != m.face_count()) return false;
  for (int32_t slot : m.face_material)
    if (slot < 0 || slot == std::numeric_limits<int32_t>::max()) return false;

  if (!m.custom_normals.empty() && m.custom_normals.size() != m.vert_count()) return false;
  for (const Vec3 &n : m.custom_normals)
    if (!finite_bits(n.x) || !finite_bits(n.y) || !finite_bits(n.z)) return false;

  return true;
}

}  // namespace bl::artist126::mesh
