// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_compare.h"
#include "../../render/raster.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace bl::ll125 {
namespace {

constexpr size_t max_pixels = 8388608;

bool stopped(const std::atomic_bool *cancel) { return cancel && cancel->load(std::memory_order_relaxed); }

bool finite_settings(const LookCapture &c) {
  // The Windows fast floating-point build can elide std::isfinite checks.
  for (double v :
       {c.near_m, c.far_m, c.lens, c.sensor_mm, c.pixel_aspect, c.shift_x, c.shift_y, c.exposure_ev})
    if (!finite_bits(v))
      return false;
  return true;
}

CompareStatus format(const LookCapture &c) {
  if (!finite_settings(c))
    return CompareStatus::Invalid;
  if (!valid_look(c))
    return CompareStatus::Invalid;
  if (size_t(c.crop[2]) > max_pixels / c.crop[3])
    return CompareStatus::Unsupported;
  const char *space = c.output == LookOutput::Linear ? "linear-sRGB" : "sRGB";
  return c.color_space == space ? CompareStatus::Ready : CompareStatus::Unsupported;
}

bool valid_pixel(CameraPixel p, const LookCapture &c, bool has_depth = true) {
  if (!has_depth) {
    if (!finite_bits(p.depth_m) || p.depth_m != -1)
      return false;
    p.depth_m = 0;
  }
  if (!finite_bits(p.depth_m) || p.depth_m < 0)
    return false;
  if (p.depth_m && (p.depth_m < c.near_m * (1 - 1e-6) || p.depth_m > c.far_m * (1 + 1e-6)))
    return false;
  for (float v : {p.r, p.g, p.b}) {
    if (!finite_bits(v) || v < 0 || (c.output == LookOutput::Display && v > 1))
      return false;
  }
  return true;
}

double luminance(CameraPixel p) { return .2126 * p.r + .7152 * p.g + .0722 * p.b; }

struct Lab {
  double l, a, b;
};

Lab lab(CameraPixel p) {
  auto decode = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
  auto f = [](double t) { return t > 216.0 / 24389 ? std::cbrt(t) : (841.0 / 108) * t + 4.0 / 29; };
  const double r = decode(p.r), g = decode(p.g), b = decode(p.b);
  const double x = f((.4124564 * r + .3575761 * g + .1804375 * b) / .95047);
  const double y = f(.2126729 * r + .7151522 * g + .0721750 * b);
  const double z = f((.0193339 * r + .1191920 * g + .9503041 * b) / 1.08883);
  return {116 * y - 16, 500 * (x - y), 200 * (y - z)};
}

// CIEDE2000 with unit parametric weights. Hue angles below are in degrees.
double delta_e(Lab x, Lab y) {
  constexpr double rad = 3.14159265358979323846 / 180;
  auto chroma_factor = [](double c) {
    const double q = std::pow(c / 25, 7);
    return std::sqrt(q / (1 + q));
  };
  auto hue = [](Lab p) {
    const double h = std::atan2(p.b, p.a) / rad;
    return h < 0 ? h + 360 : h;
  };
  const double g = .5 * (1 - chroma_factor((std::hypot(x.a, x.b) + std::hypot(y.a, y.b)) / 2));
  x.a *= 1 + g;
  y.a *= 1 + g;
  const double cx = std::hypot(x.a, x.b), cy = std::hypot(y.a, y.b);
  const double c = (cx + cy) / 2;
  const double h1 = hue(x), h2 = hue(y);
  double dh = h2 - h1, h = (h1 + h2) / 2;
  if (cx * cy == 0) {
    dh = 0;
    h = h1 + h2;
  } else if (std::abs(dh) > 180) {
    dh += dh > 0 ? -360 : 360;
    h += h < 180 ? 180 : -180;
  }
  const double t = 1 - .17 * std::cos(rad * (h - 30)) + .24 * std::cos(rad * 2 * h) +
                   .32 * std::cos(rad * (3 * h + 6)) - .20 * std::cos(rad * (4 * h - 63));
  const double l2 = std::pow((x.l + y.l) / 2 - 50, 2);
  const double dl = (y.l - x.l) / (1 + .015 * l2 / std::sqrt(20 + l2));
  const double dc = (cy - cx) / (1 + .045 * c);
  const double dH = 2 * std::sqrt(cx * cy) * std::sin(rad * dh / 2) / (1 + .015 * c * t);
  const double rt = -2 * chroma_factor(c) * std::sin(rad * 60 * std::exp(-std::pow((h - 275) / 25, 2)));
  return std::sqrt(dl * dl + dc * dc + dH * dH + rt * dc * dH);
}

double median(std::vector<double> &values) {
  if (values.empty())
    return 0;
  auto mid = values.begin() + values.size() / 2;
  std::nth_element(values.begin(), mid, values.end());
  if (values.size() % 2)
    return *mid;
  return (*mid + *std::max_element(values.begin(), mid)) / 2;
}

CameraDifference failure(CompareStatus status, LookMismatch mismatch = LookMismatch::Invalid) {
  CameraDifference d;
  d.status = status;
  d.mismatch = mismatch;
  return d;
}

} // namespace

CompareStatus capture_reference(const LookCapture &c, const RenderTarget &rt, CameraFrame &out,
                                const std::atomic_bool *cancel) {
  if (stopped(cancel))
    return CompareStatus::Cancelled;
  auto status = format(c);
  if (status != CompareStatus::Ready)
    return status;
  if (c.profile != LookProfile::Blendity || c.width != rt.width || c.height != rt.height ||
      rt.depth.size() != size_t(rt.width) * rt.height)
    return CompareStatus::Invalid;
  const bool linear = c.output == LookOutput::Linear;
  if (linear && (!rt.want_hdr || rt.hdr.size() != rt.depth.size()))
    return CompareStatus::Unsupported;
  if (!linear && (!rt.color || rt.stride < rt.width))
    return CompareStatus::Invalid;

  CameraFrame next{c, {}};
  const auto &[left, top, w, h] = c.crop;
  next.pixels.reserve(size_t(w) * h);
  for (size_t i = 0; i < size_t(w) * h; ++i) {
    if (i % 1024 == 0 && stopped(cancel))
      return CompareStatus::Cancelled;
    const size_t x = left + i % w, y = top + i / w, index = y * rt.width + x;
    const double z = rt.depth[index];
    if (!finite_bits(z) || !(z >= 0 && z <= 1))
      return CompareStatus::Invalid;
    double depth = 0;
    if (z < 1) {
      depth = c.projection == LookProjection::Perspective ? c.near_m / ((1 - z) + z * (c.near_m / c.far_m))
                                                          : (1 - z) * c.near_m + z * c.far_m;
      if (!(depth > 0 && depth <= std::numeric_limits<float>::max()) || float(depth) == 0)
        return CompareStatus::Invalid;
    }
    const Vec3 rgb = linear ? rt.hdr[index] : Color::to_vec(rt.color[y * rt.stride + x]);
    if (linear && rgb.x == -1)
      return CompareStatus::Unsupported; // unshaded HDR sentinel
    CameraPixel p{rgb.x, rgb.y, rgb.z, float(depth)};
    if (!valid_pixel(p, c))
      return CompareStatus::Invalid;
    next.pixels.push_back(p);
  }
  if (stopped(cancel))
    return CompareStatus::Cancelled;
  out = std::move(next);
  return CompareStatus::Ready;
}

CameraDifference compare_frames(const CameraFrame &a, const CameraFrame &b,
                                const std::vector<unsigned char> &mask, const std::atomic_bool *cancel) {
  if (stopped(cancel))
    return failure(CompareStatus::Cancelled);
  if (!finite_settings(a.look) || !finite_settings(b.look))
    return {};
  const auto match = compare_look(a.look, b.look);
  if (match == LookMismatch::Invalid || a.look.profile != LookProfile::Blendity)
    return {};
  if (match != LookMismatch::Match)
    return failure(CompareStatus::Mismatch, match);
  const auto status = format(a.look);
  if (status != CompareStatus::Ready)
    return failure(status);
  const size_t n = size_t(a.look.crop[2]) * a.look.crop[3];
  if (a.pixels.size() != n || b.pixels.size() != n || (!mask.empty() && mask.size() != n))
    return {};

  CameraDifference d;
  const bool linear = a.look.output == LookOutput::Linear;
  std::vector<double> distribution;
  distribution.reserve(n);
  const bool geometry = a.has_depth && b.has_depth;
  d.heat.resize(n);
  for (size_t i = 0; i < n; ++i) {
    if (i % 1024 == 0 && stopped(cancel))
      return failure(CompareStatus::Cancelled);
    const CameraPixel p = a.pixels[i], q = b.pixels[i];
    if (!valid_pixel(p, a.look, a.has_depth) || !valid_pixel(q, b.look, b.has_depth))
      return {};
    if (!mask.empty() && !mask[i])
      continue;
    CameraHeat &m = d.heat[i];
    m.selected = true;
    ++d.samples;
    m.silhouette = geometry && ((p.depth_m > 0) != (q.depth_m > 0));
    d.silhouette_fraction += m.silhouette;
    if (geometry && p.depth_m && q.depth_m) {
      ++d.overlap;
      m.depth_m = std::abs(p.depth_m - q.depth_m);
      d.mean_depth_m += m.depth_m;
    }
    if (linear) {
      const double y = luminance(p), dy = std::abs(y - luminance(q));
      m.color = float(dy);
      d.mean_abs_y += dy;
      if (y > 0)
        distribution.push_back(dy / y);
    } else {
      const double de = p.r == q.r && p.g == q.g && p.b == q.b ? 0 : delta_e(lab(p), lab(q));
      m.color = float(de);
      distribution.push_back(de);
    }
  }
  if (!d.samples)
    return failure(CompareStatus::Empty);
  d.silhouette_fraction /= d.samples;
  if (d.overlap)
    d.mean_depth_m /= d.overlap;
  if (linear) {
    d.mean_abs_y /= d.samples;
    d.nonblack = distribution.size();
    d.median_relative_y = median(distribution);
  } else {
    d.median_delta_e = median(distribution);
  }
  if (stopped(cancel))
    return failure(CompareStatus::Cancelled);
  d.status = geometry ? CompareStatus::Ready : CompareStatus::ColorOnly;
  d.mismatch = match;
  return d;
}

} // namespace bl::ll125
