// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "mesh.h"

namespace bl::meshops {
/* Signed local distance along the selected patch normal. Only positions change.
 * Supports a free patch or a cap with a ring of convex planar walls. Refuses
 * ambiguous constraints and possible contact without modifying the mesh. */
bool offset_face(Mesh &m, const std::vector<uint8_t> &selection, float distance, std::string *error);
}  // namespace bl::meshops
