// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "hub_shell.h"
#include "../core/history_restore.h"
#include "../scene/reference_recovery.h"

namespace bl::hub {

// The host pins one closed scene for the lifetime of the page. Invoke visitors
// synchronously on the owning transaction thread, including checkpoint handling.
// Reject stale scopes, foreign cache roots and meshes outside the pinned scene.
struct RecoveryAccess {
  std::string destination, cache;
  using Mesh = std::function<bool(HistoryRestore &, uint64_t fresh_revision, uint64_t generation,
                                  const HistoryRestore::Prepare &)>;
  std::function<bool(const LinkHistoryEntry &, const Mesh &)> mesh;
  using Size = std::function<std::optional<uint64_t>(const reference_recovery::Entry &)>;
  using References = std::function<bool(reference_recovery::Store &, const Size &)>;
  std::function<bool(const References &)> references;
  std::string scene_digest = {};
};

// Consumed by the next recovery_page() on the same startup thread.
void bind_recovery(RecoveryAccess access);

// A request for review, never authority to modify a scene on startup.
struct MeshReview {
  std::string project, file, cache;
  LinkHistoryEntry entry;
  RestoreChoice choice;
  std::string scene_digest;
  bool reveal = true;
};
inline thread_local std::optional<MeshReview> mesh_review;
}  // namespace bl::hub
