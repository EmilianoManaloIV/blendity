// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/texture/artist126/a126_codec_convert.h"

#ifdef BL_WITH_OPENEXR
#  include <OpenEXR/ImfChannelList.h>
#  include <OpenEXR/ImfFrameBuffer.h>
#  include <OpenEXR/ImfHeader.h>
#  include <OpenEXR/ImfIO.h>
#  include <OpenEXR/ImfInputFile.h>
#  include <stdexcept>
#endif

namespace {
namespace codec = bl::artist126::codec;

Bitmap linear_bake() {
  Bitmap image;
  image.width = 3;
  image.height = 18;
  image.is_float = true;
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      // Negative values, highlights above half's range, and precision beyond half.
      const float alpha = x == 0 ? 0.0f : (x == 1 ? 0.1234567f : 1.0f);
      image.rgbaf.insert(image.rgbaf.end(), {-0.156234f * (y + 1), 70000.125f + y,
                                            1.000123f * (x + 1), alpha});
    }
  }
  return image;
}

bool refused(const codec::Result &result) {
  return result.bytes.empty() && !result.error.empty() && !result.reused;
}

#ifdef BL_WITH_OPENEXR
class ExrMemoryInput : public Imf::IStream {
 public:
  explicit ExrMemoryInput(const std::string &bytes) : Imf::IStream("codec test"), bytes_(bytes) {}

  bool read(char data[], int count) override {
    if (count < 0 || size_t(count) > bytes_.size() - offset_)
      throw std::runtime_error("Read past the end of the EXR copy");
    std::memcpy(data, bytes_.data() + offset_, size_t(count));
    offset_ += size_t(count);
    return offset_ != bytes_.size();
  }

  uint64_t tellg() override { return offset_; }

  void seekg(uint64_t offset) override {
    if (offset > bytes_.size()) throw std::runtime_error("Seek past the end of the EXR copy");
    offset_ = size_t(offset);
  }

 private:
  const std::string &bytes_;
  size_t offset_ = 0;
};

void check_zip_float(const Bitmap &source, const std::string &bytes) {
  try {
    ExrMemoryInput stream(bytes);
    Imf::InputFile file(stream);
    const auto &header = file.header();
    CHECK(header.compression() == Imf::ZIP_COMPRESSION);
    const auto &window = header.dataWindow();
    const bool matching_window = window.min.x == 0 && window.min.y == 0 &&
                                 window.max.x == source.width - 1 && window.max.y == source.height - 1;
    CHECK(matching_window);
    if (!matching_window) return;

    std::vector<float> decoded(source.rgbaf.size(), kNaN);
    Imf::FrameBuffer frame;
    const std::array<const char *, 4> names = {"R", "G", "B", "A"};
    for (size_t i = 0; i < names.size(); ++i) {
      const auto *channel = header.channels().findChannel(names[i]);
      CHECK(channel && channel->type == Imf::FLOAT);
      frame.insert(names[i], Imf::Slice(Imf::FLOAT, reinterpret_cast<char *>(decoded.data() + i),
                                       sizeof(float) * 4, sizeof(float) * 4 * source.width));
    }
    file.setFrameBuffer(frame);
    file.readPixels(0, source.height - 1);
    CHECK(decoded == source.rgbaf);
  } catch (const std::exception &error) {
    std::printf("    Reading the ZIP FLOAT copy failed: %s\n", error.what());
    CHECK(false);
  }
}
#endif

}  // namespace

void test_a126_codec_exr() {
  test("Texture copy writes ZIP FLOAT EXR without rounding, clamping or losing alpha when supported", [] {
    const Bitmap source = linear_bake();
    const auto before = source.rgbaf;
    codec::Settings settings;
    settings.format = codec::Format::Exr;
    settings.exr_zip = true;
    const auto result = codec::encode_exr(source, settings);
#ifdef BL_WITH_OPENEXR
    CHECK(result.error.empty() && !result.bytes.empty());
    if (!result.bytes.empty()) check_zip_float(source, result.bytes);
#else
    CHECK(refused(result));
    CHECK(result.error.find("EXR") != std::string::npos);
#endif
    CHECK(source.rgbaf == before);
  });

  test("Texture copy reports unsupported EXR ZIP destinations and refuses implicit HDR downconversion", [] {
    const Bitmap source = linear_bake();
    codec::Settings settings;
    settings.format = codec::Format::Exr;
    const auto unsupported = codec::encode_exr(source, settings);
    CHECK(refused(unsupported));
    CHECK(unsupported.error.find("EXR") != std::string::npos);

    settings.exr_zip = true;
    Bitmap malformed = source;
    malformed.rgbaf.pop_back();
    CHECK(refused(codec::encode_exr(malformed, settings)));
    malformed.is_float = false;
    malformed.rgba8.resize(size_t(malformed.width) * malformed.height * 4, 255);
    CHECK(refused(codec::encode_exr(malformed, settings)));

    for (auto format : {codec::Format::Png, codec::Format::Jpeg}) {
      settings.format = format;
      CHECK(refused(codec::encode_color(source, settings)));
    }
  });
}
