// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_textures.h"
#include <limits>

using namespace bl::ll125;

void run_ll125_1080_tests() {
  test("Live Link adjoining toon walls retain scale and independent sharp and smooth seams", [] {
    Material wall;
    wall.tiling = {2, 3, 4};
    wall.offset = {.5f, .25f, 1};
    wall.mapping = static_cast<int>(MaterialMapping::Box);
    wall.axis_mode = 1;
    wall.axis_scale = 3;
    wall.shading_model = 1;
    wall.toon_bands = 3;
    wall.toon_threshold = .25f;
    wall.surface = static_cast<int>(MaterialSurface::Cutout);
    wall.alpha_clip = .75f;
    wall.double_sided = true;
    TextureSlot a, b;
    CHECK(extract_slot(wall, {}, {2, 0, .25f}, a));
    wall.tiling.x = 5;
    CHECK(extract_slot(wall, {}, {1, .25f, 0}, b));
    CHECK(a.seam.tile_metres == 2 && b.seam.tile_metres == 1);
    CHECK(a.seam.width_a == 0 && a.seam.width_b == .25f);
    CHECK(b.seam.width_a == .25f && b.seam.width_b == 0);
    CHECK(a.surface.map(Channel::BaseColor).scale.x == 2);
    CHECK(b.surface.map(Channel::BaseColor).scale.x == 5);
    CHECK(a.surface.map(Channel::Normal).offset.y == .25f);
    CHECK(a.source.axis_mode == 1 && a.source.axis_scale == 3 && a.source.tiling.z == 4);
    CHECK(a.source.toon_bands == 3 && a.source.toon_threshold == .25f);
    CHECK(a.surface.alpha == AlphaMode::Mask && a.surface.cutoff == .75f && a.surface.double_sided);
    CHECK(!extract_slot(wall, {}, {1, -1, 0}, a));
    CHECK(!extract_slot(wall, {}, {1, 0, std::numeric_limits<float>::quiet_NaN()}, a));
    wall.filter = 4;
    CHECK(!extract_slot(wall, {}, {}, a));
    wall.filter = 1;
    wall.shading_model = -1;
    CHECK(!extract_slot(wall, {}, {}, a));
    CHECK(a.seam.width_b == .25f && a.source.tiling.x == 2);
  });

  test("Live Link names a missing base image and keeps the material tint until recovery", [] {
    Material m;
    m.base_map.path = "brick.png";
    m.base_color = {.25f, .5f, 1};
    TextureSlot slot;
    CHECK(extract_slot(m, {}, {}, slot));
    bool named = false;
    for (const auto &warning : slot.warnings)
      if (warning.find("brick.png") != std::string::npos) named = true;
    CHECK(named && !slot.images[0]);
    TextureBake request;
    request.size = 8;
    request.revisions[0] = 1;
    TextureBatch batch;
    CHECK(bake_textures(slot, request, batch));
    CHECK(batch.images[0] && !batch.images[0]->pixels.empty() && batch.images[0]->pixels[0].x == .25f);
    Material::Resolved loaded;
    auto tex = std::make_shared<Texture>();
    tex->width = tex->height = 1;
    tex->levels.push_back({1, 1, {0xffffffffu}, {}});
    loaded.base = tex;
    CHECK(extract_slot(m, loaded, {}, slot));
    CHECK(slot.images[0] == tex && slot.warnings.empty());
    CHECK(m.base_map.path == "brick.png");
  });

  test("Live Link bakes a checker and regenerates only changed roughness after cancellation", [] {
    Material m;
    m.procedural = static_cast<int>(Procedural::Checker);
    m.procedural_scale = 2;
    m.base_color = {1, 0, 0};
    m.procedural_color2 = {0, 1, 0};
    m.roughness = .25f;
    TextureSlot slot;
    CHECK(extract_slot(m, {}, {}, slot));
    TextureBake request;
    request.size = 8;
    constexpr auto rough = static_cast<unsigned>(Channel::Roughness);
    request.revisions[0] = request.revisions[rough] = 1;
    TextureBatch batch;
    CHECK(bake_textures(slot, request, batch));
    const auto checker_image = batch.images[0], matte = batch.images[rough];
    CHECK(checker_image && matte);
    if (!checker_image || !matte) return;
    CHECK(checker_image->pixels.size() == 64 && matte->pixels.size() == 64);
    if (checker_image->pixels.size() != 64 || matte->pixels.size() != 64) return;
    CHECK_NEAR(std::fabs(checker_image->pixels[0].x - checker_image->pixels[4].x), 1, 1e-5);
    CHECK_NEAR(matte->pixels[0].x, .25f, 1e-5);
    CHECK(bake_textures(slot, request, batch));
    CHECK(batch.images[0] == checker_image && batch.images[rough] == matte);
    m.roughness = .75f;
    CHECK(extract_slot(m, {}, {}, slot));
    request.revisions[rough]++;
    request.cancelled = [] { return true; };
    CHECK(!bake_textures(slot, request, batch));
    CHECK(batch.images[0] == checker_image && batch.images[rough] == matte);
    request.cancelled = {};
    CHECK(bake_textures(slot, request, batch));
    CHECK(batch.images[0] == checker_image && batch.images[rough] != matte);
    const auto result = batch.images[rough];
    CHECK(result && result->pixels.size() == 64 && result->pixels[0].x == .75f);
    request.size = 0;
    CHECK(!bake_textures(slot, request, batch));
    CHECK(batch.images[rough] == result && batch.images[0] == checker_image);
  });

  test("Live Link projected textures require chart geometry and keep HDR emission", [] {
    Material m;
    m.mapping = static_cast<int>(MaterialMapping::Box);
    m.emission = {1, .5f, .25f};
    m.emission_strength = 4;
    TextureSlot slot;
    CHECK(extract_slot(m, {}, {}, slot));
    TextureBake request;
    request.size = 8;
    constexpr auto glow = static_cast<unsigned>(Channel::Emission);
    request.revisions[glow] = 1;
    TextureBatch batch;
    CHECK(!bake_textures(slot, request, batch));
    int points = 0;
    request.point = [&](Vec2 uv, SurfacePoint &point) {
      if (!points) {
        CHECK_NEAR(uv.x, .0625f, 1e-6);
        CHECK_NEAR(uv.y, .0625f, 1e-6);
      }
      ++points;
      point.uv = uv;
      point.position = point.local_position = {uv.x, uv.y, 0};
      point.normal = point.local_normal = point.geo_normal = {0, 0, 1};
      point.has_tangent = true;
      return true;
    };
    CHECK(bake_textures(slot, request, batch));
    const auto hdr = batch.images[glow];
    CHECK(points == 64 && hdr && hdr->pixels.size() == 64);
    if (hdr && !hdr->pixels.empty()) {
      CHECK_NEAR(hdr->pixels[0].x, 4, 1e-5);
      CHECK_NEAR(hdr->pixels[0].y, 2, 1e-5);
    }
    CHECK(bake_textures(slot, request, batch));
    CHECK(points == 64 && batch.images[glow] == hdr);
  });

  test("Live Link contact masks fade independently and preserve opacity", [] {
    Material m;
    TextureSlot slot;
    CHECK(extract_slot(m, {}, {1, 0, .25f}, slot));
    CHECK(slot.constants[static_cast<unsigned>(Channel::Opacity)][0] == 255);
    CHECK(slot.constants[static_cast<unsigned>(Channel::Roughness)][0] == 128);
    TextureBake r;
    r.size = 2;
    constexpr auto a = static_cast<unsigned>(Channel::SeamA);
    constexpr auto b = static_cast<unsigned>(Channel::SeamB);
    r.revisions[0] = 1;
    TextureBatch batch;
    CHECK(bake_textures(slot, r, batch));
    auto flattened = batch.images[0];
    r.revisions[a] = r.revisions[b] = 1;
    CHECK(!bake_textures(slot, r, batch));
    r.distance = [](Vec2 uv) { return uv.x * .5f; };
    CHECK(bake_textures(slot, r, batch));
    CHECK(batch.images[0] != flattened);
    if (!batch.images[a] || !batch.images[b]) return;
    CHECK(batch.images[a]->pixels.at(0).x == 0);
    CHECK(batch.images[b]->pixels.at(0).x == .5f);
    CHECK(batch.images[b]->pixels.at(1).x == 0);
  });
}
