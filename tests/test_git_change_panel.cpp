// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/version_control.h"
#include "../src/scene/colliders.h"

namespace {
namespace panel = bl::git_change_panel;
namespace git = bl::project_git;

struct ChangeFixture {
  std::string index, saved;
  std::vector<git::Request> writes;
  Editor editor;

  ChangeFixture() {
    editor.init_headless(1200, 1150);
    editor.record_buttons_for_test(true);
    state().verified_account = git::VerifiedAccount{"artist", 17, "Artist"};
    state().git_execute = [this](const git::Request &q, const std::atomic<bool> *) {
      git::Result result;
      result.ok = result.has_repository = true;
      result.snapshot = "review";
      result.branch = "studio";
      result.repository_author.name = "Studio";
      result.entries = {{' ', 'M', "Art/Room.scene"}, {'?', '?', "Art/Wall.txt"}};
      if (q.operation == git::Operation::Diff) {
        result.local = {true, index};
        result.incoming = {true, q.staged ? index : saved};
      } else if (q.operation != git::Operation::Status) {
        writes.push_back(q);
        result.ok = false;
        result.error = "Index changed.";
      }
      return result;
    };
    editor.command(strprintf("layout L(%d:0)", static_cast<int>(WindowKind::VersionControl)));
    settle();
  }

  VersionControlState &state() { return editor.version_control_for_test(); }

  void settle() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      editor.step_frame_headless();
      if (!state().busy()) { editor.step_frame_headless(); return; }
      std::this_thread::yield();
    } while (std::chrono::steady_clock::now() < deadline);
    CHECK(!state().busy());
  }

  bool click(const std::string &name) {
    Recti rect;
    const bool found = editor.button_rect_for_test(name, rect);
    CHECK(found);
    if (!found) return false;
    r34_click(editor, rect.x + rect.w / 2, rect.y + rect.h / 2);
    settle();
    return true;
  }
};
}  // namespace

void run_git_change_panel_tests() {
  test("Project Git selects only unstaged project children and shows partial folders", [] {
    panel::Panel view;
    view.files({{' ', 'M', "App/Art/a"}, {'M', 'M', "App/Art/b"}, {'?', '?', "App/Artist/c"},
                {'M', ' ', "App/staged"}, {'U', 'U', "App/conflict"}, {' ', 'M', "App2/outside"}}, "App");
    CHECK(view.paths.size() == 3);
    auto &tree = view.tree;
    CHECK(tree.rows.size() == 6);
    if (tree.rows.size() != 6) return;
    view.toggle(tree.rows[2]);
    CHECK(tree.caption(tree.rows[1]) == "[-] Partial Folder  App/Art/");
    view.toggle(tree.rows[1]);
    CHECK((view.selected_files() == std::vector<std::string>{"App/Art/a", "App/Art/b"}));
    CHECK(tree.caption(tree.rows[0]) == "[-] Partial Project");
    view.toggle(tree.rows[0]);
    CHECK(view.selected_files() == view.paths);
    view.toggle(tree.rows[0]);
    CHECK(view.selected_files().empty());
  });

  test("Staged folders include both sides of edits and exclude ignored, conflicting and outside files", [] {
    panel::Panel view;
    view.files({{'A', ' ', "App/Art/a"}, {'M', 'M', "App/Art/b"}, {'D', ' ', "App/Art/c"},
                {'A', ' ', "App/Art/cache"}, {'?', '?', "App/Art/new"}, {'U', 'U', "App/conflict"},
                {'A', ' ', "App2/outside"}, {'A', ' ', "App/Artist/sibling"}}, "App",
               git::Operation::Unstage, {"App/Art/cache"});
    CHECK(view.paths.size() == 4);
    if (view.tree.rows.size() < 3) return;
    view.toggle(view.tree.rows[1]);
    CHECK((view.selected_files() == std::vector<std::string>{"App/Art/a", "App/Art/b", "App/Art/c"}));
    view.toggle(view.tree.rows[2]);
    CHECK(view.tree.caption(view.tree.rows[1]) == "[-] Partial Folder  App/Art/");
  });

  test("Project Git stages eligible files and unstages only the reviewed folder or project", [] {
    namespace disk = std::filesystem;
    const auto root = disk::absolute(disk::u8path(test_dir())) /
                      ("git-picker-" + std::to_string(test_run_stamp()));
    disk::create_directories(root / "Art");
    disk::create_directories(root / "Other");
    git::Request q;
    q.root = root;
    q.operation = git::Operation::Init;
    const auto initialized = git::execute(q);
    CHECK(initialized.ok);
    if (!initialized.ok) return;
    std::ofstream(root / "Art/tracked.tmp") << "earlier";
    q.operation = git::Operation::Status;
    q.snapshot = git::execute(q).snapshot;
    q.operation = git::Operation::Stage;
    q.paths = {"Art/tracked.tmp"};
    CHECK(git::execute(q).ok);
    std::ofstream(root / "Art/tracked.tmp") << "later";
    std::ofstream(root / ".gitignore") << "*.tmp\n";
    for (const auto *name : {"Art/a", "Art/b", "Other/c"}) std::ofstream(root / name) << name;

    ChangeFixture f;
    auto &s = f.state();
    s.git_execute = [root](git::Request request, const std::atomic<bool> *cancel) {
      request.root = root;
      return RepositorySession::dispatch_git(request, cancel);
    };
    if (!f.click("Refresh status") || !f.click("Select project files")) return;
    const std::vector<std::string> eligible{".gitignore", "Art/a", "Art/b", "Other/c"};
    CHECK(s.ignored_paths.count("Art/tracked.tmp") == 1);
    CHECK(s.changes_panel.paths == eligible);
    if (!f.click("[ ] Project") || !f.click("Stage chosen files")) return;
    CHECK(s.pending && s.pending->operation == git::Operation::Stage && s.pending->paths == eligible);
    if (!f.click("Confirm operation") || !f.click("Select staged files")) return;
    CHECK(s.changes_panel.paths == eligible);
    if (!f.click("[ ] Folder  Art/") || !f.click("Unstage chosen files")) return;
    const std::vector<std::string> art{"Art/a", "Art/b"};
    CHECK(s.pending && s.pending->operation == git::Operation::Unstage && s.pending->paths == art);
    CHECK(s.commit_files == art);
    if (!f.click("Cancel confirmation") || !f.click("Unstage chosen files") || !f.click("Confirm operation")) return;
    CHECK(s.staged.size() == 3);
    std::ifstream sibling(root / "Other/c");
    std::string original;
    std::getline(sibling, original);
    CHECK(original == "Other/c");
    sibling.close();
    if (!f.click("Select staged files")) return;
    CHECK((s.changes_panel.paths == std::vector<std::string>{".gitignore", "Other/c"}));
    if (!f.click("[ ] File  Other/c") || !f.click("Unstage chosen files")) return;
    CHECK(s.pending && s.pending->paths == std::vector<std::string>{"Other/c"});
    if (!f.click("Cancel confirmation") || !f.click("[-] Partial Project") ||
        !f.click("Unstage chosen files") || !f.click("Confirm operation")) return;
    CHECK(s.staged.size() == 1 && s.entries[s.staged.front()].path == "Art/tracked.tmp");
    if (!f.click("Select project files") || !f.click("[ ] Folder  Art/") ||
        !f.click("Stage chosen files")) return;
    CHECK(s.pending && s.pending->paths == art);
    std::ofstream(root / "Other/c") << "changed after review";
    if (!f.click("Confirm operation")) return;
    CHECK(s.notice.find("Refresh status") != std::string::npos);
    CHECK(s.staged.size() == 1 && s.entries[s.staged.front()].path == "Art/tracked.tmp");
    for (const auto *name : {"Art/a", "Art/b", "Other/c", "Art/tracked.tmp"}) {
      std::ifstream file(root / name);
      std::string bytes;
      std::getline(file, bytes);
      if (std::string(name) == "Other/c") CHECK(bytes == "changed after review");
      else CHECK(bytes == (std::string(name) == "Art/tracked.tmp" ? "later" : name));
    }
  });

  test("Project Git exposes keyboard stops, confirms exact files and recovers from staging failure", [] {
    ChangeFixture f;
    auto &s = f.state();
    CHECK(s.branch == "studio" && s.entries.size() == 2);
    Recti branch, author, account, changes;
    CHECK(f.editor.button_rect_for_test("Branch  studio", branch));
    CHECK(f.editor.button_rect_for_test("vcs:summary:Author  Studio <17+artist@users.noreply.github.com>", author));
    CHECK(f.editor.button_rect_for_test("vcs:summary:Push account  artist", account));
    CHECK(f.editor.button_rect_for_test("vcs:summary:2 changes  /  0 staged  /  2 unstaged", changes));
    CHECK(branch.y < author.y && author.y < account.y && account.y < changes.y && changes.y < 1150);
    CHECK(s.repository_author.name == "Studio" && s.verified_account && s.verified_account->login == "artist");
    if (!f.click("Select project files")) return;
    const auto &controls = f.editor.ui_for_test().controls;
    CHECK(std::any_of(controls.begin(), controls.end(), [](const auto &c) {
      return c.tab_stop && c.label == "[ ] Folder  Art/";
    }));
    if (!f.click("[ ] File  Art/Wall.txt") || !f.click("Stage chosen files")) return;
    CHECK(f.writes.empty() && s.pending && s.pending->paths == std::vector<std::string>{"Art/Wall.txt"});
    if (!f.click("Confirm operation")) return;
    CHECK(f.writes.size() == 1 && f.writes.front().editor_ready && f.writes.front().confirmed);
    CHECK(s.notice.find("Refresh status") != std::string::npos && s.notice.find("Index changed") != std::string::npos);
    CHECK(s.changes_panel.tree.rows.empty() && !s.pending);
    if (!f.click("Refresh status") || !f.click("Select project files")) return;
    CHECK(s.changes_panel.selected_files().empty() && f.writes.size() == 1);
  });

  test("Project Git lets the keyboard select a whole folder without staging it", [] {
    ChangeFixture f;
    if (!f.click("Select project files")) return;
    Recti folder;
    if (!f.editor.button_rect_for_test("[ ] Folder  Art/", folder)) {
      CHECK(false);
      return;
    }
    platform::Event e;
    e.x = folder.x + folder.w / 2;
    e.y = folder.y + folder.h / 2;
    e.type = platform::EventType::MouseMove;
    f.editor.step_frame_headless({e});
    const auto press = [&](int key) {
      e.key = key;
      e.type = platform::EventType::KeyDown;
      f.editor.step_frame_headless({e});
      e.type = platform::EventType::KeyUp;
      f.editor.step_frame_headless({e});
    };
    press(platform::KEY_F6);
    const auto stops = f.editor.ui_for_test().controls.size();
    for (size_t i = 0; i <= stops; ++i) {
      const auto focused = f.editor.ui_for_test().focus_rect_for_test();
      if (focused.x == folder.x && focused.y == folder.y) {
        press(platform::KEY_SPACE);
        const auto &view = f.state().changes_panel;
        CHECK(view.paths.size() == 2 && view.selected_files() == view.paths);
        CHECK(!f.state().pending && f.writes.empty());
        return;
      }
      press(platform::KEY_TAB);
    }
    CHECK(false);  // The labeled folder must be reachable from the panel's first stop.
  });

  test("Project Git shows staged colliders read only with and without saved lighting edits", [] {
    for (bool mixed : {false, true}) {
      ChangeFixture f;
      Scene scene;
      auto *stairs = scene.create("Stairs");
      auto *box = stairs->add<ColliderComponent>();
      auto *lamp = stairs->add<Light>();
      const auto head = save_scene_text(scene, true);
      box->size.x = 3;
      f.index = save_scene_text(scene, true);
      if (mixed) lamp->intensity = 5;
      f.saved = save_scene_text(scene, true);
      auto &state = f.state();
      state.git_execute = [run = state.git_execute, head, mixed](const git::Request &q, const std::atomic<bool> *cancel) {
        auto result = run(q, cancel);
        if (q.operation == git::Operation::Status)
          result.entries = {{'M', mixed ? 'M' : ' ', "Art/Room.scene"}};
        if (q.operation == git::Operation::Diff && q.staged) result.local = {true, head};
        return result;
      };
      if (!f.click("Refresh status") || !f.click(mixed ? "MM  Art/Room.scene" : "M   Art/Room.scene") ||
          !f.click("Choose scene components")) return;
      auto &view = state.changes_panel;
      CHECK(view.scene && view.scene->staged.size() == 1 && !view.tree.rows.empty());
      if (!view.scene || view.tree.rows.empty()) return;
      const auto id = std::to_string(stairs->id);
      const auto &row = view.tree.rows.front();
      CHECK(view.tree.caption(row) == "Staged (read only)  Edit Stairs #" + id + " / Collider");
      CHECK(row.first == row.end);
      view.toggle(row);
      CHECK(view.selected_changes().empty());
      CHECK(view.tree.checked.size() == (mixed ? 1u : 0u));
      if (mixed) {
        if (!f.click("[ ] Edit Stairs #" + id + " / Light")) return;
        const auto selected = view.selected_changes();
        CHECK(selected.size() == 1 && selected.front().component == "Light");
      } else {
        Recti rect;
        CHECK(!f.editor.button_rect_for_test("Stage reviewed components", rect));
        CHECK(!f.editor.button_rect_for_test("Review dependencies", rect));
      }
      CHECK(!state.pending && f.writes.empty());
    }
  });

  test("Project Git previews a parent dependency without including unrelated lighting", [] {
    ChangeFixture f;
    Scene scene;
    auto *parent = scene.create("Room");
    auto *stairs = scene.create("Stairs", parent);
    auto *box = stairs->add<ColliderComponent>();
    auto *lamp = stairs->add<Light>();
    f.index = save_scene_text(scene);
    parent->set_local_position({1, 2, 3});
    box->size.x = 4;
    lamp->intensity = 17;
    f.saved = save_scene_text(scene);
    if (!f.click(" M  Art/Room.scene") || !f.click("Choose scene components")) return;
    const auto id = std::to_string(stairs->id);
    if (!f.click("[ ] Edit Stairs #" + id + " / Collider") || !f.click("Review dependencies")) return;
    auto &view = f.state().changes_panel;
    CHECK(view.review && !view.review->ready() && view.review->required.size() == 1);
    if (!view.review || view.review->required.empty()) return;
    CHECK(view.review->required.front().reason.find("parent") != std::string::npos);
    CHECK(view.selected_changes().size() == 1);
    if (!f.click("Include Edit Room #" + std::to_string(parent->id) + " / Transform")) return;
    CHECK(!view.review);
    if (!f.click("Review dependencies")) return;
    CHECK(view.review && view.review->ready());
    for (const auto &change : view.selected_changes()) CHECK(change.component != "Light");
    if (!f.click("Stage reviewed components") || !f.click("Cancel confirmation")) return;
    CHECK(f.writes.empty() && !f.state().pending && view.selected_changes().size() == 2);
    if (!f.click("Refresh status")) return;
    CHECK(!view.scene && !view.review && f.writes.empty());
  });
}
