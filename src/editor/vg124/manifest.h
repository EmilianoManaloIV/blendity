// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/manifest.h"

namespace bl {

class Scene;

namespace vg124 {

// Native scene work uses persistent object IDs as node tokens.
// Other file adapters supply the tokens and fingerprints from their own formats.
std::vector<ManifestObject> manifest_meshes(const Scene &scene);
bool export_manifest(const Scene &scene, const std::vector<ManifestObject> &objects,
                     const std::string &path);
ManifestReport preview_manifest(const std::string &path,
                                const std::vector<ManifestObject> &imported);

} // namespace vg124
} // namespace bl
