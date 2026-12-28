// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_image_resolution.h"

#include <cstdint>

namespace bl::artist126::image {

struct Estimate {
  bool valid = false;
  uint64_t file_bytes = 0;
  uint64_t transfer_bytes = 0;
  uint64_t gpu_bytes = 0;
};

/* File and transfer counters are measured by the caller. GPU bytes estimate the target texture's packed storage. */
Estimate estimate(Size size, uint64_t file_bytes, uint64_t transfer_bytes, int bytes_per_block,
                  int block_edge = 1, bool mipmaps = true);

}  // namespace bl::artist126::image
