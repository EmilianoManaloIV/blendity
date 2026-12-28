// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/lighting/a126_lighting_binding.h"

void test_a126_lighting_binding() {
  using namespace bl::artist126::lighting;
  const LightmapBinding original{{"p1", "b1", "s1", "17", "mesh"}, 7, 3, 1, 0, {0.5f, 0.5f, 0.25f, 0}};
  const BindingLimits limits{2, 2};
  test("lightmap atlas repack requires a fresh binding", [&] {
    const auto built = make_binding(original, limits);
    CHECK(built && binding_matches(*built, original, limits));
    LightmapBinding repacked = original;
    ++repacked.atlas_revision;
    repacked.page = 1;
    repacked.st = {0.25f, 0.5f, 0, 0.5f};
    CHECK(!binding_matches(original, repacked, limits));
    const auto fresh = make_binding(repacked, limits);
    CHECK(fresh && binding_matches(*fresh, repacked, limits));
    for (auto field : {&LightingTarget::project, &LightingTarget::branch, &LightingTarget::scene,
                       &LightingTarget::object, &LightingTarget::component}) {
      auto other = original;
      other.target.*field += "2";
      CHECK(!binding_matches(other, original, limits));
    }
    auto other = original;
    ++other.mesh_revision;
    CHECK(!binding_matches(other, original, limits));
    other = original;
    other.uv_channel = 0;
    CHECK(!binding_matches(other, original, limits));
    other = original;
    other.page = 1;
    CHECK(!binding_matches(other, original, limits));
    other = original;
    other.st[2] = 0.5f;
    CHECK(!binding_matches(other, original, limits));
  });
  test("lightmap binding refuses out of range or nonfinite data", [&] {
    CHECK(!make_binding(original, {1, 2}));
    CHECK(!make_binding(original, {2, 0}));
    for (float x : {0.0f, -1.0f, 0.8f, kNaN, kInf}) {
      auto invalid = original;
      invalid.st[0] = x;
      CHECK(!make_binding(invalid, limits));
      CHECK(!binding_matches(invalid, invalid, limits));
    }
    auto invalid = original;
    invalid.mesh_revision = 0;
    CHECK(!make_binding(invalid, limits));
    invalid = original;
    invalid.target.scene = "not/a/token";
    CHECK(!make_binding(invalid, limits));
  });
  test("lightmap generation and per-axis atlas bounds invalidate a binding independently", [&] {
    auto current = original;
    ++current.atlas_revision;
    CHECK(!binding_matches(original, current, limits));
    CHECK(binding_matches(current, current, limits));
    current.atlas_revision = 0;
    CHECK(!make_binding(current, limits));

    auto boundary = original;
    boundary.st = {0.75f, 0.75f, 0.25f, 0.25f};
    CHECK(make_binding(boundary, limits));
    for (size_t axis = 0; axis < 2; ++axis) {
      auto invalid = boundary;
      invalid.st[axis] = std::nextafter(0.75f, 1.0f);
      CHECK(!make_binding(invalid, limits));
      invalid = boundary;
      invalid.st[axis + 2] = -0.125f;
      CHECK(!make_binding(invalid, limits));
      invalid.st[axis + 2] = kInf;
      CHECK(!make_binding(invalid, limits));
    }
  });
}
