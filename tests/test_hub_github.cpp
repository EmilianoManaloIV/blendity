// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/hub_github.h"
#include "../src/editor/hub_shell.h"

#include "../src/editor/hub_open.h"
#include "../src/core/hub_versions.h"
#include "../src/core/project_files.h"
#include "../src/core/project_settings.h"

#include <algorithm>
#include <fstream>

void run_hub_github_tests() {
  namespace gh = bl::project_github;
  namespace git = bl::project_git;
  namespace page = bl::hub::github;
  namespace disk = std::filesystem;

  test("Hub GitHub keeps partial clones and existing projects intact on retry", [] {
    auto root = disk::absolute(disk::u8path(test_dir())) / "hub-github";
    disk::create_directories(root / "existing");
    root = disk::canonical(root);
    std::ofstream(root / "existing" / "Blendity.project") << "keep";
    gh::Request q;
    q.op = gh::Op::Clone;
    q.account = "artist";
    q.repo_url = "https://github.com/artist/room";
    q.project = root / "existing" / "child";
    q.confirmed = true;
    int attempts = 0;
    gh::Commands cli;
    cli.find = [&](const std::string &tool) { return (root / tool).u8string(); };
    cli.run = [&](const std::vector<std::string> &args, const gh::Env &, const std::atomic<bool> *) -> gh::Output {
      if (std::find(args.begin(), args.end(), ".login") != args.end()) return {0, "artist\n"};
      if (std::find(args.begin(), args.end(), "clone") == args.end()) return {1, {}};
      ++attempts;
      if (attempts == 1) std::ofstream(q.project / "partial") << "preserve";
      return {attempts == 1 ? 1 : 0, {}};
    };
    auto run = [&] { return page::clone(q, nullptr, &cli).state; };
    CHECK(run() == gh::State::Invalid && !disk::exists(q.project));
    q.project = root / "existing";
    CHECK(run() == gh::State::Invalid && attempts == 0);
    disk::create_directories(root / "worktree");
    std::ofstream(root / "worktree" / ".git") << "gitdir: elsewhere";
    q.project = root / "worktree" / "nested";
    CHECK(run() == gh::State::Invalid && attempts == 0 && !disk::exists(q.project));
    q.project = root / "first";
    q.account = "different";
    CHECK(run() == gh::State::Invalid && attempts == 0 && !disk::exists(q.project));
    q.account = "artist";
    q.confirmed = false;
    CHECK(run() == gh::State::Invalid && attempts == 0 && !disk::exists(q.project));
    q.confirmed = true;
    CHECK(run() == gh::State::Failed && attempts == 1);
    CHECK(run() == gh::State::Invalid && attempts == 1);
    q.project = root / "second";
    CHECK(run() == gh::State::Ok && attempts == 2);
    CHECK(disk::file_size(root / "first" / "partial") == 8);
    CHECK(disk::file_size(root / "existing" / "Blendity.project") == 4);
  });

  test("Hub GitHub switches only a clean unopened clone at its reviewed branch tip", [] {
    git::RepositoryState state;
    auto folder = disk::absolute(disk::u8path(test_dir())).u8string();
    auto ticket = state.begin_status(folder);
    git::Result status;
    status.ok = status.has_repository = true;
    status.branch = "main";
    status.snapshot = "reviewed";
    git::BranchInfo current;
    current.current = true;
    current.name = "main";
    current.upstream = "origin/main";
    current.tracking = std::make_pair(2u, 3u);
    git::BranchInfo target;
    target.name = "lighting";
    target.oid.assign(40, 'a');
    target.selectable = target.remote = true;
    status.branches = {current, target};
    CHECK(state.accept_status(ticket, status));
    CHECK(page::summary(state) == "main - clean - cached origin/main: 2 ahead, 3 behind");
    auto change = page::checkout(state, folder, 1);
    CHECK(change && change->operation == git::Operation::SwitchBranch && change->remote_branch);
    CHECK(change && change->branch == "lighting" && change->expected_branch_tip == target.oid);
    CHECK(change && change->snapshot == "reviewed" && change->editor_ready && change->confirmed);
    CHECK(!page::checkout(state, folder, 0) && !page::checkout(state, folder, 2));
    CHECK(!page::checkout(state, "", 1) && !page::checkout(state, folder + "-other", 1));
    state.entries.emplace_back();
    CHECK(!page::checkout(state, folder, 1));
    state.entries.clear();
    state.merge_pending = true;
    CHECK(!page::checkout(state, folder, 1));
    state.clear_status();
    CHECK(!page::checkout(state, folder, 1));
  });

  test("Hub GitHub discards late status and never offers a switch without a reviewed tip", [] {
    git::RepositoryState state;
    const auto root = disk::absolute(disk::u8path(test_dir())).u8string();
    auto first = state.begin_status(root);
    state.begin_status(root + "-other");
    auto latest = state.begin_status(root);
    git::Result reply;
    reply.ok = reply.has_repository = true;
    reply.snapshot = "clean";
    git::BranchInfo branch;
    branch.name = "studio";
    branch.selectable = true;
    reply.branches.push_back(branch);
    CHECK(!state.accept_status(first, reply));
    CHECK(state.accept_status(latest, reply));
    CHECK(page::summary(state) == "Detached HEAD - clean - no cached tracking counts");
    CHECK(!page::checkout(state, root, 0));
    reply.branches.front().oid.assign(40, 'b');
    reply.entries.emplace_back();
    CHECK(state.accept_status(state.begin_status(root), reply));
    CHECK(page::summary(state).find("changed files: 1") != std::string::npos);
    CHECK(!page::checkout(state, root, 0));
    reply.entries.clear();
    reply.stale = true;
    reply.error = "Refresh this folder";
    CHECK(state.accept_status(state.begin_status(root), reply));
    CHECK(page::summary(state) == reply.error && !page::checkout(state, root, 0));
  });

  test("Hub GitHub cannot confirm a clone without an account or open a missing checkout", [] {
    hub::Shell shell;
    shell.navigate(hub::Section::GitHub);
    auto draw = hub::github_page();
    ui::Context u;
    u.record_buttons = true;
    u.font.load_system_ui_font(13.0f);
    Image image;
    image.resize(960, 720);
    shell.frame(u, image, {}, draw);
    auto r = u.button_rects["Review clone"];
    CHECK(r.w > 0 && u.button_rects["Check local status"].w > 0);
    platform::Event e;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    e.type = platform::EventType::MouseDown;
    shell.frame(u, image, {e}, draw);
    e.type = platform::EventType::MouseUp;
    shell.frame(u, image, {e}, draw);
    shell.frame(u, image, {}, draw);
    CHECK(!u.button_rects.count("Confirm clone") && !u.button_rects.count("Open project"));
    CHECK(!shell.target && !shell.result);
  });

  test("Projects waits for a hidden GitHub checkout before resolving the preferred editor again", [] {
    auto base = test_run_dir(test_dir(), test_run_stamp(), 1526);
    const auto root = fs::join(base, "Checkout");
    std::string error;
    CHECK(project_files::create(root, error));
    const auto scene = fs::join(root, "Assets/Scenes/Room.scene");
    CHECK(fs::write_file(scene, "blendity_scene 1\nscene \"Room\"\n"));
    const auto exe = disk::absolute(disk::u8path(base) / "Other editor").u8string();
    CHECK(fs::write_file(exe, "fixture"));
    const auto old = disk::absolute(disk::u8path(base) / "Earlier editor").u8string();
    CHECK(fs::write_file(old, "fixture"));
    const std::vector<hub_editors::Editor> editors{{"1.2.5", old, {}, {}, false}, {"1.2.6", exe, {}, {}, false}};
    // Inline settings would disqualify both legacy editors before the launch guard is exercised.
    auto prefer = [&](const hub_editors::Editor &editor) {
      auto plan = hub_versions::resolve(root, editors);
      if (!plan.select(editor.executable) || !plan.remember()) return false;
      project_settings::Store choice;
      return choice.read(fs::join(root, ".blendity-hub")) && choice.get("preferred_version") == editor.version;
    };
    CHECK(prefer(editors.front()));
    const auto initial = hub_versions::resolve(root, editors);
    CHECK(initial.selected() && initial.selected()->executable == old);
    static int launches;
    launches = 0;
    static std::string launched;
    auto record = [](const std::vector<std::string> &args) {
      ++launches;
      launched = args.at(0);
      return true;
    };
    hub::Shell shell;
    shell.navigate(hub::Section::GitHub);
    std::promise<void> resume;
    auto worker = shell.write_project(root, [&, paused = resume.get_future().share()] {
      paused.wait();
      return prefer(editors.back());
    });
    shell.navigate(hub::Section::Projects);
    ui::Context ui;
    ui::Layout layout;
    bool advanced = false;
    hub::Page projects{ui, layout, shell.section, advanced, shell.request, nullptr, shell};
    auto attempt = [&](startup::Request request) {
      projects.open(request);
      if (shell.target) shell.resolve(startup::dispatch_installed(*shell.target, editors, record, false));
    };
    attempt({root, {}});
    attempt({fs::join(root, "Blendity.project"), {}});
    attempt({{}, scene});
    const bool blocked = shell.reveal_message && !shell.error.empty() && !shell.target && !shell.result &&
                         shell.section == hub::Section::Projects && launches == 0;
    resume.set_value();
    worker.wait();  // GitHub has not drawn another frame or consumed the future.
    CHECK(blocked);
    CHECK(shell.can_open(root, {}));
    attempt({root, {}});
    CHECK(worker.get());
    CHECK(launches == 1 && launched == exe && shell.result && shell.result->action == startup::Action::Handled);
  });
}
