// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "history_session.h"
#include "../core/core.h"
#include "../scene/import.h"
#include "../scene/link_update.h"
#include "../core/net.h"
#include "../core/json.h"
#include "../scene/ll125/ll125_protocol.h"

namespace bl::history_session {

inline bool matches_saved_scene(const std::string &file, const std::string &digest) {
  return digest.size() == 64 && net::sha256_file(file) == digest;
}

// Keep one recoverable selection per saved scene, separate from LRU eviction.
// On restart offer it for review, never silently replace a reopened artist scene.
inline std::string recovery_cache(const std::string &cache, const std::string &file) {
  // A nested project/scene/blob layout exceeds MAX_PATH on normal Windows profiles.
  // Keep the full project and scene identity in one directory key instead.
  const auto parent = fs::parent(cache);
  if (parent.empty() || file.empty()) return {};
  return fs::join(parent, "paired-" + net::sha256(cache + '\0' + file));
}

inline bool same_selection(const LinkHistoryEntry &a, const LinkHistoryEntry &b) {
  return a.change.stream == b.change.stream && a.change.revision == b.change.revision &&
         a.change.content_id == b.change.content_id && a.sha256 == b.sha256 && a.bytes == b.bytes;
}

// Persist the send decision separately from the selected bytes. A process exit
// after intent but before admission is ambiguous and must never imply success.
inline bool decision(const std::string &recovery, const LinkHistoryEntry &entry, bool write) {
  if (recovery.empty()) return false;
  LinkHistory log(fs::join(recovery, "decision"));
  std::string digest;
  return write ? log.store(entry.change, entry.sha256) :
                 log.read(entry.change, digest) && digest == entry.sha256;
}

inline void retire(const std::string &recovery, const ChangeRecord &change) {
  if (recovery.empty()) return;
  LinkHistory(fs::join(recovery, "decision")).erase(change);
  LinkHistory(recovery).erase(change);
}

// Both L7 swaps land in private storage. Native preparation is read-only.
struct Delivery {
  RevisionJournal journal;
  HistoryRestore policy;
  std::string frame;
  MeshPtr decoded, source;
  size_t vertices = 0;
  explicit Delivery(const std::string &stream) : journal(stream), policy(journal) {}

  struct Engine final : PreparedRestore {
    Delivery &to;
    std::string bytes;
    Engine(Delivery &d, const std::string &data) : to(d), bytes(data) {}
    void commit() noexcept override { to.frame.swap(bytes); }
  };

  struct Source final : PreparedRestore {
    Delivery &to;
    explicit Source(Delivery &d) : to(d) {}
    void commit() noexcept override { to.source.swap(to.decoded); }
  };

  bool prepare(LinkHistory &history, const LinkHistoryEntry &entry, const Scope &scope,
               uint64_t owner, uint64_t revision, uint64_t generation, RestoreChoice mode, size_t slots) {
    auto stage = [&](RestoreSide side, const std::string &data, const RecoveryRecord &)
        -> std::unique_ptr<PreparedRestore> {
      if (side == RestoreSide::Source) {
        if (!slots) return {};
        return std::make_unique<Source>(*this);
      }
      ImportResult result;
      if (net::sha256(data) != entry.change.content_id || !import_history_glb(data, result) ||
          result.nodes.size() != 1 || !result.nodes.front().mesh) return {};
      decoded = result.nodes.front().mesh;
      if (!link_update::valid_geometry(*decoded) || !decoded->shape_keys.empty()) return {};
      vertices = decoded->positions.size();
      for (auto index : decoded->face_material)
        if (size_t(index) >= slots) return {};
      return std::make_unique<Engine>(*this, data);
    };
    return recover(entry, scope, owner, policy, revision, generation, stage,
        [&](HistoryRestore &restore, uint64_t fresh, uint64_t edit, const HistoryRestore::Prepare &prepare) {
          return restore.apply(history, entry, fresh, mode, edit, prepare) == RevisionResult::Applied;
        });
  }
};

enum class Receipt { Other, Prepared, Applied, RejectedFinal };

inline Receipt receipt(const std::string &line, const ll125::Binding &binding,
                       uint64_t owner, uint64_t revision) {
  Json j;
  if (!ll125::parse_document(line, j) || j["t"].str != "ll125_ack" || j["feature"].str != "history127" ||
      j["v"].number() != 1 || j["version"].number() != 1 || j["peer"].str != binding.peer ||
      j["session"].str != binding.session || j["scene"].str != binding.scene ||
      j["owner"].str != std::to_string(owner) || j["revision"].str != std::to_string(revision))
    return Receipt::Other;
  if (j["status"].str == "prepared" && j["phase"].str == "prepare") return Receipt::Prepared;
  if (j["status"].str == "rejected" && j["phase"].str == "final") return Receipt::RejectedFinal;
  if (j["status"].str == "applied" && j["phase"].str.empty()) return Receipt::Applied;
  return Receipt::Other;
}

}  // namespace bl::history_session
