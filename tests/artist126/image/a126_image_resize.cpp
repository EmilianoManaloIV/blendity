// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/image/artist126/a126_image_resize.h"

namespace image = bl::artist126::image;

void test_a126_image_resize() {
  test("image resize filters sRGB midpoints in linear light", [] {
    Bitmap source{2, 1, false, {0, 0, 0, 255, 255, 255, 255, 255}, {}};
    const auto original = source.rgba8;
    Bitmap result;
    CHECK(image::resize(source, image::Role::Color, {1, 1}, result));
    CHECK(result.width == 1 && result.height == 1 && !result.is_float && result.rgba8.size() == 4);
    if (result.rgba8.size() == 4) {
      // The sRGB encoding of 0.5 linear is approximately 0.735, or 188 on an 8-bit scale.
      CHECK_NEAR(result.rgba8[0], 188, 1);
      CHECK(result.rgba8[0] == result.rgba8[1] && result.rgba8[1] == result.rgba8[2] && result.rgba8[3] == 255);
    }
    CHECK(image::resize(source, image::Role::LinearColor, {1, 1}, result));
    CHECK((result.rgba8 == std::vector<uint8_t>{128, 128, 128, 255}));
    CHECK(source.width == 2 && source.height == 1 && !source.is_float && source.rgba8 == original);
  });

  test("image resize retains fractional cutout coverage without a hidden-color fringe", [] {
    const Bitmap cutout{3, 1, false, {255, 0, 0, 255, 0, 255, 0, 0, 0, 0, 255, 0}, {}};
    Bitmap result;
    CHECK(image::resize(cutout, image::Role::Color, {2, 1}, result));
    CHECK(result.rgba8.size() == 8);
    if (result.rgba8.size() != 8) return;
    CHECK(result.rgba8[0] == 255 && result.rgba8[1] == 0 && result.rgba8[2] == 0);
    CHECK(result.rgba8[3] == 170 && result.rgba8[7] == 0);
    CHECK(image::resize(cutout, image::Role::Color, {3, 1}, result));
    CHECK(result.rgba8 == cutout.rgba8);
  });

  test("image resize preserves packed channels and the sign of normalized normals", [] {
    const Bitmap channels{2, 1, false, {255, 2, 40, 0, 1, 64, 8, 128}, {}};
    Bitmap result;
    for (const auto role : {image::Role::Mask, image::Role::Packed}) {
      CHECK(image::resize(channels, role, {1, 1}, result));
      CHECK((result.rgba8 == std::vector<uint8_t>{128, 33, 24, 64}));
    }

    // Encoded +X and -Y. Their average should point diagonally on the same side of both axes.
    const Bitmap normals{2, 1, true, {}, {1.0f, 0.5f, 0.5f, 0.0f, 0.5f, 0.0f, 0.5f, 1.0f}};
    CHECK(image::resize(normals, image::Role::Normal, {1, 1}, result));
    CHECK(result.is_float && result.rgbaf.size() == 4);
    if (result.rgbaf.size() != 4) return;
    const double x = 2.0 * result.rgbaf[0] - 1.0;
    const double y = 2.0 * result.rgbaf[1] - 1.0;
    const double z = 2.0 * result.rgbaf[2] - 1.0;
    CHECK_NEAR(x, 1.0 / std::sqrt(2.0), 1e-6);
    CHECK_NEAR(y, -1.0 / std::sqrt(2.0), 1e-6);
    CHECK_NEAR(z, 0.0, 1e-6);
    CHECK_NEAR(x * x + y * y + z * z, 1.0, 1e-6);
    CHECK_NEAR(result.rgbaf[3], 0.5, 1e-6);
  });

  test("image resize retains float light and preserves the last result on refusal", [] {
    Bitmap source{1, 2, true, {}, {4.0f, -2.0f, 0.5f, 1.0f, 8.0f, 0.0f, 1.5f, 1.0f}};
    const auto original = source.rgbaf;
    Bitmap result;
    CHECK(image::resize(source, image::Role::Lightmap, {1, 1}, result));
    const std::vector<float> expected{6.0f, -1.0f, 1.0f, 1.0f};
    CHECK(result.width == 1 && result.height == 1 && result.is_float && result.rgbaf == expected);
    CHECK(!image::resize(source, image::Role::Lightmap, {2, 1}, result));
    CHECK(result.width == 1 && result.height == 1 && result.is_float && result.rgbaf == expected);
    CHECK(source.width == 1 && source.height == 2 && source.is_float && source.rgbaf == original);
    source.rgbaf.pop_back();
    CHECK(!image::resize(source, image::Role::Lightmap, {1, 1}, result));
    CHECK(result.width == 1 && result.height == 1 && result.is_float && result.rgbaf == expected);
  });
}
