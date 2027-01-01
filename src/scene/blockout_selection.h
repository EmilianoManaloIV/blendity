// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bl {
class Scene;

struct BlockoutSelection {
  std::vector<uint64_t> owners;
  std::vector<std::string> conflicts, details;
  std::vector<uint64_t> conflict_ids;
  std::vector<uint64_t> remaining;
};

// Only on a disposable preview scene. Rebuild all changed owners before using their meshes.
// Discard this scene on conflict or cancellation, including any intermediate transform frames.
BlockoutSelection prepare_blockout_selection(Scene &scene, const std::vector<uint64_t> &selected,
                                            bool whole, bool include_dependencies, bool hide_sources,
                                            bool preserve_openings = false);
}  // namespace bl
