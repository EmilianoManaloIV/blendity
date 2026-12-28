// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_codec_convert.h"

namespace bl::artist126::codec {

// Canvas and bake buffers store AARRGGBB. Some opaque buffers leave the high byte unset.
inline Result convert_canvas(const std::vector<uint32_t> &pixels, int width, int height, bool alpha,
                             Settings settings = {}) {
  if (width <= 0 || height <= 0 || pixels.size() != size_t(width) * height)
    return {{}, "Canvas pixels do not match the requested size."};
  Bitmap source;
  source.width = width;
  source.height = height;
  source.rgba8.resize(pixels.size() * 4);
  size_t i = 0;
  for (uint32_t pixel : pixels) {
    source.rgba8[i++] = uint8_t(pixel >> 16);
    source.rgba8[i++] = uint8_t(pixel >> 8);
    source.rgba8[i++] = uint8_t(pixel);
    source.rgba8[i++] = alpha ? uint8_t(pixel >> 24) : 255;
  }
  if (settings.format == Format::Png) settings.include_alpha = alpha;
  return convert(source, settings);
}

}  // namespace bl::artist126::codec
