// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_charts.h"

namespace {
using namespace bl::ll125;
using Corners = std::vector<ChartCorner>;
using UVs = std::vector<Vec2>;

Corners wall() {
  const std::string owner = "v1/house/room/i1/wall";
  return {{{0, 0, 0}, {0, 0}, owner, 0, 0},
          {{1, 0, 0}, {2, 0}, owner, 1, 1},
          {{0, 1, 0}, {0, 3}, owner, 2, 2},
          {{0, 1, 0}, {0, 3}, owner, 2, 3},
          {{1, 0, 0}, {2, 0}, owner, 1, 4},
          {{1, 1, 1}, {2, 3}, owner, 3, 5}};
}

void check_uvs(const UVs &a, const UVs &b) {
  CHECK(a.size() == b.size());
  for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
    CHECK(a[i].x == b[i].x && a[i].y == b[i].y);
}

void check_sources(const Corners &a, const Corners &b) {
  CHECK(a.size() == b.size());
  for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    CHECK(a[i].position == b[i].position);
    CHECK(a[i].owner == b[i].owner && a[i].vertex == b[i].vertex && a[i].corner == b[i].corner);
    CHECK(a[i].uv0.x == b[i].uv0.x && a[i].uv0.y == b[i].uv0.y);
  }
}

void refused(const ChartResult &result, const char *expected = nullptr) {
  if (expected)
    CHECK(result.error == expected);
  CHECK(!result.error.empty());
  CHECK(result.corners.empty() && result.charts.empty() && result.uv2.empty());
}
} // namespace

void run_ll125_1075_tests() {
  using namespace bl::ll125;
  test("Custom lightmap UVs keep a continuous edge across a bent wall", [] {
    const UVs uv = {{.25f,.25f}, {.75f,.25f}, {.25f,.75f},
                    {.25f,.75f}, {.75f,.25f}, {.75f,.75f}};
    auto mesh = wall();
    const auto result = prepare_charts(mesh, uv, 16, 16, 2);
    CHECK(result.error.empty() && !result.generated);
    CHECK(result.charts == std::vector<uint32_t>({0, 0}));
    check_uvs(result.uv2, uv);
    check_sources(result.corners, wall());
    // Identical evaluated indices from another owner do not weld across the seam.
    for (size_t i = 3; i < mesh.size(); ++i) mesh[i].owner += "/other";
    refused(prepare_charts(mesh, uv, 16, 16, 2));
  });

  test("Lightmap UV overlap is caught even without crossing edges or required padding", [] {
    UVs uv = {{.25f,.25f}, {.75f,.25f}, {.25f,.75f},
              {.25f,.25f}, {.75f,.25f}, {.25f,.75f}};
    refused(prepare_charts(wall(), uv, 16, 16, 0), "overlap");
    uv[3] = {.3125f,.3125f};
    uv[4] = {.5f,.3125f};
    uv[5] = {.3125f,.5f};
    refused(prepare_charts(wall(), uv, 16, 16, 0), "overlap");
  });

  test("Lightmap padding counts pixels at the page edge and between islands", [] {
    // On a 16 by 32 page the horizontal gap and lower border are exactly two pixels.
    UVs uv = {{.125f,.0625f}, {.375f,.0625f}, {.125f,.5f},
              {.5f,.0625f}, {.875f,.0625f}, {.5f,.5f}};
    const auto result = prepare_charts(wall(), uv, 16, 32, 2);
    CHECK(result.error.empty());
    CHECK(result.charts == std::vector<uint32_t>({0, 1}));
    uv[3].x = .4375f;
    refused(prepare_charts(wall(), uv, 16, 32, 2), "insufficient padding");
    uv[3].x = .5f;
    uv[5].y = .96875f;
    refused(prepare_charts(wall(), uv, 16, 32, 2), "insufficient padding");
  });

  test("Invalid custom UVs never silently regenerate or return a partial lightmap", [] {
    auto mesh = wall();
    mesh.resize(3);
    UVs uv = {{.25f,.25f}, {.75f,.25f}};
    refused(prepare_charts(mesh, uv, 16, 16, 2));
    uv.push_back({.5f,.25f});
    refused(prepare_charts(mesh, uv, 16, 16, 2));
    uv.back() = {-.25f,.75f};
    refused(prepare_charts(mesh, uv, 16, 16, 0));
    uv.back().x = std::numeric_limits<float>::quiet_NaN();
    refused(prepare_charts(mesh, uv, 16, 16, 0));
    uv.back().x = .25f;
    const auto repaired = prepare_charts(mesh, uv, 16, 16, 2);
    CHECK(repaired.error.empty() && !repaired.generated);
    check_uvs(repaired.uv2, uv);
  });

  test("Lightmap preparation rejects empty, incomplete, nonfinite and collapsed triangles", [] {
    refused(prepare_charts({}, {}, 64, 32, 2));
    auto mesh = wall();
    mesh.pop_back();
    refused(prepare_charts(mesh, {}, 64, 32, 2));
    mesh = wall();
    mesh.back().position = {.5f,.5f,0};
    refused(prepare_charts(mesh, {}, 64, 32, 2));
    mesh.back().position.z = std::numeric_limits<float>::infinity();
    refused(prepare_charts(mesh, {}, 64, 32, 2));
    mesh = wall();
    mesh.back().uv0.x = std::numeric_limits<float>::quiet_NaN();
    refused(prepare_charts(mesh, {}, 64, 32, 2));
  });

  test("Generated lightmaps recover after a full page and preserve mirrored modifier corners", [] {
    auto mesh = wall();
    for (size_t i = 3; i < mesh.size(); ++i) {
      mesh[i].owner += "/mirror";
      mesh[i].position.x *= -3;
      mesh[i].position.y *= .5f;
      mesh[i].corner = UINT32_MAX;
    }
    std::swap(mesh[4], mesh[5]);
    const auto original = mesh;
    const auto first = prepare_charts(mesh, {}, 64, 32, 2);
    CHECK(first.error.empty() && first.generated && first.uv2.size() == mesh.size());
    CHECK(first.charts == std::vector<uint32_t>({0, 1}));
    check_sources(first.corners, original);
    refused(prepare_charts(mesh, {}, 4, 4, 2));
    refused(prepare_charts(mesh, {}, 2049, 32, 2));
    refused(prepare_charts(mesh, {}, 64, 32, UINT32_MAX));
    const auto retry = prepare_charts(mesh, {}, 64, 32, 2);
    CHECK(retry.error.empty() && retry.generated && retry.charts == first.charts);
    check_uvs(first.uv2, retry.uv2);
    check_sources(mesh, original);
    check_sources(retry.corners, original);
    for (Vec2 p : retry.uv2) {
      CHECK(p.x >= 2.f / 64 && p.x <= 62.f / 64);
      CHECK(p.y >= 2.f / 32 && p.y <= 30.f / 32);
    }
    const auto saved = prepare_charts(original, retry.uv2, 64, 32, 2);
    CHECK(saved.error.empty() && !saved.generated && saved.charts == retry.charts);
    check_uvs(saved.uv2, retry.uv2);
  });
}
