// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../scene/mesh.h"

#include <cstring>

namespace bl::artist126::mesh {

template<class T> bool same_data(const std::vector<T> &a, const std::vector<T> &b) {
  return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

/* The fields consumed by a full snapshot and by topology_serial(). Position and
 * lightmap channels are compared separately. The layout owns its data, so it can
 * be checked after both copy-on-write and in-place editing. */
struct Layout {
  bool matches(const Mesh &mesh) const;
  void capture(const Mesh &mesh);

 private:
  size_t verts_ = 0;
  std::vector<uint32_t> faces_, corners_;
  std::vector<int32_t> materials_, groups_;
  std::vector<uint64_t> seams_, sharp_edges_, loose_edges_;
  std::vector<uint8_t> face_smooth_;
  std::vector<Vec2> uv0_;
  std::vector<Vec3> normals_;
  std::vector<Vec4> colors_;
  ColorAttribute::Domain color_domain_ = ColorAttribute::Domain::Point;
  bool smooth_ = false, seams_sharp_ = false;
  float smooth_angle_ = 180.0f;
};

bool valid_geometry(const Mesh &mesh);

}  // namespace bl::artist126::mesh
