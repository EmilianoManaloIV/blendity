// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/texture/artist126/a126_codec_convert.h"

namespace {
namespace codec = bl::artist126::codec;

constexpr int kBorderX = 43;

Bitmap gradient_with_border() {
  Bitmap image;
  image.width = 99;
  image.height = 61;
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      const auto gray = uint8_t((x < kBorderX ? 16 : 156) + x / 4 + y);
      const int color = x > 64 ? (x - 65) / 3 : 0;
      image.rgba8.insert(image.rgba8.end(), {gray, uint8_t(gray + color), uint8_t(gray - color), 255});
    }
  }
  return image;
}

bool decode_copy(const codec::Result &encoded, Bitmap &decoded, const Bitmap &source) {
  if (!encoded.error.empty() || encoded.bytes.empty()) return false;
  std::string error;
  return decode_image_own(encoded.bytes, decoded, error) && !decoded.is_float &&
         decoded.width == source.width && decoded.height == source.height &&
         decoded.rgba8.size() == source.rgba8.size();
}

double border_mean_error(const Bitmap &source, const Bitmap &decoded) {
  constexpr int band = 4;
  int sum = 0;
  for (int y = 0; y < source.height; ++y) {
    for (int x = kBorderX - band; x < kBorderX + band; ++x) {
      const size_t pixel = (size_t(y) * source.width + x) * 4;
      for (size_t channel = 0; channel < 3; ++channel)
        sum += std::abs(int(source.rgba8[pixel + channel]) - decoded.rgba8[pixel + channel]);
    }
  }
  return double(sum) / (source.height * 2 * band * 3);
}

bool refused(const codec::Result &result) {
  return result.bytes.empty() && !result.error.empty() && !result.reused;
}

}  // namespace

void test_a126_codec_color() {
  test("Texture copy keeps every gradient and edge sample at PNG levels 0 and 9", [] {
    const Bitmap source = gradient_with_border();
    codec::Settings settings;
    settings.png_level = 0;
    const auto stored = codec::encode_color(source, settings);
    settings.png_level = 9;
    const auto compressed = codec::encode_color(source, settings);
    CHECK(compressed.bytes.size() < stored.bytes.size());
    for (const auto *encoded : {&stored, &compressed}) {
      CHECK(encoded->bytes.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0);
      Bitmap decoded;
      CHECK(decode_copy(*encoded, decoded, source));
      CHECK(decoded.rgba8 == source.rgba8);
    }
  });

  test("Texture copy JPEG at quality 95 preserves a hard edge better than quality 20", [] {
    const Bitmap source = gradient_with_border();
    codec::Settings settings;
    settings.format = codec::Format::Jpeg;
    settings.jpeg_quality = 20;
    const auto small = codec::encode_color(source, settings);
    settings.jpeg_quality = 95;
    const auto detailed = codec::encode_color(source, settings);
    CHECK(small.bytes.compare(0, 2, "\xff\xd8", 2) == 0);
    CHECK(detailed.bytes.compare(0, 2, "\xff\xd8", 2) == 0);
    CHECK(detailed.bytes.size() > small.bytes.size());
    Bitmap low, high;
    const bool low_ok = decode_copy(small, low, source);
    const bool high_ok = decode_copy(detailed, high, source);
    CHECK(low_ok && high_ok);
    if (!low_ok || !high_ok) return;
    const double low_error = border_mean_error(source, low);
    const double high_error = border_mean_error(source, high);
    std::printf("    JPEG edge mean absolute error @20 %.2f, @95 %.2f\n", low_error, high_error);
    CHECK(high_error < low_error && high_error < 8.0);
  });

  test("Texture copy PNG preserves hidden RGB and fractional alpha for color and data", [] {
    Bitmap source;
    source.width = 3;
    source.height = 2;
    source.rgba8 = {243, 2, 17, 0, 5, 148, 73, 96, 11, 22, 33, 255,
                    1, 222, 79, 3, 40, 41, 42, 120, 7, 83, 51, 0};
    codec::Settings settings;
    for (bool data : {false, true}) {
      settings.data = data;
      const auto encoded = codec::encode_color(source, settings);
      Bitmap decoded;
      CHECK(decode_copy(encoded, decoded, source));
      CHECK(decoded.rgba8 == source.rgba8);
      if (data) CHECK(encoded.bytes.find("iCCP") == std::string::npos &&
                      encoded.bytes.find("sRGB") == std::string::npos);
    }
  });

  test("Texture copy refuses invalid levels and malformed, translucent or data JPEG input", [] {
    Bitmap source = gradient_with_border();
    codec::Settings settings;
    for (int level : {-1, 10}) {
      settings.png_level = level;
      CHECK(refused(codec::encode_color(source, settings)));
    }
    settings.format = codec::Format::Jpeg;
    for (int quality : {0, 101}) {
      settings.jpeg_quality = quality;
      CHECK(refused(codec::encode_color(source, settings)));
    }
    for (int quality : {1, 100}) {
      settings.jpeg_quality = quality;
      Bitmap decoded;
      CHECK(decode_copy(codec::encode_color(source, settings), decoded, source));
    }
    settings.data = true;
    CHECK(refused(codec::encode_color(source, settings)));
    settings.data = false;
    source.rgba8[3] = 254;
    CHECK(refused(codec::encode_color(source, settings)));
    source.rgba8[3] = 255;
    --source.width;
    CHECK(refused(codec::encode_color(source, settings)));

    settings.format = codec::Format::Png;
    settings.png_level = 0;
    ++source.width;
    source.rgba8.pop_back();
    CHECK(refused(codec::encode_color(source, settings)));
    CHECK(refused(codec::encode_color(Bitmap{}, settings)));
  });
}
