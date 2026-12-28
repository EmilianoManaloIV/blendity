// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"

#include <algorithm>

namespace bl {

int Editor::draw_branch_status(const Recti &r, bool toolbar) {
  auto &u = ui_;
  // The caller reserves the control a slot. Load status only when the picker opens.
  const int gap = u.px(6);
  const int room = r.w;
  auto *state = version_control_.get();
  const bool active = state && state->project == project_root_;
  const std::string label = active && !state->branch.empty() ? "Git  " + state->branch : "Git branches";
  u.push_id("branch_status");
  const auto popup = u.id(toolbar ? "toolbar_picker" : "status_picker");
  u.close_popup(u.id(toolbar ? "status_picker" : "toolbar_picker"));
  if (room < u.px(84)) u.close_popup(popup);
  if (active && state->picker_popup_open && !u.popup_open(popup)) {
    state->picker_open = state->picker_popup_open = false;
  }
  if (room < u.px(84)) {
    u.pop_id();
    return 0;
  }
  const int width = std::min({room - gap, u.px(160), u.font.text_width(label) + u.px(16)});
  const Recti anchor{r.right() - width, r.y, width, r.h};
  if (u.button(anchor, label, u.popup_open(popup))) {
    auto &s = version_control_state();
    if (s.project == project_root_ && !s.pending && !s.busy() && !s.github && !s.setup && !branch_ticket_) {
      u.open_popup(popup, anchor);
      u.focus_enter_popup();
      s.picker_open = s.picker_popup_open = true;
      s.branches_tab = s.history_tab = false;
      if (!s.inspected) refresh_branch_picker();
    } else {
      dock_open(WindowKind::VersionControl);
    }
  }
  const int popup_width = std::clamp(u.canvas.width() - u.px(12), 1, u.px(430));
  u.popup(popup, popup_width, [this, popup] {
    if (!version_control_ || version_control_->project != project_root_) {
      ui_.close_popup(popup);
      return;
    }
    auto &s = *version_control_;
    const auto dock = [this, popup] {
      ui_.close_popup(popup);
      version_control_->picker_popup_open = version_control_->picker_open = false;
      dock_open(WindowKind::VersionControl);
    };
    if (s.busy() || !s.repository) {
      ui_.label(ui_.popup_row(), s.busy() ? "Reading branches..." : "No project history");
      if (ui_.button(ui_.popup_row(), "Open Version Control")) dock();
      return;
    }
    const int height = std::min(ui_.row_h() * 16, std::max(ui_.row_h(), ui_.canvas.height() - ui_.px(30)));
    const auto area = ui_.popup_row(height);
    draw_branch_picker(area,
        [this, dock](project_git::Operation op, const std::string &name, bool remote) {
          dock();
          review_picker_branch(op, name, remote);
        }, dock);
  });
  auto status = label;
  if (active) {
    const auto current = std::find_if(state->branches.begin(), state->branches.end(),
                                      [](const auto &branch) { return branch.current; });
    if (current != state->branches.end() && current->tracking)
      status += "\nAhead " + std::to_string(current->tracking->first) +
                ", behind " + std::to_string(current->tracking->second);
  }
  u.tooltip(status + "\nSearch and switch branches.");
  u.pop_id();
  return width + gap;
}

void Editor::draw_branch_picker(const Recti &r,
                                const std::function<void(project_git::Operation, const std::string &, bool)> &review,
                                const std::function<void()> &back) {
  auto &s = *version_control_;
  std::vector<artist126::branch::Branch> rows;
  rows.reserve(s.branches.size());
  for (const auto &branch : s.branches) {
    rows.push_back({(branch.remote ? "refs/remotes/origin/" : "refs/heads/") + branch.name,
                    branch.name, branch.oid, branch.upstream, branch.remote, branch.current,
                    branch.selectable, branch.tracking});
  }
  artist126::branch::draw_picker(ui_, r, s.branch_picker, rows,
      !s.snapshot.empty() && !s.head_oid.empty(), s.entries.empty(),
      [&] { s.picker_open = false; if (back) back(); },
      [&](const std::string &name) {
        s.picker_open = false;
        review(project_git::Operation::CreateBranch, name, false);
      },
      [&](const auto &branch) {
        s.picker_open = false;
        review(project_git::Operation::SwitchBranch, branch.name, branch.remote);
      });
}

}  // namespace bl
