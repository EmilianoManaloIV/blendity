// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../core/project_git.h"

namespace bl { struct Recti; }
namespace bl::ui { class Context; }

namespace bl::artist126::branch {

using Commit = project_git::HistoryCommit;

struct HistoryRow {
  size_t lane = 0;
  std::vector<size_t> incoming, parents;
  bool additional_lanes = false;
};

// Append pages in Git's --topo-order. Open parent lanes continue into later pages.
class HistoryGraph {
 public:
  void append(const std::vector<Commit> &commits);
  const std::vector<HistoryRow> &rows() const { return rows_; }

 private:
  size_t lane_for(const std::string &oid);
  std::vector<std::string> lanes_;
  std::vector<HistoryRow> rows_;
};

std::string history_display(std::string_view value);
std::string history_refs(const Commit &commit);
void draw_history(ui::Context &u, const HistoryGraph &graph, const std::vector<Commit> &commits,
                  size_t first, size_t count, Recti first_row, int row_step, std::string &selection);

}  // namespace bl::artist126::branch
