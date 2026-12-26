// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_image_resolution.h"

#include <algorithm>
#include <cstdint>

namespace bl::artist126::image {

Size resolve(int width, int height, Preset preset, int custom_edge, int max_edge) {
  if (width <= 0 || height <= 0 || max_edge <= 0) return {};
  const int long_edge = std::max(width, height);
  int edge = 0;
  switch (preset) {
    case Preset::Original: edge = long_edge; break;
    case Preset::Auto: edge = std::min(long_edge, max_edge); break;
    case Preset::P256: edge = 256; break;
    case Preset::P512: edge = 512; break;
    case Preset::P1024: edge = 1024; break;
    case Preset::P2048: edge = 2048; break;
    case Preset::P4096: edge = 4096; break;
    case Preset::P8192: edge = 8192; break;
    case Preset::Custom: edge = custom_edge; break;
    default: return {};
  }
  if (edge <= 0 || edge > max_edge) return {};
  if (edge >= long_edge) return {width, height};

  const int64_t scaled_short = static_cast<int64_t>(std::min(width, height)) * edge;
  const int short_edge = std::max(1, static_cast<int>((scaled_short + long_edge / 2) / long_edge));
  return width >= height ? Size{edge, short_edge} : Size{short_edge, edge};
}

}  // namespace bl::artist126::image
