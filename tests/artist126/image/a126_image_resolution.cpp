// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/image/artist126/a126_image_resolution.h"

namespace image = bl::artist126::image;

void test_a126_image_resolution() {
  test("image resolution presets retain landscape and portrait proportions", [] {
    struct Entry {
      image::Preset preset;
      int edge;
    };
    const Entry presets[] = {{image::Preset::P256, 256},   {image::Preset::P512, 512},
                             {image::Preset::P1024, 1024}, {image::Preset::P2048, 2048},
                             {image::Preset::P4096, 4096}, {image::Preset::P8192, 8192}};
    const auto original = image::resolve(3200, 800, image::Preset::Original);
    CHECK(original.width == 3200 && original.height == 800);
    for (const auto &entry : presets) {
      const auto landscape = image::resolve(16384, 4096, entry.preset);
      const auto portrait = image::resolve(4096, 16384, entry.preset);
      const auto tiny = image::resolve(1, 3, entry.preset);
      CHECK(landscape.width == entry.edge && landscape.height == entry.edge / 4);
      CHECK(portrait.width == entry.edge / 4 && portrait.height == entry.edge);
      CHECK(tiny.width == 1 && tiny.height == 3);
    }
    const auto custom = image::resolve(7, 12, image::Preset::Custom, 5);
    CHECK(custom.width == 3 && custom.height == 5);
    const auto thin = image::resolve(1, 7000, image::Preset::P256);
    CHECK(thin.width == 1 && thin.height == 256);
  });

  test("image resolution Auto fits the peer and refuses invalid explicit limits", [] {
    const auto fitted = image::resolve(1600, 900, image::Preset::Auto, 0, 512);
    CHECK(fitted.width == 512 && fitted.height == 288);
    const auto tiny = image::resolve(23, 5, image::Preset::Auto, 0, 512);
    CHECK(tiny.width == 23 && tiny.height == 5);
    const auto original = image::resolve(1600, 900, image::Preset::Original, 0, 512);
    const auto unsupported = image::resolve(128, 32, image::Preset::P1024, 0, 512);
    const auto custom = image::resolve(1600, 900, image::Preset::Custom, 513, 512);
    const auto invalid = image::resolve(1600, 900, image::Preset::Custom, 0, 512);
    const auto bad_source = image::resolve(0, 900, image::Preset::Auto);
    for (const auto refused : {original, unsupported, custom, invalid, bad_source}) {
      CHECK(refused.width == 0 && refused.height == 0);
    }
  });
}
