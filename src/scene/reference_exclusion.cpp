// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_exclusion.h"
#include "reference_apply.h"

namespace bl::reference_exclusion {

bool excluded(const GameObject &object) {
  if (reference_apply::is_reference(object)) return true;
  // World Kit creates a separate managed trigger box under its source mesh.
  if (!object.parent) return false;
  const auto *compound = object.get<CompoundColliderComponent>();
  return compound && compound->managed_trigger && reference_apply::is_reference(*object.parent);
}

bool inventory(const Scene &scene, std::set<uint64_t> &owners) {
  owners.clear();
  scene.for_each_ordered([&](GameObject &object, int) { owners.insert(object.id); });
  if (owners.size() != scene.object_count()) {
    owners.clear();
    return false;
  }
  for (auto it = owners.begin(); it != owners.end();) {
    const auto *object = scene.find(*it);
    if (!object) {
      owners.clear();
      return false;
    }
    if (excluded(*object)) it = owners.erase(it);
    else ++it;
  }
  return true;
}

}  // namespace bl::reference_exclusion
