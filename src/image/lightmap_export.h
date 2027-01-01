// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../scene/ll125/ll125_atlas.h"
#include "export_preferences.h"
#include "export_support.h"

namespace bl::image_export {

struct LightmapCopy {
  std::vector<uint8_t> atlas;  // ADR 0213, bottom first, including flags and light IDs.
  std::string color, direction, mask;  // EXR files, top first. Keep the source manifest.
  std::string error;
};

// Check negotiated BAP1 before allocating chart or page buffers.
std::string atlas_issue(uint32_t width, uint32_t height, const export_preferences::Fields &settings);

// Worker only. Gate BAP1 with the atlas negotiation and recheck the bake revision at delivery.
// An EXR image receiver alone does not authorize changing the atlas wire format.
LightmapCopy export_lightmap(const ll125::AtlasPage &source, const export_preferences::Fields &lightmap,
                             Receiver target, bool local_file = false);

}  // namespace bl::image_export
