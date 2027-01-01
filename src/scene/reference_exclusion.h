// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <set>

namespace bl {
class GameObject;
class Scene;

namespace reference_exclusion {
// A reference is local to the editor, regardless of which peer is listening.
bool excluded(const GameObject &object);

// Keep the complete hierarchy check before publishing a filtered inventory.
bool inventory(const Scene &scene, std::set<uint64_t> &owners);
}  // namespace reference_exclusion
}  // namespace bl
