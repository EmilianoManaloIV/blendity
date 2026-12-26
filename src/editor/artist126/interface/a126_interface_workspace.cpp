// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_interface_workspace.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace bl::artist126::ui126 {
namespace {

constexpr auto kLayoutVersion = "BlendityLayout 1";

bool valid_key(const std::string &key) {
  return !key.empty() && std::none_of(key.begin(), key.end(), [](unsigned char ch) {
    return ch < 0x20 || ch == 0x7f;
  });
}

bool read_key(std::istream &row, std::string &key) {
  row >> std::ws;
  return row.peek() == '"' && (row >> std::quoted(key)) && valid_key(key);
}

}  // namespace

const WorkspaceLayout::Panel *WorkspaceLayout::find(const std::string &workspace, const std::string &panel) const {
  const auto it = panels_.find({workspace, panel});
  return it != panels_.end() ? &it->second : nullptr;
}

bool WorkspaceLayout::pinned(const std::string &workspace, const std::string &panel, const std::string &id) const {
  const Panel *layout = find(workspace, panel);
  return layout && layout->pins.count(id);
}

bool WorkspaceLayout::hidden(const std::string &workspace, const std::string &panel, const std::string &id) const {
  const Panel *layout = find(workspace, panel);
  return layout && layout->hidden.count(id);
}

bool WorkspaceLayout::set_flag(const Key &key, const std::string &id, bool value,
                               std::set<std::string> Panel::*flags) {
  if (!valid_key(key.first) || !valid_key(key.second) || !valid_key(id)) return false;
  if (value) return (panels_[key].*flags).insert(id).second;
  const auto it = panels_.find(key);
  if (it == panels_.end()) return false;
  const bool changed = (it->second.*flags).erase(id) != 0;
  if (it->second.empty()) panels_.erase(it);
  return changed;
}

bool WorkspaceLayout::set_pinned(const std::string &workspace, const std::string &panel,
                                  const std::string &id, bool pinned) {
  return set_flag({workspace, panel}, id, pinned, &Panel::pins);
}

bool WorkspaceLayout::set_hidden(const std::string &workspace, const std::string &panel,
                                  const std::string &id, bool hidden) {
  return set_flag({workspace, panel}, id, hidden, &Panel::hidden);
}

bool WorkspaceLayout::reset(const std::string &workspace, const std::string &panel) {
  return panels_.erase({workspace, panel}) != 0;
}

std::vector<const Control *> WorkspaceLayout::ordered(const std::string &workspace, const std::string &panel,
                                                       const std::vector<Control> &controls) const {
  std::vector<const Control *> result;
  result.reserve(controls.size());
  std::unordered_map<std::string_view, const Control *> remaining;
  for (const Control &control : controls) {
    if (valid_key(control.id)) remaining.emplace(control.id, &control);
  }
  if (const Panel *layout = find(workspace, panel)) {
    for (const std::string &id : layout->order) {
      const auto it = remaining.find(id);
      if (it == remaining.end()) continue;
      result.push_back(it->second);
      remaining.erase(it);
    }
  }
  for (const Control &control : controls) {
    const auto it = remaining.find(control.id);
    if (it == remaining.end()) continue;
    result.push_back(it->second);
    remaining.erase(it);
  }
  return result;
}

bool WorkspaceLayout::move(const std::string &workspace, const std::string &panel,
                           const std::vector<Control> &controls, const std::string &id, int direction) {
  if (!valid_key(workspace) || !valid_key(panel) || (direction != -1 && direction != 1)) return false;
  const auto shown = ordered(workspace, panel, controls);
  const auto at = std::find_if(shown.begin(), shown.end(), [&](const Control *control) { return control->id == id; });
  if (at == shown.end() || (direction < 0 && at == shown.begin()) || (direction > 0 && at + 1 == shown.end())) {
    return false;
  }

  auto &order = panels_[{workspace, panel}].order;
  std::set<std::string> known(order.begin(), order.end());
  for (const Control *control : shown) {
    if (known.insert(control->id).second) order.push_back(control->id);
  }
  const std::string &neighbor = (*(at + direction))->id;
  std::iter_swap(std::find(order.begin(), order.end(), id), std::find(order.begin(), order.end(), neighbor));
  return true;
}

std::string WorkspaceLayout::save() const {
  if (panels_.empty()) return {};
  std::ostringstream out;
  out << kLayoutVersion << '\n';
  for (const auto &entry : panels_) {
    const auto &key = entry.first;
    const auto &layout = entry.second;
    auto write = [&](char kind, const std::string &id) {
      out << kind << ' ' << std::quoted(key.first) << ' ' << std::quoted(key.second) << ' ' << std::quoted(id) << '\n';
    };
    for (const auto &id : layout.pins) write('P', id);
    for (const auto &id : layout.hidden) write('H', id);
    for (const auto &id : layout.order) write('O', id);
  }
  out << "End\n";
  return out.str();
}

bool WorkspaceLayout::load(std::string_view value) {
  if (value.empty()) {
    panels_.clear();
    return true;
  }
  std::istringstream input{std::string(value)};
  std::string line;
  if (!std::getline(input, line) || line != kLayoutVersion) return false;

  WorkspaceLayout candidate;
  std::map<Key, std::set<std::string>> order_ids;
  while (std::getline(input, line)) {
    if (line == "End") {
      if (input.eof() || input.peek() != std::char_traits<char>::eof()) return false;
      panels_.swap(candidate.panels_);
      return true;
    }
    std::istringstream row{line};
    char kind = '\0';
    Key key;
    std::string id;
    if (!(row >> kind) || !read_key(row, key.first) || !read_key(row, key.second) ||
        !read_key(row, id) || !(row >> std::ws).eof()) return false;

    auto &panel = candidate.panels_[key];
    switch (kind) {
      case 'P': if (!panel.pins.insert(id).second) return false; break;
      case 'H': if (!panel.hidden.insert(id).second) return false; break;
      case 'O':
        if (!order_ids[key].insert(id).second) return false;
        panel.order.push_back(std::move(id));
        break;
      default: return false;
    }
  }
  return false;
}

}  // namespace bl::artist126::ui126
