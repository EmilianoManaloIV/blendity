// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_codec_canvas.h"

#include <array>
#include <map>

namespace bl::artist126::codec {

// Copy the overrides on the editor thread before a background bake or export.
using Compression = std::map<std::string, int>;
using BakeCompression = std::array<int, 4>;  // albedo, roughness, metallic, normal

inline int compression_for(const Compression &values, const std::string &path) {
  const auto it = values.find(path);
  return it == values.end() ? -1 : it->second;
}

// A shared atlas or packed texture can have multiple source maps. The strongest
// explicit lossless compression wins. Automatic inputs leave overrides alone.
template<class Materials>
BakeCompression bake_compression(const Compression &values, const Materials &materials) {
  BakeCompression result{-1, -1, -1, -1};
  for (const auto &m : materials) {
    if (!m) continue;
    size_t i = 0;
    for (const auto *map : {&m->base_map, &m->roughness_map, &m->metallic_map, &m->normal_map}) {
      const int value = compression_for(values, map->path);
      if (value > result[i]) result[i] = value;
      ++i;
    }
  }
  return result;
}

inline int png_level(int compression) {
  if (compression == -1) return 6;
  if (compression < 0 || compression > 100) return -1;
  return (compression * 9 + 50) / 100;
}

inline Result png_output(const std::vector<uint32_t> &pixels, int width, int height,
                         bool alpha, bool data, int compression) {
  Settings settings;
  settings.data = data;
  settings.png_level = png_level(compression);
  return convert_canvas(pixels, width, height, alpha, settings);
}

}  // namespace bl::artist126::codec
