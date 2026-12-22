// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace bl {
struct Mesh;
struct BlockoutSurface;
namespace blockout { struct Faces; }

// Called once on the completed worker mesh after assigning UVs and material slots.
void blockout_transitions(Mesh &mesh, const blockout::Faces &faces, const BlockoutSurface &surface);
}  // namespace bl
