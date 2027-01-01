// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "mesh.h"
#include "reference_identity.h"

#include <optional>

namespace bl {
struct Json;
}

namespace bl::reference_geometry {

// Adapter rows use Blendity axes and metres. Pass this full matrix to reference_identity::identify.
std::optional<Mat4> read_world(const Json &row);

struct Geometry {
  reference_identity::Placement placement;
  MeshPtr mesh;  // Evaluated local triangles for the default neutral renderer.
};

// Use the identified placement from the same row. A failed row must not replace a previous copy.
std::optional<Geometry> extract(const reference_identity::Placement &placement, const Json &row);

}  // namespace bl::reference_geometry
