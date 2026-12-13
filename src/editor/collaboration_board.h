// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../core/collab_board.h"
#include <functional>

namespace bl::ui { class Context; }

namespace bl::collab {

struct BoardDraft {
  struct FieldEdit {
    std::string value, base_value, base_head, card_title;
    std::optional<std::string> submitted;
  };
  std::string assignee_filter, sprint_filter;
  std::string new_title, new_id, new_head, submitted_title;
  std::string selected;
  size_t field_index = 0;
  std::map<std::pair<std::string, size_t>, FieldEdit> edits;
};

void draw_board(ui::Context &ui, BoardDraft &draft, const BoardCards &cards,
                const std::map<std::string, std::string> &scenes, const std::string &head,
                bool can_edit, const std::function<void(std::vector<std::string>)> &submit,
                const std::function<void(const std::string &)> &open_scene);

}  // namespace bl::collab
