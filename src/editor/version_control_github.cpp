// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"
#include "../core/project_github.h"
#include "artist126/accounts/a126_accounts_activity.h"
#include "artist126/accounts/a126_accounts_repos.h"

#include <algorithm>
#include <limits>
#include <optional>

namespace bl {
namespace gh = project_github;
namespace auth = artist126::accounts;

enum class GithubPage { Pulls, Draft, Clone, Publish, Repositories, Activity };

struct VersionControlGithubState {
  size_t review_generation = 0;
  GithubPage page = GithubPage::Pulls;
  std::string account, url, destination, base = "main", head, title, body;
  std::string listed_url;
  std::vector<gh::Pull> pulls;
  std::optional<gh::Pull> detail;
  auth::PullReview detail_review;
  std::optional<gh::Request> pending;
  std::vector<std::string> publish_files;
  size_t file_page = 0, detail_page = 0;
  std::string inspected_remote, created_commit, cloned_folder;
  bool seed_origin = true;
  auth::BrowserSignIn sign_in;
  std::string sign_in_login;
  std::filesystem::path preferences;
  std::string preferred_repository, preferred_account;
  std::vector<auth::Account> accounts;
  auth::RepositoryPage repositories;
  auth::AccountActivity activity;
  std::string activity_repository;
  std::optional<auth::RepositoryRow> selected_repository;
  bool show_accounts = false;
  int height = 0;
};

namespace {
bool contains_path(const std::filesystem::path &parent, const std::filesystem::path &child) {
  auto a = parent.begin(), b = child.begin();
  for (; a != parent.end() && b != child.end(); ++a, ++b)
    if (*a != *b) return false;
  return a == parent.end();
}

bool separate_clone_folder(const gh::Request &request, const std::string &project) {
  if (!request.project.is_absolute()) return false;
  std::error_code ec;
  auto source = std::filesystem::weakly_canonical(std::filesystem::u8path(project), ec);
  if (ec) return false;
  auto dest = std::filesystem::weakly_canonical(request.project, ec);
  if (ec || contains_path(source, dest) || contains_path(dest, source)) return false;
  // On a case-insensitive volume the same directory can have several spellings.
  for (auto dir = dest; !dir.empty(); dir = dir.parent_path()) {
    if (std::filesystem::equivalent(source, dir, ec)) return false;
    if (dir == dir.root_path()) break;
  }
  return true;
}

void clear_pulls(VersionControlGithubState &g) {
  g.detail.reset();
  g.detail_review = {};
  g.detail_page = 0;
  g.pulls.clear();
  g.listed_url.clear();
}

void clear_repository_selection(VersionControlGithubState &g) {
  g.cloned_folder.clear();
  g.selected_repository.reset();
}

void update_active(VersionControlState &s, const std::string &account) {
  auto &g = *s.remote;
  if (s.verified_account && !auth::matches_preference(account, s.verified_account->login))
    s.verified_account.reset();
  if (g.account != account) {
    clear_pulls(g);
    g.repositories = {};
    clear_repository_selection(g);
    g.activity = {};
  }
  g.account = account;
  for (auto &row : g.accounts) row.active = auth::matches_preference(g.account, row.login);
}

void browser_login(VersionControlState &s) {
  s.leave_github_review();
  s.verified_account.reset();
  update_active(s, {});
  s.start("GitHub browser sign-in", false, [commands = s.account_commands_for_test](const std::atomic<bool> *cancel) {
    gh::Request request;
    request.op = gh::Op::BrowserLogin;
    auto result = gh::execute(request, cancel, commands.get());
    auto profile = result.state == gh::State::Ok ?
        RepositorySession::profile(result.account, cancel, commands.get()) : std::nullopt;
    return [result = std::move(result), profile = std::move(profile)](VersionControlState &current) {
      if (current.cancelled.load() || result.state != gh::State::Ok || !profile) {
        current.notice = result.message + " Check the active GitHub account again.";
        return;
      }
      current.verified_account = profile;
      update_active(current, profile->login);
      current.notice = "Signed in as " + profile->login + ".";
    };
  });
}

enum class AccountAction { Refresh, Switch, Remember, CompleteSignIn };

void run_accounts(VersionControlState &s, AccountAction action, std::string login = {}) {
  const auto preferences = s.remote->preferences;
  const auto url = s.remote->url;
  if (action == AccountAction::Switch) {
    s.verified_account.reset();
    update_active(s, {});
  }
  s.start("Checking GitHub accounts", false,
          [action, login = std::move(login), preferences, url,
           commands = s.account_commands_for_test](const std::atomic<bool> *cancel) {
    const auth::Cli cli(commands.get());
    auto result = action == AccountAction::Switch ? cli.switch_account(login, cancel) :
                  action == AccountAction::Refresh ? cli.accounts(cancel) : cli.active(cancel);
    if (action == AccountAction::Remember && result.state == gh::State::Ok) {
      if (!auth::matches_preference(result.active, login))
        result.message = "The active GitHub account changed. Check the account before saving your preference.";
      else if (cancel->load())
        result.message = "Cancelled.";
      else if (!auth::save_preference(preferences, url, result.active))
        result.message = "Could not save the local repository account preference.";
      else
        result.message = "Preferred GitHub account saved for this repository.";
    }
    auto preferred = auth::load_preference(preferences, url);
    auto profile = result.state == gh::State::Ok ?
        RepositorySession::profile(result.active, cancel, commands.get()) : std::nullopt;
    return [action, url, profile = std::move(profile), preferred = std::move(preferred), login = std::move(login),
            result = std::move(result)](VersionControlState &current) {
      auto &g = *current.remote;
      current.notice = result.message;
      if (action == AccountAction::Refresh) g.accounts = std::move(result.accounts);
      if (current.cancelled.load()) {
        update_active(current, {});
        current.notice = "Account check cancelled. Check the active account again.";
        return;
      }
      update_active(current, result.active);
      current.verified_account = profile;
      g.preferred_repository = auth::repository_key(url);
      g.preferred_account = std::move(preferred);
      if (action != AccountAction::CompleteSignIn || result.state != gh::State::Ok) return;
      if (current.cancelled.load()) {
        current.notice = "Sign-in verification cancelled.";
      } else if (!auth::matches_preference(result.active, login)) {
        current.notice = "GitHub CLI is active as " + result.active + ". Finish signing in as " + login + " and verify again.";
      } else if (!g.sign_in.complete(std::chrono::steady_clock::now())) {
        current.notice = "The sign-in window expired. Start sign-in again.";
      } else {
        g.sign_in_login.clear();
        current.notice = "Signed in as " + result.active + ".";
      }
    };
  });
}

void run_repositories(VersionControlState &s, int page) {
  auto &g = *s.remote;
  g.repositories = {};
  g.selected_repository.reset();
  s.start("Loading GitHub repositories", false,
          [account = g.account, page, generation = g.review_generation,
           commands = s.account_commands_for_test](const std::atomic<bool> *cancel) {
    auto result = auth::repositories(auth::Cli(commands.get()), account, page, cancel);
    return [generation, result = std::move(result)](VersionControlState &current) mutable {
      auto &remote = *current.remote;
      if (generation != remote.review_generation || !current.github) return;
      if (current.cancelled.load()) {
        current.notice = "Repository listing cancelled. Refresh to try again.";
        return;
      }
      current.notice = result.message;
      update_active(current, result.account);
      remote.repositories = std::move(result);
    };
  });
}

void run_activity(VersionControlState &s) {
  auto &g = *s.remote;
  g.activity = {};
  s.start("Loading GitHub account activity", false,
          [account = g.account, preferences = g.preferences, url = g.url, generation = g.review_generation,
           commands = s.account_commands_for_test](const std::atomic<bool> *cancel) {
    auto preferred = auth::load_preference(preferences, url);
    auto activity = auth::account_activity(auth::Cli(commands.get()), account, preferred, cancel);
    return [generation, preferred = std::move(preferred), url, activity = std::move(activity)](
               VersionControlState &current) mutable {
      auto &remote = *current.remote;
      if (generation != remote.review_generation || !current.github) return;
      if (current.cancelled.load()) {
        current.notice = "Account activity refresh cancelled.";
        return;
      }
      current.notice = activity.message;
      update_active(current, activity.account);
      remote.preferred_repository = auth::repository_key(url);
      remote.preferred_account = std::move(preferred);
      remote.activity_repository = remote.preferred_repository;
      remote.activity = std::move(activity);
    };
  });
}

bool reads_pulls(gh::Op op) { return op == gh::Op::List || op == gh::Op::View; }

void verify_pull_read(const auth::Cli &cli, const gh::Request &request, gh::Result &result,
                      auth::PullReview &review, const std::atomic<bool> *cancel) {
  const auto repo = gh::parse_repo(request.repo_url);
  if (request.op == gh::Op::View && repo && !result.pulls.empty()) {
    review = auth::pull_review(cli, *repo, request.number, request.account, cancel);
    result.account = review.account;
    if (!auth::matches_preference(review.account, request.account)) {
      result.state = review.state;
      result.message = review.message;
    }
    return;
  }
  const auto verified = cli.active(cancel);
  result.account = verified.active;
  if (verified.state != gh::State::Ok) {
    result.state = verified.state;
    result.message = verified.message;
  } else if (!auth::matches_preference(verified.active, request.account)) {
    result.state = gh::State::Invalid;
    result.message = "The active GitHub account changed. Check the account before refreshing.";
  }
}

void run_request(VersionControlState &s, gh::Request request, const char *label) {
  const auto root = s.root;
  auto execute = s.github_execute;
  const auto preferences = s.remote->preferences;
  const bool read_pulls = reads_pulls(request.op);
  if (request.op == gh::Op::List) clear_pulls(*s.remote);
  if (request.op == gh::Op::Clone) s.remote->cloned_folder.clear();
  if (request.op == gh::Op::View) {
    s.remote->detail.reset();
    s.remote->detail_review = {};
  }
  s.start(label, false, [request, root, execute, preferences, git = s.git_execute,
                         generation = s.remote->review_generation, commands = s.account_commands_for_test,
                         read_pulls](const std::atomic<bool> *cancel) -> VersionControlState::Apply {
    gh::Result result;
    auth::PullReview review;
    const auto preferred = auth::load_preference(preferences, request.repo_url);
    bool request_executed = false;
    if (!preferred.empty() && !auth::matches_preference(request.account, preferred))
      result.message = "Switch to the repository's preferred GitHub account before proceeding.";
    else if (request.op == gh::Op::Clone && !separate_clone_folder(request, root))
      result.message = "Choose an absolute destination outside the active project.";
    else {
      request_executed = true;
      result = execute ? execute(request, cancel) : gh::execute(request, cancel, commands.get());
    }
    bool invalidate_active = request_executed && request.op != gh::Op::PreparePublish &&
        gh::parse_repo(request.repo_url) && auth::matches_preference(request.account, {}) &&
        result.account.empty() &&
        (result.state == gh::State::Invalid || result.state == gh::State::SignIn ||
         result.state == gh::State::MissingTool || result.state == gh::State::Denied);
    if (read_pulls && result.state == gh::State::Ok && (!execute || commands)) {
      verify_pull_read(auth::Cli(commands.get()), request, result, review, cancel);
      invalidate_active = result.account.empty() && result.state != gh::State::Ok;
    }
    if (request.op == gh::Op::PreparePublish && result.state == gh::State::Ok) {
      project_git::Request manifest;
      manifest.root = request.project;
      manifest.operation = project_git::Operation::Manifest;
      const auto reviewed = git(manifest, cancel);
      if (!reviewed.ok || !reviewed.initial_publish_safe || reviewed.head_oid != result.commit) {
        result.state = gh::State::Invalid;
        result.message = reviewed.ok ? "Initial publication requires one parentless commit containing only regular files." : reviewed.error;
      }
    }
    return [request, generation, preferred, read_pulls, invalidate_active, review = std::move(review),
            result = std::move(result)](VersionControlState &current) mutable {
      auto &g = *current.remote;
      if ((read_pulls || request.op == gh::Op::PreparePublish) &&
          (generation != g.review_generation || !current.github)) return;
      if (read_pulls && (current.cancelled.load() || result.state != gh::State::Ok)) clear_pulls(g);
      if (read_pulls && current.cancelled.load()) {
        current.notice = "Pull request refresh cancelled.";
        return;
      }
      current.notice = result.message;
      if (request.op == gh::Op::Account || !result.account.empty() || invalidate_active)
        update_active(current, result.account);
      if (!request.repo_url.empty()) {
        g.preferred_repository = auth::repository_key(request.repo_url);
        g.preferred_account = preferred;
      }
      if (request.op == gh::Op::CreatePrivate &&
          (result.state == gh::State::VerifyRemote || result.state == gh::State::PushRequired)) {
        g.inspected_remote = request.repo_url;
        g.created_commit = result.state == gh::State::PushRequired ? request.commit : "";
      }
      if (result.state != gh::State::Ok) return;
      if (request.op == gh::Op::Clone && current.github && generation == g.review_generation && g.url == request.repo_url &&
          auth::matches_preference(g.account, request.account))
        g.cloned_folder = request.project.u8string();
      if (request.op == gh::Op::PreparePublish) {
        auto publish = request;
        publish.op = gh::Op::CreatePrivate;
        publish.commit = result.commit;
        publish.confirmed = true;
        g.publish_files = std::move(result.files);
        g.file_page = 0;
        g.pending = std::move(publish);
      }
      if (request.op == gh::Op::List) {
        g.pulls = std::move(result.pulls);
        g.detail.reset();
        g.listed_url = request.repo_url;
      }
      if ((request.op == gh::Op::View || request.op == gh::Op::Draft) && !result.pulls.empty()) {
        g.listed_url = request.repo_url;
        g.detail = std::move(result.pulls.front());
        g.detail_review = std::move(review);
        g.detail_page = 0;
        g.page = GithubPage::Pulls;
      }
    };
  });
}

void review_origin(VersionControlState &s, const std::string &url, const std::string &commit) {
  project_git::Request status;
  status.root = std::filesystem::u8path(s.root);
  s.start("Checking private repository binding", false,
          [run = s.git_execute, status, url, commit](const std::atomic<bool> *cancel) {
    auto result = run(status, cancel);
    return [status, url, commit, result = std::move(result)](VersionControlState &current) {
      if (!result.ok || result.head_oid != commit || !result.origin_url.empty()) {
        current.notice = result.ok ? "The commit or origin changed. Refresh Project Git before proceeding." : result.error;
        return;
      }
      auto bind = status;
      bind.operation = project_git::Operation::AttachRemote;
      bind.snapshot = result.snapshot;
      bind.origin_url = url;
      bind.expected_head = commit;
      current.github = false;
      current.setup = current.history_tab = false;
      current.branches_tab = true;
      current.confirmation = "Set origin to " + url + " for commit " + commit;
      current.pending = std::move(bind);
    };
  });
}

std::string display_path(const std::string &path) {
  std::string shown;
  for (char c : path) {
    if (c == '\n') shown += "\\n";
    else if (c == '\r') shown += "\\r";
    else if (c == '\t') shown += "\\t";
    else if (c == '\\') shown += "\\\\";
    else if (static_cast<unsigned char>(c) < 32 || c == 127)
      shown += strprintf("\\x%02X", static_cast<unsigned char>(c));
    else shown += c;
  }
  return shown;
}

void lines(ui::Context &u, ui::Layout &lay, const std::string &value) {
  for (auto span : u.wrap_lines(value, std::max(1, lay.area.w)))
    u.label(lay.row(), value.substr(span.first, span.second - span.first));
}

void field(ui::Context &u, ui::Layout &lay, const char *label, std::string &value) {
  u.label(lay.row(), label);
  u.text_field(u.id(label), lay.row(), value, nullptr, label);
}

void clear_review(VersionControlGithubState &g) {
  ++g.review_generation;
  g.pending.reset();
  g.publish_files.clear();
  g.file_page = 0;
}

void show_repository_access(ui::Context &u, ui::Layout &lay, const auth::RepositoryRow &row) {
  lines(u, lay, std::string(auth::visibility_label(row.visibility)) + "  /  " + auth::access_label(row.access));
}

void draw_repositories(ui::Context &u, ui::Layout &lay, VersionControlState &s) {
  auto &g = *s.remote;
  if (g.account.empty()) {
    lines(u, lay, "Check your GitHub account to list its repositories.");
    return;
  }
  if (u.button(lay.row(), "Refresh Repositories")) {
    run_repositories(s, 1);
    return;
  }
  if (u.button(lay.row(), "Create Private Repository")) {
    g.url = "https://github.com/" + g.account + "/";
    g.seed_origin = false;
    clear_repository_selection(g);
    g.page = GithubPage::Publish;
    return;
  }
  const auto &page = g.repositories;
  if (page.state != gh::State::Ok || !auth::matches_preference(g.account, page.account)) return;
  lines(u, lay, "Repository page " + std::to_string(page.page));
  if (page.page > 1 && u.button(lay.row(), "Previous Repository Page")) {
    run_repositories(s, page.page - 1);
    return;
  }
  if (page.has_next && page.page < std::numeric_limits<int>::max() && u.button(lay.row(), "Next Repository Page")) {
    run_repositories(s, page.page + 1);
    return;
  }
  if (page.rows.empty()) lines(u, lay, "No repositories on this page.");
  for (const auto &row : page.rows) {
    const auto name = row.repo.owner + "/" + row.repo.name;
    if (!gh::parse_repo(row.repo.url())) {
      lines(u, lay, name + "  /  Open unavailable");
    } else if (u.button(lay.row(), "Open " + name)) {
      clear_repository_selection(g);
      g.url = row.repo.url();
      g.seed_origin = false;
      g.selected_repository = row;
      g.destination.clear();
      g.page = GithubPage::Clone;
      return;
    }
    show_repository_access(u, lay, row);
  }
}
void draw_activity(ui::Context &u, ui::Layout &lay, VersionControlState &s) {
  auto &g = *s.remote;
  if (g.account.empty()) {
    lines(u, lay, "Check your GitHub account to see recent activity.");
    return;
  }
  if (u.button(lay.row(), "Refresh Account Activity")) {
    run_activity(s);
    return;
  }
  if (g.activity.state != gh::State::Ok || !auth::matches_preference(g.account, g.activity.account) ||
      g.activity_repository != auth::repository_key(g.url))
    return;
  if (g.activity.events.empty()) lines(u, lay, "No recent account activity.");
  for (const auto &event : g.activity.events) {
    lines(u, lay, event.repository.owner + "/" + event.repository.name + "  " + event.type);
    lines(u, lay, event.created_at);
  }
}
}  // namespace

void auth::set_commands_for_test(VersionControlState &state, gh::Commands commands) {
  state.account_commands_for_test = std::make_shared<const gh::Commands>(std::move(commands));
}

void VersionControlState::leave_github_review() {
  if (!remote) return;
  clear_review(*remote);
  remote->repositories = {};
  remote->selected_repository.reset();
  remote->activity = {};
  clear_pulls(*remote);
}

void Editor::draw_version_control_github(const Recti &r) {
  auto &s = *version_control_;
  if (!s.remote) {
    s.remote = std::make_shared<VersionControlGithubState>();
    if (s.verified_account) s.remote->account = s.verified_account->login;
  }
  auto &g = *s.remote;
  if (g.preferences.empty() && (!headless_ || prefs_for_test_))
    g.preferences = std::filesystem::u8path(prefs_path_).parent_path();
  if (g.seed_origin && !g.pending && g.url != s.origin_url) {
    clear_repository_selection(g);
    g.url = s.origin_url;
  }
  if (s.clone) {
    clear_repository_selection(g);
    g.page = GithubPage::Clone;
    g.pending.reset();
    s.clone = false;
  }
  auto &u = ui_;
  auto sid = u.id("vc-github-scroll") ^ static_cast<ui::Id>(g.page);
  const int off = u.begin_scroll(sid, r, g.height);
  ui::Layout lay{{r.x + u.px(4), r.y, std::max(1, r.w - u.px(22)), r.h}, r.y - off, 0, u.row_h(), u.px(2)};
  const auto button = [&](const char *label) {
    const bool clicked = u.button(lay.row(), label);
    u.tooltip("Uses the selected GitHub.com repository and account. Publishing requires confirmation.");
    return clicked;
  };
  const auto finish = [&] {
    g.height = lay.y + off - r.y;
    u.end_scroll();
  };
  if (s.busy()) { u.label(lay.row(), "Working..."); finish(); return; }

  if (g.pending) {
    const auto req = *g.pending;
    lines(u, lay, req.repo_url + (req.account.empty() ? "" : " as " + req.account));
    if (req.op == gh::Op::Clone) {
      if (g.selected_repository) show_repository_access(u, lay, *g.selected_repository);
      lines(u, lay, "Clone into " + req.project.u8string());
    }
    if (req.op == gh::Op::Draft) {
      lines(u, lay, req.branch + " into " + req.base);
      lines(u, lay, req.title);
      lines(u, lay, req.body);
    }
    if (req.op == gh::Op::CreatePrivate) {
      lines(u, lay, "Create an empty private repository for this initial commit. Attaching origin and pushing require separate confirmations.");
      const auto destination = gh::parse_repo(req.repo_url);
      if (destination)
        lines(u, lay, "GitHub must permit " + req.account + " to create private repositories under " + destination->owner + ".");
      lines(u, lay, req.commit);
      constexpr size_t count = 12;
      const size_t end = std::min(g.file_page + count, g.publish_files.size());
      u.label(lay.row(), std::to_string(g.publish_files.size()) + " committed files");
      for (size_t i = g.file_page; i < end; ++i) lines(u, lay, display_path(g.publish_files[i]));
      if (g.file_page > 0 && button("Previous files")) g.file_page -= count;
      if (end < g.publish_files.size() && button("Next files")) g.file_page = end;
    }
    if (button("Confirm GitHub action")) {
      g.pending.reset();
      run_request(s, req, "GitHub");
    } else if (button("Back to editing")) clear_review(g);
    finish();
    return;
  }

  const std::vector<std::string> pages{"Pull requests", "Draft PR", "Clone", "Publish", "Repositories", "Activity"};
  const auto cells = u.button_cells(lay, pages);
  const char *page_help[] = {"Inspect pull request files, commits and checks.", "Review a draft for your pushed branch.",
                             "Open a GitHub project in a separate editor.", "Review project files before private publication.",
                             "Browse repositories for the active GitHub account.",
                             "View recent GitHub account activity."};
  for (size_t i = 0; i < pages.size(); ++i) {
    if (u.button(cells[i], pages[i], static_cast<size_t>(g.page) == i))
      g.page = static_cast<GithubPage>(i);
    u.tooltip(page_help[i]);
  }
  gh::Request req;
  req.project = std::filesystem::u8path(s.root);
  req.account = g.account;
  if (!g.account.empty()) u.label(lay.row(), "Signed in as " + g.account);
  if (button("Check GitHub account")) {
    if (s.github_execute && !s.account_commands_for_test) {
      req.op = gh::Op::Account;
      run_request(s, req, "Checking GitHub account");
    } else {
      run_accounts(s, AccountAction::Refresh);
    }
  }
  lines(u, lay, "GitHub CLI replaces the clipboard with a device code and saves sign-in in the system credential store or a local file.");
  if (button("Sign in and copy device code")) {
    if (!headless_ || (s.account_commands_for_test && s.account_commands_for_test->open_browser))
      browser_login(s);
    else
      s.notice = "Browser sign-in needs an interactive session.";
    finish();
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  auto sign_in = g.sign_in.state(now);
  if (sign_in != auth::BrowserSignIn::State::Waiting && button("Sign in with GitHub CLI")) {
    g.sign_in.begin(now);
    g.sign_in_login.clear();
    sign_in = g.sign_in.state(now);
  }
  if (sign_in == auth::BrowserSignIn::State::Waiting) {
    lines(u, lay, "Run the command in your terminal and enter its device code on GitHub.");
    lines(u, lay, gh::browser_login);
    lines(u, lay, "GitHub CLI uses your system credential store when available and can fall back to a local credentials file.");
    if (button("Copy sign-in command") && u.clipboard_set) u.clipboard_set(gh::browser_login);
    if (button("Open GitHub device sign-in") && !headless_) fs::open_external(auth::device_url);
    lines(u, lay, "After the terminal confirms sign-in, enter the GitHub login you used.");
    field(u, lay, "Expected GitHub login", g.sign_in_login);
    if (button("Verify completed sign-in")) {
      if (auth::matches_preference(g.sign_in_login, {}))
        run_accounts(s, AccountAction::CompleteSignIn, g.sign_in_login);
      else
        s.notice = "Enter the expected GitHub login before verifying sign-in.";
    }
    if (button("Cancel sign-in")) {
      g.sign_in.cancel();
      s.notice = "Sign-in instructions closed. Stop the sign-in command from your terminal.";
    }
  } else if (sign_in == auth::BrowserSignIn::State::Expired) {
    lines(u, lay, "Sign-in window expired. Stop the old terminal command and start again for a fresh code.");
  }
  if (button("Manage GitHub accounts")) g.show_accounts = !g.show_accounts;
  if (g.show_accounts) {
    lines(u, lay, "Switching accounts changes the active account for GitHub CLI on this computer.");
    for (const auto &account : g.accounts) {
      if (account.active || !account.valid) {
        lines(u, lay, account.login + (account.active ? " (active)" : " (sign in again)"));
        continue;
      }
      if (u.button(lay.row(), "Switch to " + account.login))
        run_accounts(s, AccountAction::Switch, account.login);
      u.tooltip("Switch the active GitHub CLI account and verify it.");
    }
  }
  if (g.page == GithubPage::Repositories) {
    draw_repositories(u, lay, s);
    finish();
    return;
  }
  if (g.page == GithubPage::Activity) {
    draw_activity(u, lay, s);
    finish();
    return;
  }
  const auto old_url = g.url;
  field(u, lay, "GitHub repository HTTPS URL", g.url);
  if (old_url != g.url) {
    g.seed_origin = false;
    clear_repository_selection(g);
  }
  if (!s.origin_url.empty() && g.url != s.origin_url && button("Use project origin")) {
    g.url = s.origin_url;
    g.seed_origin = true;
    clear_repository_selection(g);
  }
  if (g.url != g.listed_url) {
    clear_pulls(g);
  }
  const auto target = gh::parse_repo(g.url);
  if (target) {
    lines(u, lay, (g.url == s.origin_url ? "Origin  " : "Destination  ") + target->owner + "/" + target->name);
    if (button("Open repository on GitHub")) fs::open_external(target->url());
  } else if (!g.url.empty()) {
    lines(u, lay, "Use https://github.com/owner/repository");
  }
  req.repo_url = g.url;
  const auto repository = auth::repository_key(g.url);
  if (g.show_accounts && !repository.empty()) {
    if (repository == g.preferred_repository && !g.preferred_account.empty())
      lines(u, lay, "Preferred account for this repository: " + g.preferred_account);
    if (!g.account.empty() && button("Remember active account for this repository"))
      run_accounts(s, AccountAction::Remember, g.account);
  }
  switch (g.page) {
  case GithubPage::Clone:
    if (g.selected_repository) show_repository_access(u, lay, *g.selected_repository);
    field(u, lay, "New or empty destination folder", g.destination);
    if (button("Choose destination folder")) {
      defer([this, remote = s.remote] {
        std::string chosen;
        auto result = pick_folder("Choose an empty destination folder", fs::parent(project_root_), chosen);
        if (version_control_ && version_control_->remote == remote && result == PathPick::Chosen)
          remote->destination = std::move(chosen);
      });
    }
    if (!g.cloned_folder.empty()) {
      lines(u, lay, "Cloned into " + g.cloned_folder);
      if (button("Open cloned project in new editor")) {
        const auto self = editor_executable();
        if (s.open_clone_for_test) s.open_clone_for_test(g.cloned_folder);
        else if (headless_ || self.empty() || !sys::start_program({self, "--project", g.cloned_folder}))
          s.notice = "Could not open the cloned project.";
      }
    }
    if (button("Review clone")) {
      req.project = std::filesystem::u8path(g.destination);
      if (!req.project.is_absolute()) {
        s.notice = "Choose an absolute destination outside the active project.";
      } else {
        req.op = gh::Op::Clone;
        req.confirmed = true;
        g.pending = req;
      }
    }
    break;
  case GithubPage::Draft:
    if (!s.branch.empty() && g.head != s.branch && g.url == s.origin_url && target &&
        button("Use current branch")) g.head = s.branch;
    field(u, lay, "Pushed head branch", g.head);
    field(u, lay, "Base branch", g.base);
    field(u, lay, "Pull request title", g.title);
    field(u, lay, "Description", g.body);
    if (button("Review draft pull request")) {
      req.op = gh::Op::Draft;
      req.branch = g.head;
      req.base = g.base;
      req.title = g.title;
      req.body = g.body;
      req.confirmed = true;
      g.pending = req;
    }
    break;
  case GithubPage::Publish:
    if (!g.inspected_remote.empty() && g.inspected_remote == g.url) {
      if (g.created_commit.empty())
        lines(u, lay, "Creation could not be verified. Inspect this repository on GitHub before taking further action.");
      else if (!s.has_origin) {
        lines(u, lay, "The private repository is ready. Set origin, then confirm Push branch in Project Git.");
        if (button("Review setting origin")) review_origin(s, g.inspected_remote, g.created_commit);
      } else if (s.origin_url != g.url) {
        lines(u, lay, "The project origin differs from this destination. Check Repository Setup before pushing.");
      } else if (button("Review branch for push")) {
        s.github = false;
        s.history_tab = false;
        s.branches_tab = true;
      }
    } else if (button("Review files for private repository")) {
      if (g.account.empty() || !gh::parse_repo(g.url)) {
        s.notice = "Check your GitHub account and enter the destination HTTPS URL first.";
      } else {
        req.op = gh::Op::PreparePublish;
        run_request(s, req, "Reading committed files");
      }
    }
    break;
  case GithubPage::Pulls:
    if (g.selected_repository) show_repository_access(u, lay, *g.selected_repository);
    if (button("Refresh pull requests")) { req.op = gh::Op::List; run_request(s, req, "Loading pull requests"); }
    if (g.listed_url.empty() || g.listed_url != g.url) break;
    if (!g.detail && g.pulls.empty()) lines(u, lay, "No open pull requests.");
    if (g.detail) {
      const auto &pr = *g.detail;
      lines(u, lay, "#" + std::to_string(pr.number) + " " + pr.title);
      lines(u, lay, pr.head + " into " + pr.base);
      lines(u, lay, auth::review_label(g.detail_review));
      auto body_end = std::min<size_t>(1600, pr.body.size());
      while (body_end && body_end < pr.body.size() && (static_cast<unsigned char>(pr.body[body_end]) & 0xc0) == 0x80) --body_end;
      lines(u, lay, pr.body.substr(0, body_end));
      if (body_end < pr.body.size()) lines(u, lay, "Open on GitHub for the full description.");
      if (button("Open pull request on GitHub")) {
        auto repo = gh::parse_repo(g.listed_url);
        if (repo && pr.number > 0)
          fs::open_external("https://github.com/" + repo->owner + "/" + repo->name + "/pull/" + std::to_string(pr.number));
      }
      constexpr size_t page_size = 12;
      const size_t total = pr.checks.size() + pr.commits.size() + pr.files.size();
      const size_t end = std::min(g.detail_page + page_size, total);
      for (size_t i = g.detail_page; i < end; ++i) {
        if (i < pr.checks.size()) {
          const auto &check = pr.checks[i];
          lines(u, lay, check.name.substr(0, 256) + "  " + check.state.substr(0, 64));
        } else if (i < pr.checks.size() + pr.commits.size()) {
          const auto &commit = pr.commits[i - pr.checks.size()];
          lines(u, lay, commit.oid.substr(0, 8) + "  " + commit.title.substr(0, 256));
        } else {
          const auto &file = pr.files[i - pr.checks.size() - pr.commits.size()];
          lines(u, lay, display_path(file.path) + "  +" + std::to_string(file.additions) + " -" + std::to_string(file.deletions));
        }
      }
      if (g.detail_page && button("Previous PR details")) g.detail_page -= page_size;
      if (end < total && button("More PR details")) g.detail_page = end;
      if (button("Back to pull requests")) {
        g.detail.reset();
        g.detail_review = {};
      }
    } else {
      for (const auto &pr : g.pulls) {
        std::string label = "#" + std::to_string(pr.number) + (pr.draft ? " Draft  " : "  ") + pr.title;
        if (u.button(lay.row(), label)) {
          req.op = gh::Op::View;
          req.number = pr.number;
          run_request(s, req, "Loading pull request");
        }
        u.tooltip("Inspect " + label);
      }
    }
    break;
  case GithubPage::Repositories:
  case GithubPage::Activity:
    break;
  }
  finish();
}

}  // namespace bl
