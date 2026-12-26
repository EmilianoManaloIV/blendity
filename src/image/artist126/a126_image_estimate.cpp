// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_image_estimate.h"

#include <algorithm>
#include <limits>

namespace bl::artist126::image {

Estimate estimate(Size size, uint64_t file_bytes, uint64_t transfer_bytes, int bytes_per_block,
                  int block_edge, bool mipmaps) {
  if (size.width <= 0 || size.height <= 0 || bytes_per_block <= 0 || block_edge <= 0) return {};

  constexpr uint64_t max_bytes = std::numeric_limits<uint64_t>::max();
  uint64_t gpu_bytes = 0;
  for (;;) {
    const uint64_t blocks_x = 1 + (size.width - 1) / block_edge;
    const uint64_t blocks_y = 1 + (size.height - 1) / block_edge;
    const uint64_t blocks = blocks_x * blocks_y;
    if (blocks > (max_bytes - gpu_bytes) / bytes_per_block) return {};
    gpu_bytes += blocks * bytes_per_block;
    if (!mipmaps || (size.width == 1 && size.height == 1)) break;
    size.width = std::max(size.width / 2, 1);
    size.height = std::max(size.height / 2, 1);
  }
  return {true, file_bytes, transfer_bytes, gpu_bytes};
}

}  // namespace bl::artist126::image
