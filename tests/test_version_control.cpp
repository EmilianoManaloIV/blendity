// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/version_control.h"
#include "../src/scene/colliders.h"
#include "../src/editor/editor_collaboration.h"

#include <algorithm>
#include <thread>

namespace {
namespace git = bl::project_git;
namespace gh = bl::project_github;

struct Panel {
  std::vector<git::Request> git_calls;
  std::vector<gh::Request> github_calls;
  const std::string repo = "https://github.com/example/scene";
  Editor ed;

  explicit Panel(bool ready_to_commit = false) {
    ed.init_headless(1150, 950);
    ed.record_buttons_for_test(true);
    auto &s = state();
    s.git_execute = [this, ready_to_commit](const git::Request &q, const std::atomic<bool> *) {
      git_calls.push_back(q);
      git::Result r;
      r.ok = r.has_repository = true;
      r.snapshot = "reviewed-index";
      r.head_oid = std::string(40, 'a');
      r.checkout_snapshot = std::string(64, 'c');
      r.branch = "topic";
      if (q.operation == git::Operation::PreviewBranch) {
        r.head_oid = r.branch_target_oid = std::string(40, 'a');
        return r;
      }
      r.origin_url = repo;
      r.entries = {{' ', 'M', "Assets/Scene A"}, {'M', ' ', "Assets/Already staged"}};
      // A successful commit requires a resolved index and author on every refresh.
      if (ready_to_commit) r.repository_author = {"Fixture Artist", "artist@example.invalid"};
      else r.entries.push_back({'U', 'D', "Assets/conflict.scene"});
      if (q.operation == git::Operation::ConflictVersions) {
        r.base.present = true;
        r.base.metadata_only = true;
        r.base.size = 5368709137ULL;
        r.base.oid = std::string(40, 'a');
        r.base.mode = "100644";
        r.local = {true, "ours"};
      }
      return r;
    };
    s.github_execute = [this](const gh::Request &q, const std::atomic<bool> *) {
      github_calls.push_back(q);
      gh::Result r;
      r.state = gh::State::Ok;
      r.account = "artist";
      r.message = "OK";
      gh::Pull pr;
      pr.number = 12;
      pr.title = "Lighting";
      if (q.op == gh::Op::List || q.op == gh::Op::View) r.pulls = {pr};
      return r;
    };
    ed.command(strprintf("layout L(%d:0)", static_cast<int>(WindowKind::VersionControl)));
    settle();
  }

  VersionControlState &state() { return ed.version_control_for_test(); }
  void settle() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      ed.step_frame_headless();
      if (!state().busy()) { ed.step_frame_headless(); return; }
      std::this_thread::yield();
    } while (std::chrono::steady_clock::now() < deadline);
    CHECK(!state().busy());
  }
  bool click(const std::string &label) {
    Recti r;
    const bool found = ed.button_rect_for_test(label, r);
    CHECK(found);
    if (!found) { std::printf("    missing button: %s\n", label.c_str()); return false; }
    r34_click(ed, r.x + r.w/2, r.y + r.h/2);
    settle();
    return true;
  }
  bool type(const std::string &hint, const std::string &ascii, int finish_key = platform::KEY_ENTER) {
    Recti r;
    for (const auto &c : ed.ui_for_test().controls)
      if (c.label == hint && std::string(c.kind) == "text") r = c.r.intersect(c.clip);
    CHECK(r.w > 0 && r.h > 0);
    if (r.w <= 0 || r.h <= 0) return false;
    r34_click(ed, r.x + 2, r.y + r.h/2);
    platform::Event key;
    key.type = R34ET::KeyDown;
    key.key = platform::KEY_A;
    key.mods = platform::MOD_CTRL;
    ed.step_frame_headless({key});
    key.type = R34ET::KeyUp;
    ed.step_frame_headless({key});
    std::vector<platform::Event> events;
    for (auto ch : ascii) {
      platform::Event t;
      t.type = R34ET::Text;
      t.codepoint = static_cast<unsigned char>(ch);
      events.push_back(t);
    }
    ed.step_frame_headless(events);
    key = {};
    key.type = R34ET::KeyDown;
    key.key = finish_key;
    ed.step_frame_headless({key});
    key.type = R34ET::KeyUp;
    ed.step_frame_headless({key});
    return true;
  }
  const git::Request *last(git::Operation op) const {
    for (auto i = git_calls.rbegin(); i != git_calls.rend(); ++i)
      if (i->operation == op) return &*i;
    return nullptr;
  }
};
}  // namespace

void run_version_control_tests() {
  test("0975: filter changed paths without changing the index or hiding staged edits from review", [] {
    Panel p;
    auto normal = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      r.entries.push_back({'M', 'M', "Assets/Both"});
      r.entries.push_back({'?', '?', "Assets/New"});
      return r;
    };
    if (!p.click("Refresh status") || !p.click("Staged 2") || !p.click("MM  Assets/Both")) return;
    Recti r;
    CHECK(!p.ed.button_rect_for_test("??  Assets/New", r));
    if (!p.click("Unstaged 3")) return;
    CHECK(p.state().selected.empty());
    CHECK(p.ed.button_rect_for_test("MM  Assets/Both", r));
    if (!p.click("??  Assets/New") || !p.click("Conflicts 1") || !p.click("UD  Assets/conflict.scene")) return;
    p.state().message = "Both staged changes";
    p.settle();
    if (!p.click("Commit staged")) return;
    CHECK(p.state().commit_files.size() == 2 && !p.last(git::Operation::Stage));
    if (!p.click("Cancel confirmation") || !p.click("Branch  topic")) return;
    CHECK(p.state().picker_open);
    if (!p.click("Project Git")) return;
    CHECK(!p.state().picker_open);
  });
  test("0975: project origin and current branch are explicit draft choices", [] {
    Panel p;
    if (!p.click("Branches and sync") || !p.click("GitHub tools") || !p.click("Draft PR") ||
        !p.click("Use current branch") || !p.type("Pull request title", "Lighting") ||
        !p.click("Review draft pull request")) return;
    CHECK(p.github_calls.empty());
    if (!p.click("Confirm GitHub action")) return;
    CHECK(p.github_calls.size() == 1);
    if (p.github_calls.empty()) return;
    const auto &req = p.github_calls.back();
    CHECK(req.op == gh::Op::Draft && req.repo_url == p.repo && req.branch == "topic");
  });
  test("0975: an existing unsupported origin cannot be replaced from setup", [] {
    Panel p;
    auto normal = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      r.origin_url.clear();
      r.has_origin = true;
      return r;
    };
    p.state().setup_url = p.repo;
    if (!p.click("Refresh status") || !p.click("Repository Setup") || !p.click("Preview repository setup")) return;
    CHECK(p.state().pending && p.state().pending->origin_url.empty());
    CHECK(p.github_calls.empty());
  });
  test("0975: show both the original failure and the failed status refresh", [] {
    Panel p;
    p.state().git_execute = [](const git::Request &q, const std::atomic<bool> *) {
      git::Result result;
      result.error = q.operation == git::Operation::Status ? "Status unavailable" : "Fetch refused";
      return result;
    };
    if (!p.click("Branches and sync") || !p.click("Fetch") || !p.click("Confirm operation")) return;
    CHECK(p.state().notice.find("Fetch refused") != std::string::npos);
    CHECK(p.state().notice.find("Status unavailable") != std::string::npos);
  });
  test("0861: review identifies staged versions, hovering and cancelling do not commit or push", [] {
    Panel p;
    auto &s = p.state();
    s.entries = {{'M', 'M', "Assets/Both"}, {' ', 'M', "Assets/Local only"}, {'?', '?', "Assets/New"},
                 {'R', ' ', "Assets/New name", "Assets/Old name"}};
    s.verified_account = git::VerifiedAccount{"artist", 42, "Artist"};
    s.message = "Local review";
    p.settle();
    if (!p.click("Commit staged")) return;
    Recti row;
    CHECK(s.commit_files.size() == 2);
    CHECK(p.ed.button_rect_for_test("vcs:staged:M  Assets/Both", row));
    CHECK(p.ed.button_rect_for_test("vcs:staged:R  Assets/New name (from Assets/Old name)", row));
    CHECK(!p.ed.button_rect_for_test("vcs:staged:?  Assets/New", row));
    if (!p.click("Cancel confirmation") || !p.click("Branches and sync") || !p.click("Push branch")) return;
    CHECK(s.pending && s.confirmation.find("topic to " + p.repo) != std::string::npos);
    if (!p.ed.button_rect_for_test("Confirm operation", row)) { CHECK(false); return; }
    p.ed.step_frame_headless({r34_mouse(R34ET::MouseMove, row.x + 5, row.y + 5)});
    r34_steps(p.ed, 4);
    CHECK(s.pending && !p.last(git::Operation::Push));
    if (!p.click("Cancel confirmation")) return;
    CHECK(!s.pending && !p.last(git::Operation::Commit) && !p.last(git::Operation::Push));
  });

  test("Version Control: selected paths, reviewed commit and confirmed sync use the bound project", [] {
    Panel p(true);
    CHECK(p.ed.window_docked_for_test(WindowKind::VersionControl));
    auto &s = p.state();
    if (!p.click(" M  Assets/Scene A") || !p.click("Working diff")) return;
    auto diff = p.last(git::Operation::Diff);
    CHECK(diff && diff->path == "Assets/Scene A" && !diff->staged);
    if (!p.click("Stage selected") || !p.click("Cancel confirmation")) return;
    CHECK(!p.last(git::Operation::Stage));
    if (!p.click("Stage selected") || !p.click("Confirm operation")) return;
    auto stage = p.last(git::Operation::Stage);
    CHECK(stage && stage->paths == std::vector<std::string>{"Assets/Scene A"});
    CHECK(stage && stage->root == std::filesystem::u8path(s.root) && stage->snapshot == "reviewed-index");
    if (!p.type("Commit message", "Save lighting", platform::KEY_TAB)) return;
    Recti commit_button;
    CHECK(p.ed.button_rect_for_test("Commit staged", commit_button));
    CHECK(p.ed.ui_for_test().focus_rect_for_test().y == commit_button.y);
    platform::Event enter;
    enter.type = R34ET::KeyDown;
    enter.key = platform::KEY_ENTER;
    p.ed.step_frame_headless({enter});
    enter.type = R34ET::KeyUp;
    p.ed.step_frame_headless({enter});
    p.settle();
    if (!p.click("Confirm operation")) return;
    auto commit = p.last(git::Operation::Commit);
    CHECK(commit && commit->message == "Save lighting" && commit->confirmed);
    if (!p.click("Branches and sync") || !p.click("Fetch") || !p.click("Confirm operation")) return;
    CHECK(p.last(git::Operation::Fetch));
    p.ed.mark_changed_for_test("unsaved edit");
    if (!p.click("Pull fast-forward") || !p.click("Confirm operation")) return;
    CHECK(!p.last(git::Operation::PullFastForward));
    CHECK(p.ed.scene_dirty_for_test() && !s.notice.empty());
    p.ed.clear_scene_dirty_for_test();
    if (!p.click("Pull fast-forward") || !p.click("Confirm operation")) return;
    auto pull = p.last(git::Operation::PullFastForward);
    CHECK(pull && pull->confirmed && pull->editor_ready);
  });

  test("Version Control: preview a deleted incoming side before choosing a whole conflict version", [] {
    Panel p;
    const auto *before = &p.ed.scene();
    if (!p.click("UD  Assets/conflict.scene") || !p.click("Compare conflict")) return;
    CHECK(&p.ed.scene() == before);
    const auto &details = p.state().details;
    CHECK(std::any_of(details.begin(), details.end(), [](const auto &line) {
      return line.find("Base") != line.npos && line.find("5368709137") != line.npos &&
             line.find(std::string(40, 'a')) != line.npos && line.find("100644") != line.npos;
    }));
    CHECK(std::any_of(details.begin(), details.end(), [](const auto &line) {
      return line.find("Incoming") != line.npos && line.find("absent") != line.npos;
    }));
    if (!p.type("Optional unused path for the opposite version", "Assets/alternate.scene") ||
        !p.click("Use incoming")) return;
    CHECK(!p.last(git::Operation::Resolve));
    if (!p.click("Confirm operation")) return;
    auto resolve = p.last(git::Operation::Resolve);
    CHECK(resolve && resolve->side == git::Side::Incoming && resolve->path == "Assets/conflict.scene" &&
          resolve->preserve_as == "Assets/alternate.scene" && resolve->confirmed);
    CHECK(&p.ed.scene() == before);
  });

  test("Version Control: File clone, PR details and draft submission require the reviewed GitHub request", [] {
    Panel p;
    if (!p.click("menubar:File") || !p.click("menu:Clone from GitHub...") || !p.click("Check GitHub account")) return;
    const auto destination = std::filesystem::absolute(std::filesystem::u8path(test_dir()) / "clone-project").generic_u8string();
    if (!p.type("New or empty destination folder", destination) || !p.click("Review clone")) return;
    CHECK(p.github_calls.size() == 1 && p.github_calls.front().op == gh::Op::Account);
    if (!p.click("Confirm GitHub action")) return;
    CHECK(p.github_calls.back().op == gh::Op::Clone && p.github_calls.back().confirmed &&
          p.github_calls.back().project == std::filesystem::u8path(destination) && p.github_calls.back().account == "artist");
    std::string opened;
    p.state().open_clone_for_test = [&](const std::string &folder) { opened = folder; };
    if (!p.click("Open cloned project in new editor")) return;
    CHECK(std::filesystem::u8path(opened) == std::filesystem::u8path(destination));
    if (!p.click("Pull requests") || !p.click("Refresh pull requests") || !p.click("#12  Lighting")) return;
    CHECK(p.github_calls.back().op == gh::Op::View && p.github_calls.back().number == 12);
    if (!p.click("Draft PR") || !p.type("Pushed head branch", "topic") ||
        !p.type("Pull request title", "Review lighting") || !p.click("Review draft pull request")) return;
    CHECK(p.github_calls.back().op == gh::Op::View);
    if (!p.click("Confirm GitHub action")) return;
    const auto &draft = p.github_calls.back();
    CHECK(draft.op == gh::Op::Draft && draft.repo_url == p.repo && draft.account == "artist");
    CHECK(draft.confirmed && draft.base == "main" && draft.branch == "topic" && draft.title == "Review lighting");
  });

  test("Version Control: private creation, setting origin and push have separate confirmations", [] {
    const std::string commit(40, 'a');
    std::string origin;
    bool safe_manifest = false;
    Panel p;
    p.state().verified_account = git::VerifiedAccount{"artist", 42, "Artist"};
    auto &s = p.state();
    s.git_execute = [&](const git::Request &q, const std::atomic<bool> *) {
      p.git_calls.push_back(q);
      if (q.operation == git::Operation::AttachRemote) origin = q.origin_url;
      git::Result r;
      r.ok = r.has_repository = true;
      r.snapshot = "publish-index";
      if (q.operation == git::Operation::Manifest) r.initial_publish_safe = safe_manifest;
      r.head_oid = commit;
      r.origin_url = origin;
      r.branch = "topic";
      return r;
    };
    s.github_execute = [&](const gh::Request &q, const std::atomic<bool> *) {
      p.github_calls.push_back(q);
      gh::Result r;
      r.state = gh::State::Ok;
      r.account = "artist";
      r.commit = commit;
      r.files = {"Assets/Lighting.scene"};
      if (q.op == gh::Op::CreatePrivate) r.state = gh::State::PushRequired;
      return r;
    };
    if (!p.click("Refresh status") || !p.click("GitHub") || !p.click("Check GitHub account") ||
        !p.click("Publish") || !p.type("GitHub repository HTTPS URL", p.repo) ||
        !p.click("Review files for private repository")) return;
    CHECK(p.github_calls.back().op == gh::Op::PreparePublish && !p.last(git::Operation::Push));
    CHECK(p.last(git::Operation::Manifest));
    CHECK(s.notice.find("parentless") != std::string::npos);
    Recti confirm;
    CHECK(!p.ed.button_rect_for_test("Confirm GitHub action", confirm));
    safe_manifest = true;
    if (!p.click("Review files for private repository") || !p.click("Back to editing")) return;
    CHECK(!p.ed.button_rect_for_test("Confirm GitHub action", confirm));
    if (!p.click("Review files for private repository") || !p.click("Project Git") || !p.click("GitHub")) return;
    CHECK(!p.ed.button_rect_for_test("Confirm GitHub action", confirm));
    CHECK(std::none_of(p.github_calls.begin(), p.github_calls.end(), [](const auto &req) { return req.op == gh::Op::CreatePrivate; }));
    if (!p.click("Review files for private repository") || !p.click("Confirm GitHub action")) return;
    const auto &create = p.github_calls.back();
    CHECK(create.op == gh::Op::CreatePrivate && create.commit == commit && create.repo_url == p.repo && create.confirmed);
    if (!p.click("Review setting origin")) return;
    CHECK(!p.last(git::Operation::AttachRemote) && !p.last(git::Operation::Push));
    if (!p.click("Confirm operation")) return;
    const auto bind = p.last(git::Operation::AttachRemote);
    CHECK(bind && bind->origin_url == p.repo && bind->expected_head == commit && bind->confirmed);
    if (!p.click("Push branch")) return;
    CHECK(!p.last(git::Operation::Push));
    if (!p.click("Confirm operation")) return;
    const auto push = p.last(git::Operation::Push);
    CHECK(push && push->confirmed && push->snapshot == "publish-index");
  });

  test("1522: an unsaved scene edit blocks reviewed component staging before the index changes", [] {
    namespace disk = std::filesystem;
    using Op = git::Operation;
    const auto root = disk::absolute(disk::u8path(test_dir())) /
                      ("component-confirm-" + std::to_string(test_run_stamp()));
    disk::create_directories(root / "Assets/Scenes");
    struct RestoreProject {
      const char *previous = std::getenv("BLENDITY_PROJECT");
      std::string project = previous ? previous : "", assets = asset_root();
      ~RestoreProject() {
        set_env("BLENDITY_PROJECT", project);
        set_asset_root(assets);
      }
    } restore;
    set_env("BLENDITY_PROJECT", root.u8string());
    const std::string path = "Assets/Scenes/Stairs.scene";
    const auto read = [&](const char *name) {
      std::ifstream stream(root / name, std::ios::binary);
      return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    };
    Scene scene;
    auto *box = scene.create("Stairs")->add<ColliderComponent>();
    const auto base = save_scene_text(scene, true);
    std::ofstream(root / path, std::ios::binary) << base;
    git::Request q;
    q.root = root;
    q.operation = Op::Init;
    CHECK(git::execute(q).ok);
    q.operation = Op::Status;
    q.snapshot = git::execute(q).snapshot;
    q.operation = Op::Stage;
    q.paths = {path};
    q.editor_ready = true;
    CHECK(git::execute(q).ok);
    q = {};
    q.root = root;
    q.snapshot = git::execute(q).snapshot;
    q.operation = Op::Commit;
    q.author_name = "Fixture Artist";
    q.author_email = "artist@example.invalid";
    q.message = "Base scene";
    CHECK(git::execute(q).ok);
    box->size.x = 4;
    const auto saved = save_scene_text(scene, true);
    std::ofstream(root / path, std::ios::binary) << saved;

    Panel p;
    CHECK(p.ed.open_scene_for_test((root / path).u8string()));
    p.settle();
    CHECK(!p.ed.scene().path.empty() && !p.ed.scene_dirty_for_test());
    auto &s = p.state();
    s.git_execute = RepositorySession::dispatch_git;
    if (!p.click("Refresh status")) return;
    CHECK(s.repository && !s.snapshot.empty());
    if (!p.click(" M  " + path) || !p.click("Choose scene components")) return;
    git::Request diff;
    diff.root = root;
    diff.operation = Op::Diff;
    diff.snapshot = s.snapshot;
    diff.path = path;
    diff.paths = {path};
    auto &view = s.changes_panel;
    CHECK(view.scene && view.scene->changes.size() == 1 && !view.tree.rows.empty());
    if (!view.scene || view.tree.rows.empty()) return;
    if (!p.click(view.tree.caption(view.tree.rows.back()))) return;
    if (!p.click("Review dependencies") || !p.click("Stage reviewed components")) return;
    CHECK(s.pending && s.pending->operation == Op::Stage && s.pending->paths.empty());
    const auto index = read(".git/index");
    CHECK(!index.empty());
    const auto operation = s.operation_id;
    p.ed.command("create Cube");
    p.settle();
    CHECK(p.ed.scene_dirty_for_test());
    if (!p.click("Confirm operation")) return;
    CHECK(!s.pending && s.operation_id == operation && s.notice.find("Save the scene") != std::string::npos);
    CHECK(read(".git/index") == index && read(path.c_str()) == saved);
    CHECK(view.scene && view.review && view.review->ready());

    // Discard the unsaved edit by reopening the saved file, then confirm the same selection.
    CHECK(p.ed.open_scene_for_test((root / path).u8string()));
    p.settle();
    CHECK(!p.ed.scene_dirty_for_test());
    if (!p.click("Stage reviewed components") || !p.click("Confirm operation")) return;
    diff.snapshot = s.snapshot;
    diff.staged = true;
    auto staged = git::execute(diff);
    CHECK(staged.ok && staged.local.bytes == base && staged.incoming.bytes == saved);
  });

  test("Version Control: a scene cannot be saved while Git is staging project files", [] {
    Panel p;
    if (!p.click(" M  Assets/Scene A") || !p.click("Stage selected")) return;
    std::promise<void> resume;
    auto release = resume.get_future().share();
    auto normal = p.state().git_execute;
    p.state().git_execute = [normal, release](const git::Request &q, const std::atomic<bool> *cancel) {
      if (q.operation == git::Operation::Stage) release.wait();
      return normal(q, cancel);
    };
    Recti confirm;
    const bool found = p.ed.button_rect_for_test("Confirm operation", confirm);
    CHECK(found);
    if (!found) return;
    r34_click(p.ed, confirm.x + confirm.w/2, confirm.y + confirm.h/2);
    CHECK(p.state().busy());
    auto path = fs::join(p.state().root, "vc-stage-" + std::to_string(test_run_stamp()) + ".scene");
    p.ed.command("save " + path);
    CHECK(!fs::exists(path));
    resume.set_value();
    p.settle();
    p.ed.command("save " + path);
    CHECK(fs::exists(path));
  });

  test("Version Control: idle collaboration pauses for checkout and accepts jobs again after release", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("vc-collaboration-" + std::to_string(test_run_stamp()));
    collab::EditorCollaboration worker(root / "replica", root / "identity");
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    bool paused = false;
    while (!(paused = worker.pause_for_checkout()) && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(paused);
    if (!paused) return;
    CHECK(!worker.enqueue({collab::Action::Open, {}, {}}));
    worker.resume_after_checkout();
    CHECK(worker.enqueue({collab::Action::Open, {}, {}}));
  });

  test("Version Control: a changed scene on disk reloads only after confirmation", [] {
    Panel p;
    const auto path = fs::join(p.state().root, "vc-reload.scene");
    auto original = p.ed.scene().name;
    auto incoming = p.ed.scene().clone();
    incoming->name = "Updated on disk";
    CHECK(save_scene(p.ed.scene(), path));
    p.ed.scene().path = path;
    p.ed.clear_scene_dirty_for_test();
    auto regular = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      if (q.operation == git::Operation::PullFastForward) save_scene(*incoming, path);
      return regular(q, cancel);
    };
    if (!p.click("Branches and sync") || !p.click("Pull fast-forward") || !p.click("Confirm operation")) return;
    CHECK(p.ed.scene().name == original && p.state().review_path == path);
    if (!p.click("Reload Scene from Disk")) return;
    CHECK(p.ed.scene().name == "Updated on disk");
    CHECK(p.state().review_path.empty());
  });

  test("Version Control: a completed old-project result cannot change the current panel", [] {
    Panel p;
    // Step the normal editor tick with the panel hidden and a result from another project.
    p.ed.command("layout L(0:0)");
    auto &old = p.state();
    bool applied = false;
    old.start("Read old history", false, [&](const std::atomic<bool> *) {
      return [&](VersionControlState &) { applied = true; };
    });
    CHECK(old.busy());
    if (!old.busy()) return;
    old.job.wait();
    old.project = fs::join(test_dir(), "previous-project");
    p.ed.step_frame_headless();
    CHECK(!applied && !p.state().busy());
    CHECK(p.state().project != fs::join(test_dir(), "previous-project"));
  });

  test("Version Control: selecting a history row follows its commit across refreshes", [] {
    Panel p;
    git::HistoryCommit recent, older;
    recent.oid = std::string(40, 'a');
    recent.subject = "Lighting";
    older.oid = std::string(40, 'b');
    older.subject = "Base scene";
    recent.parents = {older.oid};
    std::vector<git::HistoryCommit> rows{recent, older};
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *) {
      p.git_calls.push_back(q);
      git::Result result;
      result.ok = true;
      result.history = rows;
      return result;
    };
    if (!p.click("History") || !p.click("bbbbbbbbbbbb  Base scene")) return;
    CHECK(p.state().history_selection == older.oid);
    rows = {older};
    if (!p.click("Refresh history")) return;
    CHECK(p.state().history_selection == older.oid);
    rows.clear();
    if (!p.click("Refresh history")) return;
    CHECK(p.state().history_loaded && p.state().history_selection.empty());
    CHECK(p.github_calls.empty() && !p.last(git::Operation::Fetch));
  });

  test("Version Control: repository setup previews local changes before confirmation", [] {
    Panel p;
    auto normal = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      auto result = normal(q, cancel);
      result.has_repository = false;
      result.origin_url.clear();
      if (q.operation == git::Operation::PreviewSetup) {
        result.snapshot = "reviewed-setup";
        result.text = "/.blendity-recovery/";
      }
      return result;
    };
    if (!p.click("Refresh status") || !p.click("Initialize project repository") ||
        !p.type("https://github.com/owner/repository", p.repo) ||
        !p.click("Preview repository setup")) return;
    const auto &lines = p.state().setup_preview;
    CHECK(std::find(lines.begin(), lines.end(), "/.blendity-recovery/") != lines.end());
    CHECK(!p.last(git::Operation::ApplySetup));
    if (!p.click("Cancel confirmation")) return;
    CHECK(!p.last(git::Operation::ApplySetup));
    if (!p.click("Preview repository setup") || !p.click("Confirm operation")) return;
    auto apply = p.last(git::Operation::ApplySetup);
    CHECK(apply && apply->confirmed && apply->origin_url == p.repo && apply->snapshot == "reviewed-setup");
    CHECK(p.github_calls.empty() && !p.last(git::Operation::Push));
  });

  test("0974: branch search reviews the exact origin ref and cancellation never switches", [] {
    Panel p;
    auto &s = p.state();
    s.head_oid = std::string(40, 'a');
    s.entries.clear();
    s.has_origin = true;
    s.branches = {{"topic", s.head_oid, "", false, true, false},
                  {"lighting", s.head_oid, "", false, false, true},
                  {"topic", s.head_oid, "", true, false, false},
                  {"Art/Sky", s.head_oid, "", true, false, true}};
    if (!p.click("Git  topic")) return;
    CHECK(s.picker_open);
    if (!p.click("Current  topic") || !p.click("Track origin/topic")) return;
    CHECK(!s.pending);
    if (!p.click("Remote  origin")) return;
    Recti rect;
    CHECK(!p.ed.button_rect_for_test("Track origin/Art/Sky", rect));
    if (!p.type("Search branches", "sky")) return;
    p.settle();
    CHECK(!p.ed.button_rect_for_test("Switch to lighting", rect));
    if (!p.click("Track origin/Art/Sky")) return;
    CHECK(!s.picker_open && s.pending && s.pending->operation == git::Operation::SwitchBranch &&
          s.pending->branch == "Art/Sky" && s.pending->remote_branch && s.pending->snapshot == "reviewed-index");
    if (!p.click("Cancel confirmation")) return;
    CHECK(!p.last(git::Operation::SwitchBranch) && !p.last(git::Operation::Fetch));
  });

  test("0974: local switch checks index and unsaved editor state and branch creation stays separate", [] {
    Panel p;
    auto &s = p.state();
    s.head_oid = std::string(40, 'a');
    p.ed.prefs_for_test(fs::join(test_dir(), "vc-create-prefs.txt"));
    s.branches = {{"lighting", s.head_oid, "", false, false, true}};
    if (!p.click("Git  topic") || !p.click("Switch to lighting")) return;
    CHECK(!s.pending);
    s.entries.clear();
    p.ed.mark_changed_for_test("unsaved edit");
    p.settle();
    if (!p.click("Switch to lighting")) return;
    CHECK(s.pending && !s.pending->remote_branch && s.pending->branch == "lighting");
    if (!p.click("Confirm operation")) return;
    CHECK(p.ed.scene_dirty_for_test() && !p.last(git::Operation::SwitchBranch));
    p.ed.clear_scene_dirty_for_test();
    if (!p.click("Git  topic") || !p.type("New local branch", "art/night") || !p.click("Create from HEAD")) return;
    CHECK(s.pending && s.pending->operation == git::Operation::CreateBranch && s.pending->branch == "art/night");
    if (!p.click("Confirm operation")) return;
    const auto *created = p.last(git::Operation::CreateBranch);
    CHECK(created && created->confirmed && created->branch == "art/night" && !p.last(git::Operation::SwitchBranch));
  });

  test("1224: review eligible changes without staging and cancel safely", [] {
    Panel p;
    auto normal = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      r.entries = {{' ', 'M', "wall.obj"}, {'?', '?', "lamp.png"}};
      return r;
    };
    if (!p.click("Refresh status") || !p.click("??  lamp.png") || !p.click("Exclude from commit")) return;
    p.state().message = "Wall";
    p.settle();
    if (!p.click("Review commit")) return;
    CHECK(p.state().pending && p.state().pending->auto_stage &&
          p.state().pending->paths == std::vector<std::string>{"wall.obj"});
    if (!p.click("Cancel confirmation")) return;
    CHECK(!p.last(git::Operation::Commit) && !p.last(git::Operation::Stage));
  });
  test("1225: changed conflict stages invalidate displayed choices", [] {
    Panel p;
    auto normal = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      if (q.operation == git::Operation::ConflictVersions) r.snapshot = "different";
      return r;
    };
    if (!p.click("UD  Assets/conflict.scene") || !p.click("Compare conflict")) return;
    Recti row;
    CHECK(!p.ed.button_rect_for_test("Use incoming", row));
    CHECK(!p.last(git::Operation::Resolve));
  });

  test("1225: finish a pending merge after keeping the local version", [] {
    Panel p;
    auto normal = p.state().git_execute;
    p.state().git_execute = [&](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      r.entries.clear();
      r.merge_pending = true;
      return r;
    };
    if (!p.click("Refresh status")) return;
    p.state().message = "Keep local pixels";
    p.settle();
    if (!p.click("Finish merge")) return;
    CHECK(p.state().pending && !p.state().pending->auto_stage && p.state().pending->paths.empty());
    if (!p.click("Cancel confirmation")) return;
    CHECK(!p.last(git::Operation::Commit));
  });

  test("1269: saving and restoring branch work each require confirmation and a separate sync", [] {
    Panel p;
    auto &s = p.state();
    p.ed.prefs_for_test(fs::join(test_dir(), "vc-workspace-prefs.txt"));
    const auto marker = p.ed.prefs_path_for_test() + ".branch-review";
    bool saved = false;
    s.git_execute = [&, normal = s.git_execute](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      if (q.operation == git::Operation::SaveWorkspace) saved = true;
      if (q.operation == git::Operation::RestoreWorkspace) saved = false;
      r.head_oid = std::string(40, 'a');
      r.snapshot = saved ? "clean" : "work";
      r.checkout_snapshot = std::string(64, saved ? 'a' : 'b');
      r.entries.clear();
      if (!saved) r.entries = {{'?', '?', "new.obj"}, {' ', 'M', "wall.obj"}, {' ', 'D', "old.obj"}};
      return r;
    };
    if (!p.click("Refresh status") || !p.click("Branches and sync") ||
        !p.click("Save work with branch") || !p.click("Cancel confirmation")) return;
    CHECK(!p.last(git::Operation::SaveWorkspace) && !fs::exists(marker));
    if (!p.click("Save work with branch") || !p.click("Confirm operation")) return;
    const auto save = p.last(git::Operation::SaveWorkspace);
    CHECK(save && save->confirmed && save->editor_ready && save->branch == "topic" &&
          save->root == std::filesystem::u8path(s.root) && save->snapshot == "work");
    std::string review;
    CHECK(fs::read_file(marker, review));
    CHECK(review.find("old.obj") != review.npos && review.find("wall.obj") != review.npos &&
          review.find("new.obj") != review.npos);
    Recti row;
    CHECK(p.ed.button_rect_for_test("Choose branch while paused", row));
    CHECK(!p.ed.button_rect_for_test("Restore branch work", row));
    if (!p.click("Sync branch changes") || !p.click("Restore branch work")) return;
    CHECK(!p.last(git::Operation::RestoreWorkspace) && !fs::exists(marker));
    if (!p.click("Confirm operation")) return;
    const auto restore = p.last(git::Operation::RestoreWorkspace);
    CHECK(restore && restore->confirmed && restore->editor_ready && restore->branch == "topic" &&
          restore->root == std::filesystem::u8path(s.root) && restore->snapshot == "clean");
    CHECK(s.branch_preview.delta.additions == std::vector<std::string>{"new.obj"});
    CHECK(s.branch_preview.delta.changes == std::vector<std::string>{"wall.obj"});
    CHECK(s.branch_preview.delta.deletions == std::vector<std::string>{"old.obj"});
    if (!p.click("Sync branch changes")) return;
    CHECK(p.ed.button_rect_for_test("Save work with branch", row) && !fs::exists(marker));
    for (auto op : {git::Operation::SaveWorkspace, git::Operation::RestoreWorkspace})
      CHECK(std::count_if(p.git_calls.begin(), p.git_calls.end(),
                          [op](const auto &q) { return q.operation == op; }) == 1);
  });

  test("1269: a moved merge target keeps Live Link paused until the original checkout is reviewed", [] {
    Panel p;
    p.ed.prefs_for_test(fs::join(test_dir(), "vc-merge-prefs.txt"));
    const auto main_thread = std::this_thread::get_id();
    bool preview_on_worker = false;
    p.state().git_execute = [&, normal = p.state().git_execute](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      r.entries.clear();
      r.head_oid = std::string(40, 'a');
      if (q.operation == git::Operation::PreviewBranch) {
        preview_on_worker = std::this_thread::get_id() != main_thread;
        r.branch_target_oid = std::string(40, 'b');
      }
      if (q.operation == git::Operation::MergeBranch) {
        r.ok = false;
        r.stale = true;
        r.error = "Branch target moved";
      }
      return r;
    };
    if (!p.click("Refresh status") || !p.click("Branches and sync") ||
        !p.type("Local branch to merge", "lighting") || !p.click("Merge local branch")) return;
    const auto preview = p.last(git::Operation::PreviewBranch);
    CHECK(preview_on_worker && preview && preview->branch_action == git::Operation::MergeBranch &&
          preview->branch == "lighting" && !p.last(git::Operation::MergeBranch));
    if (!p.click("Confirm operation")) return;
    const auto merge = p.last(git::Operation::MergeBranch);
    CHECK(merge && merge->confirmed && merge->expected_branch_tip == std::string(40, 'b'));
    Recti row;
    CHECK(!p.ed.button_rect_for_test("Sync branch changes", row));
    if (!p.click("Resume restored branch")) return;
    CHECK(p.ed.button_rect_for_test("Merge local branch", row));
  });

  test("1269: set aside work and switch branches under one Live Link pause across editors", [] {
    Panel p;
    auto &s = p.state();
    const auto prefs = fs::join(test_dir(), "vc-paused-switch-prefs.txt");
    p.ed.prefs_for_test(prefs);
    const auto marker = prefs + ".branch-review";
    const std::string source(40, 'a'), target(40, 'b');
    bool saved = false, switched = false;
    s.git_execute = [&, normal = s.git_execute](const git::Request &q, const std::atomic<bool> *cancel) {
      auto r = normal(q, cancel);
      if (q.operation == git::Operation::SaveWorkspace) saved = true;
      if (q.operation == git::Operation::SwitchBranch) switched = true;
      r.head_oid = switched ? target : source;
      r.branch = switched ? "lighting" : "topic";
      r.snapshot = switched ? "switched" : saved ? "clean" : "work";
      r.checkout_snapshot = std::string(64, switched ? 'c' : saved ? 'b' : 'a');
      r.entries.clear();
      if (!saved) r.entries = {{' ', 'M', "unfinished.obj"}};
      r.branches = {{"lighting", target, "", false, switched, !switched}};
      if (q.operation == git::Operation::PreviewBranch || q.operation == git::Operation::BranchDelta) {
        r.branch_target_oid = target;
        constexpr char files[] = "M\0lighting.scene\0";
        r.text.assign(files, sizeof(files) - 1);
      }
      return r;
    };
    if (!p.click("Refresh status") || !p.click("Branches and sync") ||
        !p.click("Save work with branch") || !p.click("Confirm operation")) return;
    CHECK(fs::exists(marker));
    if (!p.click("Choose branch while paused") || !p.click("Switch to lighting")) return;
    CHECK(s.pending && s.pending->expected_branch_tip == target && !p.last(git::Operation::SwitchBranch));
    if (!p.click("Confirm operation")) return;
    const auto checkout = p.last(git::Operation::SwitchBranch);
    CHECK(checkout && checkout->confirmed && checkout->snapshot == "clean" && checkout->branch == "lighting");
    const auto delta = p.last(git::Operation::BranchDelta);
    CHECK(delta && delta->expected_head == source && delta->snapshot == "switched");
    CHECK(s.branch_preview.delta.changes == std::vector<std::string>{"lighting.scene"});
    std::string review;
    CHECK(fs::read_file(marker, review));
    if (review.empty()) return;
    CHECK(review.find("unfinished.obj") != review.npos && review.find(target) != review.npos);
    {
      auto second = std::make_unique<Editor>();
      second->init_headless(800, 600);
      second->prefs_for_test(prefs);
      second->command("livelink start 0");
      CHECK(!second->livelink_for_test());
      CHECK(second->version_control_for_test().notice.find("Review the saved checkout") != std::string::npos);
    }
    CHECK(fs::exists(marker));
    if (!p.click("Sync branch changes")) return;
    CHECK(!fs::exists(marker) && s.branch == "lighting" && !p.last(git::Operation::RestoreWorkspace));
  });
}
