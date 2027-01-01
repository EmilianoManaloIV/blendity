// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_templates.h"
#include "project_files.h"
#include "project_settings.h"
#include <algorithm>
#include <filesystem>
#include <iterator>

namespace bl::hub_templates {
namespace {
bool configure(project_settings::Store &settings, const Selection &choice) {
  const auto preset = std::find_if(std::begin(templates), std::end(templates),
                                   [&](const Preset &p) { return choice.template_id == p.id; });
  if (preset == std::end(templates) ||
      std::find(std::begin(platforms), std::end(platforms), choice.target_platform) == std::end(platforms) ||
      std::find(std::begin(renderers), std::end(renderers), choice.renderer) == std::end(renderers)) return false;
  return settings.set("template", preset->id) &&
         settings.set("target_platform", choice.target_platform) &&
         settings.set("renderer", choice.renderer) &&
         settings.set("lighting", preset->lighting) &&
         settings.set("performance", preset->performance);
}
}  // namespace

Result create(const std::string &folder, const Selection &choice, bool confirmed, std::string &error) try {
  error.clear();
  if (!confirmed) return Result::Cancelled;
  if (folder.empty() || folder.find('\0') != folder.npos) {
    error = "Choose an empty project folder.";
    return Result::Failed;
  }
  namespace disk = std::filesystem;
  auto root = disk::absolute(disk::u8path(folder)).lexically_normal();
  if (!root.has_filename()) root = root.parent_path();
  if (disk::is_symlink(disk::symlink_status(root))) {
    error = "Choose a project folder instead of a link.";
    return Result::Failed;
  }
  project_settings::Store settings;
  if (!configure(settings, choice)) {
    error = "Choose a current template, target platform and renderer.";
    return Result::Failed;
  }
  const auto bytes = settings.save();
  const auto path = root.generic_u8string();
  if (bytes.empty()) {
    error = "Cannot prepare the project settings.";
    return Result::Failed;
  }
  if (!project_files::create(path, error)) return Result::Failed;
  // Expect no settings. Never adopt another writer's data as the starting snapshot.
  if (!project_files::save_artist_settings(path, {}, bytes)) {
    error = "Created the project folder but could not save its settings. Check the folder before retrying.";
    return Result::Failed;
  }
  return Result::Created;
} catch (const std::exception &e) {
  error = e.what();
  return Result::Failed;
}
}  // namespace bl::hub_templates
