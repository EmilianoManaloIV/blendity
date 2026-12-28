// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/image/artist126/a126_image_choice.h"

namespace image = bl::artist126::image;

void test_a126_image_choice() {
  test("image Auto selects safe formats and sizes from each destination's advertised capabilities", [] {
    const Bitmap opaque{4, 2, false, std::vector<uint8_t>(32, 255), {}};
    const Bitmap hdr{1, 1, true, {}, {5.0f, 2.0f, -0.5f, 0.75f}};
    struct Entry {
      image::Options options;
      const char *destination;
      image::Format color;
      int width;
      int height;
    };
    // These are negotiated test capabilities, with different limits for each peer.
    const Entry peers[] = {
        {{image::Destination::Unity, true, true, false, false, 2, false}, "Unity", image::Format::PNG, 2, 1},
        {{image::Destination::Unreal, true, true, true, false, 4, true}, "Unreal", image::Format::JPEG, 4, 2},
        {{image::Destination::Godot, true, false, true, false, 3, true}, "Godot", image::Format::PNG, 3, 2},
        {{image::Destination::Blender, false, true, true, false, 8, false}, "Blender", image::Format::Auto, 4, 2},
    };
    for (const auto &peer : peers) {
      const auto color = image::choose(opaque, image::Role::Color, peer.options);
      CHECK(color.format == peer.color);
      CHECK(color.ready == (peer.color != image::Format::Auto));
      CHECK(color.size.width == peer.width && color.size.height == peer.height);
      if (peer.color == image::Format::JPEG) CHECK(!color.reason.empty());
      if (!color.ready) {
        CHECK(color.reason.find(peer.destination) != std::string::npos);
        CHECK(color.reason.find("JPEG") != std::string::npos);
        const auto accepted = image::choose(opaque, image::Role::Color, peer.options, image::Format::JPEG);
        CHECK(accepted.ready && accepted.format == image::Format::JPEG);
      }

      const auto lightmap = image::choose(hdr, image::Role::Lightmap, peer.options);
      CHECK(lightmap.ready == peer.options.exr);
      if (lightmap.ready) CHECK(lightmap.format == image::Format::EXR);
      else CHECK(lightmap.reason.find(peer.destination) != std::string::npos);
    }
  });

  test("image format refusal preserves alpha, material channels and the original pixels", [] {
    const image::Options peer{image::Destination::Unreal, true, true, true, true, 3, true};
    Bitmap source{2, 1, false, {17, 33, 51, 127, 255, 120, 8, 255}, {}};
    const auto original = source.rgba8;
    for (const auto role : {image::Role::Color, image::Role::LinearColor, image::Role::Normal, image::Role::Mask,
                            image::Role::Packed}) {
      const auto refused = image::choose(source, role, peer, image::Format::JPEG);
      CHECK(!refused.ready && refused.format == image::Format::JPEG && !refused.reason.empty());
      const auto safe = image::choose(source, role, peer);
      CHECK(safe.ready && safe.format == image::Format::PNG);
    }
    CHECK(source.width == 2 && source.height == 1 && !source.is_float && source.rgba8 == original);

    const Bitmap opaque{1, 1, false, {255, 255, 255, 255}, {}};
    const auto normal = image::choose(opaque, image::Role::Normal, peer, image::Format::JPEG);
    CHECK(!normal.ready && normal.format == image::Format::JPEG && !normal.reason.empty());
    const auto packed = image::choose(opaque, image::Role::Packed, peer, image::Format::JPEG);
    CHECK(!packed.ready && packed.format == image::Format::JPEG && !packed.reason.empty());

    const Bitmap hdr{1, 1, true, {}, {3.0f, -0.5f, 0.125f, 0.75f}};
    for (const auto requested : {image::Format::PNG, image::Format::JPEG, image::Format::HDR}) {
      const auto refused = image::choose(hdr, image::Role::Lightmap, peer, requested);
      CHECK(!refused.ready && refused.format == requested);
      CHECK(refused.reason.find("EXR") != std::string::npos);
    }
    const auto accepted = image::choose(hdr, image::Role::Lightmap, peer, image::Format::EXR);
    CHECK(accepted.ready && accepted.format == image::Format::EXR);
  });

  test("image choice asks for an explicit alternative when the peer cannot fulfill the selection", [] {
    const image::Options peer{image::Destination::Godot, true, false, false, false, 3, false};
    const Bitmap source{4, 2, false, std::vector<uint8_t>(32, 255), {}};
    const auto too_large = image::choose(source, image::Role::Color, peer, image::Format::PNG, image::Preset::Original);
    CHECK(!too_large.ready && too_large.format == image::Format::PNG && !too_large.reason.empty());
    const auto scaled = image::choose(source, image::Role::Color, peer, image::Format::PNG, image::Preset::Custom, 2);
    CHECK(scaled.ready && scaled.format == image::Format::PNG);
    CHECK(scaled.size.width == 2 && scaled.size.height == 1);

    const auto unsupported = image::choose(source, image::Role::Color, peer, image::Format::JPEG);
    CHECK(!unsupported.ready && unsupported.format == image::Format::JPEG);
    CHECK(unsupported.reason.find("Godot") != std::string::npos);
    CHECK(unsupported.reason.find("PNG") != std::string::npos);

    const auto invalid_source = image::choose(Bitmap{}, image::Role::Color, peer);
    CHECK(!invalid_source.ready && !invalid_source.reason.empty());
  });

  test("image format refusal offers only alternatives that preserve required channels", [] {
    const image::Options jpeg_only{image::Destination::Blender, false, true, false, false, 8192, false};
    const Bitmap opaque{1, 1, false, {51, 102, 153, 255}, {}};
    const auto exr = image::choose(opaque, image::Role::Color, jpeg_only, image::Format::EXR);
    CHECK(!exr.ready && exr.format == image::Format::EXR);
    CHECK(exr.reason.find("JPEG") != std::string::npos);
    CHECK(exr.reason.find("lossy") != std::string::npos);
    const auto accepted_jpeg = image::choose(opaque, image::Role::Color, jpeg_only, image::Format::JPEG);
    CHECK(accepted_jpeg.ready && accepted_jpeg.format == image::Format::JPEG);

    const Bitmap transparent{1, 1, false, {51, 102, 153, 127}, {}};
    for (const auto requested : {image::Format::EXR, image::Format::HDR}) {
      const auto alpha = image::choose(transparent, image::Role::Color, jpeg_only, requested);
      const auto packed = image::choose(opaque, image::Role::Packed, jpeg_only, requested);
      CHECK(!alpha.ready && alpha.format == requested && alpha.reason.find("JPEG") == std::string::npos);
      CHECK(!packed.ready && packed.format == requested && packed.reason.find("JPEG") == std::string::npos);
    }

    const image::Options png_peer{image::Destination::Unity, true, true, false, false, 8192, true};
    const auto hdr = image::choose(opaque, image::Role::Color, png_peer, image::Format::HDR);
    CHECK(!hdr.ready && hdr.format == image::Format::HDR);
    CHECK(hdr.reason.find("PNG") != std::string::npos);
    const auto accepted_png = image::choose(opaque, image::Role::Color, png_peer, image::Format::PNG);
    CHECK(accepted_png.ready && accepted_png.format == image::Format::PNG);
  });
}
