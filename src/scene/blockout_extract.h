// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bl {
class Scene;
class GameObject;

// These functions operate on an isolated copy. Discard it on failure.
bool rebuild_blockout_preview(GameObject &owner, std::string &error);
GameObject *extract_blockout_pieces(Scene &scene, const std::vector<uint64_t> &selected,
                                    bool finished, bool keep_cutting,
                                    std::vector<std::string> &details, std::string &error);
}  // namespace bl
