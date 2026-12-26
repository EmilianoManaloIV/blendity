// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_transport_texture.h"

#include "../../../image/image.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace bl::artist126::transport {
namespace {

template <typename Pixel>
void sample_pixels(const std::vector<Pixel> &source, size_t sw, size_t sh,
                   std::vector<Pixel> &out, size_t width, size_t height) {
  out.resize(width * height * 4);
  for (size_t y = 0; y < height; ++y) {
    const size_t sy = uint64_t(y * 2 + 1) * sh / (height * 2);
    for (size_t x = 0; x < width; ++x) {
      const size_t sx = uint64_t(x * 2 + 1) * sw / (width * 2);
      // Sample RGBA as a unit, including float maps and non-color channels.
      std::copy_n(source.data() + (sy * sw + sx) * 4, 4, out.data() + (y * width + x) * 4);
    }
  }
}

}  // namespace

Bytes texture_preview(const Bitmap &source, size_t preview_edge, const TextureEncoder &encode) {
  if (!preview_edge || !encode || source.width <= 0 || source.height <= 0) return {};
  const auto sw = static_cast<size_t>(source.width), sh = static_cast<size_t>(source.height);
  preview_edge = std::min(preview_edge, size_t{1024});
  const size_t largest = std::max(sw, sh);
  if (largest <= preview_edge || sw > std::numeric_limits<size_t>::max() / 4 / sh) return {};
  const size_t source_size = sw * sh * 4;
  if ((source.is_float ? source.rgbaf.size() : source.rgba8.size()) != source_size) return {};

  Bitmap preview;
  preview.is_float = source.is_float;
  preview.width = static_cast<int>(std::max(uint64_t{1}, uint64_t(sw) * preview_edge / largest));
  preview.height = static_cast<int>(std::max(uint64_t{1}, uint64_t(sh) * preview_edge / largest));
  if (source.is_float) {
    sample_pixels(source.rgbaf, sw, sh, preview.rgbaf, preview.width, preview.height);
  } else {
    sample_pixels(source.rgba8, sw, sh, preview.rgba8, preview.width, preview.height);
  }
  std::string bytes = encode(preview);
  if (bytes.empty()) return {};
  return std::make_shared<const std::string>(std::move(bytes));
}

bool queue_texture(Queue &queue, Key key, uint64_t revision, const Bitmap &source, Bytes final,
                   size_t preview_edge, const TextureEncoder &encode) {
  if (key.stream != Stream::Map || !key.id || !revision || !final || final->empty()) return false;
  if (queue.supports_previews()) {
    Bytes preview = texture_preview(source, preview_edge, encode);
    if (preview && preview->size() < final->size()) {
      return queue.enqueue_pair({key, revision, Stage::Preview, std::move(preview)},
                                {key, revision, Stage::Final, std::move(final)});
    }
  }
  return queue.enqueue({key, revision, Stage::Final, std::move(final)});
}

}  // namespace bl::artist126::transport
