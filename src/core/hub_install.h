// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "revision_journal.h"

#include <functional>
#include <string>

namespace bl::hub_install {

enum class Backup { Ask, Copy, Skip, Cancel };
// Run on a worker with the project closed. Copy returns the recovery folder.
// Restore opens a separate copy so even edits made since the upgrade survive.
bool prepare_upgrade(const std::string &project, Backup choice, std::string &backup, std::string &error);
bool restore_backup(const std::string &backup, std::string &restored, std::string &error);

struct Package {
  std::string preferences, version, path, sums;  // Absolute paths, release version and trusted SHA256SUMS.txt.
  std::uint64_t revision = 0;
};

// Use one journal per preferences root, with stream install_stream(preferences).
// The host owns the private, immutable local package. Install beside the old
// editor and return the launcher folder only after native installation finishes.
using Installer = std::function<bool(const Package &, std::string &directory, std::string &error)>;
std::string install_stream(const std::string &preferences);
bool install(RevisionJournal &journal, const Package &package, const Installer &installer, std::string &error);

}  // namespace bl::hub_install
