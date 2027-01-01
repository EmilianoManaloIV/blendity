// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_preferences.h"

#include "../core/project_settings.h"

namespace bl::export_preferences {

static void overlay(Fields &result, const Fields &settings) {
  if (!settings.resolution.empty()) result.resolution = settings.resolution;
  if (!settings.format.empty()) result.format = settings.format;
  if (!settings.compression.empty()) result.compression = settings.compression;
}

static void overlay(Preferences &result, const Preferences &settings) {
  overlay(result.texture, settings.texture);
  overlay(result.lightmap, settings.lightmap);
}

Preferences resolve(const Preferences &global, const project_settings::Store &project,
                    const Preferences &engine, const Asset &asset, std::string_view platform) {
  return resolve(global, project, engine, asset, platform, {});
}

Preferences resolve(const Preferences &global, const project_settings::Store &project,
                    const Preferences &engine, const Asset &asset, std::string_view platform,
                    std::string_view category) {
  Preferences result = global;
  overlay(result.texture, {project.get("texture_resolution"), project.get("texture_format"),
                           project.get("texture_compression")});
  if (category == "normal" || category == "material") {
    const std::string key(category);
    overlay(result.texture, {project.get(key + "_resolution"), project.get(key + "_format"),
                             project.get(key + "_compression")});
  }
  overlay(result.lightmap, {project.get("lightmap_resolution"), project.get("lightmap_format"),
                            project.get("lightmap_compression")});
  overlay(result, engine);
  overlay(result, asset.shared);
  if (!platform.empty()) {
    const auto it = asset.platforms.find(platform);
    if (it != asset.platforms.end()) overlay(result, it->second);
  }
  return result;
}

}  // namespace bl::export_preferences
