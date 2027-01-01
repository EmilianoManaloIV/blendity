// SPDX-License-Identifier: GPL-2.0-or-later
#include "repository_state.h"

#include <utility>

namespace bl::project_git {

Request RepositoryState::Ticket::request() const {
  Request status;
  if (selection_) status.root = std::filesystem::u8path(*selection_);
  return status;
}

RepositoryState::Ticket RepositoryState::begin_status(std::string canonical_root) {
  if (canonical_root.empty() || canonical_root.find('\0') != std::string::npos ||
      !std::filesystem::u8path(canonical_root).is_absolute()) {
    clear_status();
    root.clear();
    status_error = "The project directory is unavailable.";
    return {};
  }
  if (canonical_root != root) {
    clear_status();
    root = std::move(canonical_root);
  }
  // Identity, not path equality, distinguishes a late A reply after A -> B -> A.
  pending_status_.selection_ = std::make_shared<const std::string>(root);
  return pending_status_;
}

bool RepositoryState::current(const Ticket &ticket) const {
  return ticket.selection_ && ticket.selection_ == pending_status_.selection_ &&
         root == *ticket.selection_;
}

void RepositoryState::clear_status() {
  pending_status_ = {};
  inspected = repository = merge_pending = has_origin = false;
  branch.clear();
  snapshot.clear();
  checkout_snapshot.clear();
  head_oid.clear();
  origin_url.clear();
  status_error.clear();
  entries.clear();
  ignored_paths.clear();
  branches.clear();
  staged.clear();
  unstaged.clear();
  conflicts.clear();
}

bool RepositoryState::accept_status(const Ticket &ticket, Result result) {
  if (!current(ticket)) return false;
  clear_status();
  inspected = true;
  if (!result.ok || result.stale) {
    status_error = result.error.empty() ? "Refresh repository status." : std::move(result.error);
    return true;
  }
  if (!result.has_repository) return true;

  repository = true;
  merge_pending = result.merge_pending;
  has_origin = result.has_origin || !result.origin_url.empty();
  branch = std::move(result.branch);
  snapshot = std::move(result.snapshot);
  checkout_snapshot = std::move(result.checkout_snapshot);
  head_oid = std::move(result.head_oid);
  origin_url = std::move(result.origin_url);
  entries = std::move(result.entries);
  ignored_paths.insert(result.ignored_paths.begin(), result.ignored_paths.end());
  branches = std::move(result.branches);
  group_status(entries, staged, unstaged, conflicts);
  return true;
}

}  // namespace bl::project_git
