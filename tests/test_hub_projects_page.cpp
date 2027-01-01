// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_projects.h"
#include "../src/core/project_files.h"
#include "../src/core/project_settings.h"
#include "../src/editor/hub_migration.h"
#include "../src/editor/hub_projects.h"
#include "../src/editor/artist126/visualgit/a126_visualgit_preview.h"

#include <algorithm>
#include <filesystem>
#include <thread>

namespace {

struct ProjectFrames {
  std::string base = fs::normalize(test_run_dir(test_dir(), test_run_stamp(), 1524));
  std::string prefs = fs::join(base, "prefs");
  hub::Shell shell;
  ui::Context u;
  Image image;
  bool picked = false;
  std::string selection;
  hub::DrawPage draw = hub::projects_in(prefs, [this](platform::Window *, std::string &out) {
    picked = true;
    if (!selection.empty()) {
      out = selection;
      return true;
    }
    out = "discard on cancellation";
    return false;
  });

  ProjectFrames() {
    image.resize(900, 600);
    u.record_buttons = true;
    u.font.load_system_ui_font(13.0f);
    shell.request.scale = 1.25f;
  }

  std::string add(const char *name) {
    const auto path = fs::join(base, name);
    CHECK(fs::make_dirs(fs::join(path, "Assets/Scenes")));
    CHECK(hub_projects::remember(prefs, path));
    return path;
  }

  void frame(std::vector<platform::Event> events = {}) {
    shell.frame(u, image, events, draw);
  }

  void settle() {
    // Wait for a worker result, without asserting a duration.
    for (int i = 0; i < 1000; ++i) {
      frame();
      if (!u.disabled_reasons.count("Refresh")) return;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(false);
  }

  void click(const std::string &label) {
    CHECK(u.button_rects.count(label));
    const auto r = u.button_rects[label];
    platform::Event e;
    e.type = platform::EventType::MouseDown;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    frame({e});
    e.type = platform::EventType::MouseUp;
    frame({e});
  }

  void key(int code) {
    platform::Event e;
    e.type = platform::EventType::KeyDown;
    e.key = code;
    frame({e});
    e.type = platform::EventType::KeyUp;
    frame({e});
  }

  void search(const std::string &text) {
    key(platform::KEY_F6);
    if (!u.any_editing()) key(platform::KEY_F6);
    CHECK(u.any_editing());
    std::vector<platform::Event> events;
    for (char c : text) {
      platform::Event e;
      e.type = platform::EventType::Text;
      e.codepoint = c;
      events.push_back(e);
    }
    frame(events);
  }
};

}  // namespace

void run_hub_projects_page_tests() {
  test("Projects search at 300 px and 200% cancels without opening and commits with Enter", [] {
    ProjectFrames f;
    f.image.resize(300, 900);
    f.u.scale = 2;
    f.u.font.set_pixel_height(26);
    const auto room = f.add("Narrow Hall");
    f.add("Wide Room");
    f.settle();
    f.search("Narrow Hall");
    CHECK(f.u.button_rects.count("Narrow Hall") && !f.u.button_rects.count("Wide Room"));
    f.key(platform::KEY_ESCAPE);
    CHECK(!f.shell.target && f.u.button_rects.count("Wide Room"));
    f.search("Narrow Hall");
    f.key(platform::KEY_ENTER);
    CHECK(f.shell.target && f.shell.target->project == room);
  });

  test("Projects offers creation on an empty list and cancelled browsing opens nothing", [] {
    ProjectFrames f;
    f.settle();
    CHECK(!f.u.button_rects.count("Favorite"));
    f.click("Open Folder");
    CHECK(f.picked && !f.shell.target && !f.shell.result && !fs::exists(f.prefs));
    CHECK(f.u.button_rects.count("New Project") && f.u.button_rects.count("Create Project"));
    CHECK(!(f.u.button_rects["New Project"] == f.u.button_rects["Create Project"]));
    f.click("Create Project");
    CHECK(f.shell.section == hub::Section::NewProject);
  });

  test("Projects keeps disconnected favorites visible without launching or recreating them", [] {
    ProjectFrames f;
    const auto path = f.add("Offline");
    CHECK(hub_projects::pin(f.prefs, path, true));
    CHECK(fs::move(path, fs::join(f.base, "Disconnected")));
    f.settle();
    CHECK(f.u.disabled_reasons.count("Offline"));
    f.click("Offline");
    f.search("offline");
    f.key(platform::KEY_ENTER);
    CHECK(!f.shell.target && !fs::exists(path));
    CHECK(f.u.button_rects.count("Unfavorite"));
  });

  test("Projects filters while typing, Escape restores results and Enter opens the first match", [] {
    ProjectFrames f;
    const auto room = f.add("North Hall");
    f.add("Courtyard");
    f.settle();
    f.search("norTH h");
    CHECK(f.u.button_rects.count("North Hall") && !f.u.button_rects.count("Courtyard"));
    f.key(platform::KEY_ESCAPE);
    CHECK(!f.shell.target && f.u.button_rects.count("Courtyard"));
    f.search("North Hall");
    f.key(platform::KEY_ENTER);
    CHECK(f.shell.target && f.shell.target->project == room && f.shell.target->scene.empty() &&
          f.shell.target->scale == 1.25f);
  });

  test("Projects finds a bookmark by identity and opens only the selected matching folder", [] {
    ProjectFrames f;
    const auto path = fs::join(f.base, "Gallery");
    CHECK(fs::make_dirs(fs::join(path, "Assets")));
    CHECK(hub_projects::remember(f.prefs, path, "archive-copper"));
    f.add("Other");
    f.settle();
    f.search("ARCHIVE-CoPPer");
    CHECK(f.u.button_rects.count("Gallery") && !f.u.button_rects.count("Other"));
    CHECK(!f.shell.target && !f.shell.result);
    f.click("Gallery");
    CHECK(f.shell.target && f.shell.target->project == path && f.shell.target->scene.empty());
  });

  test("Projects favorites persist and the saved scene supplies a read-only layout thumbnail", [] {
    ProjectFrames f;
    const auto path = f.add("Studio");
    const auto file = fs::join(path, "Assets/Scenes/Main.scene");
    const std::string scene = "blendity_scene 1\nobject 1 0 \"Floor\" 1\n"
                              "transform 0 0 0 0 0 0 1 1 1 1 0 0 0\nend\n";
    // An alphabetically earlier but older broken scene must not hide the latest layout.
    namespace disk = std::filesystem;
    const auto older = fs::join(path, "Assets/Scenes/Archive.scene");
    CHECK(fs::write_file(older, "unreadable"));
    std::error_code ec;
    disk::last_write_time(disk::u8path(older), disk::file_time_type::clock::now() - std::chrono::hours(2), ec);
    CHECK(!ec);
    CHECK(fs::write_file(file, scene));
    f.settle();
    f.click("Favorite");
    f.settle();
    auto row = hub_projects::find_path(f.prefs, path);
    CHECK(row && row->pinned);
    f.add("Garden");
    f.click("Refresh");
    f.settle();
    CHECK(f.u.button_rects["Studio"].y < f.u.button_rects["Garden"].y);
    f.click("Favorites Only");
    CHECK(f.u.button_rects.count("Studio") && !f.u.button_rects.count("Garden"));
    const auto expected = artist126::visualgit::preview(file, scene);
    CHECK(!expected.pixels.empty());
    if (expected.pixels.empty()) return;
    const auto r = f.u.button_rects["Studio"];
    const int x = r.x - f.u.px(5) - (2 * r.h + f.u.px(5));
    CHECK(x >= 0);
    if (x < 0) return;
    for (int i = 0; i < 1000 && f.image.row(r.y)[x] != expected.pixels.front(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      f.frame();
    }
    CHECK(f.image.row(r.y)[x] == expected.pixels.front());
    std::string after;
    CHECK(fs::read_file(file, after) && after == scene);
    CHECK(fs::read_file(older, after) && after == "unreadable");
    f.click("Unfavorite");
    f.settle();
    CHECK(!f.u.button_rects.count("Studio"));
  });

  test("1468: Projects confirms Locate, keeps the favorite and forgets only its bookmark", [] {
    ProjectFrames f;
    const auto old = fs::join(f.base, "Original");
    f.selection = fs::join(f.base, "Relocated");
    CHECK(fs::make_dirs(fs::join(old, "Assets")));
    CHECK(fs::write_file(fs::join(old, "Assets/keep.txt"), "original"));
    CHECK(hub_projects::remember(f.prefs, old, "favorite-room"));
    CHECK(hub_projects::pin(f.prefs, old, true) && fs::move(old, f.selection));
    f.settle();
    f.click("Locate");
    f.frame();
    f.click("Cancel");
    f.settle();
    CHECK(!f.shell.target && hub_projects::find_path(f.prefs, old));
    CHECK(!hub_projects::find_path(f.prefs, f.selection));
    f.click("Locate");
    f.frame();
    f.click("Confirm Location");
    f.settle();
    const auto row = hub_projects::find_identity(f.prefs, "favorite-room");
    CHECK(row && row->path == f.selection && row->available && row->pinned);
    CHECK(!f.shell.target && !hub_projects::find_path(f.prefs, old));
    f.click("Forget");
    f.settle();
    CHECK(hub_projects::list(f.prefs).empty() && !f.u.button_rects.count("Relocated"));
    std::string bytes;
    CHECK(fs::read_file(fs::join(f.selection, "Assets/keep.txt"), bytes) && bytes == "original");
    f.click("Open Folder");
    CHECK(f.shell.target && f.shell.target->project == f.selection);
    Editor editor;
    editor.init_headless(1200, 800);
    editor.prefs_for_test(fs::join(f.prefs, "prefs.txt"));
    editor.remember_project_for_test(f.selection);
    const auto reopened = hub_projects::find_path(f.prefs, f.selection);
    CHECK(reopened && !reopened->pinned && reopened->identity != "favorite-room");
  });

  test("1468: Open folder waits for a confirmed move before dispatching the new path", [] {
    ProjectFrames f;
    const auto old = f.add("Offline");
    f.selection = fs::join(f.base, "Restored");
    CHECK(hub_projects::pin(f.prefs, old, true) && fs::move(old, f.selection));
    f.settle();
    f.click("Open Folder");
    f.frame();
    CHECK(!f.shell.target && hub_projects::find_path(f.prefs, old));
    f.click("Confirm Location");
    f.settle();
    CHECK(f.shell.target && f.shell.target->project == f.selection);
    const auto rows = hub_projects::list(f.prefs);
    CHECK(rows.size() == 1 && rows.front().path == f.selection && rows.front().pinned);
  });

  test("1468: ambiguous move keeps the old favorite and never opens the chosen folder", [] {
    ProjectFrames f;
    const auto old = f.add("Missing");
    const auto other = f.add("Other");
    f.selection = fs::join(f.base, "Moved");
    CHECK(hub_projects::pin(f.prefs, old, true) && fs::move(old, f.selection));
    const auto dir = fs::join(f.prefs, "project-bookmarks");
    CHECK(fs::write_file(fs::join(dir, net::sha256(other) + ".path.id"), net::sha256(old)));
    f.settle();
    f.click("Open Folder");
    f.frame();
    f.click("Confirm Location");
    f.settle();
    CHECK(!f.shell.target && !hub_projects::find_path(f.prefs, f.selection));
    const auto row = hub_projects::find_path(f.prefs, old);
    CHECK(row && row->pinned && !row->available);
    CHECK(hub_projects::list(f.prefs).size() == 2);
  });

  test("1540: Migrating a loose room preserves the original, backup and baked lighting", [] {
    ProjectFrames f;
    const auto root = fs::join(f.base, "Old Studio");
    CHECK(fs::make_dirs(fs::join(root, "Hall")));
    CHECK(fs::make_dirs(fs::join(root, "Assets/Empty")));
    CHECK(fs::make_dirs(fs::join(root, "Assets/Materials")));
    CHECK(fs::make_dirs(fs::join(root, "Assets/Textures")));
    Scene scene;
    scene.name = "Hall";
    CHECK(save_scene(scene, fs::join(root, "Hall.scene")));
    std::string original;
    CHECK(fs::read_file(fs::join(root, "Hall.scene"), original));
    const std::string pixels("a\0b\xff", 4);
    const std::string material = "blendity_material 1\nBase_Map Assets/Textures/tiles.png\n";
    CHECK(fs::write_file(fs::join(root, "Assets/Textures/tiles.png"), pixels));
    CHECK(fs::write_file(fs::join(root, "Assets/Materials/tiles.mat"), material));
    CHECK(fs::write_file(fs::join(root, "Hall/atlas.exr"), pixels));
    CHECK(fs::write_file(fs::join(root, "notes.txt"), "keep"));
    const auto result = hub::migrate_project(root);
    CHECK(result.error.empty() && !result.project.empty() && !result.backup.empty());
    if (result.project.empty() || result.backup.empty()) return;
    CHECK(result.project != root && result.backup != root && result.project != result.backup);
    for (const auto &dir : {root, result.backup, result.project}) {
      const std::string prefix = dir == result.project ? "Assets/Scenes/" : "";
      std::string bytes;
      CHECK(fs::is_dir(fs::join(dir, "Assets/Empty")));
      CHECK(fs::read_file(fs::join(dir, prefix + "Hall.scene"), bytes) && bytes == original);
      CHECK(fs::read_file(fs::join(dir, prefix + "Hall/atlas.exr"), bytes) && bytes == pixels);
      CHECK(fs::read_file(fs::join(dir, "Assets/Textures/tiles.png"), bytes) && bytes == pixels);
      CHECK(fs::read_file(fs::join(dir, "Assets/Materials/tiles.mat"), bytes) && bytes == material);
      CHECK(fs::read_file(fs::join(dir, "notes.txt"), bytes) && bytes == "keep");
      CHECK(fs::exists(fs::join(dir, "Blendity.project")) == (dir == result.project));
    }
    CHECK(project_files::entry(result.project) == fs::join(result.project, "Assets/Scenes/Hall.scene"));
    CHECK(fs::write_file(fs::join(result.project, "notes.txt"), "new work"));
    const auto again = hub::migrate_project(root);
    CHECK(again.error.empty() && again.project != result.project && again.backup != result.backup);
    std::string bytes;
    CHECK(fs::read_file(fs::join(result.project, "notes.txt"), bytes) && bytes == "new work");
    CHECK(fs::read_file(fs::join(result.backup, "notes.txt"), bytes) && bytes == "keep");
    CHECK(fs::read_file(fs::join(root, "notes.txt"), bytes) && bytes == "keep");
  });

  test("1540: Migration keeps the chosen entry scene and updates only the copy's editor preference", [] {
    ProjectFrames f;
    const auto root = f.add("Older project");
    const std::string chosen = "Assets/Scenes/Z.scene";
    CHECK(save_scene(Scene{}, fs::join(root, "Assets/Scenes/A.scene")));
    CHECK(save_scene(Scene{}, fs::join(root, chosen)));
    std::string error;
    CHECK(project_files::remember(root, fs::join(root, chosen), error));
    project_settings::Store settings;
    CHECK(settings.read(root) && settings.set("preferred_version", "1.2.6") && settings.write(root));
    const auto result = hub::migrate_project(root);
    CHECK(result.error.empty() && !result.project.empty() && !result.backup.empty());
    if (result.project.empty() || result.backup.empty()) return;
    for (const auto &dir : {root, result.backup, result.project}) {
      CHECK(project_files::entry(dir) == fs::join(dir, chosen));
      CHECK(fs::exists(fs::join(dir, "Assets/Scenes/A.scene")));
      project_settings::Store reopened;
      CHECK(reopened.read(dir));
      CHECK(reopened.get("preferred_version") == (dir == result.project ? "1.2.7" : "1.2.6"));
    }
  });

  test("1540: Migration refuses unknown folders, damaged scenes and colliding room names", [] {
    ProjectFrames f;
    const auto root = fs::join(f.base, "Unrecognized");
    CHECK(fs::make_dirs(root));
    auto refuse = [&] {
      const auto result = hub::migrate_project(root);
      CHECK(result.project.empty() && !result.error.empty());
      CHECK(!fs::exists(fs::join(root, "Blendity.project")));
    };
    refuse();
    CHECK(fs::make_dirs(fs::join(root, "Assets/Scenes")));
    const auto entry = fs::join(root, "Assets/Scenes/Hall.scene");
    CHECK(fs::write_file(entry, "broken"));
    refuse();
    std::string bytes;
    CHECK(fs::read_file(entry, bytes) && bytes == "broken");
    CHECK(fs::write_file(entry, "blendity_scene 1\n"));
    refuse();
    CHECK(save_scene(Scene{}, entry));
    Scene other;
    other.name = "Different";
    CHECK(save_scene(other, fs::join(root, "Hall.scene")));
    refuse();
    CHECK(fs::exists(entry) && fs::exists(fs::join(root, "Hall.scene")));
  });

  test("1540: Projects migrates a selected folder and opens only the new copy on request", [] {
    ProjectFrames f;
    f.selection = f.add("Studio");
    CHECK(save_scene(Scene{}, fs::join(f.selection, "Assets/Scenes/Main.scene")));
    f.settle();
    f.click("Migrate to 1.2.7");
    for (int i = 0; i < 1000 && !f.u.button_rects.count("Open Migrated Project"); ++i) {
      f.frame();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(f.picked && !f.shell.target);
    f.click("Open Migrated Project");
    CHECK(f.shell.target && f.shell.target->project != f.selection &&
          !project_files::entry(f.shell.target->project).empty());
  });

  test("1540: A loose scene never adopts a preexisting bake or breaks shared asset paths", [] {
    ProjectFrames f;
    const auto root = f.add("Lighting");
    CHECK(save_scene(Scene{}, fs::join(root, "Hall.scene")));
    CHECK(fs::make_dirs(fs::join(root, "Assets/Scenes/Hall")));
    CHECK(fs::write_file(fs::join(root, "Assets/Scenes/Hall/LightingData.bin"), "another room"));
    const auto conflict = hub::migrate_project(root);
    CHECK(!conflict.error.empty() && conflict.project.empty() && !conflict.backup.empty());
    CHECK(fs::exists(fs::join(conflict.backup, "Assets/Scenes/Hall/LightingData.bin")));
    const auto shared = f.add("Shared");
    CHECK(save_scene(Scene{}, fs::join(shared, "Materials.scene")));
    CHECK(fs::make_dirs(fs::join(shared, "Materials")));
    CHECK(fs::write_file(fs::join(shared, "Materials/brick.mat"), "shared"));
    auto copy = hub::migrate_project(shared);
    CHECK(copy.error.empty() && !copy.project.empty());
    CHECK(fs::exists(fs::join(copy.project, "Materials/brick.mat")));
  });

  test("1702: Create Project fits in the compact Hub and opens from the keyboard", [] {
    ProjectFrames f;
    f.image.resize(480, 680);
    f.settle();
    CHECK(f.u.button_rects.count("Create Project"));
    const Recti create = f.u.button_rects["Create Project"];
    CHECK(create.w >= f.u.font.text_width("Create Project") + f.u.px(8));
    CHECK(create.x >= 0 && create.right() <= f.image.width && create.bottom() <= f.image.height);
    f.u.focus_first_in(create);
    f.frame();
    CHECK(f.u.focus_rect() == create);
    f.key(platform::KEY_ENTER);
    CHECK(f.shell.section == hub::Section::NewProject && !f.shell.target && !f.picked);
  });

  test("1540: Migration refuses linked assets without following them", [] {
    ProjectFrames f;
    const auto root = f.add("Linked");
    CHECK(save_scene(Scene{}, fs::join(root, "Assets/Scenes/Main.scene")));
    std::error_code ec;
    std::filesystem::create_directory_symlink(std::filesystem::u8path(f.base),
                                               std::filesystem::u8path(fs::join(root, "Assets/Outside")), ec);
    if (ec) return;  // Windows may require Developer Mode.
    const auto result = hub::migrate_project(root);
    CHECK(result.project.empty() && result.backup.empty() && !result.error.empty());
    std::filesystem::remove(std::filesystem::u8path(fs::join(root, "Assets/Outside")), ec);
  });
}
