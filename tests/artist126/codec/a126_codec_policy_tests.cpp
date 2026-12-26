// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/texture/artist126/a126_codec_prepare.h"

void test_a126_codec_policy() {
  namespace codec = bl::artist126::codec;
  namespace image = bl::artist126::image;
  test("Opaque canvas keeps RGB while a constant packed alpha channel remains RGBA", [] {
    const std::vector<uint32_t> px{0xff112233, 0xff445566};
    const auto rgb = codec::convert_canvas(px, 2, 1, false);
    CHECK(rgb.bytes.size() > 25 && rgb.bytes[25] == 2);
    CHECK(rgb.bytes == encode_png(px.data(), 2, 1, 2, false));
    const auto rgba = codec::convert_canvas(px, 2, 1, true);
    CHECK(rgba.bytes.size() > 25 && rgba.bytes[25] == 6);
    CHECK(rgba.bytes == encode_png(px.data(), 2, 1, 2, true));
    CHECK(codec::convert_canvas(px, 2, 1, false).reused);
  });

  test("Texture copy uses the same non-default compression for baking, packed export and transfer", [] {
    Bitmap source;
    source.width = 2;
    source.height = 1;
    source.rgba8 = {1, 2, 3, 255, 4, 5, 6, 255};
    const std::vector<uint32_t> px{0xff010203, 0xff040506};
    const codec::Compression values{{"rough.png", 0}};
    struct Inputs { TextureRef base_map, roughness_map, metallic_map, normal_map; } maps;
    maps.roughness_map.path = "rough.png";
    const auto levels = codec::bake_compression(values, std::vector<Inputs *>{&maps});
    CHECK(levels[0] == -1 && levels[1] == 0);
    const auto bake = codec::png_output(px, 2, 1, false, true, levels[1]);
    const auto packed = codec::png_output(px, 2, 1, false, true, codec::compression_for(values, "rough.png"));
    CHECK(!bake.bytes.empty() && packed.bytes == bake.bytes && packed.reused);
    codec::Request request;
    request.role = image::Role::Mask;
    request.compression = 0;
    for (auto destination : {image::Destination::Unity, image::Destination::Unreal,
                             image::Destination::Godot, image::Destination::Blender}) {
      request.receiver.destination = destination;
      const auto copy = codec::prepare(source, request);
      CHECK(copy.payload.reused && copy.payload.bytes == bake.bytes);
      CHECK(copy.sizes.valid && copy.sizes.file_bytes == bake.bytes.size() && copy.sizes.transfer_bytes == 0);
    }
    request.compression = 100;
    CHECK(codec::prepare(source, request).payload.bytes != bake.bytes);
    request.role = image::Role::Packed;
    CHECK(!codec::prepare(source, request).payload.error.empty());
    request.alpha_supported = true;
    const auto rgba = codec::prepare(source, request);
    CHECK(rgba.payload.bytes.size() > 25 && rgba.payload.bytes[25] == 6);
    request.preset = image::Preset::Custom;
    request.custom_edge = 1;
    const auto scaled = codec::prepare(source, request);
    CHECK(scaled.choice.size.width == 1 && !scaled.payload.bytes.empty());
    CHECK(source.width == 2 && source.rgba8.size() == 8);
  });
}
