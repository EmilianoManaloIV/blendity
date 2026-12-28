// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../scene/mesh.h"

namespace bl::artist126::mesh {

enum class Parity { Invalid, Singular, Regular, Mirrored };

/* World-space parity is independent of the local-space GLB handedness conversion. */
Parity parity_of(const Mat4 &world);

struct Revision {
  uint64_t object = 0;
  uint64_t mesh = 0;
  uint64_t version = 0;
  uint64_t deform = 0;
  uint64_t looks = 0;
  Parity parity = Parity::Invalid;
};

Revision revision_of(uint64_t object, const Mesh &mesh, const Mat4 &world);
bool same_revision(const Revision &a, const Revision &b);

}  // namespace bl::artist126::mesh
