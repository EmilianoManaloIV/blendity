// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../scene/ac123/api.h"

#include <functional>
#include <map>

namespace bl::ac123 {

struct BatchRow {
  Snapshot input;
  FitResult result;
  Status status;
  bool chosen = false;
};

// One detached preview per scene request. Row pointers live until the preview is destroyed.
class BatchPreview {
 public:
  using Rows = std::vector<const BatchRow *>;
  using Current = std::function<RequestToken(uint64_t)>;
  using Commit = std::function<bool(const Rows &)>;

  bool auto_refit = false;
  Cancellation cancellation() const { return cancel_; }
  void cancel() { cancel_.cancel(); }
  bool add(Snapshot input, FitResult result);
  bool choose(uint64_t owner, bool selected);
  Rows rows(bool failed_only = false) const;
  std::string summary() const;

  // Main thread, non-reentrant. Commit stages all replacements before one editor Undo
  // checkpoint and must leave the scene untouched on refusal.
  Status apply(const Current &current, const Commit &commit);

 private:
  std::map<uint64_t, BatchRow> entries_;
  Cancellation cancel_;
  bool applied_ = false;
};
}  // namespace bl::ac123
