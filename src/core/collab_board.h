// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "collab_project.h"

namespace bl::collab {

struct BoardCard {
  std::string id, title, description, assignee, priority, labels, sprint, scene;
  std::string column = "backlog";
};
using BoardCards = std::vector<BoardCard>; // Stable card ID order.
inline constexpr const char *board_columns[] = {"backlog", "todo", "in-progress", "done"};

BoardCards read_board(const RecordMap &records);
// The worker loads the revision named by args[4] and submits the resulting before/after edit.
bool board_edit(const RecordMap &base, const std::vector<std::string> &args, Edit &out, std::string &error);

}  // namespace bl::collab
