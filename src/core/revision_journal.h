// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

namespace bl {

struct ChangeRecord {
  std::string stream;  // Stable scoped target, independent of display names and paths.
  std::uint64_t revision = 0;
  std::string content_id;  // Identifies the complete result, including relevant metadata.
};

struct RecoveryRecord {
  ChangeRecord confirmed;
  std::optional<ChangeRecord> previous;
};

enum class RevisionResult { Applied, Replay, Stale, Conflict, Invalid, Failed, Busy };

// One journal per stream on the native transaction thread. The host validates payloads
// and commits the result and checkpoint together. A false return means both rolled back.
class RevisionJournal {
 public:
  using Transaction = std::function<bool(const RecoveryRecord &)>;

  explicit RevisionJournal(std::string stream) : stream_(std::move(stream)) {}

  RevisionJournal(const RevisionJournal &) = delete;
  RevisionJournal &operator=(const RevisionJournal &) = delete;

  const std::optional<RecoveryRecord> &record() const { return record_; }

  // Bootstrap from the host's trusted checkpoint. Never rewind a live stream.
  bool load(const RecoveryRecord &checkpoint) {
    if (busy_ || record_ || !valid(checkpoint.confirmed)) return false;
    const auto &previous = checkpoint.previous;
    if (previous && (!valid(*previous) || previous->revision >= checkpoint.confirmed.revision))
      return false;
    record_ = checkpoint;
    return true;
  }

  RevisionResult apply(const ChangeRecord &change, const Transaction &commit) {
    if (busy_) return RevisionResult::Busy;
    if (!valid(change)) return RevisionResult::Invalid;
    if (record_) {
      const auto &current = record_->confirmed;
      if (change.revision < current.revision) return RevisionResult::Stale;
      if (change.revision == current.revision)
        return change.content_id == current.content_id ? RevisionResult::Replay : RevisionResult::Conflict;
    }
    if (!commit) return RevisionResult::Invalid;

    // Stage all copies before native work, including when the input aliases our record.
    RecoveryRecord next{change, std::nullopt};
    if (record_) next.previous = record_->confirmed;
    struct Guard {
      bool &busy;
      ~Guard() { busy = false; }
    } guard{busy_};
    busy_ = true;
    if (!commit(next)) return RevisionResult::Failed;
    record_ = std::move(next);
    return RevisionResult::Applied;
  }

 private:
  bool valid(const ChangeRecord &change) const {
    return change.revision != 0 && !change.stream.empty() && change.stream == stream_ &&
           !change.content_id.empty();
  }

  const std::string stream_;
  std::optional<RecoveryRecord> record_;
  bool busy_ = false;
};

}  // namespace bl
