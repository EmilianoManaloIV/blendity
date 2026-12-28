// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_codec_convert.h"

#include <exception>
#include <list>
#include <mutex>
#include <string_view>
#include <utility>

namespace bl::artist126::codec {

namespace {

constexpr size_t kCacheBytes = 32 * 1024 * 1024;
constexpr size_t kCacheEntries = 8;

std::string_view cacheable_pixels(const Bitmap &source) {
  if (source.is_float) {
    if (source.rgbaf.empty() || source.rgbaf.size() > kCacheBytes / sizeof(float)) return {};
    return {reinterpret_cast<const char *>(source.rgbaf.data()), source.rgbaf.size() * sizeof(float)};
  }
  if (source.rgba8.empty() || source.rgba8.size() > kCacheBytes) return {};
  return {reinterpret_cast<const char *>(source.rgba8.data()), source.rgba8.size()};
}

bool same_settings(const Settings &a, const Settings &b) {
  return a.format == b.format && a.png_level == b.png_level && a.jpeg_quality == b.jpeg_quality &&
         a.data == b.data && a.exr_zip == b.exr_zip && a.include_alpha == b.include_alpha;
}

class ConversionCache {
 public:
  std::string lookup(const Bitmap &source, const Settings &settings, std::string_view pixels) {
    std::lock_guard<std::mutex> lock(mutex_);
    return find_locked(source, settings, pixels);
  }

  Result remember(const Bitmap &source, const Settings &settings, std::string_view pixels, Result result) {
    if (result.bytes.empty() || result.bytes.size() > kCacheBytes - pixels.size()) return result;

    std::lock_guard<std::mutex> lock(mutex_);
    // Another worker may have encoded the same input while the lock was released.
    if (std::string existing = find_locked(source, settings, pixels); !existing.empty()) {
      return {std::move(existing), {}, true};
    }
    const size_t cost = pixels.size() + result.bytes.size();
    while (entries_.size() >= kCacheEntries || bytes_ > kCacheBytes - cost) {
      bytes_ -= entries_.back().pixels.size() + entries_.back().bytes.size();
      entries_.pop_back();
    }
    entries_.push_front({source.width, source.height, source.is_float, settings, std::string(pixels), result.bytes});
    bytes_ += cost;
    return result;
  }

 private:
  struct Entry {
    int width, height;
    bool is_float;
    Settings settings;
    std::string pixels, bytes;
  };

  std::string find_locked(const Bitmap &source, const Settings &settings, std::string_view pixels) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
      const Entry &entry = *it;
      if (entry.width != source.width || entry.height != source.height || entry.is_float != source.is_float ||
          !same_settings(entry.settings, settings) || std::string_view(entry.pixels) != pixels) {
        continue;
      }
      entries_.splice(entries_.begin(), entries_, it);
      return entry.bytes;
    }
    return {};
  }

  std::mutex mutex_;
  std::list<Entry> entries_;
  size_t bytes_ = 0;
};

Result encode(const Bitmap &source, const Settings &settings) {
  switch (settings.format) {
    case Format::Png:
    case Format::Jpeg: return encode_color(source, settings);
    case Format::Exr: return encode_exr(source, settings);
  }
  return {{}, "Choose PNG, JPEG, or EXR."};
}

}  // namespace

Result convert(const Bitmap &source, Settings settings) {
  try {
    const std::string_view pixels = cacheable_pixels(source);
    if (pixels.empty()) return encode(source, settings);

    static ConversionCache cache;
    if (std::string bytes = cache.lookup(source, settings, pixels); !bytes.empty()) {
      return {std::move(bytes), {}, true};
    }
    return cache.remember(source, settings, pixels, encode(source, settings));
  }
  catch (const std::exception &error) {
    return {{}, std::string("Image conversion failed: ") + error.what()};
  }
}

}  // namespace bl::artist126::codec
