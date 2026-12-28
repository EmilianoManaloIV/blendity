// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_surface.h"
#include <limits>

void run_ll125_1067_tests() {
  using namespace bl::ll125;
  using C = bl::ll125::Channel;
  auto slot = [](C c) { return static_cast<unsigned>(c); };

  test("Live Link mirrored tile preserves orientation, linear alpha and colour", [=] {
    bl::ll125::Surface s;
    auto &m = s.map(C::BaseColor);
    m.uv = 1;
    m.scale = {-2, 0.5f};
    m.radians = 1.57079633f;
    m.offset = {0.125f, 0.5f};
    Vec2 uv{};
    CHECK(surface_uv(m, {0.125f, 0.75f}, uv));
    CHECK_NEAR(uv.x, 0.75, 1e-6);
    CHECK_NEAR(uv.y, 0.25, 1e-6);
    const std::array<uint8_t, 4> tile[2][2] = {
        {{0, 0, 0, 0}, {128, 64, 255, 127}}, {{0, 255, 0, 255}, {255, 0, 0, 255}}};
    SurfacePixels p{};
    p[slot(C::BaseColor)] = tile[uv.y >= 0.5f][uv.x >= 0.5f];
    p[slot(C::Emission)] = {255, 128, 0, 0};
    p[slot(C::DetailColor)] = {10, 0, 64, 255};
    p[slot(C::Opacity)][0] = 255;
    s.emission_strength = 3;
    s.alpha = AlphaMode::Mask;
    s.double_sided = true;
    bl::ll125::SurfaceSample a{};
    CHECK(decode_surface(s, p, a));
    CHECK_NEAR(a.base.x, 0.215861, 1e-6);
    CHECK_NEAR(a.base.y, 0.051269, 1e-6);
    CHECK_NEAR(a.base.z, 1, 1e-6);
    CHECK_NEAR(a.emission.x, 3, 1e-6);
    CHECK_NEAR(a.emission.y, 0.6475815, 1e-6);
    CHECK_NEAR(a.detail.x, 0.00303527, 1e-6);
    CHECK_NEAR(a.detail.z, 0.051269, 1e-6);
    CHECK_NEAR(a.alpha, 127.0 / 255, 1e-6);
    CHECK(!a.visible && a.double_sided);
    s.cutoff = 127.0f / 255;
    CHECK(decode_surface(s, p, a) && a.visible);
    s.alpha = AlphaMode::Blend;
    s.opacity = 0.5f;
    p[slot(C::Opacity)][0] = 64;
    CHECK(decode_surface(s, p, a) && a.visible);
    CHECK_NEAR(a.alpha, 127.0 * 64 / (255 * 255 * 2), 1e-6);
    s.alpha = AlphaMode::Opaque;
    s.double_sided = false;
    s.opacity = 0;
    CHECK(decode_surface(s, p, a) && a.visible && a.alpha == 1 && !a.double_sided);
  });

  test("Live Link packed metal ramp, normals, height and seam masks stay linear", [=] {
    bl::ll125::Surface s;
    s.map(C::Metallic).component = 2;
    s.map(C::Roughness).component = 1;
    s.map(C::Occlusion).component = 3;
    s.map(C::DetailNormal).flip_green = true;
    s.height_metres = 2;
    SurfacePixels p{};
    p[slot(C::Normal)] = p[slot(C::DetailNormal)] = {0, 255, 255, 0};
    p[slot(C::Height)][0] = 51;
    p[slot(C::DetailMask)][0] = 153;
    p[slot(C::SeamA)][0] = 102;
    p[slot(C::SeamB)][0] = 204;
    bl::ll125::SurfaceSample a{};
    for (int i = 0; i < 256; ++i) {
      p[slot(C::Metallic)] = p[slot(C::Roughness)] = p[slot(C::Occlusion)] =
          {0, 51, static_cast<uint8_t>(i), 102};
      CHECK(decode_surface(s, p, a));
      CHECK_NEAR(a.metallic, i / 255.0, 1e-6);
    }
    CHECK_NEAR(a.roughness, 0.2, 1e-6);
    CHECK_NEAR(a.occlusion, 0.4, 1e-6);
    CHECK_NEAR(a.normal.x, -0.57735027, 1e-6);
    CHECK_NEAR(a.normal.y, 0.57735027, 1e-6);
    CHECK_NEAR(a.detail_normal.y, -0.57735027, 1e-6);
    CHECK_NEAR(a.detail_normal.z, 0.57735027, 1e-6);
    CHECK_NEAR(a.height, 0.2, 1e-6);
    CHECK_NEAR(a.displacement_metres, -0.6, 1e-6);
    CHECK_NEAR(a.detail_mask, 0.6, 1e-6);
    CHECK_NEAR(a.seam_a, 0.4, 1e-6);
    CHECK_NEAR(a.seam_b, 0.8, 1e-6);
    p[slot(C::SeamA)][0] = 0;
    CHECK(decode_surface(s, p, a) && a.seam_a == 0 && a.alpha == 1);
    CHECK_NEAR(a.seam_b, 0.8, 1e-6);
  });

  test("Live Link invalid surface keeps the last sample and accepts a corrected update", [=] {
    bl::ll125::Surface s;
    SurfacePixels p{};
    bl::ll125::SurfaceSample a{};
    CHECK(valid_surface(s) && decode_surface(s, p, a));
    p[slot(C::BaseColor)][0] = p[slot(C::SeamB)][0] = 255;
    auto reject = [&](auto change) {
      auto bad = s;
      change(bad);
      CHECK(!valid_surface(bad));
      CHECK(!decode_surface(bad, p, a));
      CHECK(a.base.x == 0 && a.seam_b == 0 && a.visible);
    };
    reject([](auto &b) { b.version = 2; });
    reject([](auto &b) { b.alpha = static_cast<AlphaMode>(77); });
    reject([](auto &b) { b.opacity = -0.1f; });
    reject([](auto &b) { b.cutoff = 1.1f; });
    reject([](auto &b) { b.emission_strength = -1; });
    reject([](auto &b) { b.map(C::Metallic).srgb = true; });
    reject([](auto &b) { b.map(C::Emission).srgb = false; });
    reject([](auto &b) { b.map(C::Height).component = 4; });
    reject([](auto &b) { b.map(C::Opacity).component = -1; });
    reject([](auto &b) { b.map(C::SeamB).uv = 2; });
    reject([](auto &b) { b.map(C::Normal).radians = std::numeric_limits<float>::quiet_NaN(); });
    reject([](auto &b) { b.map(C::DetailMask).scale.x = std::numeric_limits<float>::infinity(); });
    Vec2 uv{0.25f, 0.75f};
    CHECK(!surface_uv(s.map(C::Normal), {0, std::numeric_limits<float>::infinity()}, uv));
    CHECK(uv.x == 0.25f && uv.y == 0.75f);
    CHECK(decode_surface(s, p, a) && a.base.x == 1 && a.seam_b == 1);
    for (C c : {C::BaseColor, C::Emission, C::DetailColor}) p[slot(c)] = {255, 255, 255, 255};
    s.emission_strength = 1;
    CHECK(decode_surface(s, p, a));
    for (Vec3 color : {a.base, a.emission, a.detail})
      CHECK(color.x == 1 && color.y == 1 && color.z == 1);
  });
}
