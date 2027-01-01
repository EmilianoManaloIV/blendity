// SPDX-License-Identifier: GPL-2.0-or-later
#include "history_session.h"

#include "../core/core.h"
#include "../core/link_history_path.h"
#include "../core/net.h"
#include "../scene/link_update.h"

#include <filesystem>
#include <fstream>

namespace bl::history_session {
namespace disk = std::filesystem;

std::string cache(const std::string &prefs, const std::string &project) {
  const auto base = disk::u8path(prefs);
  const auto root = disk::u8path(project);
  if (!base.is_absolute() || !root.is_absolute()) return {};
  return (base / "mesh-history" / net::sha256(root.lexically_normal().generic_u8string())).u8string();
}

std::string stream(const Scope &scope, uint64_t owner) {
  if (!owner) return {};
  const auto keys = link_identity::keys(scope, {scope, std::to_string(owner), "mesh", link_update::source(owner)});
  return keys ? keys->level_mesh : std::string{};
}

bool recover(const LinkHistoryEntry &entry, const Scope &scope, uint64_t owner, HistoryRestore &restore,
             uint64_t revision, uint64_t generation, const HistoryRestore::Prepare &prepare,
             const Visitor &visitor) {
  return prepare && visitor && revision > entry.change.revision && !entry.change.stream.empty() &&
         entry.change.stream == stream(scope, owner) && visitor(restore, revision, generation, prepare);
}

void bind(hub::RecoveryAccess access, const Scope &scope, Transaction transaction) {
  if (transaction && artist126::identity::valid_scope(scope) && !access.cache.empty() &&
      !access.destination.empty()) {
    access.mesh = [scope, transaction = std::move(transaction)](const LinkHistoryEntry &entry,
                                                               const Visitor &visit) {
      return transaction(entry, [&](uint64_t owner, HistoryRestore &restore, uint64_t revision,
                                   uint64_t generation, const HistoryRestore::Prepare &prepare) {
        return recover(entry, scope, owner, restore, revision, generation, prepare, visit);
      });
    };
  } else access.mesh = {};
  hub::bind_recovery(std::move(access));
}

Session::Session(const std::string &prefs, const std::string &project, const std::string &engine)
    : project_(project), local_(cache(prefs, project)),
      portable_(fs::join(project, ".blendity/mesh-history")), engine_(engine), requested_engine_(engine) {}

bool Session::write(const ChangeRecord &change, const std::string &data,
                    const project_settings::Store &settings, const HistoryLimits &limits) {
  std::lock_guard<std::mutex> cache_lock(cache_mutex);
  LinkHistory local(local_), portable(portable_), engine(engine_);
  if (distribute_history(settings, change, data, local, &portable, engine_.empty() ? nullptr : &engine)
      != HistoryWrite::Stored) return false;

  auto trim = [&](LinkHistory &history, const std::string &path) {
    std::error_code ec;
    const auto space = disk::space(disk::u8path(path), ec);
    return !ec && trim_history(history, settings, limits, space.available) == HistoryTrim::WithinBudget;
  };
  if (!trim(local, local_)) return false;
  const auto destination = settings.get("history_storage");
  if (destination == "project") return trim(portable, portable_);
  if (destination == "engine") return trim(engine, engine_);
  return true;
}

std::optional<BackupResult> Session::prompt() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (prompts_.empty()) return {};
  return prompts_.begin()->second;
}

void Session::forget(const std::string &key) {
  if (key.empty()) return;
  std::lock_guard<std::mutex> lock(mutex_);
  forgotten_.insert(key);
  prompts_.erase(key);
  answers_.erase(key);
}

void Session::answer(const BackupResult &shown, BackupChoice choice) {
  std::lock_guard<std::mutex> lock(mutex_);
  answers_[shown.active.stream] = {shown, choice};
}

void Session::engine_cache(const std::string &directory) {
  std::lock_guard<std::mutex> lock(mutex_);
  requested_engine_ = directory;
}

Pending stage(const std::string &key, uint64_t revision, std::shared_ptr<const std::string> bytes) {
  auto ticket = std::make_shared<Ticket>();
  ticket->bytes = std::move(bytes);
  ticket->change = {key, revision, ticket->bytes ? net::sha256(*ticket->bytes) : std::string{}};
  return ticket;
}

// A frozen placement keeps the revision it saw at freeze time, even if its
// original owner subsequently changes or another scene opens in this project.
bool Session::pins(const Placements &placements, HistoryLimits &limits) try {
  if (local_.empty()) return true;
  const auto root = history_cache_path(local_);
  if (root.empty()) return false;
  const auto dir = root / "frozen";
  std::set<std::string> thawed;
  for (const auto &[placement, source] : placements) {
    const auto name = net::sha256(placement) + ".pin";
    if (source.empty()) {
      thawed.insert(name);
      continue;
    }
    auto state = states_.find(source);
    if (state == states_.end()) continue;
    auto current = state->second.staged;
    if (!current || !current->accepted) current = state->second.active;
    if (!current || disk::exists(dir / name)) continue;
    disk::create_directories(dir);
    const auto staging = dir / (name + ".pending");
    if (disk::is_symlink(dir) || disk::is_symlink(staging)) return false;
    std::ofstream out(staging, std::ios::binary);
    out << source << '\n' << current->change.revision << '\n';
    out.close();
    if (!out) return false;
    disk::rename(staging, dir / name);
  }
  if (!disk::exists(dir)) return true;
  if (disk::is_symlink(dir)) return false;
  for (const auto &file : disk::directory_iterator(dir)) {
    const auto &path = file.path();
    if (path.extension() != ".pin") continue;
    if (file.is_symlink() || !file.is_regular_file() || file.file_size() > 4096) return false;
    if (thawed.count(path.filename().u8string())) {
      disk::remove(path);
      continue;
    }
    std::ifstream in(path, std::ios::binary);
    std::string source;
    uint64_t revision = 0;
    if (!std::getline(in, source) || source.empty() || !(in >> revision) || !revision) return false;
    limits.frozen.emplace(source, revision);
  }
  return true;
} catch (const disk::filesystem_error &) {
  return false;
}

bool Session::prepare(const std::vector<Pending> &batch, HistoryLimits limits,
                      const Placements &placements) {
  std::set<std::string> retired;
  std::map<std::string, std::pair<BackupResult, BackupChoice>> answers;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    engine_ = requested_engine_;
    retired.swap(forgotten_);
    for (const auto &ticket : batch) {
      auto answer = answers_.find(ticket->change.stream);
      if (answer != answers_.end()) answers.insert(answers_.extract(answer));
    }
  }
  if (!pins(placements, limits)) {
    Log::warn("Live Link held the update. Check frozen mesh history.");
    return false;
  }
  for (const auto &id : retired) {
    states_.erase(id);
    queue_.cancel(id);
  }
  project_settings::Store settings;
  if (!settings.read(project_)) {
    Log::warn("Live Link kept the previous meshes. Cannot read project backup settings.");
    return false;
  }
  std::map<std::string, Pending> waiting;
  for (const auto &ticket : batch) {
    const auto &next = ticket->change;
    const auto &key = next.stream;
    ticket->decision = Decision::Skip;
    if (ticket->cancelled || key.empty() || !next.revision || !ticket->bytes || ticket->bytes->empty()) continue;
    auto &state = states_[key];
    if (state.staged && state.staged->accepted) state.active = state.staged;
    if (state.active && next.revision <= state.active->change.revision) continue;
    if (state.staged && state.staged != ticket && next.revision <= state.staged->change.revision) continue;
    if (state.staged && state.staged != ticket) state.staged->cancelled = true;
    state.staged = ticket;
    if (!state.active || state.active->change.content_id == next.content_id) {
      queue_.cancel(key);
      state.incoming = {};
      ticket->decision = Decision::Send;
      std::lock_guard<std::mutex> lock(mutex_);
      prompts_.erase(key);
      continue;
    }
    // A retry may reserve a new transport revision for the exact same edit.
    if (next.content_id != state.incoming.content_id) state.incoming = next;
    if (!queue_.enqueue(state.active->change, state.incoming, *state.active->bytes)) continue;
    waiting[key] = ticket;
    limits.frozen.emplace(key, state.active->change.revision);
  }
  for (const auto &answer : answers)
    queue_.answer(answer.second.first, answer.second.second);
  const auto results = queue_.tick(settings, [&](const ChangeRecord &change, const std::string &bytes) {
    return write(change, bytes, settings, limits);
  });
  bool paused = false;
  for (const auto &result : results) {
    const auto &key = result.active.stream;
    const auto action = result.action;
    paused |= action == BackupAction::Paused;
    if (!result.warning.empty()) Log::warn("%s", result.warning.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    if (forgotten_.count(key)) continue;
    if (action == BackupAction::Prompt) prompts_[key] = result;
    else prompts_.erase(key);
    auto found = waiting.find(key);
    if (found == waiting.end()) continue;
    auto &ticket = *found->second;
    if (action == BackupAction::Ready || action == BackupAction::Overwrite) ticket.decision = Decision::Send;
    else ticket.decision = action == BackupAction::Skipped ? Decision::Skip : Decision::Retry;
    if (ticket.decision != Decision::Retry) states_[key].incoming = {};
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    paused |= settings.get("history_storage") == "engine" && engine_ != requested_engine_;
  }
  if (paused)
    for (const auto &ticket : batch) ticket->decision = Decision::Retry;
  return !paused;
}

// Synchronous consumers commit as part of release. Live Link uses prepare and
// acknowledges the ticket separately after transport acceptance.
Decision Session::release(const std::string &key, uint64_t revision, const std::string &glb,
                          const HistoryLimits &limits) {
  const auto ticket = stage(key, revision, std::make_shared<const std::string>(glb));
  if (!prepare({ticket}, limits)) return Decision::Retry;
  ticket->accepted = ticket->decision == Decision::Send;
  return ticket->decision;
}

}  // namespace bl::history_session
