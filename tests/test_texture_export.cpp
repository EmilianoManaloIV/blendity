// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/image/texture_export.h"

namespace {

using image_export::TextureCopy;

Bitmap decoded_texture(const TextureCopy &copy) {
  Bitmap decoded;
  std::string error;
  CHECK(copy.payload.error.empty());
  CHECK(!copy.payload.bytes.empty() && decode_image_own(copy.payload.bytes, decoded, error));
  CHECK(decoded.width == copy.size.width && decoded.height == copy.size.height);
  return decoded;
}

int jpeg_dc_step(const std::string &bytes) {
  const size_t table = bytes.find(std::string("\xff\xdb\x00\x43\x00", 5));
  if (table == std::string::npos || bytes.size() - table < 6) return -1;
  return static_cast<uint8_t>(bytes[table + 5]);
}

}  // namespace

void test_texture_export() {
  using namespace image_export;
  using export_preferences::Fields;

  test("Original and capped texture copies preserve aspect and never enlarge the source", [] {
    Bitmap source{3, 5, false, std::vector<uint8_t>(60, 255), {}};
    source.rgba8[0] = 17;
    source.rgba8[3] = 0;
    const auto before = source.rgba8;
    Receiver target = local_receiver();
    target.max_edge = 5;
    for (const char *resolution : {"original", "4096"}) {
      const auto result = decoded_texture(export_texture(source, Role::Color, {resolution, "", ""}, target));
      CHECK(result.width == 3 && result.height == 5 && result.rgba8 == before);
    }
    target.max_edge = 3;
    CHECK(export_texture(source, Role::Color, {"original", "", ""}, target).payload.bytes.empty());
    for (const char *resolution : {"auto", "3"}) {
      const auto result = decoded_texture(export_texture(source, Role::Color, {resolution, "PNG", "auto"}, target));
      CHECK(result.width == 2 && result.height == 3);
    }
    CHECK(source.rgba8 == before);
  });

  test("Texture reduction filters color in linear light and keeps data, normals and coverage distinct", [] {
    const Fields half{"1", "png", ""};
    const auto target = local_receiver();
    const Bitmap ramp{2, 1, false, {0, 0, 0, 255, 255, 255, 255, 255}, {}};
    const auto color = export_texture(ramp, Role::Color, half, target);
    const auto mask = export_texture(ramp, Role::Mask, half, target);
    CHECK(color.payload.bytes.find("iCCP") != std::string::npos);
    CHECK(mask.payload.bytes.find("iCCP") == std::string::npos);
    CHECK(decoded_texture(color).rgba8 == std::vector<uint8_t>({188, 188, 188, 255}));
    CHECK(decoded_texture(mask).rgba8 == std::vector<uint8_t>({128, 128, 128, 255}));
    const Bitmap cutout{2, 1, false, {255, 0, 0, 255, 0, 0, 255, 0}, {}};
    const auto red = decoded_texture(export_texture(cutout, Role::Color, half, target));
    CHECK(red.rgba8 == std::vector<uint8_t>({255, 0, 0, 128}));
    const Bitmap normal{2, 1, false, {255, 128, 128, 0, 128, 255, 127, 255}, {}};
    const auto diagonal = decoded_texture(export_texture(normal, Role::Normal, half, target));
    CHECK(diagonal.rgba8 == std::vector<uint8_t>({218, 218, 128, 128}));
  });

  test("Linear float texture reduction applies the display curve only to approved color copies", [] {
    const Bitmap source{2, 1, true, {}, {0, 0, 0, 1, 1, 1, 1, 1}};
    const Fields png{"1", "png", ""};
    const auto target = local_receiver();
    CHECK(!export_texture(source, Role::Color, {"", "exr", "0"}, target).decision.supported);
    for (Role role : {Role::Color, Role::LinearColor}) {
      const auto pending = export_texture(source, role, png, target);
      CHECK(pending.payload.bytes.empty() && pending.decision.loss.precision);
      const auto result = decoded_texture(export_texture(source, role, png, target, pending.decision.loss));
      CHECK(result.rgba8.size() == 4 && result.rgba8[0] == (role == Role::Color ? 188 : 128));
    }
  });

  test("Higher PNG effort compresses flat color without changing pixels", [] {
    const Bitmap white{64, 64, false, std::vector<uint8_t>(64 * 64 * 4, 255), {}};
    const auto stored = export_texture(white, Role::Color, {"", "png", "0"}, local_receiver());
    const auto compact = export_texture(white, Role::Color, {"", "png", "100"}, local_receiver());
    CHECK(stored.options.png_level == 0 && compact.options.png_level == 9);
    CHECK(stored.payload.bytes.size() > compact.payload.bytes.size());
    CHECK(decoded_texture(stored).rgba8 == white.rgba8);
    CHECK(decoded_texture(compact).rgba8 == white.rgba8);
  });

  test("JPEG quality changes the luminance table only after approving the copy's losses", [] {
    const Bitmap gray{8, 8, false, std::vector<uint8_t>(8 * 8 * 4, 128), {}};
    const auto target = local_receiver();
    for (const char *quality : {"0", "50", "100"}) {
      const Fields fields{"original", "JPEG", quality};
      const auto pending = export_texture(gray, Role::Color, fields, target);
      CHECK(pending.payload.bytes.empty() && !pending.payload.error.empty());
      CHECK(pending.decision.supported && pending.decision.loss.alpha && pending.decision.loss.precision);
      CHECK(export_texture(gray, Role::Color, fields, target, {false, false, true}).payload.bytes.empty());
      const auto copy = export_texture(gray, Role::Color, fields, target, pending.decision.loss);
      CHECK(jpeg_dc_step(copy.payload.bytes) == (*quality == '0' ? 255 : *quality == '5' ? 16 : 1));
      const auto result = decoded_texture(copy);
      CHECK(result.rgba8.size() == 256 && result.rgba8[0] == 128 && result.rgba8[3] == 255);
    }
    CHECK(gray.rgba8[3] == 128);
  });

  test("Invalid settings, unsupported maps and stale texture pixels produce no replacement", [] {
    Bitmap source{2, 1, false, std::vector<uint8_t>(8, 255), {}};
    for (const Fields &fields : std::vector<Fields>{{"0", "", ""}, {"3px", "", ""}, {"2147483648", "", ""},
                                                   {"", "unknown", ""}, {"", "png", "101"}, {"", "jpeg", "-1"}}) {
      const auto result = export_texture(source, Role::Color, fields, local_receiver());
      CHECK(!result.decision.supported && result.payload.bytes.empty() && !result.payload.error.empty());
    }
    CHECK(!export_texture(source, Role::Normal, {"", "jpeg", ""}, local_receiver()).decision.supported);
    CHECK(export_texture(source, Role::Color, {}, {}).payload.bytes.empty());
    source.rgba8.pop_back();
    CHECK(export_texture(source, Role::Color, {"1", "", ""}, local_receiver()).payload.bytes.empty());
    CHECK(export_texture({}, Role::Color, {}, local_receiver()).payload.bytes.empty());
  });

  test("A one-row texture keeps both ends in a capped copy and retries from the original", [] {
    const Bitmap source{4, 1, false, {0, 0, 0, 255, 0, 0, 0, 255,
                                     255, 255, 255, 255, 255, 255, 255, 255}, {}};
    const auto before = source.rgba8;
    auto target = local_receiver();
    target.max_edge = 2;
    CHECK(export_texture(source, Role::Mask, {"3", "png", ""}, target).payload.bytes.empty());
    for (const char *cap : {"auto", "2"}) {
      const auto result = decoded_texture(export_texture(source, Role::Mask, {cap, "png", "0"}, target));
      CHECK(result.width == 2 && result.height == 1);
      CHECK(result.rgba8 == std::vector<uint8_t>({0, 0, 0, 255, 255, 255, 255, 255}));
    }
    target.max_edge = 4;
    CHECK(decoded_texture(export_texture(source, Role::Mask, {"original", "png", ""}, target)).rgba8 == before);
    CHECK(source.rgba8 == before);
  });
}
