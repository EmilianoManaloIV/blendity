// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../scene/mesh.h"

namespace bl::artist126::mesh {

/* UV0 comes from Mesh; optional UV1 belongs to the same polygon corners. */
bool valid_corner_uv(const Mesh &mesh, const std::vector<Vec2> *uv1);

/* A baked lightmap can split a polygon corner across triangles. Validate the
 * triangulated addresses and UVs while keeping the original per-triangle data. */
bool valid_baked_uv(const Mesh &mesh, const RenderMesh &render, const std::vector<Vec2> &baked_uv);

/* MikkTSpace output in the prepared mesh's UV convention. Use the actual
 * exported triangle corners with their split normals. The result follows
 * tri_corners, even when the same source corner has two different frames.
 * glTF's V flip negates the bitangent sign when writing the attribute. */
std::vector<Vec4> triangle_tangents(const Mesh &mesh, const std::vector<Vec3> &corner_normals,
                                    const std::vector<uint32_t> &tri_corners);

}  // namespace bl::artist126::mesh
