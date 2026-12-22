// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../src/scene/ac123/oriented.h"
#include "../test_common.h"
#include <algorithm>
#include <limits>

namespace {
using bl::ac123::fit_oriented;
using bl::ac123::Part;
using bl::ac123::Shape;

bool same_geometry(const Part &a, const Part &b) {
  return a.id == b.id && a.shape == b.shape && a.center == b.center &&
         a.size == b.size && a.rotation.x == b.rotation.x &&
         a.rotation.y == b.rotation.y && a.rotation.z == b.rotation.z &&
         a.rotation.w == b.rotation.w && a.height == b.height &&
         a.radius == b.radius;
}

void check_order(std::vector<Vec3> points, const Part &p, float pad) {
  std::reverse(points.begin(), points.end());
  Part other;
  CHECK(fit_oriented(points, p.shape, pad, p.id, other));
  CHECK(same_geometry(p, other));
}
} // namespace

void run_ac123_oriented_tests() {
  test("ac123 oriented sloped and reflected boxes including tied axes", [] {
    const Quat q = Quat::euler({23, -31, 42});
    const Vec3 center(3, -2, 1);
    for (Vec3 half : {Vec3(3, 1, .25f), Vec3(1, 1, 1), Vec3(1, 1.00001f, 1)}) {
      for (float mirror : {1.f, -1.f}) {
        std::vector<Vec3> points;
        for (float x : {-1.f, 1.f})
          for (float y : {-1.f, 1.f})
            for (float z : {-1.f, 1.f})
              points.push_back(center + Vec3(mirror, 1, 1) *
                                            q.rotate(half * Vec3(x, y, z)));
        Part p;
        constexpr float pad = .125f;
        CHECK(fit_oriented(points, Shape::Box, pad, 7, p));
        CHECK(p.id == 7 && p.shape == Shape::Box && valid_part(p));
        CHECK(length(p.center - center) < 1e-5f);
        CHECK_NEAR(p.size.x * p.size.y * p.size.z,
                   8 * (half.x + pad) * (half.y + pad) * (half.z + pad), .001);
        Vec3 u = p.rotation.rotate({1, 0, 0}), v = p.rotation.rotate({0, 1, 0}),
             w = p.rotation.rotate({0, 0, 1});
        CHECK_NEAR(dot(cross(u, v), w), 1, 1e-5);
        for (auto x : points) {
          Vec3 local = p.rotation.conjugate().rotate(x - p.center);
          for (int i = 0; i < 3; ++i)
            CHECK(std::abs(local[i]) + pad <= .5f * p.size[i] + 1e-5f);
        }
        check_order(points, p, pad);
      }
    }
  });
  test("ac123 oriented diagonal capsule includes the cap tips", [] {
    const Quat q = Quat::euler({30, 20, -40});
    Vec3 axis = q.rotate({0, 1, 0});
    std::vector<Vec3> points;
    for (float sign : {-1.f, 1.f}) {
      points.push_back(axis * (sign * 2.5f));
      for (Vec3 d : {Vec3(.5f, 0, 0), Vec3(-.5f, 0, 0), Vec3(0, 0, .5f),
                     Vec3(0, 0, -.5f)})
        points.push_back(q.rotate(d + Vec3(0, sign * 2, 0)));
    }
    Part p;
    CHECK(fit_oriented(points, Shape::Capsule, .125f, 3, p));
    CHECK(p.shape == Shape::Capsule && valid_part(p));
    Vec3 y = p.rotation.rotate({0, 1, 0});
    CHECK_NEAR(std::abs(dot(axis, y)), 1, 1e-5);
    CHECK_NEAR(p.radius, .625, 1e-5);
    CHECK_NEAR(p.height, 5.25, 1e-4);
    float h = .5f * p.height - p.radius;
    for (auto x : points) {
      Vec3 d = x - p.center;
      CHECK(length(d - y * std::clamp(dot(y, d), -h, h)) + .125f <=
            p.radius + 1e-5f);
    }
    check_order(points, p, .125f);
  });
  test("ac123 oriented sphere padding and atomic rejection", [] {
    std::vector<Vec3> points = {{1, 2, 3}, {-1, -2, -3}, {1, 0, 0}, {-1, 0, 0}};
    Part p;
    CHECK(fit_oriented(points, Shape::Sphere, .25f, 4, p));
    CHECK(p.shape == Shape::Sphere && valid_part(p));
    CHECK_NEAR(p.radius, std::sqrt(14.) + .25, 1e-5);
    for (auto x : points)
      CHECK(length(x - p.center) + .25f <= p.radius + 1e-5f);
    check_order(points, p, .25f);
    CHECK(fit_oriented({{100, 100, 100}, {-100, -100, -100}}, Shape::Sphere, 0,
                       4, p));
    CHECK(double(p.radius) >= std::sqrt(30000.));
    const Part before = p;
    CHECK(!fit_oriented({}, Shape::Box, 0, 1, p));
    CHECK(!fit_oriented({Vec3()}, Shape::Sphere, 0, 1, p));
    CHECK(!fit_oriented(points, Shape::Hull, 0, 1, p));
    CHECK(!fit_oriented(points, Shape::Sphere, -1, 1, p));
    CHECK(!fit_oriented(points, Shape::Sphere, 0, 0, p));
    points.front().x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!fit_oriented(points, Shape::Sphere, 0, 1, p));
    CHECK(same_geometry(p, before));
  });
}
