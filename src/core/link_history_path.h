// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <filesystem>
#include <string>

namespace bl {
// Use the same validated directory for mesh payloads and frozen revisions.
// An empty path means the cache was refused.
std::filesystem::path history_cache_path(const std::string &root);
}  // namespace bl
