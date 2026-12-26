// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/core/hash.h"
#include "../../../src/texture/artist126/a126_codec_canvas.h"

void test_a126_codec_color();
void test_a126_codec_exr();

namespace {
namespace codec = bl::artist126::codec;
constexpr size_t callers = 4;

Bitmap opaque_pattern(int width, int height) {
  Bitmap image;
  image.width = width;
  image.height = height;
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x)
      image.rgba8.insert(image.rgba8.end(), {uint8_t(x * 17), uint8_t(y * 13),
                                            uint8_t((x + y) * 9), 255});
  return image;
}

void check_png_pixels(const codec::Result &result, const Bitmap &expected) {
  Bitmap decoded;
  std::string error;
  CHECK(result.error.empty());
  CHECK(decode_image_own(result.bytes, decoded, error));
  CHECK(!decoded.is_float && decoded.width == expected.width && decoded.height == expected.height);
  CHECK(decoded.rgba8 == expected.rgba8);
}

bool refused(const codec::Result &result) {
  return result.bytes.empty() && !result.error.empty() && !result.reused;
}

}  // namespace

void test_a126_codec_core() {
  test_a126_codec_color();
  test_a126_codec_exr();

  test("Texture export and transfer reuse identical copies and refresh after pixel or setting changes", [] {
    Bitmap source = opaque_pattern(13, 7);
    const auto original = source.rgba8;
    const auto source_hash = fnv1a(source.rgba8.data(), source.rgba8.size());
    codec::Settings settings;
    settings.png_level = 0;
    const auto first = codec::convert(source, settings);
    CHECK(!first.reused);
    check_png_pixels(first, source);

    Bitmap independent_copy = source;
    auto result = codec::convert(independent_copy, settings);
    CHECK(result.reused && result.error.empty() && result.bytes == first.bytes);

    ++independent_copy.rgba8[0];
    result = codec::convert(independent_copy, settings);
    CHECK(!result.reused && result.bytes != first.bytes);
    check_png_pixels(result, independent_copy);

    Bitmap reshaped = source;
    std::swap(reshaped.width, reshaped.height);
    result = codec::convert(reshaped, settings);
    CHECK(!result.reused && result.bytes != first.bytes);
    check_png_pixels(result, reshaped);

    settings.png_level = 9;
    const auto smaller = codec::convert(source, settings);
    CHECK(!smaller.reused && smaller.bytes.size() < first.bytes.size());
    check_png_pixels(smaller, source);

    settings.data = true;
    const auto data_png = codec::convert(source, settings);
    CHECK(!data_png.reused && data_png.bytes != smaller.bytes);
    check_png_pixels(data_png, source);
    CHECK(codec::convert(source, settings).reused);

    settings.data = false;
    settings.format = codec::Format::Jpeg;
    const auto jpeg = codec::convert(source, settings);
    CHECK(!jpeg.reused && jpeg.error.empty() && jpeg.bytes.compare(0, 2, "\xff\xd8", 2) == 0);
    settings.jpeg_quality = 20;
    const auto lower_quality = codec::convert(source, settings);
    CHECK(!lower_quality.reused && lower_quality.error.empty() && lower_quality.bytes != jpeg.bytes);
    CHECK(codec::convert(source, settings).reused);
    CHECK(source.rgba8 == original);
    CHECK(fnv1a(source.rgba8.data(), source.rgba8.size()) == source_hash);
  });

  test("A rejected texture conversion reports the current failure and keeps the last valid copy usable", [] {
    const Bitmap source = opaque_pattern(11, 5);
    codec::Settings settings;
    settings.png_level = 0;
    const auto first = codec::convert(source, settings);
    check_png_pixels(first, source);
    ++settings.png_level;
    Bitmap malformed = source;
    malformed.rgba8.resize(4);
    CHECK(refused(codec::convert(malformed, settings)));

    settings.png_level = 10;
    CHECK(refused(codec::convert(source, settings)));
    settings.png_level = 0;
    const auto recovered = codec::convert(source, settings);
    CHECK(recovered.reused && recovered.bytes == first.bytes);
    check_png_pixels(recovered, source);
  });

  test("Texture export and transfer can reuse the same conversion on concurrent background callers", [] {
    const Bitmap source = opaque_pattern(97, 37);
    const auto expected = codec::convert(source);
    CHECK(expected.error.empty() && !expected.bytes.empty());

    std::atomic<size_t> ready{0};
    std::atomic<bool> start{false};
    std::array<codec::Result, callers> results;
    std::array<std::thread, callers> threads;
    for (size_t i = 0; i < callers; ++i) {
      threads[i] = std::thread([&, i] {
        const Bitmap copy = source;
        ++ready;
        while (!start.load()) std::this_thread::yield();
        results[i] = codec::convert(copy);
      });
    }
    while (ready.load() != callers) std::this_thread::yield();
    start.store(true);
    for (auto &thread : threads) thread.join();
    for (const auto &result : results)
      CHECK(result.reused && result.error.empty() && result.bytes == expected.bytes);
  });

  test("Render output uses the same texture conversion and preserves packed pixels and requested alpha", [] {
    const std::vector<uint32_t> canvas = {0x00123456, 0x403377aa, 0x80238911, 0xffa86743};
    const auto original = canvas;
    Bitmap expected;
    expected.width = 2;
    expected.height = 2;
    expected.rgba8 = {0x12, 0x34, 0x56, 0, 0x33, 0x77, 0xaa, 64,
                      0x23, 0x89, 0x11, 128, 0xa8, 0x67, 0x43, 255};
    const auto transparent = codec::convert_canvas(canvas, 2, 2, true);
    check_png_pixels(transparent, expected);
    const auto shared = codec::convert(expected);
    CHECK(shared.reused && shared.error.empty() && shared.bytes == transparent.bytes);

    for (size_t i = 3; i < expected.rgba8.size(); i += 4) expected.rgba8[i] = 255;
    check_png_pixels(codec::convert_canvas(canvas, 2, 2, false), expected);
    CHECK(refused(codec::convert_canvas(canvas, 2, 3, true)));
    CHECK(refused(codec::convert_canvas({}, 0, 0, false)));

    codec::Settings jpeg;
    jpeg.format = codec::Format::Jpeg;
    CHECK(refused(codec::convert_canvas(canvas, 2, 2, true, jpeg)));
    const auto opaque = codec::convert_canvas(canvas, 2, 2, false, jpeg);
    Bitmap decoded;
    std::string error;
    CHECK(opaque.error.empty() && decode_image_own(opaque.bytes, decoded, error));
    CHECK(decoded.width == 2 && decoded.height == 2);
    CHECK(canvas == original);
  });
}
