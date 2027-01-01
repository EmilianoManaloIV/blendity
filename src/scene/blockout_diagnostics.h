// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "blockout_protection.h"
#include "blockout_partition.h"
#include <unordered_map>

namespace bl::seam {

// Scan the union. Either half of a partition in isolation has open edges by
// design. These are advisory counts, as a room can be intentionally open.
inline std::string scan(const GameObject &owner, bool full = true) {
  std::unordered_map<uint64_t, size_t> counts;
  std::unordered_set<uint64_t> seen;
  size_t overlaps = 0, open = 0, blocked = 0;
  std::vector<std::pair<Vec3,Vec3>> openings;
  const auto local = owner.world_matrix().inverse();
  if (full) {
    std::vector<const GameObject *> pieces;
    blockout_piece_objects(owner, pieces);
    for (const auto *peer : owner.children) {
      if (!owner.scene || !peer->active || !peer->blockout_peer || !peer->get<Protection>()) continue;
      const auto *group = owner.scene->find(peer->blockout_peer);
      if (group && !group->active && blockout_partition_group(*group)) blockout_piece_objects(*group, pieces);
    }
    for (auto *piece : pieces) {
      const auto *bp = piece->get<BlockoutPiece>();
      if (!bp || !bp->enabled || !bp->opening || bp->style) continue;
      const auto frame = local * piece->world_matrix() * bp->shape_offset();
      const float depth = bp->box_size().z * 0.49f;
      openings.emplace_back(frame.point(Vec3(0,0,-depth)), frame.point(Vec3(0,0,depth)));
    }
  }
  std::vector<const GameObject *> surfaces{&owner};
  for (auto *child : owner.children)
    if (child->blockout_peer && child->active && child->get<Protection>()) surfaces.push_back(child);
  std::vector<bool> hit(openings.size(), false);
  for (const auto *obj : surfaces) {
    const auto *filter = obj->mesh_filter();
    if (!filter || !filter->mesh || !readable(*filter->mesh)) return "Incomplete seam geometry";
    const auto &m = *filter->mesh;
    const Mat4 frame = obj == &owner ? Mat4::identity() : local * obj->world_matrix();
    auto pos = [&](size_t c){ return frame.point(m.positions[m.corner_verts[c]]); };
    for (size_t f = 0; f < m.face_count(); ++f) {
      size_t start = m.face_offsets[f], end = m.face_offsets[f+1];
      uint64_t shape = 0;
      for (size_t c = start; c < end; ++c) {
        auto k = edge(position(pos(c)), position(pos(c+1 == end ? start : c+1)));
        ++counts[k];
        shape += k;
      }
      if (!seen.insert(shape).second) ++overlaps;
      for (size_t j = 0; j < openings.size(); ++j) {
        if (hit[j]) continue;
        const auto &line = openings[j];
        const Ray ray{line.first, line.second - line.first};
        for (size_t c = start+1; c+1 < end; ++c) {
          const float t = ray_triangle(ray, pos(start), pos(c), pos(c+1));
          if (t > 0 && t < 1) { ++blocked; hit[j] = true; break; }
        }
      }
    }
  }
  for (const auto &item : counts) open += item.second == 1;
  return std::to_string(open) + " open edges, " + std::to_string(overlaps) + " duplicate faces" +
         (full ? ", " + std::to_string(blocked) + " blocked opening centers" : "");
}

}  // namespace bl::seam
