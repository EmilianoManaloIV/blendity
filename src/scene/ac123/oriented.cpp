// SPDX-License-Identifier: GPL-2.0-or-later
#include "oriented.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace bl::ac123 {
namespace {
using Points = std::vector<Vec3>;
using Frame = std::array<Vec3, 3>;

bool finite_point(Vec3 p) {
  return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z);
}

// Fixed cyclic Jacobi sweeps. Sorted samples keep covariance summation
// independent of face traversal, including when eigenvalues are almost equal.
Frame principal(const Points &points) {
  double mean[3]{}, a[3][3]{}, v[3][3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  for (auto p : points)
    for (int i = 0; i < 3; ++i)
      mean[i] += p[i];
  for (double &x : mean)
    x /= points.size();
  for (auto p : points)
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j)
        a[i][j] += (p[i] - mean[i]) * (p[j] - mean[j]);

  for (int sweep = 0; sweep < 10; ++sweep)
    for (int i = 0; i < 2; ++i)
      for (int j = i + 1; j < 3; ++j) {
        if (std::abs(a[i][j]) <= 1e-15 * (a[i][i] + a[j][j]))
          continue;
        double angle = 0.5 * std::atan2(2 * a[i][j], a[i][i] - a[j][j]);
        double c = std::cos(angle), s = std::sin(angle);
        auto turn = [&](double &x, double &y) {
          double t = c * x + s * y;
          y = c * y - s * x;
          x = t;
        };
        for (int k = 0; k < 3; ++k) {
          turn(v[k][i], v[k][j]);
          turn(a[k][i], a[k][j]);
        }
        for (int k = 0; k < 3; ++k)
          turn(a[i][k], a[j][k]);
      }
  Frame axes;
  for (int i = 0; i < 3; ++i)
    axes[i] = {float(v[0][i]), float(v[1][i]), float(v[2][i])};
  return axes;
}

// A cube's covariance has no preferred axes. From its lexicographically
// first corner, take the shortest edge and shortest perpendicular edge.
Frame corner(const Points &points) {
  Frame f{};
  for (int i = 0; i < 2; ++i) {
    float best = std::numeric_limits<float>::infinity();
    for (auto p : points) {
      Vec3 d = p - points.front();
      float n = length(d);
      if (n > 1e-12f && n < best &&
          (i == 0 || std::abs(dot(f[0], d)) <= 1e-5f * n)) {
        f[i] = d / n;
        best = n;
      }
    }
  }
  f[2] = normalize(cross(f[0], f[1]));
  return f;
}

float outward(double value) {
  float f = float(value);
  return f < value ? std::nextafter(f, std::numeric_limits<float>::infinity())
                   : f;
}

// Bound both the float editor projection and the geometric projection
// using a unit quaternion in double precision.
std::array<double, 3> distances(Vec3 point, Vec3 center, Quat inverse) {
  Vec3 local = inverse.rotate(point - center);
  double w = inverse.w, x = inverse.x, y = inverse.y, z = inverse.z;
  double scale = 2 / (w * w + x * x + y * y + z * z);
  double a = double(point.x) - center.x, b = double(point.y) - center.y,
         c = double(point.z) - center.z;
  double u = scale * (y * c - z * b), v = scale * (z * a - x * c),
         t = scale * (x * b - y * a);
  return {
      std::max(std::abs(double(local.x)), std::abs(a + w * u + y * t - z * v)),
      std::max(std::abs(double(local.y)), std::abs(b + w * v + z * u - x * t)),
      std::max(std::abs(double(local.z)), std::abs(c + w * t + x * v - y * u))};
}

bool measure(const Points &points, float pad, Part &p) {
  Quat inverse = p.rotation.conjugate();
  Vec3 lo{}, hi{};
  for (auto x : points) {
    Vec3 t = inverse.rotate(x - points.front());
    if (!finite_point(t))
      return false;
    for (int i = 0; i < 3; ++i) {
      lo[i] = std::min(lo[i], t[i]);
      hi[i] = std::max(hi[i], t[i]);
    }
  }
  p.center = points.front() + p.rotation.rotate((lo + hi) * 0.5f);
  if (!finite_point(p.center))
    return false;
  // Canonicalization normalizes rotation. Measure with the final stored frame.
  Part seed = p;
  if (seed.shape == Shape::Box)
    seed.size = Vec3(1);
  else
    seed.radius = 1;
  if (seed.shape == Shape::Capsule)
    seed.height = 3;
  if (!canonical_part(seed, seed))
    return false;
  p.center = seed.center;
  p.rotation = seed.rotation;
  inverse = p.rotation.conjugate();
  double radius = 0;
  for (auto x : points) {
    auto d = distances(x, p.center, inverse);
    if (p.shape == Shape::Box) {
      for (int i = 0; i < 3; ++i)
        p.size[i] = std::max(p.size[i], outward(2 * (d[i] + pad)));
    } else {
      if (p.shape == Shape::Capsule)
        d[1] = 0;
      radius =
          std::max(radius, std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
    }
  }
  if (p.shape != Shape::Box)
    p.radius = outward(radius + pad);
  if (p.shape == Shape::Capsule) {
    // Shorten the segment by the available spherical cap at each sample.
    double half = 0;
    for (auto x : points) {
      auto d = distances(x, p.center, inverse);
      double slack = radius * radius - d[0] * d[0] - d[2] * d[2];
      half = std::max(half, d[1] - std::sqrt(std::max(0., slack)));
    }
    p.height = outward(2 * (half + p.radius));
  }
  return valid_part(p);
}

double volume(const Part &p) {
  if (p.shape == Shape::Box)
    return double(p.size.x) * p.size.y * p.size.z;
  double r = p.radius;
  // Common pi factor cancels within a shape.
  return r * r *
         (4 * r / 3 + (p.shape == Shape::Capsule ? p.height - 2 * r : 0));
}
} // namespace

bool fit_oriented(const Points &input, Shape shape, float padding, uint64_t id,
                  Part &out) {
  if (input.empty() || !id || !finite_bits(padding) || padding < 0 ||
      padding > 1 ||
      (shape != Shape::Box && shape != Shape::Sphere &&
       shape != Shape::Capsule) ||
      !std::all_of(input.begin(), input.end(), finite_point))
    return false;
  Points points = input;
  std::sort(points.begin(), points.end(), [](Vec3 a, Vec3 b) {
    return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z);
  });
  points.erase(std::unique(points.begin(), points.end()), points.end());
  double best = std::numeric_limits<double>::infinity();
  auto consider = [&](Quat rotation) {
    Part p;
    p.id = id;
    p.shape = shape;
    p.rotation = rotation;
    if (!measure(points, padding, p))
      return;
    double cost = volume(p);
    // Earlier frame wins relative ties (identity, edge frame, principal axes).
    if (cost < best * (1 - 1e-6)) {
      out = p;
      best = cost;
    }
  };
  consider({});
  if (shape != Shape::Sphere) {
    for (auto f : {corner(points), principal(points)}) {
      for (int i = 0; i < (shape == Shape::Capsule ? 3 : 1); ++i) {
        Vec3 y = f[(i + 1) % 3], z = normalize(cross(f[i], y));
        if (length_sq(z) < 0.99f)
          continue;
        consider(quat_from_axes(cross(y, z), y, z));
      }
    }
  }
  return finite_bits(best);
}
} // namespace bl::ac123
