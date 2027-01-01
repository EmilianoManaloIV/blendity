// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "project_git.h"

#include <memory>
#include <set>

namespace bl::project_git {

// Shared by Setup, Project Git and GitHub on the UI thread. Only the ticket
// travels to the worker. The caller still checks the open project at delivery.
class RepositoryState {
 public:
  class Ticket {
   public:
    Request request() const;

   private:
    friend class RepositoryState;
    std::shared_ptr<const std::string> selection_;
  };

  RepositoryState() = default;
  RepositoryState(const RepositoryState &) = delete;
  RepositoryState &operator=(const RepositoryState &) = delete;

  // Use the canonical UTF-8 directory selected by the editor. A switch
  // immediately hides the old checkout, even before the new worker starts.
  Ticket begin_status(std::string canonical_root);
  bool current(const Ticket &ticket) const;
  // False means ignore this completion entirely. A current failure is
  // consumed and clears all partial Git output, retaining the diagnostic.
  bool accept_status(const Ticket &ticket, Result result);
  void clear_status();

  std::string root, branch, snapshot, checkout_snapshot, head_oid, origin_url, status_error;
  bool repository = false, inspected = false, merge_pending = false, has_origin = false;
  std::vector<StatusEntry> entries;
  std::set<std::string> ignored_paths;
  std::vector<BranchInfo> branches;
  std::vector<size_t> staged, unstaged, conflicts;

 private:
  Ticket pending_status_;
};

}  // namespace bl::project_git
