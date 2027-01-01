// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

namespace bl::hub_editors {

struct Editor {
  std::string version, executable;
  // Presence only. launch::hand_over probes the libraries before using them.
  std::string bundled_full, downloaded_full;
  bool current = false;
};

// The running build, Windows installer records and explicitly registered editors.
std::vector<Editor> discover();
// Resolve a running Lite or Full build against registrations without reading the OS registry.
std::vector<Editor> discover_running(const std::string &preferences, const std::string &running_dir,
                                     bool full, const std::string &launcher_dir, const std::string &cache);
// Registrations only, using the supplied absolute local preferences directory.
std::vector<Editor> discover(const std::string &preferences);
// The installer supplies the verified version (without v) and folder containing the launcher.
bool register_editor(const std::string &preferences, const std::string &version,
                     const std::string &directory, std::string &error);

}  // namespace bl::hub_editors
