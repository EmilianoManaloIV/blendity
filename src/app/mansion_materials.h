// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../editor/ll125/mansion_sender.h"
#include "../editor/livelink.h"
#include "../scene/scene.h"

namespace bl::mansion {
// Only the two unmodified default assignments are supported. The key comes
// from the exporter's sent snapshot, never from the receiver or fixture.
inline std::string sender_materials(Scene &scene, const livelink::Link &link,
                                    const std::string &nonce_id, const std::string &base) {
  std::string text = "sender-slots-v1 " + nonce_id + " " + base + "\n";
  for (int id : {10, 11}) {
    auto *owner = scene.find(id);
    require(owner && owner->active, "missing material owner");
    auto *renderer = owner->mesh_renderer();
    auto *mesh = owner->evaluated_mesh(0);
    require(renderer && renderer->enabled && renderer->show_in_renders && renderer->materials.empty() &&
            renderer->material(0) == default_material() && mesh && mesh->material_count() == 1 &&
            mesh->face_count() > 0, "unexpected source assignment");
    for (size_t f = 0; f < mesh->face_count(); ++f)
      require(mesh->material_of(f) == 0, "unexpected material slot");
    const auto triangles = mesh->tessellation().size() / 4;
    uint64_t stamp = 0;
    const int key = link.capture_default_slot(owner->id, stamp);
    require(key > 0 && triangles > 0, "unbound source material");
    text += std::to_string(owner->id) + " " + std::to_string(mesh->material_of(0)) + " " +
            std::to_string(key) + " " + std::to_string(triangles) + " default " + std::to_string(stamp) + "\n";
  }
  return text;
}
}  // namespace bl::mansion
