// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_surface.h"
#include "../../image/image.h"
#include <cmath>

namespace bl::ll125 {
namespace {
bool color_slot(Channel c) {
  return c == Channel::BaseColor || c == Channel::Emission || c == Channel::DetailColor;
}

bool unit(float x) { return finite_bits(x) && x >= 0 && x <= 1; }

bool valid_transform(const SurfaceMap &m) {
  return (m.uv == 0 || m.uv == 1) && finite_bits(m.radians) &&
         finite_bits(m.scale.x) && finite_bits(m.scale.y) &&
         finite_bits(m.offset.x) && finite_bits(m.offset.y);
}

float repeat(double x) {
  float f = static_cast<float>(x - std::floor(x));
  return f == 1 ? 0 : f;
}
}  // namespace

Surface::Surface() {
  for (unsigned i = 0; i < maps.size(); ++i) maps[i].srgb = color_slot(static_cast<Channel>(i));
}

bool valid_surface(const Surface &s) {
  if (s.version != 1 || s.alpha > AlphaMode::Blend || !unit(s.cutoff) || !unit(s.opacity) ||
      !unit(s.height_midlevel) || !finite_bits(s.height_metres) ||
      !finite_bits(s.emission_strength) || s.emission_strength < 0) return false;
  for (unsigned i = 0; i < s.maps.size(); ++i) {
    const auto &m = s.maps[i];
    Channel c = static_cast<Channel>(i);
    if (!valid_transform(m) || m.srgb != color_slot(c)) return false;
    if (m.flip_green && c != Channel::Normal && c != Channel::DetailNormal) return false;
    if (m.component < 0 || m.component > 3 || (c < Channel::Metallic && m.component != 0)) return false;
  }
  return true;
}

bool surface_uv(const SurfaceMap &m, Vec2 input, Vec2 &wrapped) {
  if (!valid_transform(m) || !finite_bits(input.x) || !finite_bits(input.y)) return false;
  double x = double(input.x) * m.scale.x, y = double(input.y) * m.scale.y;
  double c = std::cos(double(m.radians)), s = std::sin(double(m.radians));
  wrapped = {repeat(c * x - s * y + m.offset.x), repeat(s * x + c * y + m.offset.y)};
  return true;
}

bool decode_surface(const Surface &s, const SurfacePixels &pixels, SurfaceSample &out) {
  if (!valid_surface(s)) return false;
  using C = Channel;
  auto read = [&](C c, int k) { return pixels[static_cast<unsigned>(c)][k] / 255.0f; };
  auto scalar = [&](C c) { return read(c, s.map(c).component); };
  // Fast floating-point evaluation of the sRGB power curve can round white below 1.
  auto linear = [&](C c, int k) {
    return pixels[static_cast<unsigned>(c)][k] == 255 ? 1.0f : srgb_to_linear(read(c, k));
  };
  auto rgb = [&](C c) {
    return Vec3{linear(c, 0), linear(c, 1), linear(c, 2)};
  };
  auto normal = [&](C c) {
    float y = 2 * read(c, 1) - 1;
    return normalize(Vec3{2 * read(c, 0) - 1, s.map(c).flip_green ? -y : y, 2 * read(c, 2) - 1});
  };
  out.base = rgb(C::BaseColor);
  out.emission = rgb(C::Emission) * s.emission_strength;
  out.detail = rgb(C::DetailColor);
  out.normal = normal(C::Normal);
  out.detail_normal = normal(C::DetailNormal);
  out.metallic = scalar(C::Metallic);
  out.roughness = scalar(C::Roughness);
  out.occlusion = scalar(C::Occlusion);
  out.detail_mask = scalar(C::DetailMask);
  out.height = scalar(C::Height);
  out.displacement_metres = (out.height - s.height_midlevel) * s.height_metres;
  out.seam_a = scalar(C::SeamA);
  out.seam_b = scalar(C::SeamB);
  out.alpha = s.alpha == AlphaMode::Opaque ? 1 : read(C::BaseColor, 3) * scalar(C::Opacity) * s.opacity;
  out.visible = s.alpha == AlphaMode::Mask ? out.alpha >= s.cutoff : out.alpha > 0;
  out.double_sided = s.double_sided;
  return true;
}
}  // namespace bl::ll125
