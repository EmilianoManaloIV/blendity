// SPDX-License-Identifier: GPL-2.0-or-later
#include "collaboration_board.h"
#include "ui.h"
#include <algorithm>
#include <array>

namespace bl::collab {
namespace {
constexpr const char *column_labels[] = {"Backlog", "To Do", "In Progress", "Done"};
struct CardField {
  const char *key, *label;
  std::string BoardCard::*member;
};
constexpr CardField card_fields[] = {
  {"title", "Title", &BoardCard::title}, {"description", "Description", &BoardCard::description},
  {"assignee", "Assignee", &BoardCard::assignee}, {"priority", "Priority", &BoardCard::priority},
  {"labels", "Labels", &BoardCard::labels}, {"sprint", "Sprint", &BoardCard::sprint},
  {"column", "Column", &BoardCard::column}, {"scene", "Scene", &BoardCard::scene}
};

Recti cell(Recti row, int i, int count) {
  const int x = row.w * i / count, end = row.w * (i + 1) / count;
  return {row.x + x + 1, row.y + 1, std::max(1, end - x - 2), std::max(1, row.h - 2)};
}

const BoardCard *find_card(const BoardCards &cards, const std::string &id) {
  auto it = std::lower_bound(cards.begin(), cards.end(), id,
                             [](const BoardCard &c, const std::string &key) { return c.id < key; });
  return it != cards.end() && it->id == id ? &*it : nullptr;
}

void columns(ui::Context &u, BoardDraft &draft, const BoardCards &cards) {
  std::array<std::vector<const BoardCard *>, 4> groups;
  size_t rows = 0;
  for (const auto &card : cards) {
    if ((!draft.assignee_filter.empty() && card.assignee != draft.assignee_filter) ||
        (!draft.sprint_filter.empty() && card.sprint != draft.sprint_filter)) continue;
    auto col = std::find(std::begin(board_columns), std::end(board_columns), card.column);
    if (col == std::end(board_columns)) continue;
    auto &group = groups[col - std::begin(board_columns)];
    group.push_back(&card);
    rows = std::max(rows, group.size());
  }
  Recti header = u.popup_row();
  for (int c = 0; c < 4; ++c) u.label(cell(header, c, 4), column_labels[c]);
  for (size_t i = 0; i < rows; ++i) {
    const Recti row = u.popup_row();
    for (int c = 0; c < 4; ++c) {
      if (groups[c].size() <= i) continue;
      const auto &card = *groups[c][i];
      u.push_id(card.id.c_str());
      if (u.button(cell(row, c, 4), card.title, draft.selected == card.id)) {
        draft.selected = card.id;
        draft.field_index = 0;
      }
      u.pop_id();
    }
  }
}

void new_card(ui::Context &u, BoardDraft &draft, const BoardCards &cards, const std::string &head,
              const std::function<void(std::vector<std::string>)> &submit) {
  const BoardCard *created = draft.new_id.empty() ? nullptr : find_card(cards, draft.new_id);
  if (created && created->title == draft.submitted_title) {
    if (draft.new_title == draft.submitted_title) draft.new_title.clear();
    draft.new_id.clear();
    draft.new_head.clear();
    draft.submitted_title.clear();
  }
  const Recti row = u.popup_row();
  u.text_field(u.id("board_new_title"), cell(row, 0, 2), draft.new_title, nullptr, "New card title");
  if (draft.new_title.empty()) draft.new_head.clear();
  else if (draft.new_head.empty()) draft.new_head = head;
  if (u.button_enabled(cell(row, 1, 2), "Add Card", !draft.new_title.empty(), "Enter a title")) {
    if (draft.new_id.empty() || draft.submitted_title != draft.new_title)
      draft.new_id = new_collaboration_id();
    draft.submitted_title = draft.new_title;
    submit({"create", draft.new_id, "title", draft.new_title, draft.new_head});
  }
}

void removed_drafts(ui::Context &u, BoardDraft &draft, const BoardCards &cards,
                    const std::map<std::string, std::string> &scenes) {
  for (auto it = draft.edits.begin(); it != draft.edits.end();) {
    auto current = it++;
    const auto &key = current->first;
    if (find_card(cards, key.first)) continue;
    const auto &field = card_fields[key.second];
    u.push_id(key.first.c_str());
    u.push_id(field.key);
    u.label(u.popup_row(), "Removed card: " + current->second.card_title);
    const std::string name = field.label;
    std::string shown = current->second.value;
    if (field.member == &BoardCard::scene && !shown.empty()) {
      const auto scene = scenes.find(shown);
      shown = scene == scenes.end() ? "Unavailable scene" : scene->second;
    }
    const Recti row = u.popup_row();
    const std::string recovered = "Recovered " + name;
    u.text_field(u.id("recovered_value"), cell(row, 0, 2), shown, nullptr, recovered.c_str());
    if (u.button(cell(row, 1, 2), "Discard " + name + " Draft")) draft.edits.erase(current);
    u.pop_id();
    u.pop_id();
  }
}

void edit_value(ui::Context &u, const CardField &field, std::string &value, const std::map<std::string, std::string> &scenes) {
  if (field.member == &BoardCard::column) {
    const Recti row = u.popup_row();
    for (int c = 0; c < 4; ++c)
      if (u.button(cell(row, c, 4), column_labels[c], value == board_columns[c])) value = board_columns[c];
  }
  else if (field.member == &BoardCard::scene) {
    if (u.button(u.popup_row(), "No Linked Scene", value.empty())) value.clear();
    for (const auto &scene : scenes) {
      u.push_id(scene.first.c_str());
      if (u.button(u.popup_row(), scene.second, value == scene.first)) value = scene.first;
      u.pop_id();
    }
  }
  else {
    u.push_id(field.key);
    u.text_field(u.id("board_value"), u.popup_row().shrink(1), value, nullptr, "Field value");
    u.pop_id();
  }
}
}  // namespace

void draw_board(ui::Context &u, BoardDraft &draft, const BoardCards &cards,
                const std::map<std::string, std::string> &scenes, const std::string &head,
                bool can_edit, const std::function<void(std::vector<std::string>)> &submit,
                const std::function<void(const std::string &)> &open_scene) {
  const Recti filters = u.popup_row();
  u.text_field(u.id("board_assignee_filter"), cell(filters, 0, 2), draft.assignee_filter, nullptr, "Filter by assignee");
  u.text_field(u.id("board_sprint_filter"), cell(filters, 1, 2), draft.sprint_filter, nullptr, "Filter by sprint");
  if (can_edit) new_card(u, draft, cards, head, submit);
  columns(u, draft, cards);
  removed_drafts(u, draft, cards, scenes);

  const BoardCard *card = find_card(cards, draft.selected);
  if (!card) {
    if (!draft.selected.empty()) u.label(u.popup_row(), "Selected card was removed");
    return;
  }
  u.menu_separator();
  const auto scene = scenes.find(card->scene);
  for (const auto &field : card_fields) {
    std::string value = card->*field.member;
    if (field.member == &BoardCard::scene && !value.empty())
      value = scene == scenes.end() ? "Unavailable scene" : scene->second;
    const Recti row = u.popup_row();
    u.label(cell(row, 0, 2), field.label);
    const auto lines = u.wrap_lines(value, std::max(1, cell(row, 1, 2).w - u.px(4)));
    for (size_t i = 0; i < lines.size(); ++i) {
      const auto &line = lines[i];
      u.label(cell(i ? u.popup_row() : row, 1, 2), value.substr(line.first, line.second - line.first));
    }
  }
  if (scene != scenes.end() && u.button(u.popup_row(), "Open Linked Scene")) open_scene(scene->first);
  if (!can_edit) return;
  u.push_id(card->id.c_str());
  for (int group = 0; group < 2; ++group) {
    const Recti row = u.popup_row();
    for (int c = 0; c < 4; ++c) {
      const size_t index = group * 4 + c;
      if (u.button(cell(row, c, 4), card_fields[index].label, draft.field_index == index)) draft.field_index = index;
    }
  }
  const auto &field = card_fields[draft.field_index];
  const auto &live = card->*field.member;
  const auto key = std::make_pair(card->id, draft.field_index);
  auto saved = draft.edits.find(key);
  BoardDraft::FieldEdit clean{live, live, head, card->title, {}};
  auto &edit = saved == draft.edits.end() ? clean : saved->second;
  if (edit.submitted && *edit.submitted == live && head != edit.base_head) {
    edit.base_value = live;
    edit.base_head = head;
    edit.submitted.reset();
  }
  // A focused text widget also caches its buffer. Refresh it when its source changes.
  u.push_id(edit.base_value.c_str());
  edit_value(u, field, edit.value, scenes);
  u.pop_id();
  const Recti actions = u.popup_row();
  const bool changed = edit.value != edit.base_value;
  if (u.button_enabled(cell(actions, 0, 3), "Save Field", changed, "Change the field before saving")) {
    submit({"set", card->id, field.key, edit.value, edit.base_head});
    edit.submitted = edit.value;
  }
  const bool reload = u.button(cell(actions, 1, 3), "Reload Field");
  if (u.button(cell(actions, 2, 3), "Delete Card")) submit({"delete", card->id, "", "", head});
  if (reload || (!edit.submitted && edit.value == edit.base_value)) {
    if (saved != draft.edits.end()) draft.edits.erase(saved);
  }
  else if (saved == draft.edits.end()) draft.edits.emplace(key, std::move(clean));
  u.pop_id();
}

}  // namespace bl::collab
