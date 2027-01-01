// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>

namespace bl::hub {
struct MigrationResult {
  std::string project, backup, error;
};
MigrationResult migrate_project(const std::string &absolute_folder);
}  // namespace bl::hub
