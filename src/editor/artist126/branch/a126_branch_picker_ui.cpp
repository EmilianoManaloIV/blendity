// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_picker.h"
#include "../../ui.h"

#include <algorithm>

namespace bl::artist126::branch {

void draw_picker(ui::Context &u, const Recti &area, PickerView &state,
                 const std::vector<Branch> &branches, bool has_head, bool clean,
                 const std::function<void()> &back,
                 const std::function<void(const std::string &)> &create,
                 const std::function<void(const Branch &)> &switch_to) {
  const auto active = std::find_if(branches.begin(), branches.end(), [](const Branch &b) { return b.current; });
  const std::string status = active == branches.end() ? (has_head ? "Detached HEAD" : "No commits yet")
                                                      : "Current branch  " + active->name;
  const auto tracking = active == branches.end() ? std::string{} : branch_tracking_label(*active);
  constexpr size_t page_size = 8;
  const int h = u.row_h() + u.px(3);
  const std::array<Group, 4> order{Group::Local, Group::Remote, Group::Favorites, Group::Recent};
  const char *titles[] = {"Favorites", "Recent", "Local branches", "Remote  origin"};
  int rows = 9 + int(!clean) + int(!tracking.empty());
  for (const auto group : order) {
    const auto index = static_cast<size_t>(group);
    if (!state.expanded[index]) continue;
    const auto matches = state.model.matches(branches, group);
    const size_t page = std::min(state.pages[index], matches.empty() ? 0 : (matches.size() - 1) / page_size);
    rows += int(matches.empty()) + int(matches.size() > page_size);
    const auto end = std::min(matches.size(), (page + 1) * page_size);
    rows += static_cast<int>(end - page * page_size);
  }
  u.push_id("a126_branch_picker");
  int y = area.y - u.begin_scroll(u.id("branch_rows"), area, rows * h);
  const auto row = [&] {
    Recti result{area.x + u.px(4), y, std::max(1, area.w - u.px(20)), h - u.px(3)};
    y += h;
    return result;
  };
  if (u.button(row(), "Back to Project Git")) back();
  u.label(row(), status, u.theme.text_bright);
  u.tooltip(status);
  if (!tracking.empty()) u.label(row(), tracking);
  if (!clean) u.label(row(), "Commit or set aside changes before switching.");
  u.text_field(u.id("create"), row(), state.model.create_name, nullptr, "New local branch");
  if (u.button_enabled(row(), "Create from HEAD", has_head && !state.model.create_name.empty(),
                       has_head ? "Enter a new local branch name." : "Commit first."))
    create(state.model.create_name);
  if (u.text_field(u.id("filter"), row(), state.model.filter, nullptr, "Search branches")) {
    state.pages = {};
    state.expanded[static_cast<size_t>(Group::Local)] = state.expanded[static_cast<size_t>(Group::Remote)] = true;
  }
  for (const auto group : order) {
    const auto index = static_cast<size_t>(group);
    const auto title = titles[index];
    auto &expanded = state.expanded[index];
    if (u.button(row(), title, false, expanded ? ui::Icon::ArrowDown : ui::Icon::ArrowRight)) expanded = !expanded;
    if (!expanded) continue;
    u.push_id(title);
    const auto matches = state.model.matches(branches, group);
    const size_t pages = (matches.size() + page_size - 1) / page_size;
    auto &page = state.pages[index];
    if (page >= pages) page = 0;
    if (matches.empty()) u.label(row(), "No matching branches.");
    if (pages > 1) {
      Recti previous = row(), next = previous;
      previous.w /= 2;
      next.x += previous.w;
      next.w -= previous.w;
      if (u.button_enabled(previous, "Previous", page != 0, "First page.")) --page;
      if (u.button_enabled(next, "Next", page + 1 < pages, "Last page.")) ++page;
    }
    for (size_t i = page * page_size; i < std::min(matches.size(), (page + 1) * page_size); ++i) {
      const auto &branch = *matches[i];
      u.push_id(branch.ref.c_str());
      const bool enabled = clean && has_head && branch.selectable && !branch.current;
      const char *reason = branch.current ? "Already on this branch." :
                           !has_head ? "Commit first." : !clean ? "Commit or set aside changes first." :
                           "This branch cannot be checked out here.";
      const auto counts = branch_tracking_label(branch);
      auto label = (branch.current ? "Current  " : branch.remote ? "Track origin/" : "Switch to ") + branch.name;
      if (!counts.empty()) label += "  " + counts;
      Recti action = row(), favorite = action;
      const auto favorite_width = favorite.w > u.px(145) ? u.px(92) : std::max(1, favorite.w / 3);
      action.w = std::max(1, action.w - favorite_width - u.px(3));
      favorite.x = favorite.right() - favorite_width;
      favorite.w = favorite_width;
      if (u.button_enabled(action, label, enabled, reason, branch.current)) switch_to(branch);
      auto details = branch.ref + "\n" + branch.oid;
      if (!counts.empty()) details += "\n" + counts;
      if (enabled) u.tooltip(details);
      const bool pinned = state.model.is_favorite(branch.ref);
      if (u.button(favorite, pinned ? "Unfavorite" : "Favorite", pinned)) state.model.toggle_favorite(branch.ref);
      u.tooltip((pinned ? "Remove from favorites\n" : "Add to favorites\n") + details);
      u.pop_id();
    }
    u.pop_id();
  }
  u.end_scroll();
  u.pop_id();
}

}  // namespace bl::artist126::branch
