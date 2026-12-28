// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "a126_material_finite.h"

#include "../../../scene/material.h"

#include <optional>

namespace bl::artist126::material {

struct ShaderTexels {
  // Color samples are linear RGB. Base alpha and the other channels are data.
  std::optional<Vec4> base;
  std::optional<Vec3> emission, normal, orm;
  std::optional<float> metallic, roughness;
};

struct ShaderInputs {
  Vec3 base_color, emission;
  Vec3 tangent_normal{0, 0, 1};
  float metallic = 0, roughness = 0.5f, smoothness = 0.5f, occlusion = 1;
  float opacity = 1, cutoff = 0.5f;
  MaterialSurface alpha_mode = MaterialSurface::Opaque;
  bool double_sided = false;
};

inline bool finite_shader_color(Vec3 color) {
  return finite_input(color.x) && finite_input(color.y) && finite_input(color.z);
}

inline bool unit_shader_value(float value) {
  return finite_input(value) && value >= 0 && value <= 1;
}

inline bool valid_surface_source(const Material &source) {
  return source.surface >= int(MaterialSurface::Opaque) &&
         source.surface <= int(MaterialSurface::Transparent) &&
         finite_shader_color(source.base_color) && finite_shader_color(source.emission) &&
         unit_shader_value(source.metallic) && unit_shader_value(source.roughness) &&
         unit_shader_value(source.alpha) && unit_shader_value(source.alpha_clip) &&
         finite_input(source.normal_strength) && source.normal_strength >= 0 &&
         finite_input(source.emission_strength) && source.emission_strength >= 0 &&
         finite_shader_color(source.emission * source.emission_strength) &&
         finite_input(source.tiling.x) && finite_input(source.tiling.y) &&
         finite_input(source.offset.x) && finite_input(source.offset.y);
}

// Scalar maps override the corresponding ORM channel. Keep the installed inputs
// usable if either the material or a newly delivered sample fails validation.
inline bool translate_shader(const Material &source, const ShaderTexels &texels, ShaderInputs &out) {
  if (!valid_surface_source(source)) return false;
  const Vec4 base = texels.base.value_or(Vec4(1, 1, 1, 1));
  const Vec3 orm = texels.orm.value_or(Vec3(1));
  const Vec3 emission = texels.emission.value_or(Vec3(1));
  const float metallic = texels.metallic.value_or(orm.z);
  const float roughness = texels.roughness.value_or(orm.y);
  if (!finite_shader_color(base.xyz()) || !unit_shader_value(base.w) || !finite_shader_color(emission) ||
      !unit_shader_value(orm.x) || !unit_shader_value(orm.y) || !unit_shader_value(orm.z) ||
      !unit_shader_value(metallic) || !unit_shader_value(roughness)) return false;

  ShaderInputs candidate;
  candidate.base_color = source.base_color * base.xyz();
  candidate.emission = (source.emission * source.emission_strength) * emission;
  if (!finite_shader_color(candidate.base_color) || !finite_shader_color(candidate.emission)) return false;
  candidate.metallic = source.metallic * metallic;
  candidate.roughness = source.roughness * roughness;
  candidate.smoothness = 1.0f - candidate.roughness;
  candidate.occlusion = orm.x;
  candidate.opacity = source.alpha * base.w;
  candidate.cutoff = source.alpha_clip;
  candidate.alpha_mode = static_cast<MaterialSurface>(source.surface);
  candidate.double_sided = source.double_sided;

  if (texels.normal) {
    const Vec3 encoded = *texels.normal;
    if (!unit_shader_value(encoded.x) || !unit_shader_value(encoded.y) || !unit_shader_value(encoded.z)) return false;
    const Vec3 mapped = normalize(encoded * 2.0f - Vec3(1));
    if (mapped == Vec3(0)) return false;
    const Vec3 normal = lerp(candidate.tangent_normal, mapped, source.normal_strength);
    const float normal_length = length(normal);
    if (!finite_input(normal_length) || normal_length <= 1e-20f) return false;
    candidate.tangent_normal = normal / normal_length;
  }

  out = candidate;
  return true;
}

}  // namespace bl::artist126::material
