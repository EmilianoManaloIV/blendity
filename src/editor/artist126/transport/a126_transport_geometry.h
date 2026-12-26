// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <memory>

namespace bl { struct Mesh; }

namespace bl::artist126::transport {

enum class MeshMode { Simplified, LastAccurate, Full };
enum class MeshDelivery { Skip, Proxy, AccuratePreview, Exact };

MeshDelivery mesh_delivery(MeshMode mode, bool editing, bool previews);

// Background only. Return a standalone display proxy within face_target, or
// null if simplification cannot retain usable geometry and material slots.
// Never publish the returned Mesh as a final or edit the original Mesh.
std::unique_ptr<Mesh> simplify_mesh(const Mesh &mesh, size_t face_target);

}  // namespace bl::artist126::transport
