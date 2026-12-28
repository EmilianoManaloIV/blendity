// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_atlas.h"
#include <limits>

void run_ll125_1065_tests() {
  using namespace bl::ll125;
  test("Atlas HDR swatches and mirrored triangle survive reload", [] {
    AtlasPage a{1, 2, 0, {}, {2, 0, 0, 0, 1, 0}, {}, {}}, restored;
    std::vector<uint8_t> bytes, record;
    CHECK(encode_atlas(a, bytes));
    // Independent Python struct.pack('<4sIII4Q6f', ...) fixture.
    AtlasBinding b{0x0f75d26558ca5ea1ULL, 11, 12, 13, 16}, loaded;
    CHECK(atlas_hash(bytes) == b.page);
    CHECK(encode_binding(b, record));
    CHECK(record.size() == 56);
    CHECK(decode_binding(record, loaded));
    CHECK(atlas_matches(loaded, b));
    CHECK(decode_atlas(bytes, loaded.page, restored));
    CHECK(restored.color == a.color && restored.flags == 0);
    std::array<float, 2> uv{};
    CHECK(atlas_uv(loaded, {.5f, .25f}, true, uv));
    CHECK(uv[1] == .75f);
    b.st = {.5f, .5f, .25f, 0};
    CHECK(encode_binding(b, record));
    CHECK(decode_binding(record, loaded));
    const std::array<float, 2> corners[] = {{0, 0}, {1, 0}, {0, 1}};
    const std::array<float, 2> expected[] = {{.25f, 1}, {.25f, .5f}, {.75f, 1}};
    int i = 0;
    for (int corner : {0, 2, 1}) {
      CHECK(atlas_uv(loaded, corners[corner], true, uv));
      CHECK(uv == expected[i]);
      ++i;
    }
    ++loaded.placement;
    CHECK(!atlas_matches(loaded, b));
    record.pop_back();
    CHECK(!decode_binding(record, loaded));
    CHECK(loaded.placement == 13);
    b.st[0] = 1;
    CHECK(!encode_binding(b, record));
    a.flags = AtlasDirect;
    a.color = {3, 0, 0, 0, 2, 0};
    CHECK(encode_atlas(a, bytes));
    CHECK(!decode_atlas(bytes, b.page, restored));
    CHECK(decode_atlas(bytes, atlas_hash(bytes), restored));
    CHECK(restored.flags == AtlasDirect && restored.color == a.color);
  });

  test("Atlas rejects incomplete planes without replacing good samples", [] {
    AtlasPage a{1, 1, AtlasDirection | AtlasMask, {42}, {4, 1, 0}, {.5f, .5f, 1, 1}, {.25f, 1, 1, 1}}, out;
    std::vector<uint8_t> bytes;
    CHECK(encode_atlas(a, bytes));
    CHECK(decode_atlas(bytes, atlas_hash(bytes), out));
    CHECK(out.direction == a.direction && out.mask == a.mask && out.lights == a.lights);
    auto bad = bytes;
    bad.push_back(0);
    CHECK(!decode_atlas(bad, atlas_hash(bad), out));
    while (!bad.empty()) {
      bad.pop_back();
      if (bad.size() != bytes.size()) CHECK(!decode_atlas(bad, atlas_hash(bad), out));
    }
    CHECK(out.color == a.color && out.mask == a.mask);
    a.mask[1] = .5f;
    CHECK(!encode_atlas(a, bytes));
    a.mask.clear();
    CHECK(!encode_atlas(a, bytes));
    a.flags = AtlasDirection;
    a.lights = {};
    a.direction[3] = 0;
    CHECK(!encode_atlas(a, bytes));
    a.direction.clear();
    CHECK(!encode_atlas(a, bytes));
    a.flags = 0;
    a.width = 2049;
    CHECK(!encode_atlas(a, bytes));
    a.width = 1;
    a.color[1] = std::numeric_limits<float>::infinity();
    CHECK(!encode_atlas(a, bytes));
    CHECK(decode_atlas(bytes, atlas_hash(bytes), out));
  });
}
