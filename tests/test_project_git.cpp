// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/project_git.h"
#include "../src/core/command_capture.h"

namespace {
namespace pg = bl::project_git;
namespace disk = std::filesystem;
using Op = pg::Operation;

struct Scratch {
  disk::path root;
  std::vector<std::string> network;
  std::string setup_git;
  pg::Environment setup_env;

  explicit Scratch(const char *name) {
    root = disk::absolute(disk::u8path(test_dir())) /
           (std::string(name) + "-" + std::to_string(test_run_stamp()));
    disk::create_directories(root);
  }
  void put(const std::string &path, const std::string &bytes) const {
    std::ofstream file(root / disk::u8path(path), std::ios::binary);
    file.write(bytes.data(), std::streamsize(bytes.size()));
    CHECK(file.good());
  }
  std::string read(const std::string &path) const {
    std::ifstream f(root / disk::u8path(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
  }
  pg::Request request(Op op, const pg::Result &status = {}) const {
    pg::Request q;
    q.root = root;
    q.operation = op;
    q.snapshot = status.snapshot;
    q.editor_ready = q.confirmed = true;
    return q;
  }
  pg::Result run(const pg::Request &q) {
    return pg::execute(q, nullptr, [&](const auto &argv, pg::Environment env, const auto *cancel) {
      env["GIT_ALLOW_PROTOCOL"] = "";
      // Use the same Git installation and configuration boundary for both repository writers.
      if (setup_git.empty()) {
        setup_git = argv.front();
        setup_env = env;
      }
      for (const std::string action : {"fetch", "push"}) {
        if (std::find(argv.begin(), argv.end(), action) != argv.end()) {
          network.push_back(action);
          return pg::CommandResult{action == "fetch" ? 0 : 1, {}, action == "push" ? "rejected" : "", false};
        }
      }
      auto r = bl::sys::run_captured(argv, env, cancel);
      return pg::CommandResult{r.exit_code, r.stdout_bytes, r.stderr_bytes, r.truncated};
    });
  }
  pg::Result status() { return run(request(Op::Status)); }
  pg::Result stage(const std::vector<std::string> &paths) {
    auto q = request(Op::Stage, status());
    q.paths = paths;
    return run(q);
  }
  pg::Result commit(const std::string &message) {
    auto q = request(Op::Commit, status());
    q.message = message;
    q.author_name = "Fixture Artist";
    q.author_email = "fixture@example.invalid";
    return run(q);
  }
  bool seed() {
    auto init = run(request(Op::Init));
    CHECK(init.ok);
    if (!init.ok) return false;
    put("scene.txt", "base\n");
    auto staged = stage({"scene.txt"});
    CHECK(staged.ok);
    if (!staged.ok) return false;
    auto saved = commit("base scene");
    CHECK(saved.ok);
    return saved.ok;
  }
  bool git(std::vector<std::string> args) const {
    std::vector<std::string> a{setup_git, "-C", root.u8string(),
                               "-c", "gc.auto=0", "-c", "maintenance.auto=false",
                               "-c", "core.hooksPath=" + (root / ".git" / "no-hooks").u8string(),
                               "-c", "user.name=Fixture", "-c", "user.email=fixture@example.invalid"};
    a.insert(a.end(), args.begin(), args.end());
    auto r = bl::sys::run_captured(a, setup_env);
    if (r.exit_code != 0) {
      auto message = r.stderr_bytes.substr(0, r.stderr_bytes.find_first_of("\r\n"));
      for (char &c : message) if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
      std::printf("  fixture git %s exited %d: %.240s\n", args.front().c_str(), r.exit_code, message.c_str());
    }
    CHECK(r.exit_code == 0);
    return r.exit_code == 0;
  }
};

bool entry(const pg::Result &r, const std::string &path, char index, char work) {
  return std::any_of(r.entries.begin(), r.entries.end(), [&](const pg::StatusEntry &e) {
    return e.path == path && e.index == index && e.working_tree == work;
  });
}
}  // namespace

void run_project_git_tests() {
  test("Project Git stages literal selected filenames, preserves the index and commits with identity", [] {
    Scratch s("git-paths");
    if (!s.seed()) return;
    const std::string file = u8"-art \u2603.txt";
    std::vector<std::string> selected{file};
#ifndef _WIN32
    selected.push_back("two\nlines");
#endif
    for (const auto &name : selected) s.put(name, "selected\n");
    s.put("other", "unrelated\n");
    CHECK(s.stage(selected).ok);
    s.put(file, "work change\n");
    auto state = s.status();
    CHECK(entry(state, file, 'A', 'M'));
    CHECK(entry(state, "other", '?', '?'));
    auto diff = s.request(Op::Diff, state);
    diff.path = file;
    diff.staged = true;
    CHECK(s.run(diff).text.find("+selected") != std::string::npos);
    diff.staged = false;
    CHECK(s.run(diff).text.find("+work change") != std::string::npos);
    CHECK(s.stage({"other"}).ok);
    auto partial=s.request(Op::Commit,s.status());
    partial.paths=selected;
    partial.message="commit the selected staged versions";
    partial.author_name="Fixture";
    partial.author_email="fixture@example.invalid";
    CHECK(s.run(partial).ok);
    auto pending=s.status();
    CHECK(entry(pending,"other",'A',' ') && entry(pending,file,' ','M'));
    auto current_tree=s.run(s.request(Op::Manifest));
    CHECK(std::find(current_tree.tracked_paths.begin(),current_tree.tracked_paths.end(),"other")==current_tree.tracked_paths.end());
    s.put("another","selected assets");
    CHECK(s.stage({"another"}).ok);
    auto undo = s.request(Op::Unstage, s.status());
    undo.paths = {"other"};
    CHECK(s.run(undo).ok);
    CHECK(s.commit("selected assets").ok);
    auto after = s.status();
    CHECK(after.head_oid != state.head_oid && !after.head_oid.empty());
    CHECK(entry(after, file, ' ', 'M') && entry(after, "other", '?', '?'));
    CHECK(s.run(s.request(Op::History)).text.find("selected assets") != std::string::npos);
    auto manifest = s.run(s.request(Op::Manifest, after));
    CHECK(manifest.ok && !manifest.initial_publish_safe && manifest.head_oid == after.head_oid);
    for (const auto &name : selected)
      CHECK(std::find(manifest.tracked_paths.begin(), manifest.tracked_paths.end(), name) != manifest.tracked_paths.end());
    CHECK(std::find(manifest.tracked_paths.begin(), manifest.tracked_paths.end(), "other") == manifest.tracked_paths.end());
  });

  test("Project Git rejects stale and interrupted staging and binds only the exact worktree", [] {
    Scratch s("git-root");
    if (!s.seed()) return;
    s.put("first", "1");
    auto stage = s.request(Op::Stage, s.status());
    stage.paths = {"first"};
    s.put("second", "2");
    auto stale = s.run(stage);
    CHECK(!stale.ok && stale.stale);
    stage.snapshot = s.status().snapshot;
    std::atomic<bool> cancelled{true};
    CHECK(!pg::execute(stage, &cancelled).ok);
    CHECK(entry(s.status(), "first", '?', '?'));
    stage.paths = {"../escape"};
    CHECK(!s.run(stage).ok);
    disk::create_directory(s.root / "nested");
    stage.root /= "nested";
    auto inspect = s.request(Op::Status);
    inspect.root = stage.root;
    auto nested = s.run(inspect);
    CHECK(!nested.has_repository);
    stage.snapshot = nested.snapshot;
    stage.paths = {"first"};
    CHECK(!s.run(stage).ok);
    CHECK(!s.run(s.request(Op::Status)).head_oid.empty());
    auto tree = s.root.parent_path() / (s.root.filename().u8string() + "-linked");
    if (!s.git({"worktree", "add", "-b", "linked", tree.u8string()})) return;
    auto linked = s.request(Op::Status);
    linked.root = tree;
    auto r = s.run(linked);
    CHECK(r.ok && r.has_repository && r.branch == "linked");
    if (!r.ok) return;
    std::ofstream(tree / "linked-only") << "linked";
    auto edit = linked;
    edit.operation = Op::Stage;
    edit.snapshot = s.run(linked).snapshot;
    edit.paths = {"linked-only"};
    edit.editor_ready = edit.confirmed = true;
    CHECK(s.run(edit).ok && entry(s.run(linked), "linked-only", 'A', ' '));
    CHECK(!disk::exists(s.root / "linked-only"));
  });

  test("Project Git refuses unsupported config and preserves staged and working files", [] {
    Scratch s("git-config");
    if (!s.seed()) return;
    s.put("scene.txt", "pending change");
    auto q = s.request(Op::Stage, s.status());
    q.paths = {"scene.txt"};
    s.git({"config", "--local", "include.path", "../unreviewed-config"});
    CHECK(!s.run(q).ok);
    CHECK(s.read("scene.txt") == "pending change");
    s.git({"config", "--local", "--unset", "include.path"});
    CHECK(entry(s.status(), "scene.txt", ' ', 'M'));
    s.put(".git/shallow",s.status().head_oid+"\n");
    CHECK(!s.run(s.request(Op::Manifest)).ok);
    disk::remove(s.root/".git/shallow");
    disk::create_directories(s.root/".git/info");
    s.put(".git/info/grafts",s.status().head_oid+"\n");
    CHECK(!s.run(s.request(Op::Manifest)).ok);
  });

  test("Project Git distinguishes cached origin tips and explicitly tracks a remote branch", [] {
    Scratch s("git-tracking");
    if (!s.seed()) return;
    auto base = s.status();
    CHECK(!base.has_origin);
    if (!s.git({"remote", "add", "origin", "https://github.com/artist/scratch.git"}) ||
        !s.git({"update-ref", "refs/remotes/origin/scene/next", "HEAD"}) ||
        !s.git({"symbolic-ref", "refs/remotes/origin/HEAD", "refs/remotes/origin/scene/next"}) ||
        !s.git({"tag", base.branch})) return;
    auto list = s.run(s.request(Op::Branches));
    CHECK(list.ok && list.has_origin && list.branch == base.branch && list.text == base.branch + "\n");
    CHECK(list.branches.size() == 2);
    if (list.branches.size() != 2) return;
    CHECK(list.branches[0].current && !list.branches[0].remote);
    CHECK(list.branches[1].remote && list.branches[1].name == "scene/next" &&
          list.branches[1].oid == base.head_oid && list.branches[1].selectable);
    auto q = s.request(Op::SwitchBranch, list);
    q.branch = "scene/next";
    CHECK(!s.run(q).ok);
    q.remote_branch = true;
    if (!s.git({"update-ref", "-d", "refs/remotes/origin/scene/next"})) return;
    CHECK(s.run(q).stale && s.status().branch == base.branch);
    if (!s.git({"update-ref", "refs/remotes/origin/scene/next", "HEAD"})) return;
    q.snapshot = s.status().snapshot;
    s.put("scene.txt", "dirty\n");
    CHECK(s.run(q).stale);
    q.snapshot = s.status().snapshot;
    CHECK(!s.run(q).ok && s.read("scene.txt") == "dirty\n");
    s.put("scene.txt", "base\n");
    q.snapshot = s.status().snapshot;
    CHECK(s.run(q).ok);
    auto tracked = s.status();
    CHECK(tracked.ok && tracked.branch == q.branch);
    CHECK(std::any_of(tracked.branches.begin(), tracked.branches.end(), [](const pg::BranchInfo& b) {
      return b.current && b.upstream == "origin/scene/next";
    }));
    CHECK(std::any_of(tracked.branches.begin(), tracked.branches.end(), [](const pg::BranchInfo& b) {
      return b.remote && !b.selectable;
    }));
    q.snapshot = tracked.snapshot;
    CHECK(!s.run(q).ok);
    CHECK(s.network.empty());
  });
  test("Project Git reports an unsupported origin without exposing its URL", [] {
    Scratch s("git-origin-state");
    if (!s.seed() || !s.git({"remote", "add", "origin", "https://example.invalid/artist/project"}) ||
        !s.git({"update-ref", "refs/remotes/origin/remote-only", "HEAD"})) return;
    auto r = s.status();
    CHECK(r.ok && r.has_origin && r.origin_url.empty());
    CHECK(r.branches.size() == 2 && !r.branches.back().selectable);
  });
  test("Project Git protects branch switching and fast-forwards a clean reviewed project", [] {
    Scratch s("git-branches");
    if (!s.seed()) return;
    auto base = s.status();
    auto create = s.request(Op::CreateBranch, base);
    create.branch = "next-scene";
    CHECK(s.run(create).ok);
    auto list = s.run(s.request(Op::Branches));
    CHECK(list.ok && list.text.find("next-scene") != std::string::npos);
    s.git({"checkout", "next-scene"});
    s.put("scene.txt", "next scene\n");
    s.git({"add", "--", "scene.txt"});
    s.git({"commit", "-m", "next scene"});
    auto next = s.status();
    CHECK(next.ok && !next.head_oid.empty());
    if (!next.ok || next.head_oid.empty()) return;
    auto tip = next.head_oid;
    s.git({"checkout", base.branch});
    auto change = s.request(Op::SwitchBranch, s.status());
    change.branch = "next-scene";
    change.editor_ready = false;
    CHECK(!s.run(change).ok);
    CHECK(s.status().branch == base.branch);
    s.put("scene.txt", "unsaved\n");
    change.snapshot = s.status().snapshot;
    change.editor_ready = true;
    CHECK(!s.run(change).ok);
    CHECK(s.read("scene.txt") == "unsaved\n");
    s.git({"restore", "--", "scene.txt"});
    change.snapshot = s.status().snapshot;
    CHECK(s.run(change).ok && s.status().branch == "next-scene");
    s.git({"checkout", base.branch});
    auto bind = s.request(Op::AttachRemote, s.status());
    bind.origin_url = "https://github.com/artist/scratch.git";
    bind.expected_head = base.head_oid;
    CHECK(s.run(bind).ok);
    if (!s.git({"update-ref", "refs/remotes/origin/" + base.branch, "refs/heads/next-scene"})) return;
    auto ff = s.request(Op::PullFastForward, s.status());
    ff.branch = base.branch;
    ff.editor_ready = false;
    CHECK(!s.run(ff).ok && s.status().head_oid == base.head_oid);
    ff.editor_ready = true;
    CHECK(s.run(ff).ok);
    CHECK(s.status().head_oid == tip && s.read("scene.txt") == "next scene\n");
  });

  test("Project Git requires an explicit divergent merge and preserves the opposite whole scene without overwriting", [] {
    Scratch s("git-merge");
    if (!s.seed()) return;
    const std::string local("local\0file", 10), incoming("incoming\0file", 13);
    auto base = s.status();
    s.git({"checkout", "-b", "other"});
    s.put("scene.txt", incoming);
    s.git({"add", "--", "scene.txt"});
    s.git({"commit", "-m", "incoming scene"});
    s.git({"checkout", base.branch});
    s.put("scene.txt", local);
    CHECK(s.stage({"scene.txt"}).ok && s.commit("local scene").ok);
    auto state = s.status();
    auto bind = s.request(Op::AttachRemote, state);
    bind.origin_url = "https://github.com/artist/scratch.git";
    bind.expected_head = state.head_oid;
    CHECK(s.run(bind).ok);

    if (!s.git({"update-ref", "refs/remotes/origin/" + base.branch, "refs/heads/other"})) return;
    auto merge = s.request(Op::PullFastForward, s.status());
    merge.branch = base.branch;
    CHECK(!s.run(merge).ok);
    CHECK(s.read("scene.txt") == local && !disk::exists(s.root / ".git" / "MERGE_HEAD"));
    merge.operation = Op::PullMerge;
    merge.snapshot = s.status().snapshot;
    merge.confirmed = false;
    CHECK(!s.run(merge).ok);
    CHECK(!disk::exists(s.root / ".git" / "MERGE_HEAD"));
    merge.confirmed = true;
    merge.author_name = "Fixture";
    merge.author_email = "fixture@example.invalid";
    auto paused=s.run(merge);
    CHECK(paused.ok && std::any_of(paused.entries.begin(),paused.entries.end(),
                                   [](const auto& e){return e.conflicted();}));
    CHECK(disk::exists(s.root / ".git" / "MERGE_HEAD"));
    auto sides = s.request(Op::ConflictVersions, s.status());
    sides.path = "scene.txt";
    auto versions = s.run(sides);
    CHECK(versions.ok && versions.base.present && versions.local.present && versions.incoming.present);
    CHECK(versions.base.bytes == "base\n" && versions.local.bytes == local && versions.incoming.bytes == incoming);
    s.put("copy.scene", "existing");
    auto resolve = s.request(Op::Resolve, s.status());
    resolve.path = sides.path;
    resolve.side = pg::Side::Incoming;
    resolve.preserve_as = "copy.scene";
    CHECK(!s.run(resolve).ok && s.read("copy.scene") == "existing");
    CHECK(s.run(sides).local.bytes == local);
    resolve.preserve_as = "local-copy.scene";
    resolve.snapshot = s.status().snapshot;
    CHECK(s.run(resolve).ok);
    CHECK(s.read("local-copy.scene") == local && s.read("scene.txt") == incoming);
    auto resolved = s.status();
    CHECK(std::none_of(resolved.entries.begin(), resolved.entries.end(),
                       [](const auto &e) { return e.conflicted(); }));
  });

  test("Scene merges keep disjoint text edits as whole versions and preview oversized delete conflicts", [] {
    Scratch s("git-delete-conflict");
    if (!s.seed()) return;
    auto main = s.status().branch;
    s.put("scene.txt", "first\nmiddle\nlast\n");
    s.put("large.scene", "before");
    CHECK(s.stage({"large.scene","scene.txt"}).ok && s.commit("base versions").ok);
    s.git({"checkout","-b","incoming"});
    s.put("scene.txt","first\nmiddle\nincoming\n");
    s.git({"rm","--","large.scene"});
    s.git({"add","--","scene.txt"});
    s.git({"commit","-m","incoming edit and deletion"});
    auto incoming=s.status().head_oid;
    s.git({"checkout",main});
    s.put("scene.txt","local\nmiddle\nlast\n");
    s.put("large.scene",std::string(8*1024*1024+1,'L'));
    CHECK(s.stage({"large.scene","scene.txt"}).ok && s.commit("local edits").ok);
    auto state=s.status();
    auto attach=s.request(Op::AttachRemote,state);
    attach.expected_head=state.head_oid;
    attach.origin_url="https://github.com/artist/scratch.git";
    CHECK(s.run(attach).ok);
    s.git({"update-ref","refs/remotes/origin/"+main,incoming});
    auto merge=s.request(Op::PullMerge,s.status());
    merge.author_name="Fixture";
    merge.author_email="fixture@example.invalid";
    auto paused=s.run(merge);
    CHECK(paused.ok && entry(paused,"scene.txt",'U','U'));
    auto preview=s.request(Op::ConflictVersions);
    preview.path="large.scene";
    auto sides=s.run(preview);
    CHECK(sides.ok && sides.local.present && sides.local.metadata_only && sides.local.bytes.empty());
    CHECK(sides.local.oid.size()==40 && sides.local.size==8*1024*1024+1 && !sides.incoming.present);
    auto resolve=s.request(Op::Resolve,s.status());
    resolve.path=preview.path;
    resolve.side=pg::Side::Local;
    CHECK(!s.run(resolve).ok);
    resolve.side=pg::Side::Incoming;
    CHECK(s.run(resolve).ok && !disk::exists(s.root/"large.scene"));
  });

  test("Project Git binds a confirmed HTTPS origin to the reviewed commit and reports a rejected push", [] {
    Scratch s("git-origin");
    if (!s.seed()) return;
    auto state = s.status();
    CHECK(s.run(s.request(Op::Manifest,state)).initial_publish_safe);
    auto bind = s.request(Op::AttachRemote, state);
    bind.expected_head = state.head_oid;
    bind.origin_url = "https://github.com.invalid/artist/scratch.git";
    CHECK(!s.run(bind).ok);
    bind.origin_url = "https://github.com/artist/scratch.git";
    bind.confirmed = false;
    CHECK(!s.run(bind).ok);
    bind.confirmed = true;
    bind.expected_head = std::string(40, '0');
    CHECK(!s.run(bind).ok);
    bind.expected_head = state.head_oid;
    CHECK(s.run(bind).ok);
    state = s.status();
    CHECK(!state.origin_url.empty() && s.network.empty());
    bind.snapshot = state.snapshot;
    CHECK(!s.run(bind).ok);
    auto fetch = s.request(Op::Fetch, state);
    CHECK(s.run(fetch).ok);
    CHECK(s.read("scene.txt") == "base\n");
    auto push = s.request(Op::Push, s.status());
    push.confirmed = false;
    CHECK(!s.run(push).ok);
    CHECK(s.network == std::vector<std::string>{"fetch"});
    push.confirmed = true;
    auto rejected = s.run(push);
    CHECK(!rejected.ok && !rejected.error.empty());
    CHECK((s.network == std::vector<std::string>{"fetch", "push"}));
    CHECK(s.status().head_oid == state.head_oid);
  });

  test("Project Git shows empty history and both parents of a locally merged branch", [] {
    Scratch s("graph-merge");
    CHECK(s.run(s.request(Op::Init)).ok);
    auto empty = s.run(s.request(Op::HistoryGraph));
    CHECK(empty.ok && empty.history.empty());
    if (!s.git({"commit", "--allow-empty", "-m", "Root scene"})) return;
    auto base = s.status();
    if (!s.git({"checkout", "-b", "lighting"}) ||
        !s.git({"commit", "--allow-empty", "-m", "Light study", "-m", "Evening pass"})) return;
    auto topic = s.status().head_oid;
    if (!s.git({"update-ref", "refs/remotes/origin/lighting", topic}) ||
        !s.git({"checkout", base.branch}) ||
        !s.git({"merge", "--no-ff", "-m", "Merge lighting", "lighting"})) return;
    auto merged = s.status().head_oid;
    auto graph = s.run(s.request(Op::HistoryGraph));
    CHECK(graph.ok && graph.history.size() == 3 && graph.head_oid == merged);
    if (graph.history.size() != 3) return;
    const auto &tip = graph.history[0], &side = graph.history[1], &root = graph.history[2];
    CHECK((tip.oid == merged && tip.parents == std::vector<std::string>{base.head_oid, topic}));
    CHECK(std::find(tip.refs.begin(), tip.refs.end(), base.branch) != tip.refs.end());
    CHECK(side.oid == topic && side.parents == std::vector<std::string>{base.head_oid});
    CHECK(side.subject == "Light study" && side.message.find("Evening pass") != std::string::npos);
    CHECK(side.author == "Fixture" && !side.date.empty());
    for (const auto *ref : {"lighting", "origin/lighting"})
      CHECK(std::find(side.refs.begin(), side.refs.end(), ref) != side.refs.end());
    CHECK(root.oid == base.head_oid && root.parents.empty() && s.network.empty());
  });

  test("Project Git requires a current setup preview and preserves an artist's ignore file and origin", [] {
    Scratch s("setup-review");
    auto preview = s.request(Op::PreviewSetup);
    preview.origin_url = "https://example.invalid/artist/project";
    CHECK(!s.run(preview).ok);
    preview.origin_url = "https://github.com/artist/project";
    auto plan = s.run(preview);
    CHECK(plan.ok && !plan.keep_gitignore && !plan.snapshot.empty());
    auto apply = preview;
    apply.operation = Op::ApplySetup;
    apply.snapshot = plan.snapshot;
    apply.confirmed = false;
    CHECK(!s.run(apply).ok);
    CHECK(!disk::exists(s.root / ".git") && !disk::exists(s.root / ".gitignore"));
    const std::string custom = "# local rules\r\n*.tmp";
    s.put(".gitignore", custom);
    apply.confirmed = true;
    auto stale = s.run(apply);
    CHECK(!stale.ok && stale.stale && !disk::exists(s.root / ".git"));
    plan = s.run(preview);
    CHECK(plan.ok && plan.keep_gitignore);
    apply.snapshot = plan.snapshot;
    CHECK(s.run(apply).ok && s.read(".gitignore") == custom);
    CHECK(s.status().origin_url == preview.origin_url);
    preview.origin_url = "https://github.com/artist/another";
    CHECK(!s.run(preview).ok);
    CHECK(s.status().origin_url == apply.origin_url && s.network.empty());
  });

  test("Project Git installs the previewed rules and keeps authored project files visible", [] {
    Scratch s("setup-ignore");
    auto preview = s.run(s.request(Op::PreviewSetup));
    CHECK(preview.ok && !preview.text.empty());
    auto apply = s.request(Op::ApplySetup, preview);
    CHECK(s.run(apply).ok);
    CHECK(s.read(".gitignore") == preview.text);
    disk::create_directory(s.root / ".blendity-recovery");
    disk::create_directory(s.root / "Assets");
    disk::create_directory(s.root / "Assets/.blendity-export-123");
    s.put("Assets/.blendity-export-123/level.scene", "temporary export");
    s.put(".blendity-recovery/autosave.scene", "recovery");
    s.put("Assets/level.scene", "authored");
    s.put("Blendity.project", "metadata");
    auto status = s.status();
    CHECK(status.ok && status.head_oid.empty() && status.origin_url.empty());
    CHECK(entry(status, "Assets/level.scene", '?', '?') && entry(status, "Blendity.project", '?', '?'));
    CHECK(!entry(status, "Assets/.blendity-export-123/level.scene", '?', '?'));
    CHECK(!entry(status, ".blendity-recovery/autosave.scene", '?', '?') && s.network.empty());
  });
}
