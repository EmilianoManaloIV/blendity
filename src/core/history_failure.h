// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "link_history.h"
#include "project_settings.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace bl {

enum class BackupAction { Ready, Retry, Prompt, Paused, Skipped, Overwrite };
enum class BackupChoice { Retry, Skip, Overwrite };

struct BackupResult {
  ChangeRecord active, incoming;
  BackupAction action = BackupAction::Retry;
  std::string warning;

 private:
  friend class HistoryFailureQueue;
  // Copies of a displayed prompt share its identity, even across a project switch.
  struct Ticket {};
  std::shared_ptr<const Ticket> ticket;
};

// One serialized worker per project. Retain the incoming edit at the caller until
// released or skipped. Cancel on external edits, unlink or deletion. Revalidate
// the active and incoming revisions at native commit, including after Overwrite.
class HistoryFailureQueue {
 public:
  using Writer = std::function<bool(const ChangeRecord &, const std::string &)>;
  HistoryFailureQueue() = default;
  HistoryFailureQueue(const HistoryFailureQueue &) = delete;
  HistoryFailureQueue &operator=(const HistoryFailureQueue &) = delete;

  bool enqueue(const ChangeRecord &active, const ChangeRecord &incoming, std::string active_payload);
  void cancel(const std::string &stream) { pending_.erase(stream); }
  std::size_t pending() const { return pending_.size(); }
  bool answer(const BackupResult &prompt, BackupChoice choice);

  // One attempt per tick. Only Ready and Overwrite allow a native update.
  std::vector<BackupResult> tick(const project_settings::Store &settings, LinkHistory &history);
  std::vector<BackupResult> tick(const project_settings::Store &settings, const Writer &write);

 private:
  struct Pending {
    BackupResult result;
    std::string payload;
    std::optional<BackupChoice> choice;
  };
  static void attempt(Pending &item, bool ask, const Writer &write);
  std::map<std::string, Pending> pending_;
};

}  // namespace bl
