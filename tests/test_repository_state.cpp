// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/repository_session.h"

#include <algorithm>
#include <fstream>

namespace {
namespace git = bl::project_git;
namespace disk = std::filesystem;

disk::path scratch_directory() {
  auto path = disk::absolute(disk::u8path(test_dir())) /
              ("repository-state-" + std::to_string(test_run_stamp()));
  disk::create_directories(path);
  return disk::canonical(path);
}

bool setup_checkout(const disk::path &root, const std::string &name) {
  disk::create_directory(root);
  std::ofstream(root / (name + ".txt"), std::ios::binary) << "artist data";
  git::Request setup;
  setup.root = root;
  setup.operation = git::Operation::PreviewSetup;
  setup.origin_url = "https://github.com/artist/" + name;
  auto preview = git::execute(setup);
  if (!preview.ok) return false;
  setup.snapshot = preview.snapshot;
  setup.operation = git::Operation::ApplySetup;
  setup.confirmed = setup.editor_ready = true;
  return git::execute(setup).ok;
}

git::Result status_fixture() {
  git::Result result;
  result.ok = result.has_repository = result.merge_pending = true;
  result.origin_url = "https://github.com/artist/model";
  result.branch = "model";
  result.head_oid = "revision";
  result.snapshot = "status";
  result.checkout_snapshot = "checkout";
  result.entries = {{'M', 'M', "both", {}}, {'?', '?', "new", {}}, {'U', 'U', "conflict", {}},
                    {'!', '!', "ignored", {}}, {'A', ' ', "added", {}}};
  result.branches.emplace_back();
  return result;
}
}  // namespace

void run_repository_state_tests() {
  test("Setup and Git status switch origins and paths together despite late replies", [] {
    const auto parent = scratch_directory();
    const auto a = parent / "A project", b = parent / "B project";
    const bool ready = setup_checkout(a, "alpha") && setup_checkout(b, "beta");
    CHECK(ready);
    if (!ready) return;
    git::RepositoryState state;
    auto first = state.begin_status(a.u8string());
    auto alpha = git::execute(first.request());
    CHECK(state.accept_status(first, alpha));
    CHECK(state.repository && state.branch == "main" && state.has_origin);
    CHECK(state.origin_url == "https://github.com/artist/alpha");
    auto late = state.begin_status(a.u8string());
    auto second = state.begin_status(b.u8string());
    CHECK(!state.repository && !state.inspected && state.entries.empty());
    CHECK(state.root == b.u8string() && state.origin_url.empty() && state.branch.empty());
    CHECK(state.accept_status(second, git::execute(second.request())));
    CHECK(state.repository && state.branch == "main" && state.root == b.u8string());
    CHECK(state.origin_url == "https://github.com/artist/beta" && state.snapshot != alpha.snapshot);
    CHECK(std::any_of(state.entries.begin(), state.entries.end(),
                      [](const auto &entry) { return entry.path == "beta.txt"; }));
    CHECK(std::none_of(state.entries.begin(), state.entries.end(),
                       [](const auto &entry) { return entry.path == "alpha.txt"; }));
    auto back = state.begin_status(a.u8string());
    CHECK(!state.accept_status(late, alpha));
    CHECK(!state.inspected && state.current(back));
    CHECK(state.accept_status(back, git::execute(back.request())));
    CHECK(state.origin_url == alpha.origin_url && state.snapshot == alpha.snapshot);
    CHECK(!state.accept_status(back, {}));
    for (auto path : {a / "alpha.txt", b / "beta.txt"}) {
      std::ifstream file(path, std::ios::binary);
      std::string bytes;
      std::getline(file, bytes);
      CHECK(bytes == "artist data");
    }
  });

  test("Repository session stages only the reviewed file and rejects partial file fallback", [] {
    const auto root = scratch_directory() / "selected";
    const bool ready = setup_checkout(root, "model");
    CHECK(ready);
    if (!ready) return;
    git::Request request;
    request.root = root;
    auto status = RepositorySession::dispatch_git(request, nullptr);
    CHECK(status.ok);
    request.snapshot = status.snapshot;
    request.operation = git::Operation::Stage;
    request.editor_ready = true;
    CHECK(!RepositorySession::dispatch_git(request, nullptr).ok);
    request.paths = {"model.txt"};
    request.partial_candidate = "not a whole file";
    CHECK(!RepositorySession::dispatch_git(request, nullptr).ok);
    request.partial_candidate.clear();
    CHECK(RepositorySession::dispatch_git(request, nullptr).ok);
    request.operation = git::Operation::Status;
    status = RepositorySession::dispatch_git(request, nullptr);
    CHECK(status.ok);
    CHECK(std::any_of(status.entries.begin(), status.entries.end(), [](const auto &entry) {
      return entry.path == "model.txt" && entry.index == 'A';
    }));
    CHECK(std::any_of(status.entries.begin(), status.entries.end(), [](const auto &entry) {
      return entry.path == ".gitignore" && entry.index == '?';
    }));
    request.operation = git::Operation::Unstage;
    request.snapshot = status.snapshot;
    CHECK(RepositorySession::dispatch_git(request, nullptr).ok);
    request.operation = git::Operation::Status;
    status = RepositorySession::dispatch_git(request, nullptr);
    CHECK(status.ok && std::all_of(status.entries.begin(), status.entries.end(),
                                   [](const auto &entry) { return entry.index == '?'; }));
  });

  test("Project Git only displays the newest refresh and separates conflicted paths", [] {
    git::RepositoryState state;
    const auto root = scratch_directory().u8string();
    auto old = state.begin_status(root);
    auto latest = state.begin_status(root);
    git::RepositoryState other;
    auto unrelated = other.begin_status(root);
    CHECK(!state.accept_status(unrelated, status_fixture()));
    CHECK(state.accept_status(latest, status_fixture()));
    CHECK(!state.accept_status(old, {}));
    CHECK(state.branch == "model" && state.merge_pending && state.has_origin);
    CHECK(state.staged == std::vector<size_t>({0, 4}));
    CHECK(state.unstaged == std::vector<size_t>({0, 1}));
    CHECK(state.conflicts == std::vector<size_t>({2}));
    auto detached = status_fixture();
    detached.branch.clear();
    detached.has_origin = true;
    detached.origin_url.clear();
    CHECK(state.accept_status(state.begin_status(root), detached));
    CHECK(state.repository && state.branch.empty() && state.head_oid == "revision");
    CHECK(state.has_origin && state.origin_url.empty());
    auto pending = state.begin_status(root);
    state.clear_status();
    CHECK(!state.accept_status(pending, detached) && !state.inspected);
  });

  test("GitHub and Project Git discard partial status on errors and unavailable projects", [] {
    git::RepositoryState state;
    auto root = scratch_directory().u8string();
    for (bool stale : {false, true}) {
      CHECK(state.accept_status(state.begin_status(root), status_fixture()));
      auto failure = status_fixture();
      failure.ok = stale;
      failure.stale = stale;
      failure.error = "Refresh failed";
      CHECK(state.accept_status(state.begin_status(root), failure));
      CHECK(state.inspected && !state.repository && state.status_error == failure.error);
      CHECK(!state.has_origin && !state.merge_pending && state.origin_url.empty());
      CHECK(state.branch.empty() && state.head_oid.empty() && state.branches.empty());
      CHECK(state.snapshot.empty() && state.checkout_snapshot.empty() && state.entries.empty());
      CHECK(state.staged.empty() && state.unstaged.empty() && state.conflicts.empty());
    }
    auto empty = state.begin_status(root);
    CHECK(state.accept_status(empty, git::execute(empty.request())));
    CHECK(state.inspected && !state.repository && state.status_error.empty());
    auto pending = state.begin_status(root);
    CHECK(!state.current(state.begin_status("")));
    CHECK(!state.current(pending) && state.root.empty() && !state.status_error.empty());
  });

  test("An invalid Git selection clears the displayed checkout and rejects a late success", [] {
    git::RepositoryState state;
    const auto root = scratch_directory().u8string();
    for (const auto &invalid : {std::string("relative"), root + std::string("\0other", 6)}) {
      CHECK(state.accept_status(state.begin_status(root), status_fixture()));
      auto pending = state.begin_status(root);
      auto rejected = state.begin_status(invalid);
      CHECK(!state.current(rejected) && !state.accept_status(pending, status_fixture()));
      CHECK(state.root.empty() && !state.repository && !state.status_error.empty());
      CHECK(state.origin_url.empty() && state.branch.empty() && state.entries.empty());
      CHECK(state.staged.empty() && state.unstaged.empty() && state.conflicts.empty());
    }
  });
}
