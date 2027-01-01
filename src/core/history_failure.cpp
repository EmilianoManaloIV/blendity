// SPDX-License-Identifier: GPL-2.0-or-later
#include "history_failure.h"

#include <utility>

namespace bl {
namespace {

bool same_record(const ChangeRecord &a, const ChangeRecord &b) {
  return a.stream == b.stream && a.revision == b.revision && a.content_id == b.content_id;
}

}  // namespace

bool HistoryFailureQueue::enqueue(const ChangeRecord &active, const ChangeRecord &incoming,
                                  std::string active_payload) {
  if (active.stream.empty() || active.stream != incoming.stream || !active.revision ||
      incoming.revision <= active.revision || active.content_id.empty() ||
      incoming.content_id.empty() || active_payload.empty())
    return false;

  auto &item = pending_[active.stream];
  if (item.result.incoming.revision) {
    // A new native baseline requires cancellation. A duplicate must not dismiss
    // a prompt or change the bytes the artist authorized us to replace.
    if (!same_record(active, item.result.active) || active_payload != item.payload) return false;
    if (incoming.revision <= item.result.incoming.revision)
      return same_record(incoming, item.result.incoming);
  }
  item = Pending{};
  item.result.active = active;
  item.result.incoming = incoming;
  item.payload = std::move(active_payload);
  return true;
}

bool HistoryFailureQueue::answer(const BackupResult &prompt, BackupChoice choice) {
  auto it = pending_.find(prompt.active.stream);
  if (it == pending_.end() || !prompt.ticket || prompt.action != BackupAction::Prompt) return false;
  auto &item = it->second;
  if (item.choice || item.result.ticket != prompt.ticket ||
      !same_record(item.result.active, prompt.active) || !same_record(item.result.incoming, prompt.incoming))
    return false;
  item.choice = choice;
  return true;
}

void HistoryFailureQueue::attempt(Pending &item, bool ask, const Writer &write) {
  auto &result = item.result;
  if (ask && result.ticket && !item.choice) return;

  const auto choice = std::exchange(item.choice, std::nullopt);
  result.ticket.reset();
  result.warning.clear();
  if (ask && choice == BackupChoice::Skip) {
    result.action = BackupAction::Skipped;
    return;
  }
  if (ask && choice == BackupChoice::Overwrite) {
    result.action = BackupAction::Overwrite;
    return;
  }
  if (write && write(result.active, item.payload)) {
    result.action = BackupAction::Ready;
    return;
  }

  result.action = ask ? BackupAction::Prompt : BackupAction::Retry;
  result.warning = "Could not back up " + result.active.stream + ". Its mesh is unchanged. ";
  if (ask) {
    result.ticket = std::make_shared<BackupResult::Ticket>();
    result.warning += "Retry, skip this update or replace without a backup?";
  } else {
    result.warning += "Live Link will retry automatically.";
  }
}

std::vector<BackupResult> HistoryFailureQueue::tick(const project_settings::Store &settings,
                                                    LinkHistory &history) {
  return tick(settings, [&history](const ChangeRecord &active, const std::string &payload) {
    return history.store(active, payload);
  });
}

std::vector<BackupResult> HistoryFailureQueue::tick(const project_settings::Store &settings,
                                                    const Writer &write) {
  const auto policy = settings.get("backup_failure");
  bool paused = false;
  // Preflight the whole batch before granting any releases. Recheck even earlier
  // successes on a paused tick in case retention removed a backup meanwhile.
  for (auto &pair : pending_) {
    attempt(pair.second, policy == "ask", write);
    if (policy == "pause" && pair.second.result.action != BackupAction::Ready) paused = true;
  }

  std::vector<BackupResult> results;
  results.reserve(pending_.size());
  for (auto it = pending_.begin(); it != pending_.end();) {
    auto &result = it->second.result;
    if (paused) {
      result.action = BackupAction::Paused;
      if (!result.warning.empty()) result.warning += " All sync is paused.";
    }
    results.push_back(result);
    if (result.action == BackupAction::Ready || result.action == BackupAction::Skipped ||
        result.action == BackupAction::Overwrite)
      it = pending_.erase(it);
    else
      ++it;
  }
  return results;
}

}  // namespace bl
