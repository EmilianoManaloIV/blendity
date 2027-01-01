// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_editors.h"
#include "../src/core/hub_templates.h"
#include "../src/core/project_settings.h"
#include "../src/editor/hub_shell.h"
#include "../src/editor/hub_open.h"
#include "../src/editor/hub_newproject.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string_view>
#include <thread>

namespace {

std::string offline_release(const std::string &) { return {}; }

std::string published_release(const std::string &version) {
  if (version != "7.3.1" && version != "1.2.6") return {};
  return R"({"tag_name":"v)" + version +
         R"(","assets":[{"name":"Blendity-Setup-test.exe"},{"name":"Blendity.AppImage"},)"
         R"({"name":"Blendity.dmg"},{"name":"SHA256SUMS.txt"}]})";
}

struct CreationFrames {
  std::string root = std::filesystem::absolute(std::filesystem::u8path(test_dir()) /
      ("creation-" + std::to_string(std::random_device{}()))).generic_u8string();
  std::string prefs = fs::join(root, "preferences");
  std::string project = fs::join(root, "My project");
  std::string previous;
  hub::Shell shell;
  ui::Context u;
  Image image;
  hub::DrawPage draw;

  explicit CreationFrames(hub::ReleaseLookup lookup = offline_release) {
    if (const auto *old = std::getenv("BLENDITY_PREFS_DIR")) previous = old;
    set_env("BLENDITY_PREFS_DIR", prefs);
    draw = hub::creation_page(lookup);
    CHECK(fs::make_dirs(root));
    image.resize(1000, 800);
    u.record_buttons = true;
    u.font.load_system_ui_font(13.0f);
    shell.navigate(hub::Section::NewProject);
    frame();
  }

  ~CreationFrames() {
    draw = {};
    set_env("BLENDITY_PREFS_DIR", previous);
  }

  void frame(std::vector<platform::Event> events = {}) {
    CHECK(shell.frame(u, image, events, draw));
  }

  void drop() {
    platform::Event e;
    e.type = platform::EventType::Drop;
    e.paths = {project};
    frame({e});
  }

  void click(const std::string &label) {
    click_rect(u.button_rects[label]);
  }

  Recti shown(const std::string &label) const {
    for (const auto &control : u.controls)
      if (std::string_view(control.kind) == "combo" && control.label == label) return control.r;
    return {};
  }

  void global_defaults() {
    const auto dir = fs::join(prefs, "Hub/Global");
    project_settings::Store global;
    CHECK(fs::make_dirs(dir) && global.read(dir));
    CHECK(global.set("lighting", "blendity") && global.set("performance", "maximum"));
    CHECK(global.write(dir));
  }

  void click_rect(Recti r) {
    CHECK(r.w > 0 && r.h > 0);
    if (r.empty()) return;
    platform::Event e;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    e.type = platform::EventType::MouseDown;
    frame({e});
    e.type = platform::EventType::MouseUp;
    frame({e});
    frame();
  }

  void wait_for_button(const std::string &name) {
    for (int i = 0; i < 500 && !u.button_rects.count(name); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      frame();
    }
    CHECK(u.button_rects.count(name));
  }

  void installations() {
    shell.navigate(hub::Section::Installations);
    frame();
    for (int i = 0; i < 500 && !u.button_rects.count("Refresh installations"); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      if (!shell.frame(u, image, {}, draw)) break;
    }
    CHECK(u.button_rects.count("Refresh installations"));
    CHECK(u.button_rects.count("View optional libraries on GitHub"));
  }
};

}  // namespace

void test_hub_newproject() {
  test("New Project keeps browsing and cancellation separate from creation and startup", [] {
    CreationFrames f;
    f.drop();
    f.click("Game");
    f.click("Mobile");
    f.click("iOS");
    f.click("Path tracer");
    CHECK(!fs::exists(f.project) && !f.shell.target && !f.shell.result);
    f.click("Cancel");
    CHECK(f.shell.section == hub::Section::Projects);
    CHECK(!fs::exists(f.project) && !f.shell.target && !f.shell.result);
    f.installations();
    f.click("Cancel");
    CHECK(!fs::exists(f.project) && !f.shell.target && !f.shell.result);
  });

  test("An occupied non-project folder keeps its contents and never queues startup", [] {
    CreationFrames f;
    CHECK(fs::make_dirs(f.project));
    const auto file = fs::join(f.project, "notes.txt");
    CHECK(fs::write_file(file, "keep me"));
    f.drop();
    f.click("Create and Open Project");
    std::string bytes;
    CHECK(fs::read_file(file, bytes) && bytes == "keep me");
    CHECK(!fs::exists(fs::join(f.project, "Blendity.project")));
    CHECK(!f.shell.target && !f.shell.result);
  });

  test("New Project opens only after saving template, platform and rendering choices once", [] {
    CreationFrames f;
    f.shell.request.scale = 1.25f;
    f.drop();
    f.click("Mobile");
    f.click("Web");
    f.click("Path tracer");
    f.click("Create and Open Project");
    CHECK(f.shell.target && f.shell.target->project == f.project && f.shell.target->scene.empty());
    CHECK(f.shell.target && f.shell.target->scale == 1.25f && !f.shell.result);
    project_settings::Store saved;
    CHECK(saved.read(f.project));
    CHECK(saved.get("template") == "mobile" && saved.get("target_platform") == "web");
    CHECK(saved.get("renderer") == "path_tracer" && saved.get("lighting") == "engine");
    const auto before = saved.save();
    f.shell.target.reset();
    f.drop();
    f.click("Studio");
    f.click("Create and Open Project");
    CHECK(!f.shell.target && !f.shell.result);
    CHECK(saved.read(f.project) && saved.save() == before);
  });

  test("Mobile template and Mobile target save independent project settings", [] {
    for (bool use_template : {true, false}) {
      CreationFrames f;
      f.drop();
      if (use_template) {
        f.click("Mobile");
      } else {
        f.click("Game");
        f.click("Mobile target");
      }
      CHECK(!f.shell.target && !fs::exists(f.project));
      f.click("Create and Open Project");
      project_settings::Store saved;
      CHECK(f.shell.target && f.shell.target->project == f.project);
      CHECK(saved.read(f.project));
      CHECK(saved.get("template") == (use_template ? "mobile" : "game"));
      CHECK(saved.get("target_platform") == (use_template ? "android" : "mobile"));
      CHECK(saved.get("lighting") == (use_template ? "engine" : "hybrid"));
      CHECK(saved.get("performance") == (use_template ? "efficient" : "balanced"));
    }
  });

  test("Mobile previews Global lighting and performance and saves both displayed choices", [] {
    CreationFrames f;
    f.shell.navigate(hub::Section::Settings);
    f.frame();
    f.global_defaults();
    f.shell.navigate(hub::Section::NewProject);
    f.drop();
    f.click("Mobile");
    CHECK(!f.shown("Lighting  blendity (Global)").empty());
    CHECK(!f.shown("Performance  maximum (Global)").empty());
    CHECK(!fs::exists(f.project) && !f.shell.target);
    f.click("Create and Open Project");
    project_settings::Store saved;
    CHECK(f.shell.target && saved.read(f.project));
    CHECK(saved.get("template") == "mobile" && saved.get("lighting") == "blendity");
    CHECK(saved.get("performance") == "maximum");
  });

  test("Changed defaults require review and a template selection affects only this project", [] {
    CreationFrames f;
    f.drop();
    f.click("Mobile");
    f.click("Web");
    f.click("Path tracer");
    f.global_defaults();
    f.click("Create and Open Project");
    CHECK(!fs::exists(f.project) && !f.shell.target && !f.shell.result);
    f.click_rect(f.shown("Lighting  blendity (Global)"));
    f.click("menu:Lighting  engine (Template)");
    f.click("Mobile");
    CHECK(!f.shown("Lighting  engine (Template)").empty());
    CHECK(!f.shown("Performance  maximum (Global)").empty());
    f.click("Create and Open Project");
    project_settings::Store saved, global;
    CHECK(f.shell.target && saved.read(f.project));
    CHECK(saved.get("lighting") == "engine" && saved.get("performance") == "maximum");
    CHECK(saved.get("target_platform") == "web" && saved.get("renderer") == "path_tracer");
    CHECK(global.read(fs::join(f.prefs, "Hub/Global")) && global.get("lighting") == "blendity");
  });

  test("A direct scene prompt offers the original release only when its installer is listed", [] {
    for (auto lookup : {published_release, offline_release}) {
      CreationFrames f(lookup);
      std::string error;
      CHECK(hub_templates::create(f.project, hub_templates::defaults(hub_templates::templates[0]), true, error)
            == hub_templates::Result::Created);
      project_settings::Store saved;
      CHECK(saved.read(f.project) && saved.set("preferred_version", "7.3.1") && saved.write(f.project));
      const auto before = saved.save();
      const auto scene = fs::join(f.project, "Assets/Scenes/Room.scene");
      CHECK(fs::write_file(scene, "blendity_scene 1\n"));
      f.shell.target = startup::Request{{}, scene};
      f.shell.resolve(startup::dispatch_installed(*f.shell.target, {}, nullptr, false));
      CHECK(f.shell.section == hub::Section::Installations);
      std::error_code ec;
      CHECK(std::filesystem::equivalent(std::filesystem::u8path(f.shell.request.scene),
                                        std::filesystem::u8path(scene), ec));
      f.frame();
      const bool listed = lookup == published_release;
      f.wait_for_button(listed ? "View Blendity 7.3.1 release" : "Retry release check");
      CHECK(!f.u.button_rects.count(listed ? "Retry release check" : "View Blendity 7.3.1 release"));
      f.click("Cancel");
      CHECK(!f.shell.target && !f.shell.result && saved.read(f.project) && saved.save() == before);
    }
  });

  test("Installations hides an incompatible original and still offers a compatible patch", [] {
    CreationFrames f(published_release);
    std::string error;
    CHECK(hub_templates::create(f.project, hub_templates::defaults(hub_templates::templates[0]), true, error)
          == hub_templates::Result::Created);
    project_settings::Store settings;
    CHECK(settings.read(f.project) && settings.set("preferred_version", "1.2.6") && settings.write(f.project));
    const auto editor = fs::join(f.root, "compatible");
    CHECK(fs::make_dirs(editor));
#ifdef _WIN32
    CHECK(fs::write_file(fs::join(editor, "Blendity.exe"), "fixture"));
#else
    CHECK(fs::write_file(fs::join(editor, "Blendity"), "fixture"));
#endif
    CHECK(hub_editors::register_editor(f.prefs, "1.2.99", editor, error));
    f.shell.request = {f.project, {}};
    f.installations();
    CHECK(!f.u.button_rects.count("View Blendity 1.2.6 release"));
    CHECK(!f.u.button_rects.count("Retry release check"));
    f.click("Choose Blendity 1.2.99    No optional libraries");
    CHECK(f.u.button_rects.count("Back up before upgrading"));
    f.click("Cancel");
    CHECK(!f.shell.target && settings.read(f.project) && settings.get("preferred_version") == "1.2.6");
  });

  test("Installations preserves the requested scene and remembers only a confirmed compatible version", [] {
    CreationFrames f;
    std::string error;
    CHECK(hub_templates::create(f.project, hub_templates::defaults(hub_templates::templates[0]), true, error)
          == hub_templates::Result::Created);
    project_settings::Store saved;
    CHECK(saved.read(f.project) && saved.set("preferred_version", "7.3.1") && saved.write(f.project));
    const auto editor = fs::join(f.root, "editor");
    CHECK(fs::make_dirs(editor));
#ifdef _WIN32
    CHECK(fs::write_file(fs::join(editor, "Blendity.exe"), "fixture"));
#else
    CHECK(fs::write_file(fs::join(editor, "Blendity"), "fixture"));
#endif
    CHECK(fs::write_file(fs::join(editor, launch::full_program_name()), "optional library fixture"));
    CHECK(hub_editors::register_editor(f.prefs, "7.3.2", editor, error));
    f.shell.request = {f.project, fs::join(f.project, "Assets/Scenes/Room.scene"), 1.5f};
    CHECK(fs::write_file(f.shell.request.scene, "blendity_scene 1\n"));
    f.installations();
    f.click("Choose Blendity 7.3.2    Bundled libraries");
    CHECK(f.u.button_rects.count("Back up before upgrading"));
    f.click("Back up before upgrading");
    for (int i = 0; i < 500 && !f.u.button_rects.count("Remember and open"); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      if (!f.shell.frame(f.u, f.image, {}, f.draw)) break;
    }
    CHECK(f.u.button_rects.count("Remember and open"));
    CHECK(fs::exists(f.project + ".backup-1/project/Blendity.project"));
    CHECK(fs::exists(f.project + ".backup-1/sha256"));
    f.click("Cancel");
    CHECK(saved.read(f.project) && saved.get("preferred_version") == "7.3.1");
    CHECK(!f.shell.target && !f.shell.result);
    f.installations();
    f.click("Choose Blendity 7.3.2    Bundled libraries");
    f.click("Skip backup, remember and open");
    CHECK(saved.read(f.project) && saved.get("preferred_version") == "7.3.2");
    CHECK(f.shell.target && f.shell.target->scene == f.shell.request.scene &&
          f.shell.target->project == f.project && f.shell.target->scale == 1.5f);
  });

  test("Installations rejects changed setup files and registers only the verified private copy", [] {
    CreationFrames f;
#ifdef _WIN32
    const std::string name = "Blendity-Setup-Windows.exe", launcher = "Blendity.exe";
#elif defined(__APPLE__)
    const std::string name = "Blendity-macos.dmg", launcher = "Blendity";
#else
    const std::string name = "Blendity-linux-x86_64.AppImage", launcher = "Blendity";
#endif
    hub_install::Package package{f.prefs, "7.4.1", fs::join(f.root, name), net::sha256("verified") + "  " + name, 1};
    RevisionJournal journal(hub_install::install_stream(f.prefs));
    std::string error, staged;
    int calls = 0;
    const auto adapter = [&](const hub_install::Package &copy, std::string &dir, std::string &) {
      ++calls;
      staged = copy.path;
      CHECK(staged != package.path && net::sha256_file(staged) == net::sha256("verified"));
      dir = fs::join(f.root, "installed");
      return fs::make_dirs(dir) && fs::write_file(fs::join(dir, launcher), "launcher");
    };
    CHECK(fs::write_file(package.path, "changed"));
    CHECK(!hub::install_local_editor(journal, package, adapter, error));
    CHECK(!error.empty() && calls == 0 && hub_editors::discover(f.prefs).empty());
    CHECK(fs::write_file(package.path, "verified"));
    CHECK(hub::install_local_editor(journal, package, adapter, error));
    CHECK(calls == 1 && !fs::exists(staged) && fs::exists(package.path));
    CHECK(hub_editors::discover(f.prefs).size() == 1);
    CHECK(!f.shell.target && !f.shell.result);
  });

  test("Restoring an upgrade backup requires confirmation and opens only the separate copy", [] {
    CreationFrames f;
    std::string backup, error;
    CHECK(hub_templates::create(f.project, hub_templates::defaults(hub_templates::templates[1]), true, error)
          == hub_templates::Result::Created);
    CHECK(hub_install::prepare_upgrade(f.project, hub_install::Backup::Copy, backup, error));
    CHECK(fs::write_file(fs::join(f.project, "later.txt"), "later"));
    f.installations();
    platform::Event drop;
    drop.type = platform::EventType::Drop;
    drop.paths = {backup};
    f.frame({drop});
    f.click("Cancel");
    CHECK(!fs::exists(backup + ".restored-1") && !f.shell.target);
    f.frame({drop});
    f.click("Restore a copy");
    for (int i = 0; i < 500 && !f.u.button_rects.count("Open restored project"); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      if (!f.shell.frame(f.u, f.image, {}, f.draw)) break;
    }
    CHECK(!f.shell.target && !f.shell.result);
    f.click("Open restored project");
    CHECK(f.shell.target && f.shell.target->project == backup + ".restored-1");
    CHECK(fs::exists(fs::join(f.project, "later.txt")) && !fs::exists(backup + ".restored-1/later.txt"));
  });

  test("Disabling downloaded libraries preserves the archive contents and installed editor", [] {
    CreationFrames f;
    const auto editor = fs::join(f.root, "lite");
    const auto cache = fs::join(f.prefs, "libs/v7.5.2");
    CHECK(fs::make_dirs(editor) && fs::make_dirs(cache));
#ifdef _WIN32
    const auto exe = fs::join(editor, "Blendity.exe");
#else
    const auto exe = fs::join(editor, "Blendity");
#endif
    CHECK(fs::write_file(exe, "launcher"));
    CHECK(fs::write_file(fs::join(cache, launch::full_program_name()), "full"));
    std::string error;
    CHECK(hub_editors::register_editor(f.prefs, "7.5.2", editor, error));
    // macOS temporary directories can reach the same folder through /var or /private/var.
    std::string alias = fs::join(f.root, "./preferences");
#ifndef _WIN32
    alias = fs::join(f.root, "prefs-alias");
    std::filesystem::create_directory_symlink(std::filesystem::u8path(f.prefs), std::filesystem::u8path(alias));
#endif
    set_env("BLENDITY_PREFS_DIR", alias);
    const auto editors = hub_editors::discover();
    const auto expected = fs::join(fs::normalize(cache), launch::full_program_name());
    CHECK(std::any_of(editors.begin(), editors.end(), [&](const hub_editors::Editor &item) {
      return item.version == "7.5.2" && item.downloaded_full == expected;
    }));
    f.installations();
    f.click("Disable downloaded libraries for 7.5.2");
    f.click("Cancel");
    CHECK(fs::exists(cache));
    f.click("Disable downloaded libraries for 7.5.2");
    f.click("Disable libraries");
    f.installations();
    CHECK(!fs::exists(cache) && fs::exists(exe));
    bool retained = false;
    for (const auto &entry : std::filesystem::directory_iterator(std::filesystem::u8path(f.prefs) / "libs"))
      if (entry.path().filename().u8string().find("v7.5.2.disabled-") == 0)
        retained = net::sha256_file((entry.path() / launch::full_program_name()).u8string()) == net::sha256("full");
    CHECK(retained && !f.shell.target && !f.shell.result);
  });
}
