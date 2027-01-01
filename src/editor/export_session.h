// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_settings.h"
#include "../image/texture_export.h"
#include "artist126/settings/a126_settings_store.h"

namespace bl::export_session {

struct Session {
  project_settings::Store project;
  export_preferences::Preferences global;
  std::map<std::string, export_preferences::Preferences> engines;
};

// Refresh on the editor thread only when the settings revision changes.
bool load(Session &out, std::string_view raw_project);
std::string texture_id(std::string_view path, std::string_view platform);
std::string asset_import_mode(const artist126::settings::Store &store, std::string_view path,
                              std::string_view platform);
export_preferences::Asset asset_settings(const artist126::settings::Store &store, std::string_view path,
                                         std::string_view platform);
export_preferences::Preferences effective(const Session &session, std::string_view app,
                                          const export_preferences::Asset &asset, const link127::Report &rows);
export_preferences::Preferences effective(const Session &session, std::string_view app,
                                          const export_preferences::Asset &asset, const link127::Report &rows,
                                          image_export::Role role);

struct Target {
  export_preferences::Fields fields;
  image_export::Receiver receiver;
  std::string import_mode;
};

Target target(const Session &session, std::string_view app, const export_preferences::Asset &asset,
              const link127::Report &rows, std::string_view asset_mode = {});
Target target(const Session &session, std::string_view app, const export_preferences::Asset &asset,
              const link127::Report &rows, std::string_view asset_mode,
              image_export::Role role);
// Preview and final copies use the same permissions. Never infer loss approval.
image_export::TextureCopy encode(const Bitmap &source, image_export::Role role, const Target &target,
                                 int preview_edge = 0, image_export::Loss accepted = {});

}  // namespace bl::export_session
