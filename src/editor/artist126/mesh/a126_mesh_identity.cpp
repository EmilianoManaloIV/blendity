// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_mesh_identity.h"

namespace bl::artist126::mesh {

Parity parity_of(const Mat4 &world) {
  for (float v : world.m)
    if (!finite_bits(v)) return Parity::Invalid;

  // Promoting first keeps the determinant in range even for extreme finite float scales.
  const double a = world.at(0, 0), b = world.at(0, 1), c = world.at(0, 2);
  const double d = world.at(1, 0), e = world.at(1, 1), f = world.at(1, 2);
  const double g = world.at(2, 0), h = world.at(2, 1), i = world.at(2, 2);
  const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
  if (det == 0.0) return Parity::Singular;
  return det < 0.0 ? Parity::Mirrored : Parity::Regular;
}

Revision revision_of(uint64_t object, const Mesh &mesh, const Mat4 &world) {
  return {object, mesh.uid.v, mesh.version, mesh.deform_version, mesh.looks, parity_of(world)};
}

bool same_revision(const Revision &a, const Revision &b) {
  return a.object == b.object && a.mesh == b.mesh && a.version == b.version &&
         a.deform == b.deform && a.looks == b.looks && a.parity == b.parity;
}

}  // namespace bl::artist126::mesh
