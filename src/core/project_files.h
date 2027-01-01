// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <vector>

namespace bl::project_files {
constexpr int interval_seconds = 600;
constexpr int retained = 24;

// The caller supplies the project directory or local preferences directory. Missing means defaults.
bool read_artist_settings(const std::string &dir, std::string &bytes, bool local = false);
bool save_artist_settings(const std::string &dir, const std::string &expected, const std::string &bytes, bool local = false);

// Normalize only complete Windows line endings in a bounded project marker.
// Keep lone CRs for the signature and scene path checks to reject.
inline void normalize_manifest_lines(std::string &bytes) {
  for (auto pos = bytes.find("\r\n"); pos != bytes.npos; pos = bytes.find("\r\n", pos))
    bytes.erase(pos, 1);
}

// A project is a folder. The relative entry scene is the only thing the manifest needs to locate.
bool create(const std::string &folder, std::string &error);
bool remember(const std::string &folder, const std::string &scene, std::string &error);
// An unavailable recorded scene is distinct from a new project. The reported name is for display only.
std::string entry(const std::string &folder, std::string *unavailable = nullptr);
bool inside_assets(const std::string &folder, const std::string &scene);
bool reserve_scene(const std::string &folder, const std::string &name, std::string &path, std::string &error);
// Refresh only the timestamp of an intact bookmark. Publish new or damaged records atomically.
bool remember_bookmark(const std::string &file, const std::string &root);
bool replace_scene(const std::string &path, const std::string &bytes);
bool checkpoint(const std::string &folder, const std::string &label, const std::string &bytes, std::string &error);
std::vector<std::string> history(const std::string &folder);
bool recovery_path(const std::string &folder, const std::string &path);
}  // namespace bl::project_files
