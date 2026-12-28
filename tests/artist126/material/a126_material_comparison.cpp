// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_comparison.h"

void test_a126_material_comparison() {
  using namespace bl::artist126::material;
  test("A matching slot count cannot hide swapped textures or flat rendered triangles", [] {
    Samples before{{"wall", {"paintA", 1, {0, 0, 1, 0, 1, 1}, 0xff0000ff, 0xaa0000ff, 0x404040ff}},
                   {"ceiling", {"paintB", 2, {0, 0, 1, 1, 0, 1}, 0x00ff00ff, 0x00aa00ff, 0x404040ff}}};
    CHECK(compare_render(before, before).empty());
    auto after = before;
    std::swap(after["wall"].slot, after["ceiling"].slot);
    CHECK(!compare_render(before, after).empty());
    auto restart = after;
    CHECK(compare_render(after, restart).empty());
    restart["wall"].uv[2] = kNaN;
    CHECK(!compare_render(after, restart).empty());
    restart = after;
    restart["ceiling"].source = restart["wall"].source;
    CHECK(!compare_render(after, restart).empty());
    restart = after;
    restart["ceiling"].frame = restart["ceiling"].flat;
    CHECK(!compare_render(after, restart).empty());
    CHECK(!compare_render(restart, restart).empty());
    CHECK(!compare_render({}, {}).empty());

    auto missing_triangle = after;
    const auto other = missing_triangle.at("ceiling");
    missing_triangle.erase("ceiling");
    missing_triangle.emplace("floor", other);
    CHECK(!compare_render(after, missing_triangle).empty());

    restart = after;
    restart["wall"].material = restart["ceiling"].material;
    CHECK(!compare_render(after, restart).empty());
    restart = after;
    restart["wall"].uv[4] += 0.125f;
    CHECK(!compare_render(after, restart).empty());

    restart = after;
    restart["wall"].frame += 3u << 24;
    CHECK(compare_render(after, restart).empty());
    restart["wall"].frame += 1u << 24;
    CHECK(!compare_render(after, restart).empty());

    // A transparent cutout can still have another visible sample of its material.
    auto with_cutout = after;
    auto cutout = with_cutout["wall"];
    cutout.frame &= 0xffffff00u;
    with_cutout.emplace("wall-cutout", cutout);
    CHECK(compare_render(with_cutout, with_cutout).empty());
    with_cutout.erase("wall");
    CHECK(!compare_render(with_cutout, with_cutout).empty());
  });
}
