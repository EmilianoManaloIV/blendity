// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/branch/a126_branch_history.h"

namespace branch = bl::artist126::branch;

void test_a126_branch_history() {
  test("History graph joins both sides of a merge across page boundaries", [] {
    const branch::Commit merge{"merge", "Jo Artist", "2026-01-05T12:00:00Z", "Join rooms", {},
                               {"left", "right"}, {"HEAD -> main", "tag: rooms"}};
    const branch::Commit left{"left", "Bea Artist", "2026-01-04T12:00:00Z", "Floor", {}, {"base"}, {}};
    const branch::Commit right{"right", "Xi Artist", "2026-01-03T12:00:00Z", "Ceiling", {}, {"base"}, {"rooms"}};
    const branch::Commit base{"base", "Jo Artist", "2026-01-01T12:00:00Z", "House", {}, {}, {}};
    const std::vector<branch::Commit> commits{merge, left, right, base};
    branch::HistoryGraph graph;
    graph.append({merge, left});
    CHECK(graph.rows().size() == 2);
    graph.append({right, base});
    graph.append({});
    const auto &rows = graph.rows();
    CHECK(rows.size() == 4);
    if (rows.size() < 4) return;

    CHECK(rows[0].incoming.empty());
    CHECK((rows[0].parents == std::vector<size_t>{rows[1].lane, rows[2].lane}));
    CHECK(rows[1].lane != rows[2].lane);
    CHECK(rows[1].parents == std::vector<size_t>{rows[3].lane});
    CHECK(std::find(rows[2].incoming.begin(), rows[2].incoming.end(), rows[2].lane) != rows[2].incoming.end());
    CHECK(rows[2].parents == std::vector<size_t>{rows[3].lane});
    CHECK(rows[3].incoming == std::vector<size_t>{rows[3].lane});
    CHECK(rows[3].parents.empty());

    ui::Context u;
    Image image;
    image.resize(600, 160);
    u.record_buttons = true;
    std::string selected;
    u.begin_frame(&image, 1.0);
    branch::draw_history(u, graph, commits, 0, commits.size(), {0, 0, 600, 20}, 24, selected);
    u.end_frame();
    const auto merge_row = std::find_if(u.controls.begin(), u.controls.end(), [](const ui::Context::ControlRec &row) {
      return row.label.find("Join rooms") != std::string::npos;
    });
    CHECK(merge_row != u.controls.end());
    if (merge_row != u.controls.end()) {
      CHECK(merge_row->label.find("Merge") != std::string::npos);
      CHECK(merge_row->label.find(merge.author) != std::string::npos);
      CHECK(merge_row->label.find(merge.date) != std::string::npos);
      CHECK(merge_row->label.find("HEAD -> main, tag: rooms") != std::string::npos);
    }
    CHECK(std::any_of(image.pixels.begin(), image.pixels.end(), [](uint32_t pixel) { return pixel != 0xFF000000; }));
    CHECK(selected.empty());
  });

  test("History graph continues over many pages and safely draws beyond the end", [] {
    branch::HistoryGraph graph;
    constexpr size_t page_size = 37;
    constexpr size_t total = 1025;
    std::vector<branch::Commit> commits;
    std::vector<branch::Commit> page;
    for (size_t i = 0; i < total; ++i) {
      branch::Commit commit;
      commit.oid = std::to_string(i);
      if (i + 1 < total) commit.parents = {std::to_string(i + 1)};
      commits.push_back(commit);
      page.push_back(std::move(commit));
      if (page.size() == page_size || i + 1 == total) {
        graph.append(page);
        page.clear();
      }
    }
    const auto &rows = graph.rows();
    CHECK(rows.size() == total);
    if (rows.size() != total) return;
    for (size_t first = page_size; first < total; first += page_size) {
      CHECK(rows[first - 1].parents == std::vector<size_t>{rows[first].lane});
      CHECK(rows[first].incoming == std::vector<size_t>{rows[first].lane});
    }
    CHECK(rows.back().parents.empty());
    CHECK(branch::history_display("Title\nwith\tcontrols") == "Title with controls");
    CHECK(branch::history_display(u8"caf\u00e9") == u8"caf\u00e9");

    ui::Context u;
    Image image;
    image.resize(400, 80);
    u.record_buttons = true;
    std::string selected = "old-selection";
    u.begin_frame(&image, 1.0);
    branch::draw_history(u, graph, commits, total, 5, {0, 0, 400, 20}, 24, selected);
    u.end_frame();
    CHECK(u.controls.empty());
    CHECK(selected == "old-selection");
  });

  test("History rows show available metadata and select the full commit ID", [] {
    const branch::Commit base{"bbbbbbbbbbbb" + std::string(28, '1'), {}, {}, "Base scene", {}, {}, {}};
    const branch::Commit author_only{"bbbbbbbbbbbb" + std::string(28, '2'), "Jo\tArtist", {}, "Lighting",
                                     {}, {base.oid}, {}};
    const branch::Commit date_only{std::string(40, 'a'), {}, "2026-01-05T12:00:00Z", "New room",
                                   {}, {author_only.oid}, {"tag: rooms"}};
    const std::vector<branch::Commit> commits{date_only, author_only, base};
    const std::array<std::string, 3> labels{
        "aaaaaaaaaaaa  New room  2026-01-05T12:00:00Z  [tag: rooms]",
        "bbbbbbbbbbbb  Lighting  Jo Artist",
        "bbbbbbbbbbbb  Base scene",
    };
    branch::HistoryGraph graph;
    graph.append(commits);

    ui::Context u;
    Image image;
    image.resize(600, 100);
    u.record_buttons = true;
    std::string selected;
    double time = 0;
    const auto draw_frame = [&] {
      u.begin_frame(&image, time += 1.0 / 60.0);
      branch::draw_history(u, graph, commits, 0, commits.size(), {0, 0, 600, 20}, 24, selected);
      u.end_frame();
    };
    draw_frame();
    CHECK(u.controls.size() == labels.size());
    if (u.controls.size() != labels.size()) return;
    for (size_t i = 0; i < labels.size(); ++i) {
      const auto &row = u.controls[i];
      CHECK(row.label == labels[i]);
      const Recti &r = row.r;
      const auto tooltip = u.tooltip_texts.find(std::to_string(r.x) + "," + std::to_string(r.y) + "," +
                                               std::to_string(r.w) + "," + std::to_string(r.h));
      CHECK(tooltip != u.tooltip_texts.end() && tooltip->second == labels[i]);
    }

    const auto click = [&](Recti row) {
      u.in.mx = row.x + row.w / 2;
      u.in.my = row.y + row.h / 2;
      u.in.down[0] = u.in.pressed[0] = true;
      draw_frame();
      u.in.down[0] = u.in.pressed[0] = false;
      u.in.released[0] = true;
      draw_frame();
      u.in.released[0] = false;
    };
    click(u.controls[2].r);
    CHECK(selected == base.oid);
    click(u.controls[1].r);
    CHECK(selected == author_only.oid);
  });
}
