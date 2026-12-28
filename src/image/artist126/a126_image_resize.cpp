// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_image_resize.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <stdexcept>
#include <utility>

namespace bl::artist126::image {
namespace {

/* Coordinates in units of 1 / output_edge keep shared pixel boundaries exact. */
struct Span {
  int64_t start, end;
  int scale;

  int first() const { return static_cast<int>(start / scale); }
  int limit() const { return static_cast<int>((end + scale - 1) / scale); }

  double coverage(int i) const {
    const int64_t left = static_cast<int64_t>(i) * scale;
    return static_cast<double>(std::min(end, left + scale) - std::max(start, left));
  }
};

Span source_span(int index, int source_edge, int output_edge) {
  const int64_t start = static_cast<int64_t>(index) * source_edge;
  return {start, start + source_edge, output_edge};
}

using Pixel = std::array<double, 4>;

Pixel read_pixel(const Bitmap &source, bool srgb, int x, int y) {
  const size_t index = (static_cast<size_t>(y) * source.width + x) * 4;
  if (source.is_float) {
    const float *p = &source.rgbaf[index];
    return {p[0], p[1], p[2], p[3]};
  }
  const uint8_t *p = &source.rgba8[index];
  Pixel result = {p[0] / 255.0, p[1] / 255.0, p[2] / 255.0, p[3] / 255.0};
  if (srgb) {
    for (int c = 0; c < 3; ++c) result[c] = srgb_byte_to_linear(p[c]);
  }
  return result;
}

Pixel area_average(const Bitmap &source, bool srgb, bool use_coverage, Span xs, Span ys) {
  Pixel sum{};
  double color_area = 0.0;
  const double area = static_cast<double>(source.width) * source.height;
  const int x_limit = xs.limit();
  const int y_limit = ys.limit();
  for (int y = ys.first(); y < y_limit; ++y) {
    const double dy = ys.coverage(y);
    for (int x = xs.first(); x < x_limit; ++x) {
      const double weight = xs.coverage(x) * dy;
      const Pixel p = read_pixel(source, srgb, x, y);
      const double color_weight = use_coverage ? weight * std::clamp(p[3], 0.0, 1.0) : weight;
      for (int c = 0; c < 3; ++c) sum[c] += p[c] * color_weight;
      sum[3] += p[3] * weight;
      color_area += color_weight;
    }
  }

  const double color_scale = color_area > 0.0 ? 1.0 / color_area : 0.0;
  for (int c = 0; c < 3; ++c) sum[c] *= color_scale;
  sum[3] /= area;
  return sum;
}

void normalize_normal(Pixel &pixel) {
  const double x = 2.0 * pixel[0] - 1.0;
  const double y = 2.0 * pixel[1] - 1.0;
  const double z = 2.0 * pixel[2] - 1.0;
  const double length = std::sqrt(x * x + y * y + z * z);
  if (length <= 1e-12) {
    pixel[0] = 0.5;
    pixel[1] = 0.5;
    pixel[2] = 1.0;
    return;
  }
  pixel[0] = 0.5 + 0.5 * x / length;
  pixel[1] = 0.5 + 0.5 * y / length;
  pixel[2] = 0.5 + 0.5 * z / length;
}

void write_pixel(Bitmap &bitmap, size_t index, Pixel pixel, bool srgb) {
  if (bitmap.is_float) {
    for (int c = 0; c < 4; ++c) bitmap.rgbaf[index + c] = static_cast<float>(pixel[c]);
    return;
  }
  if (srgb) {
    for (int c = 0; c < 3; ++c) pixel[c] = linear_to_srgb(static_cast<float>(pixel[c]));
  }
  for (int c = 0; c < 4; ++c) {
    bitmap.rgba8[index + c] = static_cast<uint8_t>(std::lround(255.0 * std::clamp(pixel[c], 0.0, 1.0)));
  }
}

}  // namespace

bool resize(const Bitmap &source, Role role, Size size, Bitmap &out) {
  if (size.width <= 0 || size.height <= 0 || size.width > source.width || size.height > source.height) {
    return false;
  }
  const Info info = inspect(source, role);
  if (!info.valid) return false;
  if (&source == &out && size.width == source.width && size.height == source.height) return true;

  Bitmap result;
  try {
    if (size.width == source.width && size.height == source.height) {
      result = source;
    }
    else {
      result.width = size.width;
      result.height = size.height;
      result.is_float = source.is_float;
      const size_t components = static_cast<size_t>(size.width) * size.height * 4;
      if (result.is_float) result.rgbaf.resize(components);
      else result.rgba8.resize(components);

      // Coverage describes composited color. Data textures keep all channels independent.
      const bool use_coverage = info.transparent && (role == Role::Color || role == Role::LinearColor);
      for (int y = 0; y < size.height; ++y) {
        const Span ys = source_span(y, source.height, size.height);
        for (int x = 0; x < size.width; ++x) {
          const Span xs = source_span(x, source.width, size.width);
          Pixel pixel = area_average(source, info.srgb, use_coverage, xs, ys);
          if (role == Role::Normal) normalize_normal(pixel);
          const size_t index = (static_cast<size_t>(y) * size.width + x) * 4;
          write_pixel(result, index, pixel, info.srgb);
        }
      }
    }
  }
  catch (const std::bad_alloc &) {
    return false;
  }
  catch (const std::length_error &) {
    return false;
  }
  out = std::move(result);
  return true;
}

}  // namespace bl::artist126::image
