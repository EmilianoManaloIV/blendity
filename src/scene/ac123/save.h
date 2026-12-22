// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

#include <map>

namespace bl { class GameObject; }

namespace bl::ac123 {

struct BoxExclusion {
  Vec3 center, size;
  Quat rotation;
};

struct Exclusions {
  // Preserve caller keys verbatim, including index zero. Translate zero-based
  // indices to persistent positive face IDs before passing them to FitInput.
  std::vector<uint64_t> faces;
  std::vector<BoxExclusion> boxes;
  std::map<uint64_t, std::vector<uint64_t>> provenance;  // Part ID to persistent face IDs.
};

// Owner comes from the containing object, including after duplication.
// Failure leaves every output unchanged. Callers check source freshness separately.
bool encode_compound(const Compound &set, std::string &data, const Exclusions &exclusions = {});
bool decode_compound(const std::string &data, uint64_t owner, Compound &out, Exclusions *exclusions = nullptr);

// For installation and export. Checks evaluated geometry, leaving non-geometry
// dependencies, material resolution and target capabilities to the caller.
// inactive distinguishes a valid set with no enabled parts from a failed check.
bool installed_compound(const GameObject &owner, Compound &out, bool *inactive = nullptr);
}  // namespace bl::ac123
