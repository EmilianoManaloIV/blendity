// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_projects.h"
#include "../src/core/project_files.h"
#include <filesystem>

namespace hp = bl::hub_projects;

void test_hub_projects() {
  test("1468: favorites sort before newer projects and search matches paths and identities", [] {
    const auto base = fs::normalize(test_run_dir(test_dir(), test_run_stamp(), 14681));
    const auto prefs = fs::join(base, "prefs"), room = fs::join(base, "North Hall"), other = fs::join(base, "Atrium");
    CHECK(hp::list(prefs).empty() && !fs::exists(prefs));
    CHECK(fs::make_dirs(fs::join(room, "Assets")));
    CHECK(fs::make_dirs(fs::join(other, "Assets")));
    CHECK(hp::remember(prefs, room, "room-alpha"));
    CHECK(hp::remember(prefs, room + "/."));
    CHECK(!hp::remember(prefs, room, "different"));
    CHECK(!hp::remember(prefs, other, "room-alpha"));
    CHECK(hp::remember(prefs, other));
    const auto file = fs::join(fs::join(prefs, "project-bookmarks"), net::sha256(room) + ".path");
    namespace disk = std::filesystem;
    std::error_code ec;
    disk::last_write_time(disk::u8path(file), disk::file_time_type::clock::now() - std::chrono::hours(2), ec);
    CHECK(!ec);
    auto rows = hp::list(prefs);
    CHECK(rows.size() == 2 && rows.front().path == other);
    CHECK(hp::pin(prefs, room, true) && hp::pin(prefs, room, true));
    rows = hp::list(prefs);
    CHECK(rows.size() == 2 && rows.front().path == room && rows.front().pinned);
    CHECK(hp::list(prefs, "norTH hALL").size() == 1);
    CHECK(hp::list(prefs, "ROOM-ALPHA").size() == 1);
    CHECK(hp::list(prefs, "no such project").empty());
    CHECK(hp::pin(prefs, room, false));
    auto row = hp::find_path(prefs, room + "/.");
    CHECK(row && !row->pinned && row->identity == "room-alpha" && row->available);
    CHECK(!hp::relocate(prefs, room, other));
    CHECK(hp::list(prefs).size() == 2);
  });

  test("1468: locate a missing favorite without changing its files or losing its identity", [] {
    const auto base = fs::normalize(test_run_dir(test_dir(), test_run_stamp(), 14682));
    const auto prefs = fs::join(base, "prefs"), old = fs::join(base, "External"), moved = fs::join(base, "Moved");
    CHECK(fs::make_dirs(fs::join(old, "Assets")));
    CHECK(fs::write_file(fs::join(old, "Assets/keep.scene"), "unchanged"));
    CHECK(hp::remember(prefs, old, "stable-room") && hp::pin(prefs, old, true));
    CHECK(fs::move(old, moved));
    auto row = hp::find_identity(prefs, "stable-room");
    CHECK(row && row->path == old && row->pinned && !row->available);
    CHECK(hp::list(prefs, "EXTERNAL").size() == 1);
    CHECK(!hp::remember(prefs, old));
    CHECK(!hp::relocate(prefs, old, fs::join(base, "gone")));
    CHECK(!fs::exists(old) && hp::find_path(prefs, old));
    CHECK(hp::relocate(prefs, old, moved));
    row = hp::find_identity(prefs, "stable-room");
    CHECK(row && row->path == moved && row->pinned && row->available);
    CHECK(!hp::find_path(prefs, old) && hp::list(prefs).size() == 1);
    CHECK(hp::forget(prefs, moved));
    CHECK(!hp::find_identity(prefs, "stable-room") && hp::list(prefs).empty());
    std::string bytes;
    CHECK(fs::read_file(fs::join(moved, "Assets/keep.scene"), bytes) && bytes == "unchanged");
    CHECK(!fs::exists(fs::join(moved, "Blendity.settings")) && !fs::exists(fs::join(moved, "Blendity.project")));
  });

  test("1468: legacy bookmarks survive a move and damaged records cannot redirect Forget", [] {
    const auto base = fs::normalize(test_run_dir(test_dir(), test_run_stamp(), 14683));
    const auto prefs = fs::join(base, "prefs"), dir = fs::join(prefs, "project-bookmarks");
    const auto old = fs::join(base, "Legacy"), next = fs::join(base, "New");
    CHECK(fs::make_dirs(dir) && fs::make_dirs(fs::join(next, "Assets")));
    const auto file = fs::join(dir, net::sha256(old) + ".path");
    CHECK(project_files::remember_bookmark(file, old) && fs::write_file(file + ".pin", "1"));
    CHECK(fs::write_file(fs::join(dir, "invalid.path"), next));
    CHECK(!hp::forget(prefs, next) && !hp::remember(prefs, "relative"));
    CHECK(!hp::remember(prefs, next, std::string("x\0y", 3)));
    CHECK(hp::list(prefs).size() == 1);
    CHECK(hp::relocate(prefs, old, next));
    CHECK(fs::make_dirs(fs::join(old, "Assets")) && hp::remember(prefs, old));
    const auto row = hp::find_identity(prefs, net::sha256(old));
    CHECK(row && row->path == next && row->pinned);
    const auto replacement = hp::find_path(prefs, old);
    CHECK(replacement && !replacement->pinned && replacement->identity != net::sha256(old));
    CHECK(fs::exists(fs::join(dir, "invalid.path")));
  });

  test("1468: conflicting identities block relocation even when the destination is unlisted", [] {
    const auto base = fs::normalize(test_run_dir(test_dir(), test_run_stamp(), 14684));
    const auto prefs = fs::join(base, "prefs"), a = fs::join(base, "A/Room"), b = fs::join(base, "B/Room");
    const auto moved = fs::join(base, "Moved");
    CHECK(fs::make_dirs(fs::join(a, "Assets")) && fs::make_dirs(fs::join(b, "Assets")));
    CHECK(hp::remember(prefs, a, "first") && hp::remember(prefs, b, "second"));
    CHECK(hp::pin(prefs, a, true) && fs::move(a, moved));
    // A damaged sidecar gives two otherwise valid rows the same identity.
    const auto dir = fs::join(prefs, "project-bookmarks");
    CHECK(fs::write_file(fs::join(dir, net::sha256(b) + ".path.id"), "first"));
    CHECK(hp::list(prefs, "Room").size() == 2 && !hp::find_identity(prefs, "first"));
    CHECK(!hp::relocate(prefs, a, moved));
    const auto old = hp::find_path(prefs, a);
    CHECK(old && old->pinned && !old->available);
    CHECK(!hp::find_path(prefs, moved) && hp::find_path(prefs, b));
  });

  test("1468: editor Forget retires custom identity and reopening ignores stale sidecars", [] {
    const auto prefs = fs::normalize(test_run_dir(test_dir(), test_run_stamp(), 14685));
    const auto path = fs::join(prefs, "Room");
    CHECK(fs::make_dirs(fs::join(path, "Assets")));
    CHECK(hp::remember(prefs, path, "retired"));
    const auto sidecar = fs::join(fs::join(prefs, "project-bookmarks"), net::sha256(path) + ".path.id");
    Editor ed;
    ed.init_headless(1200, 800);
    ed.prefs_for_test(fs::join(prefs, "prefs.txt"));
    ed.record_buttons_for_test(true);
    ed.project_home_for_test();
    Recti rect{};
    for (int i = 0; i < 5; ++i) {
      ed.step_frame_headless();
      if (ed.button_rect_for_test("Forget", rect)) break;
    }
    CHECK(!rect.empty());
    if (rect.empty()) return;
    r34_click(ed, rect.x + rect.w / 2, rect.y + rect.h / 2);
    CHECK(!fs::exists(sidecar) && hp::list(prefs).empty());
    // Simulate a previous editor that left metadata behind when forgetting a project.
    CHECK(fs::write_file(sidecar, "retired"));
    ed.remember_project_for_test(path);
    const auto row = hp::find_path(prefs, path);
    CHECK(row && row->identity != "retired" && !fs::exists(sidecar));
    CHECK(fs::is_dir(fs::join(path, "Assets")));
  });
}
