// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bl::hub_projects {
struct Project {
  std::string path, identity;
  bool pinned = false, available = false;
  int64_t opened = 0;
};

// Pass the preferences directory, not prefs.txt. Refresh off the draw thread as drives can be offline.
std::string preferences();
std::vector<Project> list(const std::string &prefs, const std::string &query = "");
std::optional<Project> find_path(const std::string &prefs, const std::string &path);
std::optional<Project> find_identity(const std::string &prefs, const std::string &identity);

// Supply a trusted persistent identity on first open if known. Otherwise the key identifies
// only this local bookmark. A copied project needs its own bookmark.
bool remember(const std::string &prefs, const std::string &path, const std::string &identity = "");
bool pin(const std::string &prefs, const std::string &path, bool pinned);
// Only after the artist confirms the new location. Never moves or deletes project data.
bool relocate(const std::string &prefs, const std::string &old_path, const std::string &new_path);
bool forget(const std::string &prefs, const std::string &path);
}  // namespace bl::hub_projects
