// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_presets.h"
#include "export_support.h"

namespace bl::export_presets {
namespace {

struct Budget {
  const char *label;
  int texture;
  int lightmap;
};

// These are starting points for the artist. Only the receiver advertises
// actual transfer limits. Never guess a platform from the engine name.
Budget budget(std::string_view target) {
  if (target == "desktop") return {"Desktop", 4096, 2048};
  if (target == "standalone_vr") return {"Standalone VR", 2048, 1024};
  if (target == "quest") return {"Quest (standalone VR)", 2048, 1024};
  if (target == "android") return {"Android (mobile)", 1024, 512};
  if (target == "ios") return {"iOS (mobile)", 1024, 512};
  if (target == "mobile") return {"Mobile", 1024, 512};
  return {nullptr, 0, 0};
}

}  // namespace

Proposal propose(std::string_view destination, std::string_view target, const link127::Report &rows) {
  const auto preset = budget(target);
  Proposal result;
  auto &text = result.summary;
  text = destination.empty() ? "No destination" : std::string(destination);
  text += " / ";
  if (!preset.label) {
    text += target.empty() ? "No target" : "Unknown target " + std::string(target);
    text += ". Keep current settings until you choose a target.";
    return result;
  }
  text += preset.label;
  if (destination.empty()) {
    text += ". Keep current settings until you choose a destination.";
    return result;
  }

  text += ". Suggested long edges in pixels. ";
  const int maximum = image_export::receiver(rows).max_edge;
  if (maximum > 0) {
    const bool capped = preset.texture > maximum;
    auto &edge = result.limits.texture.resolution;
    edge = std::to_string(capped ? maximum : preset.texture);
    text += "Textures up to " + edge + (capped ? " (receiver limit). " : ". ");
  } else {
    text += "Textures unchanged (no texture support). ";
  }
  if (link127::supports(rows, "atlas")) {
    auto &edge = result.limits.lightmap.resolution;
    edge = std::to_string(preset.lightmap);
    text += "Lightmaps up to " + edge + ".";
  } else {
    text += "Lightmaps unchanged (no atlas support).";
  }
  return result;
}

}  // namespace bl::export_presets
