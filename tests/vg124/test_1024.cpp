// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/overlay.h"

#include <limits>

namespace {
using Region = std::vector<Vec3>;

Region box_points(float left, float right, float bottom = -.5f, float top = .5f) {
  Region points;
  for (float x : {left, right})
    for (float y : {bottom, top})
      for (float z : {.25f, .75f}) points.push_back({x, y, z});
  return points;
}
}  // namespace

void run_vg124_1024_tests() {
  Image image;
  image.resize(144, 144);
  const Recti view(8, 8, 128, 128);
  Canvas canvas;
  canvas.begin(&image);
  const Recti original_clip = canvas.clip();
  const auto blank = image.pixels;
  vg124::Group group;
  group.id = 1;
  auto paint = [&](const std::vector<Region> &regions, bool filter = false, float floor_y = 0) {
    image.pixels = blank;
    auto result = vg124::paint_regions(canvas, view, Mat4::identity(), group, regions, filter, floor_y);
    CHECK(canvas.clip() == original_clip);
    return result;
  };

  // Empty scenes, disabled groups and invalid coordinates leave the underlying view intact.
  const auto left = box_points(-.75f, .25f);
  const auto right = box_points(-.25f, .75f);
  CHECK(paint({}).bounds.empty() && image.pixels == blank);
  group.enabled = false;
  CHECK(paint({left}).bounds.empty() && image.pixels == blank);
  group.enabled = true;
  auto broken = left;
  broken.front().x = std::numeric_limits<float>::quiet_NaN();
  CHECK(paint({broken}).invalid && image.pixels == blank);
  CHECK(paint({broken, left}).invalid && image.pixels != blank);

  group.blend_distance = std::numeric_limits<float>::infinity();
  CHECK(paint({left}).invalid && image.pixels == blank);
  group.blend_distance = 0;
  CHECK(paint({left}, true, std::numeric_limits<float>::quiet_NaN()).invalid);

  // An overlapping pair has the same exterior as a single box, plus internal member edges.
  const auto whole = box_points(-.75f, .75f);
  auto result = paint({left, right});
  CHECK(!result.clipped && !result.invalid && result.bounds == Recti(24, 40, 96, 64));
  const auto pair = image.pixels;
  paint({whole});
  auto offset = [](int x, int y) { return y * 144 + x; };
  CHECK(image.pixels != pair);
  CHECK(image.row(72)[25] == pair[offset(25, 72)]);
  CHECK(image.row(72)[72] == pair[offset(72, 72)]);
  CHECK(image.row(72)[72] != blank[offset(72, 72)]);
  const auto single = image.pixels;
  group.blend_distance = .125f;
  paint({left, right});
  CHECK(image.row(72)[27] != pair[offset(27, 72)]);
  CHECK(image.row(72)[59] == pair[offset(59, 72)]);  // No falloff at the internal seam.
  group.blend_distance = 0;
  group.id = 2;
  paint({whole});
  CHECK(image.pixels != single);  // Same color, different hatch direction.
  group.id = 1;

  // Separate islands leave their gap visible. Height isolation only removes the other floor.
  const auto low = box_points(-.75f, -.25f, -.75f, -.25f);
  const auto high = box_points(.25f, .75f, .25f, .75f);
  paint({low, high});
  CHECK(image.row(72)[72] == blank[offset(72, 72)]);
  CHECK(image.row(40)[104] != blank[offset(104, 40)]);
  paint({low, high}, true, -.5f);
  CHECK(image.row(40)[104] == blank[offset(104, 40)]);
  CHECK(image.row(104)[40] != blank[offset(40, 104)]);
  CHECK(paint({low, high}, true, 0).bounds.empty() && image.pixels == blank);

  // Partially visible regions warn without drawing over the neighboring editor panel.
  result = paint({box_points(-1.5f, .25f)});
  CHECK(result.clipped && result.bounds.x == view.x);
  CHECK(image.row(72)[7] == blank[offset(7, 72)]);
  CHECK(image.row(72)[12] != blank[offset(12, 72)]);
  auto near_plane = left;
  near_plane.front().z = -.25f;
  CHECK(paint({near_plane}).clipped);
}
