// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "wire.h"

#include <cstddef>
#include <map>

namespace bl::vg124 {

constexpr std::size_t manifest_max_bytes = 64u << 20;
constexpr std::size_t manifest_max_records = 65535; // Per object table or group table.

// The file adapter supplies a stable node token and its current content fingerprint.
struct ManifestObject {
  OwnerId owner = 0;
  Id token = 0;
  Id fingerprint = 0;
};

struct ManifestReport {
  bool valid = false; // Framing and source integrity only. See issues for binding repair.
  std::map<OwnerId, OwnerId> owners;
  std::vector<WireEvent> groups; // Source IDs and effective profile requests.
  std::vector<std::string> issues;
};

std::string encode_manifest(const Model &model, const ProfileCatalog &catalog,
                            const std::vector<ManifestObject> &objects);
ManifestReport inspect_manifest(const std::string &bytes,
                                const std::vector<ManifestObject> &imported);

} // namespace bl::vg124
