// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_projects.h"
#include "../src/core/hub_recovery.h"
#include "../src/core/project_files.h"
#include "../src/core/project_settings.h"
#include "../src/editor/hub_open.h"
#include "../src/editor/hub_projects.h"
#include "../src/scene/git_partial.h"

#include <thread>

namespace {
namespace disk = std::filesystem;
namespace pg = bl::project_git;
using Op = pg::Operation;

struct ArtistProject {
  std::string base = disk::absolute(disk::u8path(test_run_dir(test_dir(), test_run_stamp(), 1533))).generic_u8string();
  std::string root = base + "/Room project", loose = base + "/Stair hall.scene";
  std::string prefs = base + "/prefs", path, original;
  std::string previous = std::getenv("BLENDITY_PROJECT"), previous_root = asset_root();
  std::string old_prefs = std::getenv("BLENDITY_PREFS_DIR");
  uint64_t id = 0;
  hub::Shell shell;
  std::vector<hub_editors::Editor> editors;

  ArtistProject() {
    std::string error;
    set_env("BLENDITY_PREFS_DIR", prefs);
    CHECK(project_files::create(root, error));
    Scene scene;
    auto *stairs = scene.create("Staircase");
    id = stairs->id;
    stairs->add<ColliderComponent>()->size.x = 1;
    stairs->add<Light>()->intensity = 2;
    original = save_scene_text(scene, true);
    CHECK(fs::write_file(loose, original));
    const auto exe = base + "/Installed editor";
    CHECK(fs::write_file(exe, "installed"));
    editors.push_back({"1.2.7", exe, {}, {}, true});
  }

  ~ArtistProject() {
    set_env("BLENDITY_PREFS_DIR", old_prefs);
    set_env("BLENDITY_PROJECT", previous);
    set_asset_root(previous_root);
  }

  void dispatch(startup::Request request) {
    shell.target = request;
    shell.resolve(startup::dispatch_installed(request, editors, nullptr, false));
  }

  bool click_projects(const char *label) {
    ui::Context u;
    Image image;
    image.resize(1100, 900);
    u.record_buttons = true;
    u.font.load_system_ui_font(13.0f);
    auto projects = hub::projects_in(prefs, [&](platform::Window *, std::string &folder) {
      folder = root;
      return true;
    });
    auto recovery = hub::recovery_page();
    auto draw = [&](hub::Page &page) {
      if (page.section == hub::Section::Projects) projects(page);
      if (page.section == hub::Section::Recovery) recovery(page);
    };
    auto click = [&](const char *name) {
      // Inspection and import run on the recovery page's worker.
      for (int i = 0; i < 1000; ++i) {
        u.button_rects.clear();
        if (!shell.frame(u, image, {}, draw)) return false;
        if (u.button_rects.count(name)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      if (!u.button_rects.count(name)) {
        std::printf("Hub action unavailable: %s\n", name);
        return false;
      }
      const auto r = u.button_rects[name];
      platform::Event event;
      event.x = r.x + r.w / 2;
      event.y = r.y + r.h / 2;
      for (auto type : {platform::EventType::MouseDown, platform::EventType::MouseUp}) {
        event.type = type;
        shell.frame(u, image, {event}, draw);
      }
      return true;
    };
    if (!click(label)) return false;
    if (shell.section != hub::Section::Recovery) return shell.target.has_value();
    // Route a loose scene through the same prompt as a direct file launch.
    dispatch({{}, loose});
    if (shell.request.scene.empty() || shell.result) return false;
    return click("Use this project") && click("Import into existing project") &&
           click("Open recovered project") && shell.target.has_value();
  }

  bool recover() {
    CHECK(shell.section == hub::Section::Projects);
    const auto existing = root + "/Assets/Scenes/Stair hall.scene";
    CHECK(fs::write_file(existing, original));
    CHECK(hub_projects::remember(prefs, root));
    if (!click_projects("Recovery")) return false;
    dispatch(*shell.target);
    CHECK(shell.result && shell.result->action == startup::Action::Open);
    if (!shell.result) return false;
    root = shell.result->project;
    path = disk::relative(disk::u8path(shell.result->scene), disk::u8path(root)).generic_u8string();
    if (path == "Assets/Scenes/Stair hall.scene" || path.rfind("Assets/Scenes/", 0) != 0) return false;
    set_env("BLENDITY_PROJECT", root);
    set_asset_root(root);
    return true;
  }

  pg::Request request(Op operation) const {
    pg::Request q;
    q.root = disk::u8path(root);
    q.editor_ready = true;
    if (operation != Op::Init) {
      const auto status = pg::execute(q);
      CHECK(status.ok && !status.has_origin);
      q.snapshot = status.snapshot;
      q.path = path;
      q.paths = {path};
    }
    q.operation = operation;
    q.author_name = "Offline Artist";
    q.author_email = "artist@example.invalid";
    return q;
  }

  pg::Result run(Op operation, const std::string &message = {}, bool staged = false) const {
    auto q = request(operation);
    q.message = message;
    q.staged = staged;
    auto r = pg::execute(q);
    if (!r.ok) std::printf("Artist Git operation failed: %s\n", r.error.c_str());
    CHECK(r.ok);
    return r;
  }

  bool open(const std::string &file, float size, float light, bool edit = false) const {
    auto editor = std::make_unique<Editor>();
    editor->init_headless(800, 600);
    if (!editor->open_scene_for_test(file)) return false;
    auto *stairs = editor->scene().find(id);
    if (!stairs || stairs->name != "Staircase") return false;
    auto *box = stairs->get<ColliderComponent>();
    auto *lamp = stairs->get<Light>();
    if (!box || !lamp || box->size.x != size || lamp->intensity != light) return false;
    if (!edit) return true;
    box->size.x = 3;
    lamp->intensity = 7;
    return project_files::replace_scene(file, save_scene_text(editor->scene(), true));
  }
};

void commit_collider(ArtistProject &p) {
  if (!p.run(Op::Init).ok || !p.run(Op::Stage).ok || !p.run(Op::Commit, "Recovered room").ok) return;
  const auto file = p.shell.result->scene;
  CHECK(p.open(file, 1, 2, true));
  const auto work = p.run(Op::Diff);
  const auto &index = work.local.bytes, &saved = work.incoming.bytes;
  CHECK(index == p.original && saved != index);
  const auto diff = scene_git_diff::compare(index, index, saved);
  CHECK(diff.error.empty() && diff.unstaged.size() == 2);
  std::vector<scene_git_diff::Change> selected;
  for (const auto &row : diff.unstaged)
    if (row.object_id == p.id && row.component == "Collider") selected.push_back(row);
  CHECK(selected.size() == 1);
  const auto review = git_dependencies::review(index, saved, selected);
  CHECK(review.ready());
  if (!review.ready()) return;
  auto staged = git_partial::stage(p.request(Op::Stage), index, saved, selected);
  if (!staged.ok) std::printf("Partial staging failed: %s\n", staged.error.c_str());
  CHECK(staged.ok);
  if (!staged.ok) return;
  const auto preview = p.run(Op::Diff, {}, true);
  CHECK(preview.local.bytes == index && preview.incoming.bytes != saved);
  if (!p.run(Op::Commit, "Resize only the stair collider").ok) return;
  const auto committed = p.run(Op::Diff, {}, true);
  CHECK(committed.local.present && committed.local.oid != preview.local.oid);
  Scene expected;
  std::string error;
  CHECK(load_scene_text(p.original, expected, error));
  auto *stairs = expected.find(p.id);
  CHECK(stairs && stairs->get<ColliderComponent>());
  if (!stairs || !stairs->get<ColliderComponent>()) return;
  stairs->get<ColliderComponent>()->size.x = 3;
  CHECK(committed.local.bytes == save_scene_text(expected, true));
  CHECK(committed.local.oid == preview.incoming.oid && committed.local.oid == committed.incoming.oid);
  const auto remaining = p.run(Op::Diff);
  CHECK(remaining.incoming.bytes == saved);
  const auto changes = scene_git_diff::compare(index, committed.local.bytes, remaining.incoming.bytes);
  CHECK(changes.error.empty());
  CHECK(changes.staged.size() == 1 && changes.staged.front().component == "Collider");
  CHECK(changes.unstaged.size() == 1 && changes.unstaged.front().component == "Light");
  const auto copy = p.root + "/Assets/Scenes/From HEAD.scene";
  CHECK(fs::write_file(copy, committed.local.bytes));
  CHECK(p.open(copy, 3, 2));
  CHECK(p.open(file, 3, 7));
  std::string bytes;
  CHECK(fs::read_file(p.loose, bytes) && bytes == p.original);
  CHECK(fs::read_file(file, bytes) && bytes == saved);
  CHECK(fs::read_file(p.root + "/Assets/Scenes/Stair hall.scene", bytes) && bytes == p.original);
}
}  // namespace

void run_artist_flow127_tests() {
  test("Artist offline recovery commits only the collider and reopens local lighting", [] {
    ArtistProject p;
    const bool opened = p.recover();
    CHECK(opened);
    if (opened) commit_collider(p);
  });

  test("Artist import refuses a changed loose scene without replacing existing work", [] {
    ArtistProject p;
    const auto existing = p.root + "/Assets/Scenes/Stair hall.scene";
    CHECK(fs::write_file(existing, p.original));
    const auto report = hub_recovery::inspect(p.loose, p.prefs);
    CHECK(report.error.empty());
    CHECK(fs::write_file(p.loose, p.original + "\n"));
    auto result = hub_recovery::recover(report, hub_recovery::Action::Import, p.root);
    CHECK(!result.error.empty() && result.scene.empty());
    std::string bytes;
    CHECK(fs::read_file(existing, bytes) && bytes == p.original);
    CHECK(fs::read_file(p.loose, bytes) && bytes == p.original + "\n");
    const auto scenes = disk::u8path(existing).parent_path();
    CHECK(std::distance(disk::directory_iterator(scenes), disk::directory_iterator{}) == 1);
  });

  test("Artist opening a folder with a missing editor stays in Installations", [] {
    ArtistProject p;
    project_settings::Store settings;
    CHECK(settings.read(p.root) && settings.set("preferred_version", "1.2.6") && settings.write(p.root));
    std::string before, after;
    CHECK(project_files::read_artist_settings(p.root, before));
    CHECK(p.click_projects("Open Folder"));
    CHECK(p.shell.target && p.shell.target->project == p.root);
    if (!p.shell.target) return;
    p.dispatch(*p.shell.target);
    CHECK(!p.shell.result && p.shell.section == hub::Section::Installations);
    CHECK(project_files::read_artist_settings(p.root, after) && before == after);
  });
}
