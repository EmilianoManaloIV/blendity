// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../scene/decal_projection.h"
#include "image.h"
#include <array>

namespace bl::decal {
using Maps = std::array<Bitmap, 8>;  // color, opacity, normal, roughness, metallic, AO, height, emission

// An empty result means the UVs are safe for one placement. A mirrored island
// with its own texels is safe. Only overlapping or tiled islands repeat a mark.
std::string uv_issue(const Mesh &);
bool unique_uv(Mesh &);

// Transfer original maps from a tiled layout to a derived layout without
// changing either mesh. Pass maps for just the requested material slot.
bool remap(const Mesh &original, const Mesh &derived, int slot, Maps &base, int size, std::string &error);

// A null patch makes an independent overlay. A patch composites onto the
// supplied maps. Red supplies the opacity mask. Missing maps disable channels.
// Results use top-down RGBA8 with straight alpha and sRGB color and emission.
bool bake(const Maps &images, const Patch *patch, Maps &base, int size, float opacity,
          float height_strength, std::string &error);
}
