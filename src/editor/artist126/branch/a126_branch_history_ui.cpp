// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_history.h"
#include "../../ui.h"

#include <algorithm>

namespace bl::artist126::branch {

void draw_history(ui::Context &u, const HistoryGraph &graph, const std::vector<Commit> &commits,
                  size_t first, size_t count, Recti first_row, int row_step, std::string &selection) {
  const auto available = std::min(graph.rows().size(), commits.size());
  if (first >= available) return;
  const auto end = first + std::min(count, available - first);
  const auto graph_width = std::max(1, std::min(u.px(116), first_row.w / 3));
  const uint32_t colors[]{Color::hex(0x71b7ff), Color::hex(0x67ca91), Color::hex(0xf2ad65),
                          Color::hex(0xdba0fb), Color::hex(0xf684aa), Color::hex(0x68d7df)};
  const auto x = [&](size_t lane) { return first_row.x + u.px(7) + static_cast<int>(lane) * u.px(10); };
  const auto visible = [&](size_t lane) { return x(lane) + u.px(4) < first_row.x + graph_width; };
  for (size_t i = first; i < end; ++i) {
    const auto &commit = commits[i];
    const auto &edges = graph.rows()[i];
    Recti row = first_row;
    row.y += static_cast<int>(i - first) * row_step;
    const int mid = row.y + row_step / 2;
    const int bottom = row.y + row_step;
    const int edge = first_row.x + graph_width;
    const auto graph_x = [&](size_t lane) { return std::min(x(lane), edge); };
    bool overflow = edges.additional_lanes || !visible(edges.lane);
    u.canvas.push_clip({row.x, row.y, graph_width, row_step});
    for (const auto lane : edges.incoming) {
      overflow |= !visible(lane);
      if (visible(lane))
        u.canvas.line(x(lane), row.y, x(lane), lane == edges.lane ? mid : bottom, colors[lane % 6], u.px(2));
    }
    for (const auto lane : edges.parents) {
      overflow |= !visible(lane);
      u.canvas.line(graph_x(edges.lane), mid, graph_x(lane), bottom, colors[lane % 6], u.px(2));
    }
    if (visible(edges.lane))
      u.canvas.fill_circle(x(edges.lane), mid, u.px(commit.parents.size() > 1 ? 5 : 4), colors[edges.lane % 6]);
    u.canvas.pop_clip();
    row.x += graph_width;
    row.w = std::max(1, row.w - graph_width);
    std::string title = commit.oid.substr(0, 12) + (commit.parents.size() > 1 ? "  Merge  " : "  ") +
                        (overflow ? "[more lanes]  " : "") + history_display(commit.subject);
    if (!commit.author.empty()) title += "  " + history_display(commit.author);
    if (!commit.date.empty()) title += "  " + history_display(commit.date);
    const auto refs = history_refs(commit);
    if (!refs.empty()) title += "  [" + refs + "]";
    u.push_id(commit.oid.c_str());
    if (u.button(row, title, commit.oid == selection)) selection = commit.oid;
    u.tooltip(title);
    u.pop_id();
  }
}

}  // namespace bl::artist126::branch
