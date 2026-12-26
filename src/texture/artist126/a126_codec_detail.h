// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>

namespace bl::artist126::codec {

inline bool valid_rgba_storage(int width, int height, std::size_t samples) {
  if (width <= 0 || height <= 0 || samples % 4 != 0) return false;
  const std::size_t pixels = samples / 4;
  return pixels % width == 0 && pixels / width == static_cast<std::size_t>(height);
}

}  // namespace bl::artist126::codec
