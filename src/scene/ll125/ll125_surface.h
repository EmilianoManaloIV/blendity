// SPDX-License-Identifier: GPL-2.0-or-later
// Live Link surface semantics (ADR 0215). Never transmit native struct layouts.
#pragma once
#include "../../core/math.h"
#include <array>
#include <cstdint>

namespace bl::ll125 {

enum class Channel : uint8_t {
  BaseColor, Emission, DetailColor, Normal, DetailNormal, Metallic, Roughness,
  Occlusion, Opacity, DetailMask, Height, SeamA, SeamB, Count
};
enum class AlphaMode : uint8_t { Opaque, Mask, Blend };

struct SurfaceMap {
  Vec2 scale{1, 1}, offset{0, 0};
  float radians = 0;
  int uv = 0, component = 0;
  bool srgb = false, flip_green = false;
};

template<typename T> using SurfaceSlots = std::array<T, static_cast<unsigned>(Channel::Count)>;
using SurfacePixels = SurfaceSlots<std::array<uint8_t, 4>>;

struct Surface {
  int version = 1;
  AlphaMode alpha = AlphaMode::Opaque;
  bool double_sided = false;
  float cutoff = 0.5f, opacity = 1, emission_strength = 1;
  float height_metres = 0, height_midlevel = 0.5f;
  SurfaceSlots<SurfaceMap> maps{};
  Surface();
  SurfaceMap &map(Channel c) { return maps.at(static_cast<unsigned>(c)); }
  const SurfaceMap &map(Channel c) const { return maps.at(static_cast<unsigned>(c)); }
};

struct SurfaceSample {
  Vec3 base, emission, detail, normal, detail_normal;
  float metallic, roughness, occlusion, alpha, detail_mask, height, displacement_metres;
  float seam_a, seam_b; // raw masks
  bool visible, double_sided;
};

bool valid_surface(const Surface &surface);
bool surface_uv(const SurfaceMap &map, Vec2 input, Vec2 &wrapped);
// One already sampled straight RGBA8 texel per slot. Failure preserves output.
bool decode_surface(const Surface &surface, const SurfacePixels &pixels, SurfaceSample &out);

}  // namespace bl::ll125
