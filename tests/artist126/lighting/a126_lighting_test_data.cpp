// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/lighting/a126_lighting_data.h"

void test_a126_lighting_data() {
  using namespace bl::artist126::lighting;
  const LightmapBinding binding{{"p1", "b1", "s1", "17", "mesh"}, 7, 3, 1, 0, {0.5f, 0.5f, 0.25f, 0}};
  const BindingLimits limits{2, 1};
  const PageSupport full{true, true, true};
  ll125::AtlasPage page;
  page.width = page.height = 1;
  page.flags = ll125::AtlasDirection | ll125::AtlasMask;
  page.lights = {21, 22, 23, 24};
  page.color = {8, 2, 0.5f};
  page.direction = {0.5f, 0.75f, 0.5f, 0.6f};
  page.mask = {0, 1, 0.5f, 0.25f};

  test("lightmap HDR, direction and all four mask channels round trip", [&] {
    std::vector<uint8_t> bytes;
    CHECK(ll125::encode_atlas(page, bytes));
    ll125::AtlasPage received;
    CHECK(read_bound_page(bytes, ll125::atlas_hash(bytes), binding, binding, limits, full, received) ==
          PageStatus::Ready);
    CHECK(received.color == page.color);
    CHECK(received.direction == page.direction);
    CHECK(received.mask == page.mask);
    CHECK(received.lights == page.lights);

    auto color = page;
    color.flags = 0;
    color.direction.clear();
    color.mask.clear();
    color.lights = {};
    CHECK(ll125::encode_atlas(color, bytes));
    CHECK(read_bound_page(bytes, ll125::atlas_hash(bytes), binding, binding, limits, {true}, received) ==
          PageStatus::Ready);
    CHECK(received.color == page.color && received.direction.empty() && received.mask.empty());
  });
  test("lightmap rejection leaves the last valid page available", [&] {
    std::vector<uint8_t> bytes;
    CHECK(ll125::encode_atlas(page, bytes));
    if (bytes.empty()) return;
    const auto content = ll125::atlas_hash(bytes);
    auto received = page;
    received.color[0] = 4;
    auto stale = binding;
    ++stale.mesh_revision;
    CHECK(read_bound_page(bytes, content, stale, binding, limits, full, received) == PageStatus::BindingMismatch);
    for (PageSupport support : {PageSupport{false, true, true}, {true, false, true}, {true, true, false}})
      CHECK(read_bound_page(bytes, content, binding, binding, limits, support, received) ==
            PageStatus::UnsupportedPlane);
    CHECK(read_bound_page(bytes, 0, binding, binding, limits, full, received) == PageStatus::InvalidPage);
    bytes.pop_back();
    CHECK(read_bound_page(bytes, ll125::atlas_hash(bytes), binding, binding, limits, full, received) ==
          PageStatus::InvalidPage);
    CHECK(received.color[0] == 4 && received.direction == page.direction && received.mask == page.mask);
  });
  test("lightmap direction and shadow mask support are independent", [&] {
    for (const bool direction : {false, true}) {
      auto one_plane = page;
      one_plane.flags = direction ? ll125::AtlasDirection : ll125::AtlasMask;
      if (direction) {
        one_plane.mask.clear();
        one_plane.lights = {};
      } else {
        one_plane.direction.clear();
      }
      std::vector<uint8_t> bytes;
      CHECK(ll125::encode_atlas(one_plane, bytes));

      ll125::AtlasPage received;
      const PageSupport negotiated{true, direction, !direction};
      CHECK(read_bound_page(bytes, ll125::atlas_hash(bytes), binding, binding, limits, negotiated, received) ==
            PageStatus::Ready);
      CHECK(received.color == page.color);
      CHECK(received.direction == one_plane.direction && received.mask == one_plane.mask);
      CHECK(received.lights == one_plane.lights);
      bytes.push_back(0);
      CHECK(read_bound_page(bytes, ll125::atlas_hash(bytes), binding, binding, limits, negotiated, received) ==
            PageStatus::InvalidPage);
      CHECK(received.color == page.color && received.flags == one_plane.flags);
    }
  });
}
