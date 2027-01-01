// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bl {

class Scene;
class GameObject;

// Resolve whole editable Blockouts once each, in selection order. Never expand to touching neighbors.
bool blockout_combine_selection(const Scene &scene, const std::vector<uint64_t> &selected,
                                std::vector<GameObject *> &owners, std::string &error);

// Returns the new group, or nullptr with no changes on refusal.
GameObject *blockout_compound(Scene &scene, const std::vector<uint64_t> &selected,
                              const std::string &name, std::string &error);

}  // namespace bl
