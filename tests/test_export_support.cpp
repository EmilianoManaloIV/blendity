// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/image/export_support.h"

namespace {
namespace output = bl::image_export;
using output::Format;
using output::Role;

output::Receiver peer(std::initializer_list<std::string_view> keys, bool png_only = false) {
  return output::receiver(link127::report([&](const char *key, int version) {
    return version == 1 && std::find(keys.begin(), keys.end(), key) != keys.end();
  }, png_only));
}

Bitmap decode_copy(const artist126::codec::Result &result) {
  Bitmap decoded;
  std::string error;
  CHECK(result.error.empty());
  CHECK(decode_image_own(result.bytes, decoded, error));
  return decoded;
}
}  // namespace

void run_export_support_tests() {
  test("PNG keeps transparency at either effort and refuses missing receiver permissions", [] {
    const Bitmap source{1, 1, false, {55, 23, 1, 102}, {}};
    const auto paired = peer({"texture126", "alpha126", "jpeg", "hdr126", "exrzip"}, true);
    CHECK(!paired.jpeg && !paired.exr_zip);
    for (int level : {0, 9}) {
      const output::Options options{Format::PNG, level};
      CHECK(decode_copy(output::encode(source, Role::Color, options, paired)).rgba8 == source.rgba8);
    }
    CHECK(!output::check(source, Role::Color, {Format::PNG, 10}, paired).supported);
    CHECK(!output::check(source, Role::Color, {}, peer({"alpha126"})).supported);
    CHECK(!output::check(source, Role::Color, {Format::JPEG}, paired).supported);
    const auto rgb = peer({"texture126"});
    CHECK(!output::check(source, Role::Packed, {}, rgb).supported);
    const auto warning = output::check(source, Role::Color, {}, rgb);
    CHECK(warning.supported && warning.loss.alpha && !warning.loss.precision);
    CHECK(output::encode(source, Role::Color, {}, rgb).bytes.empty());
    const auto copy = decode_copy(output::encode(source, Role::Color, {}, rgb, warning.loss));
    CHECK(copy.rgba8 == std::vector<uint8_t>({55, 23, 1, 255}));
  });

  test("Declining JPEG preserves the last PNG and a changed receiver cancels approval", [] {
    const Bitmap source{1, 1, false, {200, 70, 20, 64}, {}};
    const auto target = peer({"texture126", "jpeg", "alpha126"});
    const auto previous = output::encode(source, Role::Color, {}, target);
    CHECK(!previous.bytes.empty());
    std::string asset = previous.bytes;
    const output::Options jpeg{Format::JPEG, 6, 100};
    const auto warning = output::check(source, Role::Color, jpeg, target);
    CHECK(warning.supported && warning.loss.alpha && warning.loss.precision);
    CHECK(warning.message.find("alpha") != std::string::npos);
    CHECK(warning.message.find("precision") != std::string::npos);
    for (output::Loss accepted : {output::Loss{}, output::Loss{false, false, true}}) {
      const auto pending = output::encode(source, Role::Color, jpeg, target, accepted);
      if (!pending.bytes.empty()) asset = pending.bytes;
      CHECK(!pending.error.empty() && asset == previous.bytes);
    }
    CHECK(output::encode(source, Role::Color, jpeg, peer({"texture126"}), warning.loss).bytes.empty());
    const auto copy = decode_copy(output::encode(source, Role::Color, jpeg, target, warning.loss));
    CHECK(copy.width == 1 && copy.height == 1 && copy.rgba8.size() == 4 && copy.rgba8[3] == 255);
    CHECK(source.rgba8[3] == 64);
    CHECK(!output::check(source, Role::Normal, jpeg, target).supported);
    CHECK(!output::check(source, Role::Color, {Format::JPEG, 6, 0}, target).supported);
  });

  test("Lightmap PNG distinguishes precision loss from clipping and preserves linear channels", [] {
    Bitmap source{1, 1, true, {}, {0.5f, 1.0f, 0.0f, 0.25f}};
    const auto target = output::local_receiver();
    const auto low = output::check(source, Role::Lightmap, {}, target);
    CHECK(low.supported && low.loss.precision && !low.loss.hdr && !low.loss.alpha);
    source.rgbaf[1] = 70000.0f;
    source.rgbaf[2] = -0.125f;
    const auto high = output::check(source, Role::Lightmap, {}, target);
    CHECK(high.supported && high.loss.precision && high.loss.hdr && !high.loss.alpha);
    CHECK(high.message.find("HDR") != std::string::npos);
    CHECK(output::encode(source, Role::Lightmap, {}, target, low.loss).bytes.empty());
    const auto copy = decode_copy(output::encode(source, Role::Lightmap, {}, target, high.loss));
    CHECK(copy.rgba8 == std::vector<uint8_t>({128, 255, 0, 64}));
    CHECK(source.rgbaf[1] == 70000.0f);
    source.rgbaf[3] = 1.25f;
    CHECK(output::check(source, Role::Lightmap, {}, target).loss.alpha);
    source.rgbaf[0] = kNaN;
    CHECK(!output::check(source, Role::Lightmap, {}, target).supported);
  });

  test("ZIP FLOAT EXR needs both receiver permissions and a working encoder", [] {
    const Bitmap source{1, 1, true, {}, {-0.25f, 70000.125f, 1.000123f, 0.125f}};
    const output::Options exr{Format::EXR};
    for (const auto target : {peer({"texture126", "hdr126"}), peer({"texture126", "exrzip"})})
      CHECK(!output::check(source, Role::Lightmap, exr, target).supported);
    const auto target = peer({"texture126", "alpha126", "hdr126", "exrzip"});
    const auto check = output::check(source, Role::Lightmap, exr, target);
    CHECK(check.supported == exr_available() && !check.loss.any());
    const auto copy = output::encode(source, Role::Lightmap, exr, target);
    if (exr_available()) {
      artist126::codec::Settings settings;
      settings.format = artist126::codec::Format::Exr;
      settings.exr_zip = true;
      CHECK(!copy.bytes.empty() && copy.bytes == artist126::codec::encode_exr(source, settings).bytes);
    }
    else CHECK(copy.bytes.empty() && !copy.error.empty());
  });

  test("Missing pixels and oversized copies leave the receiver unchanged", [] {
    const auto target = peer({"texture126"});
    CHECK(!output::check({}, Role::Color, {}, target).supported);
    const Bitmap wide{2049, 1, false, std::vector<uint8_t>(2049 * 4, 255), {}};
    CHECK(!output::check(wide, Role::Color, {}, target).supported);
    CHECK(output::check(wide, Role::Color, {}, peer({"texture126", "edge4096"})).supported);
  });

  test("Packed PNG retains the fourth channel and refuses obsolete loss approval", [] {
    Bitmap source{2, 1, false, {3, 7, 9, 0, 10, 12, 16, 203}, {}};
    const auto target = peer({"texture126", "alpha126", "jpeg"});
    const auto before = source.rgba8;
    CHECK(output::encode(source, Role::Packed, {}, target, {true, false, false}).bytes.empty());
    CHECK(decode_copy(output::encode(source, Role::Packed, {}, target)).rgba8 == before);
    for (auto role : {Role::Packed, Role::Normal, Role::Mask, Role::Lightmap})
      CHECK(!output::check(source, role, {Format::JPEG}, target).supported);
    CHECK(source.rgba8 == before);
    source.rgba8.pop_back();
    CHECK(!output::check(source, Role::Packed, {}, target).supported);
    source.rgba8 = before;
    source.rgbaf.resize(8);
    CHECK(output::encode(source, Role::Packed, {}, target).bytes.empty());
  });
}
