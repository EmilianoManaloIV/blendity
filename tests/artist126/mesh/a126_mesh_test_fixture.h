// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../test_common.h"

namespace a126_mesh_tests {

// Two triangles share an edge in geometry but sample mirrored checker charts.
inline Mesh checker_wall(bool folded = false) {
  Mesh m;
  m.positions = {{0, 0, 0}, {2, 0, 0}, {0, 1, 0}, {2, 1, folded ? 1.0f : 0.0f}};
  m.add_face({0, 1, 2});
  m.add_face({1, 3, 2});
  m.face_material = {0, 1};
  m.uvs = {{0, 0}, {1, 0}, {0, 1}, {0.75f, 0.25f}, {0.75f, 0.75f}, {1.25f, 0.75f}};
  m.set_seam(1, 2, true);
  return m;
}

inline std::vector<Vec2> lightmap_chart() {
  return {{0.125f, 0.125f}, {0.375f, 0.125f}, {0.125f, 0.375f},
          {0.625f, 0.625f}, {0.875f, 0.625f}, {0.625f, 0.875f}};
}

}  // namespace a126_mesh_tests
