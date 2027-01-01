// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_github.h"
#include "hub_shell.h"

#include "../core/core.h"
#include "../platform/platform.h"

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <utility>

namespace bl::hub::github {
namespace gh = project_github;
namespace git = project_git;
namespace disk = std::filesystem;

gh::Result clone(const gh::Request &request, const std::atomic<bool> *cancel, const gh::Commands *commands) {
  gh::Result refused;
  refused.state = gh::State::Invalid;
  refused.message = "Choose an absolute folder outside any existing project or repository.";
  if (request.op != gh::Op::Clone || !request.confirmed || !request.project.is_absolute()) return refused;
  auto path = request.project;
  if (!path.has_filename()) path = path.parent_path();
  std::error_code ec;
  auto parent = disk::canonical(path.parent_path(), ec);
  if (ec || parent != path.parent_path()) return refused;
  for (;;) {
    for (const char *marker : {"Blendity.project", ".git"}) {
      auto info = disk::symlink_status(parent / marker, ec);
      if (info.type() != disk::file_type::not_found) return refused;
    }
    if (parent == parent.root_path()) break;
    parent = parent.parent_path();
  }
  // The service rechecks the account, rejects aliases and requires an empty destination.
  return gh::execute(request, cancel, commands);
}

std::optional<git::Request> checkout(const git::RepositoryState &state, const std::string &unopened_clone,
                                     size_t index) {
  if (!state.repository || unopened_clone.empty() || state.root != unopened_clone ||
      !state.entries.empty() || state.merge_pending || state.snapshot.empty() || index >= state.branches.size())
    return {};
  const auto &branch = state.branches[index];
  if (!branch.selectable || branch.current || branch.oid.empty()) return {};
  git::Request q;
  q.operation = git::Operation::SwitchBranch;
  q.root = disk::u8path(state.root);
  q.snapshot = state.snapshot;
  q.branch = branch.name;
  q.expected_branch_tip = branch.oid;
  q.remote_branch = branch.remote;
  q.editor_ready = q.confirmed = true;
  return q;
}

std::string summary(const git::RepositoryState &state) {
  if (!state.status_error.empty()) return state.status_error;
  if (!state.repository) return "No Git repository in this folder.";
  std::string line = state.branch.empty() ? "Detached HEAD" : state.branch;
  line += state.entries.empty() ? " - clean" : " - changed files: " + std::to_string(state.entries.size());
  if (state.merge_pending) line += " - merge pending";
  for (const auto &b : state.branches) {
    if (!b.current || !b.tracking) continue;
    return line + " - cached " + b.upstream + ": " + std::to_string(b.tracking->first) +
           " ahead, " + std::to_string(b.tracking->second) + " behind";
  }
  return line + " - no cached tracking counts";
}

namespace {
struct Reply {
  gh::Result remote;
  git::Result status;
  std::string error;
};

struct Panel {
  std::string account, url, folder, unopened, notice;
  git::RepositoryState repo;
  git::RepositoryState::Ticket ticket;
  std::atomic<bool> cancel{false};
  std::future<Reply> job;
  enum class Action { Login, Account, Clone, Status, Switch } action = Action::Account;
  bool review = false;

  ~Panel() { cancel = true; }  // The future joins before cancellation storage is destroyed.

  template<typename Work> void start(Action next, Work work, Shell *writer = nullptr) {
    action = next;
    cancel = false;
    review = false;
    notice.clear();
    try {
      job = writer ? writer->write_project(folder, std::move(work))
                   : std::async(std::launch::async, std::move(work));
    } catch (...) {
      repo.clear_status();
      notice = "Could not start GitHub work. Try again.";
    }
  }

  void identify(bool login) {
    account.clear();
    start(login ? Action::Login : Action::Account, [login, stop = &cancel] {
      gh::Request q;
      q.op = login ? gh::Op::BrowserLogin : gh::Op::Account;
      Reply r;
      r.remote = gh::execute(q, stop);
      return r;
    });
  }

  bool valid_folder() {
    try {
      if (folder.find('\0') == std::string::npos && disk::u8path(folder).is_absolute()) return true;
    } catch (const std::exception &) {
      // A pasted path can contain invalid text on Windows.
    }
    notice = "Choose a valid absolute folder path.";
    return false;
  }

  void download(Shell &shell) {
    gh::Request q;
    q.op = gh::Op::Clone;
    q.account = account;
    q.repo_url = url;
    q.project = disk::u8path(folder);
    q.confirmed = true;
    repo.clear_status();
    unopened.clear();
    start(Action::Clone, [q, stop = &cancel] {
      Reply r;
      r.remote = clone(q, stop);
      return r;
    }, &shell);
  }

  void refresh(Shell &shell, std::optional<git::Request> change = {}) {
    if (!valid_folder()) return;
    ticket = repo.begin_status(folder);
    if (!repo.current(ticket)) {
      notice = "Enter an absolute folder path.";
      return;
    }
    start(change ? Action::Switch : Action::Status, [change, status = ticket.request(), stop = &cancel] {
      Reply r;
      if (change) {
        auto result = git::execute(*change, stop);
        if (!result.ok || result.stale) r.error = result.error.empty() ? "Switch failed." : result.error;
      }
      r.status = git::execute(status, stop);
      return r;
    }, change ? &shell : nullptr);
  }

  void complete(Shell &shell) {
    Reply r;
    try {
      r = job.get();
    } catch (...) {
      repo.clear_status();
      notice = "Operation interrupted. Inspect the folder and refresh before retrying.";
      return;
    }
    if (action == Action::Status || action == Action::Switch) {
      if (cancel) repo.clear_status();
      else if (repo.accept_status(ticket, std::move(r.status))) notice = r.error;
      if (cancel) notice = "Cancelled. Check status again before continuing.";
      return;
    }
    notice = cancel ? "Cancelled. Check the active account and destination." : r.remote.message;
    if (cancel || r.remote.state != gh::State::Ok) {
      if (action == Action::Clone) notice += " Keep partial files and retry in another empty folder.";
      if (action == Action::Login) notice += " Check the active account before retrying.";
      if (r.remote.state == gh::State::SignIn || r.remote.state == gh::State::Denied ||
          (!r.remote.account.empty() && account != r.remote.account)) account.clear();
      return;
    }
    account = r.remote.account;
    if (action == Action::Clone) {
      unopened = folder;
      refresh(shell);
      notice = "Cloned the repository.";
    }
  }

  void draw(Page &page);
};

void Panel::draw(Page &page) {
  auto &u = page.ui;
  auto &layout = page.layout;
  auto button = [&](const std::string &name) { return u.button(layout.row(), name); };
  auto line = [&](const std::string &text) {
    for (auto span : u.wrap_lines(text, std::max(1, layout.area.w - 12)))
      u.label(layout.row(), text.substr(span.first, span.second - span.first));
  };
  if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) complete(page.shell);
  if (job.valid()) {
    if (action == Action::Login) {
      line("Wait for GitHub CLI to copy a new XXXX-XXXX code. Paste only that code on github.com/login/device. "
           "If unavailable, cancel and retry with clipboard access and updated GitHub CLI.");
      if (page.window && button("Reopen GitHub device page")) fs::open_external(gh::device_login_url);
    } else {
      line(action == Action::Clone ? "Cloning into " + folder :
           action == Action::Switch ? "Switching branch..." :
           action == Action::Status ? "Checking local status..." : "Checking GitHub account...");
    }
    if (cancel) line("Cancelling...");
    else if (button("Cancel")) cancel = true;
    return;
  }
  if (!notice.empty()) line(notice);
  if (review) {
    line("Clone " + url + " as " + account + " into:");
    line(folder);
    if (button("Confirm clone")) download(page.shell);
    else if (button("Edit details")) review = false;
    return;
  }
  if (!account.empty()) line("GitHub account: " + account);
  if (button("Check active GitHub account")) return identify(false);
  line("GitHub CLI replaces your clipboard with a device code and saves sign-in details in "
       "the system credential store or local user configuration.");
  if (page.window && button("Sign in and copy device code")) return identify(true);
  layout.space(6);
  line("GitHub repository URL");
  u.text_field(u.id("repository"), layout.row(), url, nullptr, "https://github.com/owner/project");
  line("Project folder (new or empty for cloning)");
  const auto previous = folder;
  u.text_field(u.id("destination"), layout.row(), folder);
  if (page.window && button("Choose folder")) {
    std::string selected;
    if (platform::folder_dialog(page.window, "Choose project folder", folder, selected)) folder = selected;
  }
  if (previous != folder) {
    repo.clear_status();
    unopened.clear();
    notice.clear();
  }
  if (button("Review clone")) {
    if (account.empty()) notice = "Sign in or check the active GitHub account first.";
    else if (!gh::parse_repo(url)) notice = "Enter a GitHub.com HTTPS repository URL.";
    else if (valid_folder()) {
      notice.clear();
      review = true;
    }
    return;
  }
  if (button("Check local status")) return refresh(page.shell);
  if (!repo.inspected) return;
  line(summary(repo));
  if (!repo.repository) return;
  if (button("Open project")) {
    unopened.clear();
    auto target = page.request;
    target.project = folder;
    target.scene.clear();
    page.open(target);
    return;
  }
  if (unopened == repo.root && repo.entries.empty() && !repo.merge_pending) {
    for (size_t i = 0; i < repo.branches.size(); ++i) {
      const auto &b = repo.branches[i];
      if (!b.selectable) continue;
      if (button(std::string("Switch to ") + (b.remote ? "origin/" : "") + b.name))
        return refresh(page.shell, checkout(repo, unopened, i));
    }
  }
  if (page.advanced_toggle()) {
    line("HEAD: " + repo.head_oid);
    line("Cached status uses the last clone or fetch. Open Project Git to fetch updates.");
  }
}
}  // namespace
}  // namespace bl::hub::github

namespace bl::hub {
DrawPage github_page() {
  return [panel = std::make_shared<github::Panel>()](Page &page) { panel->draw(page); };
}
}  // namespace bl::hub
