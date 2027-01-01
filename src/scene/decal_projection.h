// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mesh.h"
#include <string>
namespace bl::decal {
struct Target { const Mesh *mesh; Mat4 world; uint64_t id; };
struct Projector {
  Mat4 world;
  int mode=0; // 0 planar 1 conform 2 cylinder 3 sphere
  float width=1, height=1, depth=1, angle=85, offset=0.002f;
  bool first=true, backfaces=false;
};
struct Patch {
  uint64_t id=0;
  Mesh mesh; // world-space triangles, decal UVs, face_material from host
  std::vector<Vec2> host_uv; // parallel to corners
};
std::vector<Patch> project(const Projector &, const std::vector<Target> &);
int recommend(const Target &);
}
