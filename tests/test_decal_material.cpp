// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/image/decal_bake.h"

namespace {
using namespace bl::decal;

Bitmap solid(int size, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
  Bitmap m;
  m.width = m.height = size;
  for (int i = 0; i < size * size; ++i) m.rgba8.insert(m.rgba8.end(), {r, g, b, a});
  return m;
}

Mesh square() {
  Mesh mesh;
  mesh.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
  mesh.face_offsets = {0, 3, 6};
  mesh.corner_verts = {0, 1, 2, 0, 2, 3};
  mesh.uvs = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  return mesh;
}

Patch square_patch() {
  Patch patch;
  patch.mesh = square();
  patch.host_uv = patch.mesh.uvs;
  return patch;
}
}  // namespace

void run_decal_material_tests() {
  using namespace bl::decal;
  test("1649 shared UV roundoff does not force a second mesh, genuine overlaps still fail", [] {
    Mesh m = square();
    const float drift = std::numeric_limits<float>::epsilon() / 2;
    m.uvs[3].x = drift;
    CHECK(uv_issue(m).empty());
    CHECK(m.uvs[3].x == drift);
    Mesh seam = m;
    for (auto &v : seam.uvs) v = v * .5f;
    seam.corner_verts.insert(seam.corner_verts.begin(), {0,1,2});
    seam.uvs.insert(seam.uvs.begin(), {{.7f,.7f},{.8f,.7f},{.8f,.8f}});
    seam.face_offsets.push_back(9);
    auto collapsed = square();
    collapsed.uvs = {{.5f,.5f+drift},{0,0},{0,1},{.5f,.5f},{.7f,.5f},{.9f,.5f}};
    CHECK(uv_issue(collapsed).find("Collapsed") != std::string::npos);
    CHECK(uv_issue(seam).empty());
    std::rotate(seam.corner_verts.begin(), seam.corner_verts.begin()+3, seam.corner_verts.end());
    std::rotate(seam.uvs.begin(), seam.uvs.begin()+3, seam.uvs.end());
    CHECK(uv_issue(seam).empty());
    m.uvs[3].x = 1e-5f;
    CHECK(!uv_issue(m).empty());
    m.uvs[3].x = drift;
    m.positions.push_back(m.positions[0]);
    m.corner_verts[3] = 4;
    CHECK(!uv_issue(m).empty());
  });
  test("1638 UV projection detects repeats and overlaps but accepts shared edges and unique mirrored islands", [] {
    Mesh mesh = square();
    CHECK(uv_issue(mesh).empty());
    mesh.uvs.clear();
    CHECK(uv_issue(mesh).find("Missing") != std::string::npos);
    mesh.uvs = square().uvs;
    mesh.uvs[1].x = 2;
    CHECK(uv_issue(mesh).find("Repeating") != std::string::npos);
    mesh.uvs = square().uvs;
    mesh.uvs[5] = mesh.uvs[1];
    CHECK(uv_issue(mesh).find("Overlapping") != std::string::npos);
    mesh.uvs = square().uvs;
    std::swap(mesh.uvs[4], mesh.uvs[5]);
    CHECK(uv_issue(mesh).empty());
    mesh.uvs[4] = mesh.uvs[5];
    CHECK(uv_issue(mesh).find("Collapsed") != std::string::npos);
    mesh.uvs[4].x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!uv_issue(mesh).empty());
    mesh.face_offsets.clear();
    CHECK(!unique_uv(mesh));
  });

  test("1638 a tiled wall gets unique UVs on a copy and its sampled brick pattern follows the new layout", [] {
    Mesh original = square();
    for (Vec2 &uv : original.uvs) uv = uv * 2;
    Mesh derived = original;
    CHECK(unique_uv(derived));
    CHECK(uv_issue(derived).empty());
    CHECK(derived.positions == original.positions && derived.corner_verts == original.corner_verts);
    CHECK(original.uvs[1].x == 2.0f);
    Maps maps;
    // Two single-texel stripes have no flat interior after bilinear sampling.
    // Four texels per stripe test the original thresholds away from blended edges.
    maps[0] = solid(8, 0, 0, 0);
    for (int y = 0; y < 8; ++y)
      for (int x = 0; x < 4; ++x)
        maps[0].rgba8[4 * (y * 8 + x)] = 255;
    const auto copy = maps[0].rgba8;
    std::string error;
    CHECK(remap(original, derived, 0, maps, 64, error));
    CHECK(maps[0].width == 64 && maps[0].height == 64);
    if (maps[0].width != 64) return;
    int light = 0, dark = 0;
    for (size_t i = 0; i < maps[0].rgba8.size(); i += 4) {
      light += maps[0].rgba8[i] > 240;
      dark += maps[0].rgba8[i] < 40;
    }
    CHECK(light > 100 && dark > 100);
    CHECK(copy[0] == 255 && copy[16] == 0);
    const auto before = maps[0].rgba8;
    CHECK(!remap(original, derived, 3, maps, 64, error));
    CHECK(maps[0].rgba8 == before);
  });

  test("1638 wrapped decals preserve straight color and apply image alpha, mask and opacity once", [] {
    Maps images, out;
    images[0] = solid(2, 200, 90, 40, 128);
    images[1] = solid(2, 128, 128, 128);
    std::string error;
    CHECK(bake(images, nullptr, out, 2, 0.5f, 1, error));
    if (out[0].rgba8.empty()) return;
    CHECK(out[0].rgba8[0] == 200 && out[0].rgba8[1] == 90 && out[0].rgba8[2] == 40);
    CHECK_NEAR(out[0].rgba8[3], 32, 1);
    CHECK(out[1].rgba8.empty());
    images[0].rgba8[3] = 0;
    CHECK(bake(images, nullptr, out, 2, 1, 1, error));
    CHECK(out[0].rgba8[3] == 0 && out[0].rgba8[0] == 200);
    CHECK(out[0].rgba8[7] == 64);
  });

  test("1638 a projected layer respects UV orientation, preserves the host alpha and paints a diagonal only once", [] {
    Maps images, base;
    images[0] = solid(2, 255, 0, 0, 128);
    images[0].rgba8[8] = images[0].rgba8[12] = 0;
    images[0].rgba8[10] = images[0].rgba8[14] = 255;
    base[0] = solid(2, 0, 0, 0, 187);
    base[3] = solid(3, 231, 231, 231);
    const auto roughness = base[3].rgba8;
    Patch patch = square_patch();
    std::string error;
    CHECK(bake(images, &patch, base, 2, 1, 1, error));
    CHECK_NEAR(base[0].rgba8[0], 188, 1);
    CHECK_NEAR(base[0].rgba8[10], 188, 1);
    CHECK(base[0].rgba8[3] == 187 && base[0].rgba8[15] == 187);
    CHECK(base[3].rgba8 == roughness && base[3].width == 3);
    CHECK(images[0].rgba8[0] == 255 && images[0].rgba8[3] == 128);
    const auto prior = base[0].rgba8;
    images[0] = solid(2, 255, 255, 255, 0);
    CHECK(bake(images, &patch, base, 2, 1, 1, error));
    CHECK(base[0].rgba8 == prior);
  });

  test("1638 data channels remain linear and height adds relief without erasing the existing normal", [] {
    Maps images, base;
    base[0] = solid(4, 150, 150, 150);
    base[2] = solid(4, 128, 165, 249);
    images[3] = solid(4, 37, 37, 37);
    images[4] = solid(4, 206, 206, 206);
    images[5] = solid(4, 128, 128, 128);
    images[6] = solid(4, 0, 0, 0);
    images[7] = solid(4, 15, 60, 200);
    for (int i = 0; i < 16; ++i) images[6].rgba8[4 * i] = uint8_t((i % 4) * 85);
    Patch patch = square_patch();
    std::string error;
    CHECK(bake(images, &patch, base, 4, 1, 1, error));
    if (base[3].rgba8.empty()) return;
    CHECK(base[3].rgba8[4] == 37 && base[4].rgba8[4] == 206);
    CHECK(base[5].rgba8[4] == 128 && base[0].rgba8[4] < 150);
    CHECK(base[6].rgba8[4] == 85 && base[7].rgba8[6] == 200);
    CHECK(base[2].rgba8[4] < 100 && base[2].rgba8[5] > 145);
    CHECK(base[2].rgba8[6] > 190);
  });

  test("1638 projection refuses corrupt images, invalid UVs and excessive dimensions without changing the original", [] {
    Maps images, base;
    images[0] = solid(2, 20, 30, 40);
    base[0] = solid(2, 125, 25, 5);
    const auto original = base[0].rgba8;
    Patch patch = square_patch();
    std::string error;
    CHECK(!bake(images, &patch, base, 4097, 1, 1, error));
    patch.host_uv.pop_back();
    CHECK(!bake(images, &patch, base, 2, 1, 1, error));
    patch = square_patch();
    patch.host_uv[0].x = std::numeric_limits<float>::infinity();
    CHECK(!bake(images, &patch, base, 2, 1, 1, error));
    images[0].rgba8.pop_back();
    CHECK(!bake(images, nullptr, base, 2, 1, 1, error));
    CHECK(!error.empty() && base[0].rgba8 == original);
  });

  test("1706 a shared diagonal remains paintable with unequal UV coordinate scales", [] {
    Mesh wall = square();
    // The diagonal's products can round differently when the compiler fuses
    // a multiply and subtract. Its two endpoints still match exactly.
    constexpr float low = .0197999999f, high = .980200052f;
    wall.uvs = {{low, low}, {high, low}, {high, high}, {low, low}, {high, high}, {low, high}};
    CHECK(uv_issue(wall).empty());
    wall.uvs[0] = wall.uvs[3] = {1e-9f, 5e-10f};
    wall.uvs[2] = wall.uvs[4] = {.900001f, .979999f};
    CHECK(uv_issue(wall).empty());
    wall.uvs[5] = wall.uvs[1];
    CHECK(uv_issue(wall).find("Overlapping") != std::string::npos);

    Mesh original = square();
    for (auto &uv : original.uvs) uv = uv * 2;
    Mesh derived = original;
    CHECK(unique_uv(derived));
    CHECK(uv_issue(derived).empty());
    CHECK(original.uvs[1].x == 2);
    for (auto uv : derived.uvs)
      CHECK(uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1);
    Maps maps;
    maps[0] = solid(4, 11, 77, 153);
    maps[0].rgba8.pop_back();
    const auto before = maps[0].rgba8;
    std::string error;
    CHECK(!remap(original, derived, 0, maps, 64, error));
    CHECK(!error.empty() && maps[0].rgba8 == before);
  });
}
