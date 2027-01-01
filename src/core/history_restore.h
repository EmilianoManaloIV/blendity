// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "link_history.h"

#include <functional>
#include <memory>

namespace bl {

// Copy the selected binary snapshot to a new absolute UTF-8 path on a worker.
bool history_download(LinkHistory &history, const LinkHistoryEntry &selected,
                      const std::string &absolute_new_file);

enum class RestoreChoice { Review, Both, EngineOnly };
enum class RestoreSide { Engine, Source };

// Decode and validate into private storage. Destruction discards unapplied work.
// Only a non-failing final swap under the shared transaction lock belongs here.
struct PreparedRestore {
  virtual ~PreparedRestore() = default;
  virtual void commit() noexcept = 0;
};

// One per scoped mesh. Serialize with L1 updates and hold the host's restore
// barrier across both swaps. Never call upsert recursively on this journal.
class HistoryRestore {
 public:
  using Prepare = std::function<std::unique_ptr<PreparedRestore>(
      RestoreSide, const std::string &, const RecoveryRecord &)>;

  explicit HistoryRestore(RevisionJournal &journal) : journal_(journal) {}
  HistoryRestore(const HistoryRestore &) = delete;
  HistoryRestore &operator=(const HistoryRestore &) = delete;

  RevisionResult apply(LinkHistory &history, const LinkHistoryEntry &selected,
                       std::uint64_t fresh_revision, RestoreChoice choice,
                       std::uint64_t geometry_generation, const Prepare &prepare);

  bool allows_sync() const { return choice_ != RestoreChoice::Review; }
  // Use a monotone source edit counter. Resends and transform edits do not advance it.
  bool allows_geometry(std::uint64_t generation) const {
    return allows_sync() && (choice_ != RestoreChoice::EngineOnly || generation > held_generation_);
  }
  void resume() {
    if (choice_ == RestoreChoice::Review) choice_ = RestoreChoice::Both;
  }

 private:
  RevisionJournal &journal_;
  RestoreChoice choice_ = RestoreChoice::Both;
  std::uint64_t held_generation_ = 0;
};

}  // namespace bl
