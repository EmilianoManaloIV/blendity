// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../src/scene/mesh.h"
#include <istream>

namespace bl::ac123 {
// Two checked door meshes from 0933. Integer millimetres on disk.
inline MeshPtr read_stress_door(std::istream &in) {
  unsigned vertices, faces;
  if (!(in >> vertices >> faces) || vertices < 3 || vertices > 4096 || !faces || faces > 8192) return {};
  auto mesh = std::make_shared<Mesh>();
  for (unsigned i = 0; i < vertices; ++i) {
    int x, y, z;
    if (!(in >> x >> y >> z)) return {};
    mesh->add_vert(Vec3(float(x), float(y), float(z)) * 0.001f);
  }
  for (unsigned i = 0; i < faces; ++i) {
    uint32_t a, b, c;
    if (!(in >> a >> b >> c) || a >= vertices || b >= vertices || c >= vertices ||
        a == b || b == c || a == c) return {};
    mesh->add_face({a, b, c});
  }
  return mesh;
}
}  // namespace bl::ac123
