// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace bl::artist126::material {

enum class Origin { Unknown, Artist, Generated, LegacyPlaceholder };

struct NativeSlot {
  Origin origin = Origin::Unknown;
  std::string binding;  // verified project, scene, owner and submesh
  std::string installed, observed;  // shader, parameters, textures and render state
  uint64_t revision = 0;
  bool overridden = false, external = false, empty = false;
};

struct Replacement {
  std::string binding, fingerprint;
  uint64_t revision = 0;
  bool valid = false, textured = false;
};

// Re-read the native state at commit time. The callback must commit atomically.
// Never infer provenance from an empty texture, name or default shader alone.
template<class Apply>
bool replace_generated(NativeSlot &slot, const Replacement &next, Apply apply) {
  if (!next.valid || next.fingerprint.empty() || next.binding.empty() ||
      slot.binding != next.binding || next.revision <= slot.revision ||
      slot.overridden || slot.external || slot.installed.empty() || slot.installed != slot.observed)
    return false;
  if (slot.origin == Origin::LegacyPlaceholder) {
    if (!slot.empty || !next.textured) return false;
  } else if (slot.origin != Origin::Generated) return false;
  NativeSlot committed{Origin::Generated, next.binding, next.fingerprint, next.fingerprint, next.revision};
  if (!apply()) return false;
  slot = std::move(committed);
  return true;
}

}  // namespace bl::artist126::material
