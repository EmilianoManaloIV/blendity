// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/image/artist126/a126_image_inspect.h"

namespace image = bl::artist126::image;

void test_a126_image_inspect() {
  test("image inspection distinguishes transparency from a data channel", [] {
    const Bitmap opaque{1, 1, false, {17, 113, 231, 255}, {}};
    const auto color = image::inspect(opaque, image::Role::Color);
    CHECK(color.valid && color.srgb && color.bits == 8);
    CHECK(!color.transparent && !color.alpha_data && !color.packed && !color.hdr);

    const auto packed = image::inspect(opaque, image::Role::Packed);
    CHECK(packed.valid && packed.packed && packed.alpha_data);
    CHECK(!packed.srgb && !packed.transparent);

    Bitmap source{2, 1, false, {255, 0, 0, 255, 0, 0, 255, 63}, {}};
    const auto original = source.rgba8;
    const auto cutout = image::inspect(source, image::Role::Color);
    CHECK(cutout.valid && cutout.srgb && cutout.transparent && !cutout.alpha_data);
    const auto linear_color = image::inspect(source, image::Role::LinearColor);
    CHECK(linear_color.valid && !linear_color.srgb && linear_color.transparent);
    for (const auto role : {image::Role::Mask, image::Role::Normal}) {
      const auto data = image::inspect(source, role);
      CHECK(data.valid && !data.srgb && !data.transparent && !data.packed && data.alpha_data);
      CHECK(!image::inspect(opaque, role).alpha_data);
    }
    CHECK(source.width == 2 && source.height == 1 && !source.is_float && source.rgba8 == original);
  });

  test("image inspection reports float precision and rejects corrupt storage", [] {
    Bitmap source{1, 1, true, {}, {8.25f, -0.5f, 0.125f, 1.0f}};
    const auto original = source.rgbaf;
    for (const auto role : {image::Role::Color, image::Role::Lightmap}) {
      const auto info = image::inspect(source, role);
      CHECK(info.valid && !info.srgb && info.hdr && info.bits == 32);
      CHECK(!info.transparent && !info.alpha_data);
    }
    CHECK(source.width == 1 && source.height == 1 && source.is_float && source.rgbaf == original);
    source.rgbaf[1] = kNaN;
    CHECK(!image::inspect(source, image::Role::Lightmap).valid);
    source.rgbaf = original;
    source.rgbaf[3] = kInf;
    CHECK(!image::inspect(source, image::Role::Lightmap).valid);

    const Bitmap short_row{2, 1, false, {0, 0, 0, 255}, {}};
    const Bitmap negative_width{-1, 1, false, {}, {}};
    const Bitmap empty;
    CHECK(!image::inspect(short_row, image::Role::Color).valid);
    CHECK(!image::inspect(negative_width, image::Role::Color).valid);
    CHECK(!image::inspect(empty, image::Role::Color).valid);
  });
}
