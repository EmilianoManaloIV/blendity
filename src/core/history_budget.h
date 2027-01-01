// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "link_history.h"
#include "project_settings.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace bl {

// Resolve an explicitly selected engine project on this machine. Never take a
// destination path from a shared project setting or a bridge message.
std::string history_engine_directory(const std::string &project, const std::string &folder);

struct HistoryLimits {
  using Key = std::pair<std::string, std::uint64_t>;  // Stable stream and revision.
  std::set<Key> active, frozen;
  std::map<std::string, std::size_t> counts;  // Missing means no count limit.
};

enum class HistoryWrite { Stored, LocalFailed, CopyFailed };
enum class HistoryTrim { WithinBudget, Protected, Failed };

// Serialize per cache on a worker. On CopyFailed retry before expiring local history.
HistoryWrite distribute_history(const project_settings::Store &settings, const ChangeRecord &completed,
                                const std::string &payload, LinkHistory &local,
                                LinkHistory *project = nullptr, LinkHistory *engine = nullptr);

// Supply current free bytes for this cache volume and a current snapshot of protected revisions.
// Failed may follow successful individual erasures. Refresh free space before a retry.
HistoryTrim trim_history(LinkHistory &cache, const project_settings::Store &settings,
                         const HistoryLimits &limits, std::uint64_t available_bytes);

}  // namespace bl
