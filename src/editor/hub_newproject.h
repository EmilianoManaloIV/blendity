// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../core/hub_install.h"
#include "hub_shell.h"

namespace bl::hub {
// Fetch one official tag on a worker. Offline callers can supply an empty response.
using ReleaseLookup = std::string (*)(const std::string &version);
DrawPage creation_page(ReleaseLookup lookup);

// The caller supplies the checksum list from the official release, never from the package folder.
bool install_local_editor(RevisionJournal &journal, hub_install::Package package,
                          const hub_install::Installer &installer, std::string &error);
}  // namespace bl::hub
