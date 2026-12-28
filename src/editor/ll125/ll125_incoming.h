// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_edits.h"

#include "../../scene/ll125/ll125_identity.h"

#include <functional>
#include <optional>

namespace bl {
class Editor;
struct Transform;
}

namespace bl::ll125 {

bool incoming_transform(const std::string &value, Transform &out);

struct IncomingAdapter {
  bool can_edit = false;
  // Resolve a live managed binding, check owner, schema and current topology. Never mutate here.
  std::function<bool(const EditChange &)> validate;
  // Commit all writes and receipt together, or leave both untouched. Sequence zero is local
  // Undo/Redo, never a peer ack. Route remote writes away from ack.origin. No reentry.
  std::function<bool(const EditAck &, const std::vector<EditWrite> &)> commit;
};

struct IncomingTarget {
  const IdentityRecord *record = nullptr;
  std::uint64_t object = 0;
};

// Resolve from the current editor session only. Journal must durably accept the
// receipt and writes before scene mutation, without changing the editor or context.
IncomingAdapter incoming_transforms(Editor &, const EditContext &, bool can_edit,
                                    const std::string &owner,
                                    std::function<IncomingTarget(const std::string &)> resolve,
                                    decltype(IncomingAdapter::commit) journal);

// One per negotiated project/peer. Refresh context from local state before each operation.
// Only the last applied batch is retained here. Drop pending state on session replacement.
class IncomingChanges {
 public:
  const EditProposal *pending() const { return pending_ ? &*pending_ : nullptr; }
  EditResult stage(EditContext &, const EditProposal &, const IncomingAdapter &);
  EditResult approve(EditContext &, const IncomingAdapter &);
  EditResult approve(EditContext &, const IncomingAdapter &, const std::vector<std::size_t> &rows);
  EditResult reject(EditContext &, const IncomingAdapter &);
  EditResult undo(EditContext &, const IncomingAdapter &);
  EditResult redo(EditContext &, const IncomingAdapter &);

 private:
  std::optional<EditProposal> pending_, inverse_;
  bool undone_ = false;
  EditResult apply(EditContext &, const EditProposal &, const IncomingAdapter &, EditDecision,
                   bool local = false);
};

} // namespace bl::ll125
