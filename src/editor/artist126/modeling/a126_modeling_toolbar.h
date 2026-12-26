// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bl::artist126::modeling {

inline bool has_selected_vertices(const std::vector<uint8_t> &selected, size_t vertex_count, size_t minimum) {
  const size_t end = std::min(selected.size(), vertex_count);
  for (size_t i = 0; i < end; ++i)
    if (selected[i] && --minimum == 0) return true;
  return false;
}

inline bool has_selected_edge(const std::unordered_set<uint64_t> &selected,
                              const std::vector<std::pair<uint32_t, uint32_t>> &edges, size_t vertex_count) {
  if (selected.empty()) return false;
  return std::any_of(edges.begin(), edges.end(), [&](const auto &edge) {
    const auto [a, b] = edge;
    return a < b && b < vertex_count && selected.count((uint64_t(a) << 32) | b);
  });
}

inline bool has_selected_face(const std::vector<uint8_t> &selected, const std::vector<uint32_t> &offsets,
                              uint32_t minimum_corners) {
  if (offsets.empty()) return false;
  const size_t end = std::min(selected.size(), offsets.size() - 1);
  for (size_t i = 0; i < end; ++i)
    if (selected[i] && offsets[i + 1] >= offsets[i] && offsets[i + 1] - offsets[i] >= minimum_corners) return true;
  return false;
}

}  // namespace bl::artist126::modeling
