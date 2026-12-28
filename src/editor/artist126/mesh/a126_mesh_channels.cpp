// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_channels.h"

#include "../../../../extern/mikktspace_shim.hh"

#include <limits>

namespace bl::artist126::mesh {
namespace {

bool finite(Vec2 uv) { return finite_bits(uv.x) && finite_bits(uv.y); }
bool finite(Vec3 p) { return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z); }

bool finite_uvs(const std::vector<Vec2> &uv) {
  for (Vec2 v : uv)
    if (!finite(v)) return false;
  return true;
}

struct MikkTriangles {
  const Mesh &mesh;
  const std::vector<Vec3> &normals;
  const std::vector<uint32_t> &corners;
  std::vector<Vec4> &frames;

  bool has_uv() const { return true; }
  int GetNumFaces() { return int(corners.size() / 3); }
  int GetNumVerticesOfFace(int) { return 3; }
  uint32_t corner(int f, int v) const { return corners[size_t(f) * 3 + v]; }
  mikk::float3 GetPosition(int f, int v) {
    const Vec3 p = mesh.positions[mesh.corner_verts[corner(f, v)]];
    return mikk::float3(p.x, p.y, p.z);
  }
  mikk::float3 GetNormal(int f, int v) {
    const Vec3 n = normals[corner(f, v)];
    return mikk::float3(n.x, n.y, n.z);
  }
  mikk::float3 GetTexCoord(int f, int v) {
    const Vec2 uv = mesh.uvs[corner(f, v)];
    return mikk::float3(uv.x, uv.y, 1.0f);
  }
  void SetTangentSpace(int f, int v, mikk::float3 t, bool orient) {
    frames[size_t(f) * 3 + v] = Vec4(t.x, t.y, t.z, orient ? 1.0f : -1.0f);
  }
};

Vec3 fallback_tangent(Vec3 n) {
  const Vec3 axis = std::fabs(n.x) < 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
  return normalize(axis - n * dot(axis, n));
}

}  // namespace

bool valid_corner_uv(const Mesh &m, const std::vector<Vec2> *uv1) {
  if (!m.uvs.empty() && (!m.has_uvs() || !finite_uvs(m.uvs))) return false;
  return !uv1 || (uv1->size() == m.corner_count() && finite_uvs(*uv1));
}

bool valid_baked_uv(const Mesh &m, const RenderMesh &rm, const std::vector<Vec2> &baked_uv) {
  if (m.face_offsets.empty() || baked_uv.empty() || baked_uv.size() != rm.tri_corner.size() ||
      baked_uv.size() % 3 != 0 || rm.tri_face.size() != baked_uv.size() / 3) return false;

  for (size_t i = 0; i < baked_uv.size(); ++i) {
    const size_t f = rm.tri_face[i / 3], c = rm.tri_corner[i];
    if (f >= m.face_count() || c >= m.corner_count() || !finite(baked_uv[i])) return false;
    if (c < m.face_offsets[f] || c >= m.face_offsets[f + 1]) return false;
  }
  return true;
}

std::vector<Vec4> triangle_tangents(const Mesh &m, const std::vector<Vec3> &normals,
                                    const std::vector<uint32_t> &corners) {
  if (!m.has_uvs() || normals.size() != m.corner_count() || corners.empty() ||
      corners.size() % 3 != 0 || corners.size() > size_t(std::numeric_limits<int>::max())) return {};
  for (uint32_t c : corners) {
    if (c >= m.corner_count() || m.corner_verts[c] >= m.vert_count()) return {};
    if (!finite(m.positions[m.corner_verts[c]]) || !finite(normals[c]) || !finite(m.uvs[c])) return {};
  }

  std::vector<Vec4> result(corners.size());
  MikkTriangles adapter{m, normals, corners, result};
  mikk::Mikktspace<MikkTriangles> mikk(adapter);
  mikk.genTangSpace();
  for (size_t i = 0; i < result.size(); ++i) {
    const Vec4 t = result[i];
    const Vec3 n = normalize(normals[corners[i]]);
    // MikkTSpace can return its default axis for a collapsed UV triangle.
    const Vec3 projected = t.xyz() - n * dot(t.xyz(), n);
    const float len = length_sq(projected);
    const Vec3 tangent = finite_bits(len) && len >= 1e-10f ? projected / std::sqrt(len) : fallback_tangent(n);
    result[i] = Vec4(tangent, t.w < 0.0f ? -1.0f : 1.0f);
  }
  return result;
}

}  // namespace bl::artist126::mesh
