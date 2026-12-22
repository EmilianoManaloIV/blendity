// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/hulls.h"

#include <limits>
#include <set>

namespace {
using bl::ac123::decompose_hulls;
using bl::ac123::Hull;

// A 3 x 3 x 1 prism minus a 2 x 2 x 1 corner. Shear preserves volume.
Vec3 fixture_point(float x, float y, float z) { return {x + 0.5f * y - 4, y + 2, z - 1}; }

Hull notched_prism() {
  Hull h;
  for (float z : {0.f, 1.f}) {
    for (auto p : {Vec3{0, 0, z}, Vec3{3, 0, z}, Vec3{3, 1, z}, Vec3{1, 1, z}, Vec3{1, 3, z}, Vec3{0, 3, z}})
      h.vertices.push_back(fixture_point(p.x, p.y, p.z));
  }
  for (uint32_t i = 1; i <= 4; ++i) {
    h.triangles.push_back({0, i + 1, i});
    h.triangles.push_back({6, i + 6, i + 7});
  }
  for (uint32_t i = 0; i < 6; ++i) {
    uint32_t j = (i + 1) % 6;
    h.triangles.push_back({i, j, j + 6});
    h.triangles.push_back({i, j + 6, i + 6});
  }
  return h;
}

// Independent face, closed-edge, signed volume and occupancy checks.
double check_piece(const Hull &h, bool (&covered)[3][3]) {
  CHECK(h.vertices.size() >= 4 && h.vertices.size() <= 64);
  CHECK(h.triangles.size() >= 4 && h.triangles.size() <= 124);
  std::set<std::pair<uint32_t, uint32_t>> edges;
  bool outside[3][3] = {};
  double volume = 0;
  for (auto f : h.triangles) {
    for (int i = 0; i < 3; ++i) {
      CHECK(f[i] < h.vertices.size());
      if (f[i] >= h.vertices.size()) return 0;
      CHECK(edges.emplace(f[i], f[(i + 1) % 3]).second);
    }
    Vec3 a = h.vertices[f[0]], b = h.vertices[f[1]], c = h.vertices[f[2]];
    Vec3 n = cross(b - a, c - a);
    CHECK(length(n) > 0);
    volume += dot(a, n) / 6.0;
    for (Vec3 p : h.vertices)
      CHECK(dot(p - a, n) <= 1e-6f * length(n));
    for (int x = 0; x < 3; ++x)
      for (int y = 0; y < 3; ++y)
        if (dot(fixture_point(x + .5f, y + .5f, .5f) - a, n) > 1e-6f * length(n)) outside[x][y] = true;
  }
  for (auto e : edges)
    CHECK(edges.count({e.second, e.first}) == 1);
  CHECK(volume > 0);
  for (int x = 0; x < 3; ++x)
    for (int y = 0; y < 3; ++y)
      if (!outside[x][y]) covered[x][y] = true;
  return volume;
}
} // namespace

void run_ac123_hulls_tests() {
  test("Auto Colliders: convex pieces preserve both arms and the empty notch on repeat fits", [] {
    const Hull h = notched_prism();
    const std::vector<Vec3> probes{fixture_point(2, 2, .5f)};
    std::vector<Hull> pieces, repeat;
    CHECK(decompose_hulls(h, probes, 8, pieces));
    CHECK(pieces.size() >= 2 && pieces.size() <= 8);
    bool covered[3][3] = {};
    double volume = 0;
    for (const auto &piece : pieces)
      volume += check_piece(piece, covered);
    CHECK_NEAR(volume, 5, 1e-5);
    for (int x = 0; x < 3; ++x)
      for (int y = 0; y < 3; ++y)
        CHECK(covered[x][y] == (x == 0 || y == 0));
    CHECK(decompose_hulls(h, probes, 8, repeat));
    CHECK(repeat.size() == pieces.size());
    for (size_t i = 0; i < pieces.size() && i < repeat.size(); ++i) {
      CHECK(pieces[i].vertices == repeat[i].vertices);
      CHECK(pieces[i].triangles == repeat[i].triangles);
    }
  });

  test("Auto Colliders: protected space, exhausted limits and malformed solids leave no pieces", [] {
    const Hull h = notched_prism();
    auto reject = [&](const Hull &input, int limit, std::vector<Vec3> probes) {
      std::vector<Hull> out{h};
      CHECK(!decompose_hulls(input, probes, limit, out));
      CHECK(out.empty());
    };
    reject(h, 1, {});
    reject(h, 0, {});
    for (float x : {.5f, 1.f})
      reject(h, 8, {fixture_point(2, 2, .5f), fixture_point(x, 2, .5f)});
    Hull bad = h;
    bad.triangles.pop_back();
    reject(bad, 8, {});
    bad = h;
    std::swap(bad.triangles[0][0], bad.triangles[0][1]);
    reject(bad, 8, {});
    bad = h;
    bad.triangles[0][2] = 99;
    reject(bad, 8, {});
    bad = h;
    for (auto &p : bad.vertices)
      p.z = 0;
    reject(bad, 8, {});
    bad = h;
    bad.vertices[0].x = std::numeric_limits<float>::infinity();
    reject(bad, 8, {});
  });
  test("Auto Colliders: a 64 vertex bipyramid fits one piece even in place", [] {
    std::vector<Hull> pieces(1);
    Hull &h = pieces.front();
    h.vertices = {{0, 0, 1}, {0, 0, -1}};
    for (uint32_t i = 0; i < 62; ++i) {
      float a = 2 * kPi * i / 62;
      h.vertices.emplace_back(std::cos(a), std::sin(a), 0);
      uint32_t j = (i + 1) % 62;
      h.triangles.push_back({0, i + 2, j + 2});
      h.triangles.push_back({1, j + 2, i + 2});
    }
    CHECK(decompose_hulls(h, {}, 1, pieces));
    CHECK(pieces.size() == 1);
    if (!pieces.empty()) {
      CHECK(pieces.front().vertices.size() == 64);
      CHECK(pieces.front().triangles.size() == 124);
      CHECK(!decompose_hulls(pieces.front(), {{0, 0, 0}}, 1, pieces));
      CHECK(pieces.empty());
    }
  });
  test("Auto Colliders: a sealed internal air pocket stays empty", [] {
    Hull shell;
    for (float r : {2.f, 1.f}) {
      uint32_t offset = uint32_t(shell.vertices.size());
      for (float z : {-r, r})
        for (float y : {-r, r})
          for (float x : {-r, r})
            shell.vertices.emplace_back(x, y, z);
      const uint32_t sides[][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4},
                                   {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
      for (auto &side : sides)
        for (int i = 1; i <= 2; ++i) {
          std::array<uint32_t, 3> t{offset + side[0], offset + side[i], offset + side[i + 1]};
          if (offset) std::swap(t[1], t[2]);
          shell.triangles.push_back(t);
        }
    }
    std::vector<Hull> pieces;
    CHECK(decompose_hulls(shell, {{0, 0, 0}, {.99f, .99f, .99f}}, 64, pieces));
    double sum = 0;
    for (const Hull &h : pieces) {
      bool excludes_center = false;
      for (auto t : h.triangles) {
        Vec3 a = h.vertices[t[0]], n = cross(h.vertices[t[1]] - a, h.vertices[t[2]] - a);
        excludes_center |= dot(a, n) < 0;
        sum += dot(a, n) / 6.0;
      }
      CHECK(excludes_center);
    }
    CHECK_NEAR(sum, 56, 1e-5);
  });
}
