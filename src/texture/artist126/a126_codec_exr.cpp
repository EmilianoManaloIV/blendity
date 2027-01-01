// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_codec_convert.h"
#include "a126_codec_detail.h"

#ifdef BL_WITH_OPENEXR
#  include <OpenEXR/ImfChannelList.h>
#  include <OpenEXR/ImfFrameBuffer.h>
#  include <OpenEXR/ImfHeader.h>
#  include <OpenEXR/ImfIO.h>
#  include <OpenEXR/ImfOutputFile.h>

#  include <cstring>
#  include <stdexcept>
#  include <utility>
#endif

namespace bl::artist126::codec {

#ifdef BL_WITH_OPENEXR
namespace {

// OpenEXR seeks back to fill the scanline offset table after encoding.
class MemoryOutput : public Imf::OStream {
 public:
  MemoryOutput() : Imf::OStream("memory") {}

  void write(const char data[], int count) override
  {
    if (count < 0 || static_cast<size_t>(count) > bytes_.max_size() - position_) {
      throw std::length_error("image exceeds the memory stream size limit");
    }
    const size_t end = position_ + static_cast<size_t>(count);
    if (end > bytes_.size()) bytes_.resize(end);
    std::memcpy(bytes_.data() + position_, data, count);
    position_ = end;
  }

  uint64_t tellp() override { return position_; }

  void seekp(uint64_t position) override
  {
    if (position > bytes_.max_size()) throw std::length_error("invalid memory stream seek");
    position_ = static_cast<size_t>(position);
  }

  std::string take_bytes() { return std::move(bytes_); }

 private:
  std::string bytes_;
  size_t position_ = 0;
};

}  // namespace
#endif

static Result encode_float_exr(const Bitmap &source, bool zip) {
  if (!source.is_float || !valid_rgba_storage(source.width, source.height, source.rgbaf.size())) {
    return {{}, "EXR requires linear RGBA32F data matching the image dimensions."};
  }
#ifdef BL_WITH_OPENEXR
  for (float value : source.rgbaf)
    if (!finite_bits(value)) return {{}, "The linear bake contains non-finite samples."};
  try {
    MemoryOutput stream;
    {
      Imf::Header header(source.width, source.height);
      header.compression() = zip ? Imf::ZIP_COMPRESSION : Imf::NO_COMPRESSION;
      const char *channels[] = {"R", "G", "B", "A"};
      Imf::FrameBuffer frame;
      constexpr size_t stride = 4 * sizeof(float);
      // OpenEXR uses the same Slice type for reading and writing. OutputFile only reads it.
      char *base = reinterpret_cast<char *>(const_cast<float *>(source.rgbaf.data()));
      for (size_t channel = 0; channel < 4; ++channel) {
        header.channels().insert(channels[channel], Imf::Channel(Imf::FLOAT));
        frame.insert(channels[channel], Imf::Slice(Imf::FLOAT, base + channel * sizeof(float), stride, stride * source.width));
      }
      Imf::OutputFile file(stream, header);
      file.setFrameBuffer(frame);
      file.writePixels(source.height);
    }
    return {stream.take_bytes(), {}};
  }
  catch (const std::exception &error) {
    return {{}, std::string("EXR encoding failed: ") + error.what()};
  }
#else
  (void)zip;
  return {{}, "This build has no OpenEXR support."};
#endif
}

Result encode_exr(const Bitmap &source, const Settings &settings) {
  if (settings.format != Format::Exr) return {{}, "Choose EXR for linear RGBA32F."};
  if (!settings.exr_zip) return {{}, "The destination has not confirmed support for ZIP FLOAT EXR."};
  return encode_float_exr(source, true);
}

Result encode_local_uncompressed_exr(const Bitmap &source) {
  return encode_float_exr(source, false);
}

}  // namespace bl::artist126::codec
