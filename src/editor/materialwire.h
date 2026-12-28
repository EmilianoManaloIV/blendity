// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "artist126/material/a126_material_effects.h"
#include "../scene/scene.h"

namespace bl::artist126::material {

inline bool transferable(const MeshRenderer *renderer) {
  if (renderer)
    for (const auto &m : renderer->materials)
      if (m && m->live_link_token().empty()) return false;
  return true;
}

// The worker has a UV chart only. Do not ask for permission to bake a route it cannot run.
inline bool can_bake_uv(const Material &m) {
  return m.procedural && !m.mapping && !m.axis_mode && !m.wrap && !m.vertex_color &&
         m.metallic_map.empty() && m.roughness_map.empty() && m.normal_map.empty() && m.emission_map.empty();
}

}  // namespace bl::artist126::material
