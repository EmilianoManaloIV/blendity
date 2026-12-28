// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/image/artist126/a126_image_estimate.h"

namespace image = bl::artist126::image;

void test_a126_image_estimate() {
  test("image size estimates separate file, transfer and mipmapped texture bytes", [] {
    // A 7 x 5 image has four 4 x 4 blocks at level zero. The 3 x 2 and 1 x 1 mip levels need one block each.
    const auto compressed = image::estimate({7, 5}, 189, 228, 16, 4);
    CHECK(compressed.valid && compressed.file_bytes == 189 && compressed.transfer_bytes == 228);
    CHECK(compressed.gpu_bytes == 96);
    const auto base = image::estimate({7, 5}, 189, 228, 16, 4, false);
    CHECK(base.valid && base.gpu_bytes == 64);

    // The 3 x 9 mip chain contains 27 + 4 + 2 + 1 texels at four bytes per texel.
    const auto plain = image::estimate({3, 9}, 0, 0, 4);
    CHECK(plain.valid && plain.gpu_bytes == 136);
    CHECK(plain.file_bytes == 0 && plain.transfer_bytes == 0);
    const auto single = image::estimate({1, 1}, 85, 121, 8, 4);
    CHECK(single.valid && single.gpu_bytes == 8);
  });

  test("image size estimates refuse invalid layouts and overflowing mip totals", [] {
    constexpr int largest = std::numeric_limits<int>::max();
    const auto base = image::estimate({largest, largest}, 1, 2, 4, 1, false);
    CHECK(base.valid && base.gpu_bytes == uint64_t{4} * largest * largest);
    const auto total_overflow = image::estimate({largest, largest}, 1, 2, 4);
    const auto product_overflow = image::estimate({largest, largest}, 1, 2, 8, 1, false);
    const auto bad_size = image::estimate({0, 1}, 1, 2, 4);
    const auto bad_block_size = image::estimate({1, 1}, 1, 2, 4, -1);
    const auto bad_block_bytes = image::estimate({1, 1}, 1, 2, 0);
    for (const auto &refused : {total_overflow, product_overflow, bad_size, bad_block_size, bad_block_bytes}) {
      CHECK(!refused.valid);
      CHECK(refused.gpu_bytes == 0);
    }
  });
}
