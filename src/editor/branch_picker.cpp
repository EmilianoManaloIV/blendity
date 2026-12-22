// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"

#include <algorithm>

namespace bl {

int Editor::draw_branch_status(const Recti &r) {
  auto &u = ui_;
  // Leave the log, job tray and frame counters in place. Never start Git just to paint this button.
  const int gap = u.px(6);
  const int room = r.w - u.px(undo_.empty() ? 90 : 200);
  if (room < u.px(84)) return 0;
  auto *state = version_control_.get();
  const bool active = state && state->project == project_root_;
  const std::string label = active && !state->branch.empty() ? "Git  " + state->branch : "Git branches";
  const int width = std::min({room - gap, u.px(160), u.font.text_width(label) + u.px(16)});
  u.push_id("branch_status");
  if (u.button({r.right() - width, r.y, width, r.h}, label, active && state->picker_open)) {
    auto &s = version_control_state();
    // Focus an existing review without replacing its request or discarding a pending GitHub action.
    if (s.project == project_root_ && !s.pending && !s.busy() && !s.github && !s.setup) {
      s.picker_open = true;
      s.branches_tab = s.history_tab = false;
    }
    dock_open(WindowKind::VersionControl);
  }
  u.tooltip(label + "\nOpen Version Control to search and switch branches.");
  u.pop_id();
  return width + gap;
}

void Editor::draw_branch_picker(const Recti &r,
                                const std::function<void(project_git::Operation, const std::string &, bool)> &review) {
  auto &s = *version_control_;
  auto &u = ui_;
  const int h = u.row_h() + u.px(3);
  constexpr size_t per_page = 8;
  const bool ready = !s.snapshot.empty() && !s.head_oid.empty();
  const bool clean = s.entries.empty();
  // Measure only the current pages. Never create a control for every ref in a large repository.
  const auto needle = to_lower(s.picker_filter);
  std::vector<const project_git::BranchInfo *> local, origin;
  for (const auto &branch : s.branches) {
    if (needle.empty() || to_lower(branch.remote ? "origin/" + branch.name : branch.name).find(needle) != std::string::npos)
      (branch.remote ? origin : local).push_back(&branch);
  }
  const auto height = [=](bool open, size_t count) {
    return open ? static_cast<int>(std::max<size_t>(1, std::min(per_page, count))) + int(count > per_page) : 0;
  };
  const int rows = 7 + (!ready || !clean ? 1 : 0) +
                   height(s.picker_local, local.size()) + height(s.picker_origin, origin.size());
  u.push_id("branch_picker");
  int y = r.y - u.begin_scroll(u.id("branches"), r, rows * h);
  const auto row = [&] {
    Recti cell{r.x + u.px(4), y, std::max(1, r.w - u.px(20)), h - u.px(3)};
    y += h;
    return cell;
  };
  if (u.button(row(), "Back to Project Git")) s.picker_open = false;
  u.label(row(), s.branch.empty() ? "No current branch" : "Current branch  " + s.branch, u.theme.text_bright);
  if (!ready) u.label(row(), s.snapshot.empty() ? "Refresh status before choosing a branch." : "Commit first to create a branch.");
  else if (!clean) u.label(row(), "Commit or set aside changes before switching.");
  u.text_field(u.id("create"), row(), s.picker_create, nullptr, "New local branch");
  if (u.button_enabled(row(), "Create from HEAD", ready && !s.picker_create.empty(),
                       ready ? "Enter a new local branch name." : "Refresh status and check the current commit.")) {
    s.picker_open = false;
    review(project_git::Operation::CreateBranch, s.picker_create, false);
  }
  u.tooltip("Review a new branch at the current commit. Stay on the current branch.");
  if (u.text_field(u.id("filter"), row(), s.picker_filter, nullptr, "Search branches")) {
    s.picker_local_page = s.picker_origin_page = 0;
    s.picker_local = s.picker_origin = true;
  }
  const auto group = [&](bool remote, bool &expanded, size_t &page) {
    const char *title = remote ? "Remote  origin" : "Local branches";
    u.push_id(title);
    if (u.button(row(), title, false, expanded ? ui::Icon::ArrowDown : ui::Icon::ArrowRight)) expanded = !expanded;
    if (expanded) {
      const auto &matches = remote ? origin : local;
      if (matches.empty()) u.label(row(), remote && !s.has_origin ? "No origin configured." :
                                        needle.empty() ? "No branches here." : "No matching branches.");
      const size_t pages = (matches.size() + per_page - 1) / per_page;
      if (page >= pages) page = 0;
      if (pages > 1) {
        Recti next = row(), previous = next;
        previous.w /= 2;
        next.x += previous.w;
        next.w -= previous.w;
        if (u.button_enabled(previous, "Previous", page > 0, "First page.")) --page;
        if (u.button_enabled(next, "Next", page + 1 < pages, "Last page.")) ++page;
      }
      for (size_t i = page * per_page; i < std::min(matches.size(), (page + 1) * per_page); ++i) {
        const auto &branch = *matches[i];
        auto rect = row();
        const int indent = std::min(rect.w - 1, u.px(12));
        rect.x += indent;
        rect.w -= indent;
        const auto label = (branch.current ? "Current  " : remote ? "Track origin/" : "Switch to ") + branch.name;
        const bool enabled = ready && clean && branch.selectable && !branch.current;
        const char *why = branch.current ? "Already on this branch." :
                          !ready ? "Check the repository status and current commit." :
                          !clean ? "Commit or set aside changes first." :
                          remote ? "Check for a matching local branch and a supported origin." : "Unsupported branch name.";
        if (u.button_enabled(rect, label, enabled, why, branch.current)) {
          s.picker_open = false;
          review(project_git::Operation::SwitchBranch, branch.name, remote);
        }
        if (enabled) u.tooltip(label + "\n" + branch.oid + (remote ? "\nCreate a local tracking branch and switch." :
                                   branch.upstream.empty() ? "" : "\nTracks " + branch.upstream));
      }
    }
    u.pop_id();
  };
  group(false, s.picker_local, s.picker_local_page);
  group(true, s.picker_origin, s.picker_origin_page);
  u.end_scroll();
  u.pop_id();
}

}  // namespace bl
