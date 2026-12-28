// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_textures.h"

namespace bl::ll125 {
namespace {
using C = Channel;
constexpr unsigned index_of(C c) { return static_cast<unsigned>(c); }

bool positive_or_zero(float v) { return finite_bits(v) && v >= 0; }
bool numeric(Vec3 v) { return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z); }

std::string image_name(const TextureRef &ref) {
  return " (" + ref.path.substr(ref.path.find_last_of("/\\") + 1) + ")";
}

uint8_t unit_byte(float v) {
  return static_cast<uint8_t>(clampf(v, 0, 1) * 255 + 0.5f);
}

SurfacePixels constant_texels(const Material &m) {
  SurfacePixels pixels{};
  auto color = [&](C c, Vec3 v) {
    auto encode_color = [](float x) { return unit_byte(linear_to_srgb(clampf(x, 0, 1))); };
    pixels[index_of(c)] = {encode_color(v.x), encode_color(v.y), encode_color(v.z), 255};
  };
  color(C::BaseColor, m.base_color);
  color(C::Emission, m.emission);
  pixels[index_of(C::DetailColor)] = {255, 255, 255, 255};
  pixels[index_of(C::Normal)] = pixels[index_of(C::DetailNormal)] = {128, 128, 255, 255};
  pixels[index_of(C::Metallic)][0] = unit_byte(m.metallic);
  pixels[index_of(C::Roughness)][0] = unit_byte(m.roughness);
  pixels[index_of(C::Opacity)][0] = pixels[index_of(C::Occlusion)][0] = 255;
  pixels[index_of(C::Height)][0] = 128;
  return pixels;
}

void bind_image(TextureSlot &slot, C c, const TextureRef &ref, const TexturePtr &image,
                const char *fallback) {
  slot.images[index_of(c)] = image;
  if (!image && !ref.empty()) slot.warnings.emplace_back(fallback + image_name(ref));
}

void check_extensions(TextureSlot &slot) {
  const auto &m = slot.source;
  const auto &tx = slot.resolved;
  auto &warnings = slot.warnings;
  if (std::max({m.base_color.x, m.base_color.y, m.base_color.z}) > 1 ||
      std::max({m.emission.x, m.emission.y, m.emission.z}) > 1)
    warnings.emplace_back("HDR tint exceeds RGBA8 constants, use linear factors or a float bake");
  if (m.mapping || m.axis_mode || m.procedural || m.wrap || m.vertex_color)
    warnings.emplace_back("Extended mapping requires native support or a UV bake");
  if (m.shading_model || m.principled_extras() || m.unlit || m.surface == int(MaterialSurface::Glass))
    warnings.emplace_back("Lighting model requires native support. Texture baking preserves inputs only");
  if (m.axis_mode) {
    const std::string *parts[] = {&m.axis_top, &m.axis_side, &m.axis_bottom, &m.axis_high};
    const char *names[] = {"Top", "Side", "Bottom", "High"};
    for (int i = 0; i < 4; ++i)
      if (!parts[i]->empty() && !tx.axis[i])
        warnings.emplace_back(std::string("Missing axis ") + names[i] + ", using parent material");
  }
  if (m.shading_model != 1) return;
  auto missing = [&](const TextureRef &ref, const TexturePtr &image, const char *name) {
    if (!ref.empty() && !image) warnings.emplace_back(std::string("Missing ") + name + ", using toon defaults" + image_name(ref));
  };
  missing(m.toon_ramp_map, tx.toon_ramp, "ramp");
  missing(m.shade_map, tx.shade, "shade");
  missing(m.toon_shadow_bias_map, tx.toon_bias, "shadow bias");
  missing(m.toon_specular_map, tx.toon_specular, "specular");
  missing(m.toon_rim_map, tx.toon_rim_mask, "rim");
  missing(m.face_shadow_map, tx.face_shadow, "face shadow");
  missing(m.line_map, tx.line, "line");
  missing(m.hatch_map, tx.hatch, "hatch");
  if (!m.liltoon()) return;
  missing(m.lil.shadow_color_tex, tx.lil_shadow_tex, "first shadow");
  missing(m.lil.shadow2_color_tex, tx.lil_shadow2_tex, "second shadow");
  missing(m.lil.strength_mask, tx.lil_strength_mask, "strength");
  missing(m.lil.border_mask, tx.lil_border_mask, "border");
  missing(m.lil.rim_color_tex, tx.lil_rim_tex, "rim color");
  missing(m.lil.backlight_tex, tx.lil_backlight_tex, "backlight");
  missing(m.lil.matcap_tex, tx.lil_matcap, "matcap");
  missing(m.lil.matcap_mask, tx.lil_matcap_mask, "matcap mask");
  missing(m.lil.emission_map, tx.lil_emission, "toon emission");
  missing(m.lil.emission_blend_mask, tx.lil_emission_mask, "emission blend");
}

bool geometry(const TextureBake &r, Vec2 uv, SurfacePoint &p) {
  p.normal = p.geo_normal = p.local_normal = {0, 0, 1};
  p.has_tangent = true;
  p.uv = uv;
  p.position = p.local_position = {uv.x, uv.y, 0};
  p.live_textures = true;
  if (r.point && !r.point(uv, p)) return false;
  return finite_bits(p.uv.x) && finite_bits(p.uv.y) && numeric(p.position) &&
         numeric(p.local_position) && numeric(p.local_normal) && numeric(p.normal) &&
         length_sq(p.normal) > 1e-12f;
}

// ADR 0207 smoothstep. The receiver applies half the mask as the neighbour weight.
float contact_mask(float distance, float width) {
  if (distance >= width) return 0;
  float t = distance / width;
  return 1 - t * t * (3 - 2 * t);
}

bool encode(C c, const bl::SurfaceSample &s, const SurfacePoint &p, TextureSeam seam,
            float distance, Vec4 &value) {
  switch (c) {
    case C::BaseColor: value = Vec4(s.albedo, s.alpha); break;
    case C::Emission: value = Vec4(s.emission, 1); break;
    case C::Metallic: value = Vec4(Vec3(s.metallic), 1); break;
    case C::Roughness: value = Vec4(Vec3(s.roughness), 1); break;
    case C::Normal: {
      Vec3 n = normalize(p.normal);
      Vec3 t = normalize(p.tangent.xyz() - n * dot(n, p.tangent.xyz()));
      if (!p.has_tangent || length_sq(t) < 0.5f || std::fabs(p.tangent.w) != 1) return false;
      Vec3 b = cross(n, t) * p.tangent.w;
      Vec3 local{dot(s.normal, t), dot(s.normal, b), dot(s.normal, n)};
      value = Vec4(local * 0.5f + Vec3(0.5f), 1);
      break;
    }
    case C::SeamA:
    case C::SeamB:
      value = Vec4(Vec3(contact_mask(distance, c == C::SeamA ? seam.width_a : seam.width_b)), 1);
      break;
    default: return false;
  }
  return numeric(value.xyz()) && finite_bits(value.w);
}

using Pending = SurfaceSlots<std::shared_ptr<BakedTexture>>;

bool separate_contacts(const TextureBake &r) {
  return r.revisions[index_of(C::SeamA)] || r.revisions[index_of(C::SeamB)];
}

bool sample_pixel(const TextureSlot &slot, const TextureBake &r, const Pending &pending,
                  bool shade, bool masks, Vec2 uv) {
  float distance = masks ? r.distance(uv) : 0;
  if (!positive_or_zero(distance)) return false;
  SurfacePoint p{};
  bl::SurfaceSample sample{};
  if (shade) {
    if (!geometry(r, uv, p)) return false;
    if (separate_contacts(r)) p.contacts = nullptr;
    sample = evaluate_material(slot.source, slot.resolved, p);
  }
  for (unsigned i = 0; i < pending.size(); ++i) {
    if (!pending[i]) continue;
    Vec4 value;
    if (!encode(C(i), sample, p, slot.seam, distance, value)) return false;
    pending[i]->pixels.push_back(value);
  }
  return true;
}
}  // namespace

bool extract_slot(const Material &m, const Material::Resolved &tx, TextureSeam seam, TextureSlot &out) {
  if (!positive_or_zero(seam.tile_metres) || !positive_or_zero(seam.width_a) ||
      !positive_or_zero(seam.width_b) || !numeric(m.tiling) || !numeric(m.offset) ||
      !numeric(m.base_color) || !numeric(m.emission) || !finite_bits(m.roughness) ||
      !finite_bits(m.metallic) || !finite_bits(m.normal_strength) || !finite_bits(m.procedural_scale) ||
      m.wrap < 0 || m.wrap > 3 || m.filter < 0 || m.filter > 3 ||
      m.shading_model < 0 || m.shading_model > 2 ||
      m.mapping < 0 || m.mapping > 2 || m.axis_mode < 0 || m.axis_mode > 2 ||
      (m.axis_mode && (!finite_bits(m.axis_scale) || m.axis_scale <= 0)) ||
      m.procedural < 0 || m.procedural > int(Procedural::ColorGrid) ||
      m.surface < 0 || m.surface >= int(MaterialSurface::Volume)) return false;
  TextureSlot slot;
  slot.constants = constant_texels(m);
  slot.source = m;
  slot.resolved = tx;
  slot.seam = seam;
  auto &s = slot.surface;
  s.alpha = m.opaque() ? AlphaMode::Opaque :
            m.surface == int(MaterialSurface::Cutout) ? AlphaMode::Mask : AlphaMode::Blend;
  s.double_sided = m.double_sided;
  s.cutoff = m.alpha_clip;
  s.opacity = m.alpha;
  s.emission_strength = m.emission_strength;
  for (C c : {C::BaseColor, C::Emission, C::Normal, C::Metallic, C::Roughness}) {
    s.map(c).scale = {m.tiling.x, m.tiling.y};
    s.map(c).offset = {m.offset.x, m.offset.y};
  }
  if (!valid_surface(s)) return false;
  if (m.procedural != int(Procedural::Checker) && m.procedural != int(Procedural::Noise))
    bind_image(slot, C::BaseColor, m.base_map, tx.base, "Missing base image, using base color");
  bind_image(slot, C::Emission, m.emission_map, tx.emission, "Missing emission image, using emission color");
  bind_image(slot, C::Normal, m.normal_map, tx.normal, "Missing normal image, using flat normal");
  bind_image(slot, C::Metallic, m.metallic_map, tx.metallic, "Missing metallic image, using metallic factor");
  bind_image(slot, C::Roughness, m.roughness_map, tx.roughness, "Missing roughness image, using roughness factor");
  check_extensions(slot);
  out = std::move(slot);
  return true;
}

bool bake_textures(const TextureSlot &slot, const TextureBake &r, TextureBatch &batch) {
  auto cancelled = [&] { return r.cancelled && r.cancelled(); };
  if (r.size < 1 || r.size > 2048 || cancelled()) return false;
  Pending pending{};
  TextureBatch next;
  const bool had_masks = batch.images[index_of(C::SeamA)] || batch.images[index_of(C::SeamB)];
  const bool same_mode = had_masks == separate_contacts(r);
  bool shade = false, masks = false;
  for (unsigned i = 0; i < pending.size(); ++i) {
    if (!r.revisions[i]) continue;
    const auto &old = batch.images[i];
    if (same_mode && old && old->size == r.size && old->revision == r.revisions[i]) {
      next.images[i] = old;
      continue;
    }
    if (C(i) == C::SeamA || C(i) == C::SeamB) masks = true;
    else if (C(i) == C::BaseColor || C(i) == C::Emission || C(i) == C::Normal ||
             C(i) == C::Roughness || C(i) == C::Metallic) shade = true;
    else return false;
    auto &image = pending[i];
    image = std::make_shared<BakedTexture>();
    image->size = r.size;
    image->revision = r.revisions[i];
    image->pixels.reserve(r.size * r.size);
    next.images[i] = image;
  }
  const auto &m = slot.source;
  if ((masks && !r.distance) || (shade && !r.point && (m.axis_mode || m.mapping || m.vertex_color)))
    return false;
  if (shade || masks) {
    for (int y = 0; y < r.size; ++y) {
      if (cancelled()) return false;
      for (int x = 0; x < r.size; ++x) {
        Vec2 uv{(x + 0.5f) / r.size, (y + 0.5f) / r.size};
        if (!sample_pixel(slot, r, pending, shade, masks, uv)) return false;
      }
    }
  }
  if (cancelled()) return false;
  batch = std::move(next);
  return true;
}

}  // namespace bl::ll125
