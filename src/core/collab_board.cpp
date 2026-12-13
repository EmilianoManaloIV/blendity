// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_board.h"
#include <algorithm>
#include <iterator>

namespace bl::collab {
namespace {
struct Field {
  const char *name;
  std::string BoardCard::*member;
};
constexpr Field fields[] = {
  {"title", &BoardCard::title}, {"description", &BoardCard::description},
  {"assignee", &BoardCard::assignee}, {"priority", &BoardCard::priority},
  {"labels", &BoardCard::labels}, {"sprint", &BoardCard::sprint},
  {"scene", &BoardCard::scene}, {"column", &BoardCard::column}
};

bool starts_with(const std::string &key, const std::string &prefix) {
  return key.compare(0, prefix.size(), prefix) == 0;
}
bool valid_title(const std::string &title) {
  return title.find_first_not_of(" \t\r\n") != std::string::npos;
}
bool fits_field(const std::string &field, const std::string &value) {
  const size_t limit = field == "description" ? 8192 : 256;
  return value.size() <= limit && value.find('\0') == std::string::npos;
}
bool valid_column(const std::string &value) {
  return std::find(std::begin(board_columns), std::end(board_columns), value) != std::end(board_columns);
}
}  // namespace

BoardCards read_board(const RecordMap &records) {
  BoardCards cards;
  for (auto it = records.lower_bound("board/"); it != records.end() && starts_with(it->first, "board/"); ++it) {
    const std::string &key = it->first;
    if (key.size() != 44 || key.compare(38, 6, "/title") != 0 ||
        !fits_field("title", it->second) || !valid_title(it->second)) continue;
    BoardCard card;
    card.id = key.substr(6, 32);
    if (!collaboration_id(card.id)) continue;
    const std::string prefix = key.substr(0, 39);
    for (const auto &field : fields) {
      const auto value = records.find(prefix + field.name);
      if (value != records.end() && fits_field(field.name, value->second)) card.*field.member = value->second;
    }
    if (!valid_column(card.column)) card.column = board_columns[0];
    cards.push_back(std::move(card));
  }
  return cards;
}

bool board_edit(const RecordMap &base, const std::vector<std::string> &args, Edit &out, std::string &error) {
  const auto fail = [&](const char *message) { error = message; return false; };
  if (args.size() != 5 || !collaboration_id(args[1]) || args[4].empty())
    return fail("Choose a card in a shared project revision");
  const auto &op = args[0], &field = args[2], &value = args[3];
  const std::string prefix = "board/" + args[1] + "/";
  const auto first = base.lower_bound(prefix);
  const bool has_records = first != base.end() && starts_with(first->first, prefix);
  if (op == "create") {
    if (has_records || field != "title") return fail("A new card needs an unused ID and a title");
  }
  else if (op != "set" && op != "delete") return fail("Unknown board action");
  else if (!base.count(prefix + "title")) return fail("Card no longer exists in this revision");

  Edit edit;
  if (op == "delete") {
    if (!field.empty() || !value.empty()) return fail("Delete takes only a card ID");
    for (auto it = first; it != base.end() && starts_with(it->first, prefix); ++it)
      edit.changes.push_back({it->first, it->second, {}});
  }
  else {
    if (std::none_of(std::begin(fields), std::end(fields), [&](const Field &f) { return field == f.name; }))
      return fail("Unknown card field");
    if (!fits_field(field, value)) return fail("Card field contains a NUL or exceeds its text limit");
    if (field == "title" && !valid_title(value)) return fail("Enter a card title");
    if (field == "column" && !value.empty() && !valid_column(value)) return fail("Choose a workflow column");
    if (field == "scene" && !value.empty() &&
        (!collaboration_id(value) || !base.count("scenes/" + value + "/name")))
      return fail("Choose an existing shared scene");
    const std::string key = prefix + field;
    const Value before = record_value(base, key);
    const Value after = value.empty() ? Value{} : Value{value};
    if (before == after) return fail("Card field already has that value");
    edit.changes.push_back({key, before, after});
  }
  out = std::move(edit);
  error.clear();
  return true;
}

}  // namespace bl::collab
