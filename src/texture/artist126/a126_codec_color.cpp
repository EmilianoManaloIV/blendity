// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_codec_convert.h"
#include "a126_codec_detail.h"

#include "../../render/canvas.h"

#include <utility>

namespace bl::artist126::codec {

Result encode_color(const Bitmap &source, const Settings &settings) {
  const bool jpeg = settings.format == Format::Jpeg;
  if (!jpeg && settings.format != Format::Png) return {{}, "Choose PNG or JPEG for RGBA8."};
  if (source.is_float) return {{}, "RGBA32F needs EXR to retain lighting precision."};
  if (!valid_rgba_storage(source.width, source.height, source.rgba8.size())) {
    return {{}, "RGBA8 data does not match the image dimensions."};
  }
  // Bound the signed indexes used by the fallback deflater and the JPEG block encoder.
  if (source.rgba8.size() / 4 > 16384u * 16384u) return {{}, "Choose a smaller texture copy (up to 268435456 pixels)."};
  if (jpeg) {
    if (settings.jpeg_quality < 1 || settings.jpeg_quality > 100) return {{}, "JPEG quality must be 1 to 100."};
    if (settings.data) return {{}, "JPEG discards data map precision. Choose PNG."};
    if (source.width > UINT16_MAX || source.height > UINT16_MAX) return {{}, "JPEG dimensions must fit in 16 bits."};
  }
  else if (settings.png_level < 0 || settings.png_level > 9) {
    return {{}, "PNG compression must be 0 to 9."};
  }

  const bool alpha = !jpeg && settings.include_alpha;
  std::vector<uint32_t> packed(source.rgba8.size() / 4);
  for (size_t i = 0; i < packed.size(); ++i) {
    const uint8_t *rgba = &source.rgba8[i * 4];
    if (!alpha && rgba[3] != 255) {
      return {{}, jpeg ? "JPEG cannot retain transparency. Choose PNG."
                       : "RGB PNG cannot retain transparency. Enable alpha."};
    }
    packed[i] = (uint32_t(rgba[3]) << 24) | (uint32_t(rgba[0]) << 16) | (uint32_t(rgba[1]) << 8) | rgba[2];
  }

  const int w = source.width;
  const int h = source.height;
  std::string bytes = jpeg ? bl::encode_jpeg(packed.data(), w, h, w, settings.jpeg_quality)
                           : bl::encode_png_copy(packed.data(), w, h, w, alpha, settings.png_level, !settings.data);
  if (bytes.empty()) return {{}, jpeg ? "JPEG encoding failed." : "PNG encoding failed."};
  return {std::move(bytes), {}};
}

}  // namespace bl::artist126::codec
