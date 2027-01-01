// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>

namespace bl::hub_templates {
struct Preset {
  const char *id;
  const char *label;
  const char *target_platform;
  const char *renderer;
  const char *lighting;
  const char *performance;
};

inline constexpr const char *platforms[] = {"desktop", "android", "ios", "web", "standalone_vr", "quest", "mobile"};
inline constexpr const char *renderers[] = {"raster", "path_tracer"};
inline constexpr Preset templates[] = {
    {"studio", "Studio", "desktop", "path_tracer", "blendity", "balanced"},
    {"game", "Game", "desktop", "raster", "hybrid", "balanced"},
    {"mobile", "Mobile", "android", "raster", "engine", "efficient"},
};

struct Selection {
  std::string template_id;
  std::string target_platform;
  std::string renderer;
};

inline Selection defaults(const Preset &preset) {
  return {preset.id, preset.target_platform, preset.renderer};
}

enum class Result { Created, Cancelled, Failed };

// Keep selection edits in memory. Launch only after both manifest and preferences are saved.
Result create(const std::string &folder, const Selection &choice, bool confirmed, std::string &error);
}  // namespace bl::hub_templates
