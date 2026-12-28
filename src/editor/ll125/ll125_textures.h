// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../render/shading.h"
#include "../../scene/ll125/ll125_surface.h"
#include <functional>

namespace bl::ll125 {

// Effective Blockout scale (0 inherits mesh UVs) and independent contact widths, ADR 0207.
struct TextureSeam {
  float tile_metres = 0, width_a = 0, width_b = 0;
};

// Sender only. Never serialize native objects, asset paths, or resolved pointers.
struct TextureSlot {
  Surface surface;
  TextureSeam seam;
  SurfacePixels constants{};  // ADR 0215 texels for unbound maps, including authored factors
  Material source;  // factors, sampler, projection, procedural parameters and toon extensions
  Material::Resolved resolved;
  SurfaceSlots<TexturePtr> images{};
  std::vector<std::string> warnings;
};

// Resolve/freeze on a private material copy before dispatch, including axis parts.
bool extract_slot(const Material &source, const Material::Resolved &resolved, TextureSeam seam,
                  TextureSlot &out);

struct TextureBake {
  int size = 0;
  // Positive dependency revisions per slot and channel, including chart, graph and image edits.
  // Zero leaves a channel native. Use a separate batch per binding and chart.
  SurfaceSlots<uint64_t> revisions{};
  // Map destination UV centers to source geometry, including frozen contacts where needed.
  // Without a callback only a planar UV material can be evaluated.
  std::function<bool(Vec2, SurfacePoint &)> point;
  // Requesting either mask disables contact mixing in all shaded channels.
  // Optional distance in metres to the shared edge for independent SeamA/B masks.
  std::function<float(Vec2)> distance;
  std::function<bool()> cancelled;
};

struct BakedTexture {
  int size = 0;
  uint64_t revision = 0;
  std::vector<Vec4> pixels;  // bottom row first, linear, straight, factors included
};

struct TextureBatch {
  SurfaceSlots<std::shared_ptr<const BakedTexture>> images{};
};

// Explicit worker operation. On success use identity UV and neutral factors for baked maps.
// BaseColor includes alpha. Emission is HDR. Normal is encoded tangent +Y.
bool bake_textures(const TextureSlot &slot, const TextureBake &request, TextureBatch &batch);

}  // namespace bl::ll125
