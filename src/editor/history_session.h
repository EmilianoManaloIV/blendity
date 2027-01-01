// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "hub_recovery.h"
#include "../core/history_budget.h"
#include "../core/history_failure.h"
#include "../core/history_restore.h"
#include "../scene/link_identity.h"

#include <atomic>
#include <mutex>

namespace bl::history_session {

using Scope = artist126::identity::Scope;
// A verified read updates LRU metadata. Serialize it with writer/retention work.
inline std::mutex cache_mutex;
std::string cache(const std::string &preferences_directory, const std::string &project_root);
std::string stream(const Scope &scope, uint64_t owner);
using Visitor = std::function<bool(HistoryRestore &, uint64_t, uint64_t, const HistoryRestore::Prepare &)>;
bool recover(const LinkHistoryEntry &entry, const Scope &scope, uint64_t owner, HistoryRestore &restore,
             uint64_t revision, uint64_t generation, const HistoryRestore::Prepare &prepare,
             const Visitor &visitor);

// The host owns the native lock and resolves the selected stream to a trusted owner.
// Invoke the supplied callback synchronously before releasing that lock.
using LockedMesh = std::function<bool(uint64_t, HistoryRestore &, uint64_t, uint64_t,
                                     const HistoryRestore::Prepare &)>;
using Transaction = std::function<bool(const LinkHistoryEntry &, const LockedMesh &)>;
void bind(hub::RecoveryAccess access, const Scope &scope, Transaction transaction);

enum class Decision { Send, Retry, Skip };

// A ticket belongs to one exact encoded source. The sender marks acceptance
// after its final current check. A displaced ticket cannot change the baseline.
struct Ticket {
  ChangeRecord change;
  std::shared_ptr<const std::string> bytes;
  std::atomic<bool> accepted{false}, cancelled{false};
  Decision decision = Decision::Retry;
};
using Pending = std::shared_ptr<Ticket>;
// Placement -> source. Empty source explicitly releases this placement's pin.
using Placements = std::map<std::string, std::string>;
Pending stage(const std::string &key, uint64_t revision, std::shared_ptr<const std::string> bytes);

// One worker owns each project queue. Only prompt/answer and retirement cross to the UI.
class Session {
 public:
  Session(const std::string &prefs, const std::string &project, const std::string &engine = {});
  bool prepare(const std::vector<Pending> &batch, HistoryLimits limits = {},
               const Placements &placements = {});
  Decision release(const std::string &key, uint64_t revision, const std::string &glb,
                   const HistoryLimits &limits = {});
  std::optional<BackupResult> prompt() const;
  void engine_cache(const std::string &directory);
  void forget(const std::string &key);
  void answer(const BackupResult &shown, BackupChoice choice);

 private:
  struct State {
    Pending active, staged;
    ChangeRecord incoming;
  };
  bool pins(const Placements &placements, HistoryLimits &limits);
  bool write(const ChangeRecord &change, const std::string &data, const project_settings::Store &settings,
             const HistoryLimits &limits);
  std::string project_, local_, portable_, engine_, requested_engine_;
  HistoryFailureQueue queue_;
  std::map<std::string, State> states_;
  mutable std::mutex mutex_;
  std::set<std::string> forgotten_;
  std::map<std::string, BackupResult> prompts_;
  std::map<std::string, std::pair<BackupResult, BackupChoice>> answers_;
};

}  // namespace bl::history_session
