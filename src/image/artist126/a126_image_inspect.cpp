// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_image_inspect.h"

#include <limits>

namespace bl::artist126::image {

Info inspect(const Bitmap &source, Role role) {
  switch (role) {
    case Role::Color:
    case Role::LinearColor:
    case Role::Normal:
    case Role::Mask:
    case Role::Packed:
    case Role::Lightmap: break;
    default: return {};
  }

  if (source.width <= 0 || source.height <= 0) return {};
  const size_t width = static_cast<size_t>(source.width);
  const size_t height = static_cast<size_t>(source.height);
  if (width > std::numeric_limits<size_t>::max() / height / 4) return {};
  const size_t components = width * height * 4;

  bool below_opaque = false;
  bool non_unit_alpha = false;
  if (source.is_float) {
    if (source.rgbaf.size() != components || !source.rgba8.empty()) return {};
    for (size_t i = 0; i < components; i += 4) {
      const float *pixel = &source.rgbaf[i];
      if (!finite_bits(pixel[0]) || !finite_bits(pixel[1]) || !finite_bits(pixel[2]) || !finite_bits(pixel[3])) {
        return {};
      }
      below_opaque |= pixel[3] < 1.0f;
      non_unit_alpha |= pixel[3] != 1.0f;
    }
  }
  else {
    if (source.rgba8.size() != components || !source.rgbaf.empty()) return {};
    for (size_t i = 3; i < components; i += 4) {
      below_opaque |= source.rgba8[i] != 255;
    }
    non_unit_alpha = below_opaque;
  }

  Info info;
  info.valid = true;
  info.srgb = role == Role::Color && !source.is_float;
  info.packed = role == Role::Packed;
  info.alpha_data = info.packed || ((role == Role::Normal || role == Role::Mask) && non_unit_alpha);
  info.transparent = !info.alpha_data && below_opaque;
  info.hdr = source.is_float;
  info.bits = source.is_float ? 32 : 8;
  return info;
}

}  // namespace bl::artist126::image
