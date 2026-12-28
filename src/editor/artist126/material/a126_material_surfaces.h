// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "a126_material_finite.h"

#include "../../../scene/mesh.h"
#include "../../../scene/scene.h"

namespace bl::artist126::material {

// A generated surface has one UV per corner and a valid renderer binding per face.
// Empty face slots and an empty renderer both carry the editor's implicit slot zero.
inline bool valid_blockout_surface(const Mesh &mesh, size_t renderer_slots) {
  if (mesh.face_offsets.empty() || mesh.face_offsets.front() != 0 ||
      mesh.face_offsets.back() != mesh.corner_count() || mesh.uvs.size() != mesh.corner_count())
    return false;

  const size_t faces = mesh.face_count();
  if (!mesh.face_material.empty() && mesh.face_material.size() != faces) return false;
  const size_t slots = renderer_slots == 0 ? 1 : renderer_slots;
  for (size_t face = 0; face < faces; ++face) {
    const size_t begin = mesh.face_offsets[face], end = mesh.face_offsets[face + 1];
    if (end < begin || end - begin < 3 || end > mesh.corner_count()) return false;
    const int slot = mesh.face_material.empty() ? 0 : mesh.face_material[face];
    if (slot < 0 || static_cast<size_t>(slot) >= slots) return false;
  }
  for (size_t corner = 0; corner < mesh.corner_count(); ++corner) {
    const Vec2 &uv = mesh.uvs[corner];
    if (mesh.corner_verts[corner] >= mesh.vert_count() ||
        !finite_input(uv.x) || !finite_input(uv.y)) return false;
  }
  return true;
}

inline bool valid_blockout_surface(const Mesh *mesh, const MeshRenderer *renderer) {
  return mesh && renderer && valid_blockout_surface(*mesh, renderer->materials.size());
}

}  // namespace bl::artist126::material
