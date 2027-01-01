// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "blockout_object.h"

namespace bl {
// A linked group has no surface of its own. Its children still enter the
// parent's CSG build, even while only the editable mesh is visible.
inline bool blockout_partition_group(const GameObject &g) {
  return g.blockout_peer && !g.mesh_filter() && !g.get<Blockout>() && !g.get<BlockoutPiece>() &&
         !g.children.empty() && blockout_of_piece(g);
}

bool partition_blockout_surface(GameObject &owner, MeshPtr &mesh, blockout::Faces &faces,
                                const std::vector<std::string> &slots, std::string &error);
}  // namespace bl
