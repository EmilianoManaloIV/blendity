// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace bl::ll125 {

// ADR 0213. Optional planes are promised by flags, never inferred from byte count.
enum AtlasFlags : uint32_t { AtlasDirection = 1, AtlasMask = 2, AtlasDirect = 4 };
struct AtlasPage {
  uint32_t width = 0, height = 0, flags = 0;
  std::array<uint64_t, 4> lights{};
  std::vector<float> color, direction, mask;
};

struct AtlasBinding {
  uint64_t page = 0, geometry = 0, placement = 0, lighting = 0;
  float texels_per_meter = 0;
  std::array<float, 4> st{1, 1, 0, 0};
};

// Worker-only. On validation failure outputs retain their previous values.
uint64_t atlas_hash(const std::vector<uint8_t> &bytes);
bool encode_atlas(const AtlasPage &page, std::vector<uint8_t> &bytes);
bool decode_atlas(const std::vector<uint8_t> &bytes, uint64_t expected_page, AtlasPage &page);
bool encode_binding(const AtlasBinding &binding, std::vector<uint8_t> &bytes);
bool decode_binding(const std::vector<uint8_t> &bytes, AtlasBinding &binding);
// Check after decoding against the current owner manifest, including on reopen.
bool atlas_matches(const AtlasBinding &binding, const AtlasBinding &expected);
bool atlas_uv(const AtlasBinding &binding, std::array<float, 2> uv, bool top_left,
              std::array<float, 2> &result);

}  // namespace bl::ll125
