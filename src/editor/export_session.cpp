// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_session.h"

#include "../image/export_presets.h"
#include "hub_settings.h"

#include <utility>

namespace bl::export_session {

bool load(Session &out, std::string_view raw_project) {
  Session next;
  project_settings::Store global;
  if (!next.project.load(raw_project) || !hub::read_preferences(global, "Global")) return false;
  next.global = hub::export_defaults(global);
  for (const char *name : {"Unity", "Unreal", "Blender", "Godot"}) {
    project_settings::Store profile;
    if (!hub::read_preferences(profile, name)) return false;
    next.engines.emplace(name, hub::export_defaults(profile));
  }
  out = std::move(next);
  return true;
}

std::string texture_id(std::string_view path, std::string_view platform) {
  // The settings store hex-encodes IDs. A NUL separator cannot alias a filesystem path.
  std::string id(path);
  if (!platform.empty()) {
    id.push_back('\0');
    id.append(platform);
  }
  return id;
}

std::string asset_import_mode(const artist126::settings::Store &store, std::string_view path,
                              std::string_view platform) {
  constexpr auto scope = artist126::settings::Scope::Texture;
  if (!platform.empty()) {
    const auto mode = store.get(scope, texture_id(path, platform), "import_mode");
    if (!mode.empty()) return mode;
  }
  // Empty delegates to target() so an explicit automatic still overrides enforce.
  return store.get(scope, path, "import_mode");
}

export_preferences::Asset asset_settings(const artist126::settings::Store &store, std::string_view path,
                                         std::string_view platform) {
  constexpr auto scope = artist126::settings::Scope::Texture;
  auto read = [&](std::string_view id) {
    auto field = [&](const char *key) {
      return store.has_override(scope, id, key) ? store.get(scope, id, key) : std::string{};
    };
    return export_preferences::Fields{field("resolution"), field("format"), field("compression")};
  };
  export_preferences::Asset asset;
  asset.shared.texture = read(path);
  if (!platform.empty()) asset.platforms[std::string(platform)].texture = read(texture_id(path, platform));
  return asset;
}

export_preferences::Preferences effective(const Session &session, std::string_view app,
                                          const export_preferences::Asset &asset, const link127::Report &rows) {
  return effective(session, app, asset, rows, image_export::Role::Color);
}

export_preferences::Preferences effective(const Session &session, std::string_view app,
                                          const export_preferences::Asset &asset, const link127::Report &rows,
                                          image_export::Role role) {
  export_preferences::Preferences engine;
  for (const auto &profile : session.engines) {
    if (app.substr(0, profile.first.size()) != profile.first) continue;
    engine = profile.second;
    break;
  }
  const auto platform = session.project.get("target_platform");
  using image_export::Role;
  const char *category = role == Role::Normal ? "normal" : role == Role::Mask || role == Role::Packed ? "material" : "";
  auto settings = export_preferences::resolve(session.global, session.project, engine, asset, platform, category);
  const auto limits = export_presets::propose(app, platform, rows).limits;
  if (settings.texture.resolution.empty()) settings.texture.resolution = limits.texture.resolution;
  if (settings.lightmap.resolution.empty()) settings.lightmap.resolution = limits.lightmap.resolution;
  return settings;
}

Target target(const Session &session, std::string_view app, const export_preferences::Asset &asset,
              const link127::Report &rows, std::string_view asset_mode) {
  return target(session, app, asset, rows, asset_mode, image_export::Role::Color);
}

Target target(const Session &session, std::string_view app, const export_preferences::Asset &asset,
              const link127::Report &rows, std::string_view asset_mode,
              image_export::Role role) {
  Target out;
  out.fields = effective(session, app, asset, rows, role).texture;
  out.receiver = image_export::receiver(rows);
  const auto mode = asset_mode.empty() ? session.project.get("import_mode") : std::string(asset_mode);
  // Omission means legacy behavior, which can bind the texture automatically.
  const bool automatic = link127::supports(rows, "auto127");
  const bool enforce = link127::supports(rows, "enforce127");
  if ((mode == "automatic" && automatic) || (mode == "enforce" && enforce) ||
      (mode == "export_only" && (automatic || enforce)))
    out.import_mode = mode;
  return out;
}

image_export::TextureCopy encode(const Bitmap &source, image_export::Role role, const Target &target,
                                 int preview_edge, image_export::Loss accepted) {
  auto fields = target.fields;
  if (preview_edge > 0) fields.resolution = std::to_string(preview_edge);
  // A final-copy decision never authorizes independently resampled preview pixels.
  return image_export::export_texture(source, role, fields, target.receiver,
                                       preview_edge > 0 ? image_export::Loss{} : accepted);
}

}  // namespace bl::export_session
