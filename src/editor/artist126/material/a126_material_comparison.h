// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "a126_material_finite.h"

#include "../../../core/math.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>

namespace bl::artist126::material {

// Key by semantic triangle and sample ID, independent of draw order. UVs in
// winding order after putting the same authored corner first on each side.
struct TriangleSample {
  std::string material;
  int slot = -1;
  std::array<float, 6> uv{};
  uint32_t source = 0, frame = 0, flat = 0;  // straight RGBA8
};
using Samples = std::map<std::string, TriangleSample>;

inline int pixel_difference(uint32_t a, uint32_t b) {
  int difference = 0;
  for (int shift : {0, 8, 16, 24}) {
    const int delta = int((a >> shift) & 255) - int((b >> shift) & 255);
    if (std::abs(delta) > difference) difference = std::abs(delta);
  }
  return difference;
}

// Compare matched in-engine clean import and observed frame. Each material
// must have a visible sample distinguishable from the flat control.
inline std::string compare_render(const Samples &reference, const Samples &observed) {
  if (reference.empty() || reference.size() != observed.size()) return "Missing or extra triangle samples";
  std::map<std::string, bool> visible;
  for (const auto &[id, expected] : reference) {
    auto found = observed.find(id);
    if (id.empty() || found == observed.end()) return "Missing triangle " + id;
    const auto &actual = found->second;
    if (expected.material.empty() || expected.material != actual.material ||
        expected.slot < 0 || expected.slot != actual.slot) return "Wrong binding " + id;
    for (size_t i = 0; i < expected.uv.size(); ++i)
      if (!finite_input(expected.uv[i]) || !finite_input(actual.uv[i]) ||
          std::abs(expected.uv[i] - actual.uv[i]) > 1e-5f) return "Wrong UV " + id;
    if (actual.source != expected.source) return "Wrong source pixel " + id;
    if (pixel_difference(actual.frame, expected.frame) > 3 ||
        pixel_difference(actual.flat, expected.flat) > 3) return "Wrong frame " + id;
    bool &seen = visible[actual.material];
    if ((actual.frame & 255) && (expected.frame & 255) &&
        pixel_difference(actual.frame, actual.flat) > 3 &&
        pixel_difference(expected.frame, expected.flat) > 3) seen = true;
  }
  for (const auto &[material, seen] : visible)
    if (!seen) return "No visible texture evidence for " + material;
  return {};
}

}  // namespace bl::artist126::material
