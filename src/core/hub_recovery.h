// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bl::hub_recovery {
// Startup and recovery must accept the same destination before any files are written.
// Pass a canonical directory. An existing manifest takes precedence over legacy markers.
bool project_root(const std::filesystem::path &root);

struct Match {
  std::string project, scene;  // scene only when the bytes agree
  std::vector<std::string> found, missing;
};
struct Report {
  std::string scene, error;
  std::vector<std::string> assets, missing;
  std::vector<Match> matches;
  uint64_t fingerprint = 0;
};

// Read only. Scan on demand outside the draw loop. missing is unresolved across all roots.
Report inspect(const std::string &scene, const std::string &preferences);

enum class Action { Cancel, Locate, Import, NewProject };
struct Result {
  std::string project, scene, error;
  std::vector<std::string> missing;
};

// Require a user-selected folder, even with a single candidate. Only an explicitly
// chosen source supplies files for Import or New Project. Empty scene means do not open.
Result recover(const Report &report, Action action, const std::string &folder,
               const std::string &source_project = {});
}  // namespace bl::hub_recovery
