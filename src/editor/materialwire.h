// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "artist126/material/a126_material_effects.h"
#include "../scene/scene.h"
#include <algorithm>

namespace bl::artist126::material {

// The link's standard surface has no refraction. An alpha of one is the
// default for a dielectric, but would make the receiver hide everything behind it.
inline MaterialPtr glass_for_link(const MaterialPtr &source, const MaterialPtr &surface) {
  if (source->surface != int(MaterialSurface::Glass)) return surface;
  auto glass = std::make_shared<Material>(*surface);
  glass->surface = int(MaterialSurface::Transparent);
  // Preserve authored opacity. A procedural bake already carries it in the map.
  if (source->alpha == 1.0f)
    glass->alpha = 0.15f + 0.65f * std::clamp(source->roughness, 0.f, 1.f);
  return glass;
}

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
