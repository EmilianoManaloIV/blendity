// SPDX-License-Identifier: GPL-2.0-or-later

#include "../test_common.h"
#include "../../src/scene/vg124/blend.h"

namespace {

using namespace bl::vg124;

constexpr double tolerance = 1e-12;

Group make_group(GroupId id) {
  Group group;
  group.id = id;
  return group;
}

using bl::blockout::detail::V3;

V3 rotate_room(V3 p) {
  const double diagonal = std::sqrt(0.5);
  return {(p.x - p.z) * diagonal, p.y, (p.x + p.z) * diagonal};
}

Vec3 room_point(V3 p) {
  const V3 world = rotate_room(p);
  return {float(world.x), float(world.y), float(world.z)};
}

BlendFace make_face(std::vector<V3> corners) {
  const V3 normal = cross(corners[1] - corners[0], corners[2] - corners[0]);
  return {std::move(corners), normal * (1 / length(normal))};
}

BlendSolid make_solid_box(V3 min, V3 max, bool rotated = false) {
  std::array<V3, 8> v{{
      {min.x, min.y, min.z}, {max.x, min.y, min.z}, {max.x, max.y, min.z}, {min.x, max.y, min.z},
      {min.x, min.y, max.z}, {max.x, min.y, max.z}, {max.x, max.y, max.z}, {min.x, max.y, max.z},
  }};
  if (rotated)
    for (V3 &corner : v) corner = rotate_room(corner);
  return {{
      make_face({v[0], v[4], v[7], v[3]}), make_face({v[1], v[2], v[6], v[5]}),
      make_face({v[0], v[1], v[5], v[4]}), make_face({v[3], v[7], v[6], v[2]}),
      make_face({v[0], v[3], v[2], v[1]}), make_face({v[4], v[5], v[6], v[7]}),
  }};
}

} // namespace

void run_vg124_1018_tests() {
  test("1018: the lobby effect stays full across the common doorway and restores the baseline", [] {
    const std::vector<BlendBox> rooms{{{0, 0, 0}, {4, 4, 4}}, {{4, 0, 0}, {8, 4, 4}}};
    // Same path and weights as the 1009 lobby fixture.
    constexpr float x[] = {-1.f, 0.5f, 2.f, 3.75f, 4.f, 4.25f, 7.5f, 9.f};
    constexpr double expected_depth[] = {-1, 0.5, 2, 2, 2, 2, 0.5, -1};
    constexpr double expected_weight[] = {0, 0.5, 1, 1, 1, 1, 0.5, 0};
    Group lobby = make_group(100);
    lobby.blend_distance = 1;
    BlendState state;
    for (size_t sample = 0; sample < std::size(x); ++sample) {
      const double depth = union_depth({x[sample], 2, 2}, rooms);
      CHECK_NEAR(depth, expected_depth[sample], tolerance);
      CHECK_NEAR(blend_weight(lobby, depth), expected_weight[sample], tolerance);
      CHECK_NEAR(blend_channel(state, 10, {{&lobby, depth, 14}}, 1.0 / 60.0),
                 10 + 4 * expected_weight[sample], tolerance);
    }
  });

  test("1018: a partial doorway fades from its exposed rim", [] {
    const std::vector<BlendBox> rooms{{{0, 0, 0}, {4, 4, 4}}, {{4, 1, 1}, {8, 3, 3}}};
    const double approach_depth = union_depth({3.5f, 2, 2}, rooms);
    CHECK_NEAR(approach_depth, std::sqrt(1.25), tolerance);
    CHECK_NEAR(union_depth({4, 2, 2}, rooms), 1, tolerance);
    CHECK_NEAR(union_depth({4.5f, 2, 2}, rooms), 1, tolerance);
    CHECK_NEAR(union_depth({4, 0.75f, 2}, rooms), 0, tolerance);
    CHECK_NEAR(union_depth({4.5f, 0.75f, 2}, rooms), -1, tolerance);

    Group doorway = make_group(100);
    doorway.blend_distance = 2;
    BlendState state;
    CHECK_NEAR(blend_channel(state, 0, {{&doorway, approach_depth, 1}}, 0),
               std::sqrt(1.25) / 2, tolerance);
    CHECK_NEAR(blend_channel(state, 0, {{&doorway, union_depth({4, 2, 2}, rooms), 1}}, 0),
               0.5, tolerance);
  });

  test("1018: a shared rotated doorway has no internal fade", [] {
    const BlendSolid left = make_solid_box({-4, -2, -2}, {0, 2, 2}, true);
    const BlendSolid right = make_solid_box({0, -2, -2}, {4, 2, 2}, true);
    const std::vector<const BlendSolid *> rooms{&left, &right};
    const double x[] = {-5, -3.5, -2, -0.25, 0, 0.25, 2, 3.5, 5};
    const double expected_depth[] = {-1, 0.5, 2, 2, 2, 2, 2, 0.5, -1};
    Group lobby = make_group(100);
    lobby.blend_distance = 1;
    BlendState state;
    for (size_t sample = 0; sample < std::size(x); ++sample) {
      const double depth = solid_union_depth(room_point({x[sample], 0, 0}), rooms);
      const double weight = std::clamp(expected_depth[sample], 0.0, 1.0);
      CHECK_NEAR(depth, expected_depth[sample], 1e-6);
      CHECK_NEAR(blend_channel(state, 2, {{&lobby, depth, 6}}, 0), 2 + 4 * weight, 1e-6);
    }
  });

  test("1018: a partially covered oblique wall fades from the doorway rim", [] {
    const BlendSolid room = make_solid_box({-4, -2, -2}, {0, 2, 2}, true);
    const BlendSolid corridor = make_solid_box({0, -1, -1}, {4, 1, 1}, true);
    const std::vector<const BlendSolid *> solids{&room, &corridor};
    CHECK_NEAR(solid_union_depth(room_point({-0.5, 0, 0}), solids), std::sqrt(1.25), 1e-6);
    CHECK_NEAR(solid_union_depth(room_point({0, 0, 0}), solids), 1, tolerance);
    CHECK_NEAR(solid_union_depth(room_point({0.5, 0, 0}), solids), 1, 1e-6);
    CHECK_NEAR(solid_union_depth(room_point({0, 1.25, 0}), solids), 0, tolerance);
    CHECK_NEAR(solid_union_depth(room_point({0.5, 1.25, 0}), solids), -1, tolerance);
  });

  test("1018: a box joined to a convex pyramid measures depth to their exposed surface", [] {
    const BlendSolid room = make_solid_box({-4, -2, -2}, {0, 2, 2});
    const V3 a{0, -1, -1}, b{0, -1, 1}, c{0, 1, 1}, d{0, 1, -1}, tip{2, 0, 0};
    const BlendSolid pyramid{{
        make_face({a, b, c, d}), make_face({b, a, tip}), make_face({c, b, tip}),
        make_face({d, c, tip}), make_face({a, d, tip}),
    }};
    const std::vector<const BlendSolid *> solids{&room, &pyramid};
    // The closest point lies on the rim at x = -1 and on a sloped face at x = -0.25.
    CHECK_NEAR(solid_union_depth({-1, 0, 0}, solids), std::sqrt(2.0), tolerance);
    CHECK_NEAR(solid_union_depth({-0.25f, 0, 0}, solids), 2.25 / std::sqrt(5.0), tolerance);
    CHECK_NEAR(solid_union_depth({0, 0, 0}, solids), 2 / std::sqrt(5.0), tolerance);
    CHECK_NEAR(solid_union_depth({0.5f, 0, 0}, solids), 1.5 / std::sqrt(5.0), tolerance);
    CHECK_NEAR(solid_union_depth({1.5f, 0.5f, 0}, solids), -1, tolerance);
  });

  test("1018: coincident solids preserve the boundary and missing or invalid solids are skipped", [] {
    const BlendSolid room = make_solid_box({-4, -2, -2}, {0, 2, 2}, true);
    BlendSolid coincident = room;
    std::reverse(coincident.faces.begin(), coincident.faces.end());
    BlendSolid invalid = room;
    invalid.faces.front().normal = {};
    const BlendSolid empty;
    const Vec3 center = room_point({-2, 0, 0});
    CHECK_NEAR(solid_union_depth(center, {&room, &coincident, &room}), 2, 1e-6);
    CHECK_NEAR(solid_union_depth({0, 0, 0}, {&coincident, &room}), 0, tolerance);
    CHECK_NEAR(solid_union_depth(center, {nullptr, &empty, &invalid, &room}), 2, 1e-6);
    CHECK_NEAR(solid_union_depth(center, {nullptr, &empty, &invalid}), -1, tolerance);
    CHECK_NEAR(solid_union_depth(center, {}), -1, tolerance);
    CHECK_NEAR(solid_union_depth({kNaN, 0, 0}, {&room}), -1, tolerance);
  });

  test("1018: overlapping floors keep the shared effect continuous and exclude the gap in separate floors", [] {
    const std::vector<BlendBox> overlapping{{{0, 0, 0}, {4, 3, 4}}, {{0, 2, 0}, {4, 5, 4}}};
    constexpr float y[] = {-1.f, 0.5f, 2.f, 2.5f, 3.f, 4.5f, 6.f};
    constexpr double expected[] = {0, 0.25, 1, 1, 1, 0.25, 0};
    Group floors = make_group(100);
    floors.blend_distance = 2;
    BlendState state;
    for (size_t sample = 0; sample < std::size(y); ++sample) {
      const double depth = union_depth({2, y[sample], 2}, overlapping);
      CHECK_NEAR(blend_channel(state, 4, {{&floors, depth, 12}}, 0), 4 + 8 * expected[sample], tolerance);
    }

    // The 1009 separate floors fixture has an actual 0.25 m gap.
    const std::vector<BlendBox> separate{{{0, 0, 0}, {4, 4, 4}}, {{0, 4.25f, 0}, {4, 8.25f, 4}}};
    CHECK_NEAR(union_depth({2, 2, 2}, separate), 2, tolerance);
    CHECK_NEAR(union_depth({2, 4.125f, 2}, separate), -1, tolerance);
    CHECK_NEAR(union_depth({2, 6, 2}, separate), 1.75, tolerance);
  });

  test("1018: a nested priority blends over the outer group and the current baseline", [] {
    const BlendBox outer_box{{0, 0, 0}, {8, 8, 8}};
    const BlendBox inner_box{{2, 2, 2}, {6, 6, 6}};
    CHECK_NEAR(union_depth({2, 4, 4}, {outer_box, inner_box}), 2, tolerance);
    Group outer = make_group(3);
    Group inner = make_group(9);
    outer.weight = 0.5f;
    outer.priority = -2;
    inner.weight = 0.5f;
    inner.priority = 4;
    BlendState state;
    const auto sample = [&](float x, double baseline) {
      const double inner_depth = union_depth({x, 4, 4}, {inner_box});
      const double outer_depth = union_depth({x, 4, 4}, {outer_box});
      return blend_channel(state, baseline, {{&inner, inner_depth, 20}, {&outer, outer_depth, 8}}, 0);
    };
    CHECK_NEAR(sample(1, 0), 4, tolerance);
    CHECK_NEAR(sample(4, 0), 12, tolerance);
    CHECK_NEAR(sample(4, 4), 13, tolerance);
    CHECK_NEAR(sample(7, 0), 4, tolerance);
    CHECK_NEAR(sample(9, 0), 0, tolerance);

    // Reverse the authored IDs' order without changing priority to check it takes precedence.
    outer.id = 9;
    inner.id = 3;
    CHECK_NEAR(sample(4, 0), 12, tolerance);
  });

  test("1018: a priority tie gives the smaller numeric ID the final blend", [] {
    Group first = make_group(2);
    Group second = make_group(10);
    first.weight = second.weight = 0.5f;
    const BlendInput a{&first, 0, 20};
    const BlendInput b{&second, 0, 8};
    BlendState state;
    CHECK_NEAR(blend_channel(state, 4, {a, b}, 0), 13, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {b, a}, 0), 13, tolerance);
  });

  test("1018: smooth easing applies to spatial and temporal progress independently", [] {
    Group group = make_group(1);
    group.weight = 0.75f;
    group.blend_distance = 2;
    const double depth = 0.5;
    constexpr double smooth_quarter = 0.15625;
    CHECK_NEAR(blend_weight(group, depth), 0.75 * 0.25, tolerance);
    CHECK_NEAR(blend_weight(group, depth, BlendEase::Smooth), 0.75 * smooth_quarter, tolerance);
    BlendState state;
    const BlendInput input{&group, depth, 16, 2, 2, BlendEase::Smooth};
    CHECK_NEAR(blend_channel(state, 0, {input}, 0.5), 16 * 0.75 * smooth_quarter * smooth_quarter, tolerance);
    CHECK_NEAR(blend_channel(state, 0, {input}, 1.5), 16 * 0.75 * smooth_quarter, tolerance);
  });

  test("1018: missing input reverses from current progress and keeps the last spatial weight", [] {
    Group group = make_group(1);
    group.blend_distance = 2;
    const BlendInput input{&group, 1, 12, 1, 2};
    BlendState state;
    CHECK_NEAR(blend_channel(state, 4, {input}, 0.5), 6, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {}, 0.5), 5, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {input}, 0.25), 6, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {{&group, -1, 40}}, 0.5), 5, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {}, 0.5), 4, tolerance);
  });

  test("1018: cancellation restores the baseline and a channel retains only its own history", [] {
    const Group group = make_group(1);
    BlendState first, second;
    const BlendInput input{&group, 0, 12, 1, 2};
    CHECK_NEAR(blend_channel(first, 4, {input}, 0.5), 8, tolerance);
    CHECK_NEAR(blend_channel(second, 2, {input}, 0.25), 4.5, tolerance);
    first = {};
    CHECK_NEAR(blend_channel(first, 4, {}, 0), 4, tolerance);
    CHECK_NEAR(blend_channel(second, 2, {}, 0), 4.5, tolerance);
    CHECK_NEAR(blend_channel(first, 4, {input}, 0.25), 6, tolerance);
  });

  test("1018: a hard cut bypasses distance and time in both directions", [] {
    Group group = make_group(1);
    group.blend_distance = 2;
    const BlendInput cut{&group, 0, 12, 4, 5, BlendEase::Smooth, true};
    BlendState state;
    CHECK_NEAR(blend_channel(state, 4, {cut}, 0), 12, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {}, 0), 4, tolerance);
  });

  test("1018: absent profiles leave old scenes alone and legacy group timing still applies", [] {
    Group group = make_group(1);
    group.transition_seconds = 2;
    const BlendInput input{&group, 0, 12};
    BlendState state;
    CHECK_NEAR(blend_channel(state, 4, {}, 1), 4, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {input}, 0.5), 6, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {}, 0.25), 5, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {}, 0.25), 4, tolerance);
  });

  test("1018: invalid boxes and channels leave usable inputs and the baseline intact", [] {
    const BlendBox reversed{{4, 4, 4}, {0, 0, 0}};
    const BlendBox flat{{0, 0, 0}, {4, 0, 4}};
    const BlendBox nonfinite{{0, 0, 0}, {kInf, 4, 4}};
    const BlendBox valid{{0, 0, 0}, {4, 4, 4}};
    CHECK_NEAR(union_depth({2, 2, 2}, {}), -1, tolerance);
    CHECK_NEAR(union_depth({2, 2, 2}, {reversed, flat, nonfinite}), -1, tolerance);
    CHECK_NEAR(union_depth({2, 2, 2}, {reversed, flat, nonfinite, valid}), 2, tolerance);
    CHECK_NEAR(union_depth({kNaN, 2, 2}, {valid}), -1, tolerance);

    Group duplicate_a = make_group(1);
    Group duplicate_b = make_group(1);
    Group disabled = make_group(2);
    disabled.enabled = false;
    const Group valid_group = make_group(3);
    BlendState state;
    CHECK_NEAR(blend_channel(state, 4, {{}, {&disabled, 2, 99}, {&valid_group, kNaN, 99},
                                       {&duplicate_a, 2, 99}, {&duplicate_b, 2, 101}}, 0), 4, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {{&valid_group, 2, kInf}}, 0), 4, tolerance);
    CHECK_NEAR(blend_channel(state, 4, {{&duplicate_a, 2, 99}, {&valid_group, 2, 12},
                                       {&duplicate_b, 2, 101}}, 0), 12, tolerance);
  });

  test("1018: positive elapsed time advances even in small steps", [] {
    const Group group = make_group(1);
    const BlendInput input{&group, 0, 1e13, 1, 1};
    BlendState state;
    CHECK_NEAR(blend_channel(state, 0, {input}, 1e-13), 1, tolerance);
    CHECK_NEAR(blend_channel(state, 0, {input}, 1e-13), 2, tolerance);
  });

  test("1018: equal elapsed entry and exit samples match at 30, 60 and 120 Hz", [] {
    Group group = make_group(1);
    group.weight = 0.75f;
    group.blend_distance = 1;
    const BlendInput input{&group, 0.5, 10, 0.8, 1.6};
    constexpr double expected[] = {2.75, 3.5, 2.75, 2};
    for (int rate : {30, 60, 120}) {
      BlendState state;
      const double dt = 1.0 / rate;
      const std::vector<BlendInput> present{input};
      const std::vector<BlendInput> missing;
      for (int phase = 0; phase < 4; ++phase) {
        const auto &inputs = phase < 2 ? present : missing;
        const int ticks = phase < 2 ? rate / 5 : 2 * rate / 5;
        double value = 2;
        for (int step = 0; step < ticks; ++step) value = blend_channel(state, 2, inputs, dt);
        CHECK_NEAR(value, expected[phase], tolerance);
      }
    }
  });
}
