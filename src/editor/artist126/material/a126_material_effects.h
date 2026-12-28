// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_material_shader.h"

#include <cstdint>
#include <string_view>

namespace bl::artist126::material {

enum class EffectAction { KeepPrevious, Native, Ask, Bake, ClosestNative };

struct EffectOption {
  std::string_view label, setting;
};

inline constexpr EffectOption unsupported_effect_options[] = {
    {"Auto Bake", "automatic"}, {"Ask", "ask"}, {"Closest Native", "editable"}};

enum UnsupportedEffect : uint32_t {
  ProceduralColor = 1, SpatialMapping = 2, VertexColor = 4,
  LightingLayers = 8, StylizedShading = 16, Refraction = 32, Volume = 64
};

struct EffectRevision {
  std::string material_id;
  uint64_t source_revision = 0;
  uint64_t binding_generation = 0;

  bool operator==(const EffectRevision &other) const {
    return material_id == other.material_id && source_revision == other.source_revision &&
           binding_generation == other.binding_generation;
  }
};

struct EffectDecision {
  EffectAction action = EffectAction::KeepPrevious;
  uint32_t bakeable = 0, omitted = 0;
  std::string limitation;
};

inline uint32_t unsupported_effects(const Material &source) {
  uint32_t effects = 0;
  if (source.procedural) effects |= ProceduralColor;
  if (source.mapping || source.axis_mode || source.wrap) effects |= SpatialMapping;
  if (source.vertex_color) effects |= VertexColor;
  if (source.principled_extras() || source.specular != 0.5f || source.exposure_occlusion != 0)
    effects |= LightingLayers;
  if (source.shading_model || source.unlit) effects |= StylizedShading;
  if (source.surface == int(MaterialSurface::Glass)) effects |= Refraction;
  if (source.volume()) effects |= Volume;
  return effects;
}

// Construct a fresh descriptor with the factors and UV maps the editable shader
// can show. Return no descriptor for invalid source factors or an unknown mode.
inline std::optional<Material> closest_native_surface(const Material &source) {
  if (source.surface < int(MaterialSurface::Opaque) ||
      source.surface > int(MaterialSurface::Volume)) return std::nullopt;
  Material native;
  native.name = source.name;
  native.base_color = source.base_color;
  native.metallic = source.metallic;
  native.roughness = source.roughness;
  native.alpha = source.alpha;
  native.alpha_clip = source.alpha_clip;
  native.normal_strength = source.normal_strength;
  native.emission = source.emission;
  native.emission_strength = source.emission_strength;
  native.double_sided = source.double_sided;
  native.cast_shadows = source.cast_shadows;
  native.surface = source.surface;
  if (source.surface == int(MaterialSurface::Glass)) native.surface = int(MaterialSurface::Transparent);
  if (source.volume()) native.surface = int(MaterialSurface::Opaque);
  native.tiling = source.tiling;
  native.offset = source.offset;
  if (!valid_surface_source(native)) return std::nullopt;

  if (!source.mapping && !source.axis_mode && !source.volume()) {
    if (!source.procedural) native.base_map = source.base_map;
    native.metallic_map = source.metallic_map;
    native.roughness_map = source.roughness_map;
    native.normal_map = source.normal_map;
    native.emission_map = source.emission_map;
  }
  return native;
}

inline std::string effect_limitations(uint32_t omitted) {
  std::string message;
  auto append = [&](UnsupportedEffect effect, std::string_view label) {
    if (!(omitted & effect)) return;
    if (!message.empty()) message += ", ";
    message += label;
  };
  append(ProceduralColor, "procedural color");
  append(SpatialMapping, "extended mapping");
  append(VertexColor, "vertex color");
  append(LightingLayers, "lighting layers");
  append(StylizedShading, "stylized or unlit shading");
  append(Refraction, "refraction");
  append(Volume, "volume shading");
  return message.empty() ? message : "The native surface omits " + message + ".";
}

// The caller supplies a current, route-specific capability preflight and a
// revision that advances for source edits, including Undo and redo.
inline EffectDecision decide_effects(const Material &source, bool receiver_ready, std::string_view preference,
                                     const EffectRevision &revision, const EffectRevision *approved = nullptr) {
  if (!receiver_ready) return {EffectAction::KeepPrevious, 0, 0, "Receiver material capability is unavailable."};
  if (revision.material_id.empty() || !revision.source_revision || !revision.binding_generation)
    return {EffectAction::KeepPrevious, 0, 0, "Material identity or revision is unavailable."};
  if (!preference.empty() && preference != "automatic" && preference != "ask" && preference != "editable")
    return {EffectAction::KeepPrevious, 0, 0, "Material fallback setting is invalid."};

  if (source.procedural < int(Procedural::None) || source.procedural > int(Procedural::ColorGrid) ||
      source.mapping < int(MaterialMapping::UV) || source.mapping > int(MaterialMapping::Generated) ||
      source.axis_mode < 0 || source.axis_mode > 2 || source.wrap < 0 || source.wrap > 3 ||
      source.shading_model < 0 || source.shading_model > 2)
    return {EffectAction::KeepPrevious, 0, 0, "Material effect mode is invalid."};

  const auto effects = unsupported_effects(source);
  if (effects & (Refraction | Volume)) {
    if (!closest_native_surface(source))
      return {EffectAction::KeepPrevious, 0, 0, "Material surface values are invalid."};
  } else if (!valid_surface_source(source)) {
    return {EffectAction::KeepPrevious, 0, 0, "Material surface values are invalid."};
  }
  if (!effects) return {EffectAction::Native, 0, 0, {}};

  const uint32_t bakeable = source.volume() ? 0 : effects & (ProceduralColor | SpatialMapping | VertexColor);
  if (!bakeable || preference == "editable")
    return {EffectAction::ClosestNative, 0, effects, effect_limitations(effects)};

  const auto omitted = effects & ~bakeable;
  std::string limitation = "Bake spatial effects into UV textures. Edit the source material in Blendity.";
  if (omitted) limitation += " " + effect_limitations(omitted);
  if (preference == "ask" && (!approved || !(revision == *approved)))
    return {EffectAction::Ask, bakeable, omitted, limitation};
  return {EffectAction::Bake, bakeable, omitted, limitation};
}

}  // namespace bl::artist126::material
