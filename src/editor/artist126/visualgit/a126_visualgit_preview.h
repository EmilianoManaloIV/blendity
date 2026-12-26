// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bl::artist126::visualgit {

inline constexpr int preview_edge = 32;
inline constexpr std::size_t preview_max_bytes = 8 * 1024 * 1024;

struct Preview {
  std::string label;
  std::vector<uint32_t> pixels;  // Empty if unavailable, otherwise 32 x 32, top-left first, 0xAARRGGBB.
};

// Worker-side, read-only preview. No referenced assets are opened.
Preview preview(std::string_view path, std::string_view bytes);

}  // namespace bl::artist126::visualgit
