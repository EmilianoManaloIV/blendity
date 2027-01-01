// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../core/math.h"
#include <string>
#include <vector>

namespace bl::ll125 {
struct ChartCorner {
  Vec3 position;
  Vec2 uv0;
  std::string owner;            // Persistent binding key from the caller.
  uint32_t vertex = UINT32_MAX; // Evaluated, scoped to owner.
  uint32_t corner = UINT32_MAX; // Original loop, or generated.
};

struct ChartResult {
  std::string error;
  bool generated = false;
  std::vector<ChartCorner> corners;
  std::vector<Vec2> uv2;
  std::vector<uint32_t> charts; // One dense chart index per triangle.
};

// Worker input in final winding, transformed into one coordinate space.
// Supply effective atlas rectangle dimensions, lower-left UVs and texel
// padding. Empty UV2 requests generation before baking. On error all output
// arrays are empty.
ChartResult prepare_charts(const std::vector<ChartCorner> &triangles,
                           const std::vector<Vec2> &custom_uv2, uint32_t width,
                           uint32_t height, uint32_t padding);
// Only for the exact, hash-verified UVs used by an existing Blendity bake.
ChartResult verify_baked_charts(const std::vector<ChartCorner> &triangles,
                               const std::vector<Vec2> &uv, uint32_t width,
                               uint32_t height, uint32_t padding);
} // namespace bl::ll125
