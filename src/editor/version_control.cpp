// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"
#include "editor_collaboration.h"

#include <algorithm>
#include <chrono>

namespace bl {
namespace {
using Op = project_git::Operation;
using Request = project_git::Request;
using Result = project_git::Result;
using State = VersionControlState;

std::string canonical_project(const std::string &path) {
  std::error_code ec;
  auto root = std::filesystem::canonical(std::filesystem::u8path(path), ec);
  return ec ? std::string{} : root.u8string();
}

std::string display(std::string_view value) {
  std::string shown;
  for (unsigned char c : value) {
    if (shown.size() >= 512) { shown += "..."; break; }
    if (c < 32 || c == 127 || c == '\\') shown += strprintf("\\x%02X", static_cast<unsigned>(c));
    else shown += static_cast<char>(c);
  }
  return shown;
}

bool reads_only(Op op) {
  return op == Op::Status || op == Op::History || op == Op::Diff || op == Op::Branches || op == Op::ConflictVersions;
}
bool writes_tree(Op op) {
  return op == Op::PullFastForward || op == Op::PullMerge || op == Op::SwitchBranch ||
         op == Op::Resolve;
}

void accept_status(State &s, Result result) {
  s.inspected = true;
  s.snapshot = result.ok ? std::move(result.snapshot) : "";
  s.repository = result.ok && result.has_repository;
  s.entries = std::move(result.entries);
  s.branch = std::move(result.branch);
  s.origin_url = std::move(result.origin_url);
  s.head_oid = std::move(result.head_oid);
  s.conflict_reviewed = false;
  s.page = std::min(s.page, s.entries.empty() ? size_t(0) : (s.entries.size() - 1) / 12);
  const auto selected = std::find_if(s.entries.begin(), s.entries.end(), [&](const auto &e) { return e.path == s.selected; });
  if (selected == s.entries.end()) s.selected.clear();
  if (!result.ok) s.notice = result.error;
}

std::vector<std::string> text_rows(std::string_view value) {
  std::vector<std::string> rows;
  while (!value.empty() && rows.size() < 1024) {
    const size_t end = value.find('\n');
    rows.push_back(display(value.substr(0, end)));
    if (end == value.npos) return rows;
    value.remove_prefix(end + 1);
  }
  if (!value.empty()) rows.push_back("More output is available in Git.");
  return rows;
}

std::vector<std::string> version_rows(const Result &result) {
  std::vector<std::string> rows;
  auto add = [&](const char *name, const project_git::Version &v) {
    if (!v.present) {
      rows.emplace_back(std::string(name) + ": absent (deleted or never added)");
      return;
    }
    const uint64_t size = v.metadata_only ? v.size : v.bytes.size();
    rows.emplace_back(std::string(name) + ": " + std::to_string(size) + " bytes" +
                      (v.oid.empty() ? "" : "  " + display(v.oid)) + (v.mode.empty() ? "" : "  mode " + display(v.mode)));
    if (v.metadata_only) return;
    const std::string_view sample(v.bytes.data(), std::min<size_t>(v.bytes.size(), 256));
    const bool plain = std::all_of(sample.begin(), sample.end(), [](unsigned char c) {
      return (c >= 32 && c < 127) || c == '\n' || c == '\t' || c == '\r';
    });
    if (!sample.empty() && plain) rows.emplace_back(display(sample) + (v.bytes.size() > sample.size() ? "..." : ""));
  };
  add("Base", result.base);
  add("Local", result.local);
  add("Incoming", result.incoming);
  return rows;
}

// Compare bounded bytes on the worker. An unreadable, deleted or larger scene keeps the reload prompt.
std::optional<std::string> saved_scene_bytes(const std::string &path) {
  if (path.empty()) return {};
  constexpr size_t limit = 4 * 1024 * 1024;
  std::error_code ec;
  const auto size = std::filesystem::file_size(std::filesystem::u8path(path), ec);
  if (ec || size > limit) return {};
  std::string bytes;
  if (!fs::read_prefix(path, static_cast<size_t>(size) + 1, bytes) || bytes.size() != size) return {};
  return bytes;
}

void run_git(State &s, Request request, std::string label) {
  const Op op = request.operation;
  s.start(label, writes_tree(op) || op == Op::Stage, [run = s.git_execute, scene_path = writes_tree(op) ? s.review_path : std::string{},
                                   request = std::move(request), op, label](const std::atomic<bool> *cancel) {
    auto before = saved_scene_bytes(scene_path);
    auto result = run(request, cancel);
    const bool same_scene = before && before == saved_scene_bytes(scene_path);
    std::optional<Result> fresh;
    if (!reads_only(op) && !cancel->load()) {
      Request status;
      status.root = request.root;
      fresh = run(status, cancel);
    }
    std::vector<std::string> lines;
    if (result.ok && op != Op::Status)
      lines = op == Op::ConflictVersions ? version_rows(result) : text_rows(result.text);
    result.base = result.local = result.incoming = {};
    return [result = std::move(result), fresh = std::move(fresh), op, label, same_scene, lines = std::move(lines)](State &s) mutable {
      if (same_scene) s.review_path.clear();
      s.notice = result.ok ? label + " complete." : result.error;
      if (op == Op::Status) { accept_status(s, std::move(result)); return; }
      if (!reads_only(op)) {
        s.snapshot.clear();
        s.conflict_reviewed = false;
        if (op == Op::Commit && result.ok) s.message.clear();
        if (fresh) accept_status(s, std::move(*fresh));
      }
      if (op == Op::ConflictVersions) s.conflict_reviewed = result.ok;
      s.details = std::move(lines);
      s.detail_page = 0;
    };
  });
}

}  // namespace

VersionControlState::~VersionControlState() {
  cancel();
  if (busy()) job.wait();
}

void VersionControlState::start(const std::string &name, bool changes_worktree, Work work) {
  if (busy() || root.empty()) return;
  if (!project.empty() && canonical_project(project) != root) {
    notice = "Project directory changed. Reopen Version Control.";
    return;
  }
  cancelled.store(false);
  label = name;
  notice = name + "...";
  writing = changes_worktree;
  ++operation_id;
  try {
    job = std::async(std::launch::async, [this, work = std::move(work)] { return work(&cancelled); });
  } catch (const std::exception &) {
    writing = false;
    notice = "Could not start a worker. Retry the operation.";
  }
}

void VersionControlState::poll(bool same_project) {
  if (!busy() || job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  writing = false;
  try {
    auto apply = job.get();
    if (same_project && apply) apply(*this);
  } catch (const std::exception &) {
    snapshot.clear();
    notice = "The operation stopped unexpectedly. Refresh before retrying.";
  }
}

VersionControlState &Editor::version_control_state() {
  if (!version_control_) {
    version_control_ = std::make_shared<State>();
    version_control_->project = project_root_;
    version_control_->root = canonical_project(project_root_);
    if (version_control_->root.empty()) version_control_->notice = "The project directory is unavailable.";
  }
  return *version_control_;
}

void Editor::version_control_poll() {
  if (collaboration_paused_for_git_ && !version_control_mutating()) {
    if (collaboration_) collaboration_->resume_after_checkout();
    collaboration_paused_for_git_ = false;
  }
  if (!version_control_) return;
  auto &s = *version_control_;
  const bool ready = s.busy() && s.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
  if (s.project != project_root_ || (ready && s.root != canonical_project(project_root_))) {
    s.cancel();
    if (s.busy() && !ready) return;
    s.poll(false);
    version_control_.reset();
    return;
  }
  if (!s.busy() || ready) s.poll(true);
  if (s.review_scene != scene_ident_ || !scene_ || s.review_path != scene_->path) s.review_path.clear();
}

bool Editor::version_control_mutating() const { return version_control_ && version_control_->writing; }

bool Editor::version_control_save_blocked() {
  if (!version_control_) return false;
  auto &s = *version_control_;
  if (s.writing) s.notice = "Wait for Version Control to finish before saving.";
  else if (s.review_path.empty() || !scene_ || s.review_path != scene_->path || s.review_scene != scene_ident_) return false;
  else s.notice = "Review the scene on disk in Version Control before saving.";
  refuse(s.notice, {}, {});
  return true;
}

void Editor::open_version_control_clone() {
  auto &s = version_control_state();
  s.github = s.clone = true;
  s.pending.reset();
  dock_open(WindowKind::VersionControl);
}

void Editor::draw_version_control(const Recti &r) {
  auto &s = version_control_state();
  auto &u = ui_;
  const int h = u.row_h() + u.px(3);
  auto row = [&](int i) { return Recti{r.x + u.px(4), r.y + i*h, r.w - u.px(8), h - u.px(2)}; };
  Recti bar = row(0);
  bar.w /= 2;
  if (u.button(bar, "Project Git", !s.github)) s.github = false;
  u.tooltip("Inspect changes, commits and branches in this project.");
  bar.x += bar.w;
  if (u.button(bar, "GitHub", s.github)) { s.github = true; s.pending.reset(); }
  u.tooltip("Clone or publish a project, and browse or open GitHub pull requests.");
  u.label(row(1), display(std::filesystem::u8path(s.root).generic_u8string()), u.theme.text_dim);
  u.label(row(2), display(s.notice), u.theme.text_bright);
  u.tooltip(s.notice);
  if (s.busy()) {
    if (u.button(row(3), "Cancel Operation")) s.cancel();
    u.tooltip("Request cancellation of the current command. Check its result before retrying.");
    return;
  }
  if (s.root.empty() || s.project != project_root_) return;
  int head = 3;
  if (!s.review_path.empty()) {
    u.label(row(head++), "Git may have changed " + display(fs::filename(s.review_path)), u.theme.text_bright);
    if (u.button(row(head++), "Reload Scene from Disk")) {
      const auto path = s.review_path;
      if (!fs::exists(path)) s.notice = "The scene was deleted on disk. Keep the editor copy to save it again.";
      else defer([this, path, scene = s.review_scene] {
        if (version_control_ && scene_ident_ == scene && version_control_->review_path == path)
          open_scene_asked(path);
      });
    }
    u.tooltip("Open the version saved on disk and review any unsaved editor changes first.");
    if (u.button(row(head++), "Keep Editor Copy for Next Save")) s.review_path.clear();
    u.tooltip("Keep the current scene open so you can save it again.");
  }
  Recti body{r.x, r.y + head*h, r.w, r.h - head*h};
  if (body.h <= 0) return;
  if (s.github) draw_version_control_github(body);
  else draw_version_control_git(body);
}

void Editor::draw_version_control_git(const Recti &r) {
  auto &s = *version_control_;
  auto &u = ui_;
  const auto make = [&](Op op) {
    Request req;
    req.operation = op;
    req.root = std::filesystem::u8path(s.root);
    req.snapshot = s.snapshot;
    req.path = s.selected;
    req.branch = s.new_branch;
    req.message = s.message;
    req.author_name = s.author_name;
    req.author_email = s.author_email;
    return req;
  };
  if (!s.inspected) {
    run_git(s, make(Op::Status), "Refresh status");
    return;
  }
  const int h = u.row_h() + u.px(4);
  int rows = 6;
  if (s.repository) rows += s.branches_tab ? 9 : 13 + static_cast<int>(std::min<size_t>(12, s.entries.size()));
  rows += static_cast<int>(std::min<size_t>(12, s.details.size())) + 2;
  if (s.pending) rows = 5;
  const int offset = u.begin_scroll(u.id(s.pending ? "vcs_confirm" : s.branches_tab ? "vcs_sync" : "vcs_files"), r, rows*h);
  int y = r.y - offset;
  auto row = [&] {
    Recti cell{r.x + u.px(4), y, std::max(1, r.w - u.px(20)), h - u.px(3)};
    y += h;
    return cell;
  };
  const auto label = [&](const std::string &text) { u.label(row(), text, u.theme.text); };
  const auto button = [&](const char *text, bool enabled = true, const char *why = "") {
    const bool clicked = u.button_enabled(row(), text, enabled, why);
    if (enabled) {
      const std::string_view action(text);
      if (action == "Refresh status") u.tooltip("Read the current branch, index and project files again.");
      else if (action == "Initialize project repository") u.tooltip("Start a local history in this folder and ignore generated output.");
      else u.tooltip("Applies only to the open project's Git checkout. Changes to the checkout require confirmation.");
    }
    return clicked;
  };
  const auto field = [&](const char *id, std::string &value, const char *hint) {
    u.text_field(u.id(id), row(), value, nullptr, hint);
  };
  const auto queue = [&](Request req, const char *what) {
    if (reads_only(req.operation)) return run_git(s, std::move(req), what);
    s.confirmation = what;
    if (!req.path.empty() && (req.operation == Op::Stage || req.operation == Op::Unstage || req.operation == Op::Resolve))
      s.confirmation += " - " + display(req.path);
    if (req.operation == Op::Commit) s.confirmation += " - " + display(req.message);
    if (req.operation == Op::SwitchBranch || req.operation == Op::CreateBranch) s.confirmation += " - " + display(req.branch);
    if (req.operation == Op::Push) s.confirmation += " - " + display(s.branch) + " to " + display(s.origin_url);
    if (!req.preserve_as.empty()) s.confirmation += " (keep opposite version at " + display(req.preserve_as) + ")";
    s.pending = std::move(req);
  };
  if (s.pending) {
    label(s.confirmation);
    if (writes_tree(s.pending->operation) && (!board_file_.empty() || !paper_name_.empty()))
      label("Closes saved Board and Paper documents; reopen after checkout.");
    u.tooltip(s.confirmation);
    if (button("Cancel confirmation")) s.pending.reset();
    else if (button("Confirm operation")) {
      Request request = std::move(*s.pending);
      s.pending.reset();
      const bool changes = writes_tree(request.operation);
      const bool holds_files = changes || request.operation == Op::Stage;
      if (canonical_project(project_root_) != s.root) s.notice = "Project directory changed. Reopen Version Control.";
      else if (holds_files && (!version_control_documents_ready() || file_jobs_running() || dialog_ == Dialog::SaveAs || collab_follow_ || collab_dirty_ || collab_capture_serial_))
        s.notice = "Finish pending saves and collaboration work before changing repository files.";
      else if (changes && (scene_dirty_ || pending_change_ || playing_ || !s.review_path.empty()))
        s.notice = "Save the scene, finish pending jobs and leave collaboration before changing project files.";
      else {
        if (holds_files && collaboration_) {
          if (!collaboration_->pause_for_checkout()) {
            s.notice = "Finish pending collaboration work or reopen the project outside the shared session.";
            u.end_scroll();
            return;
          }
          collaboration_paused_for_git_ = true;
        }
        request.confirmed = true;
        request.editor_ready = true;
        if (changes && scene_) {
          s.review_scene = scene_ident_;
          s.review_path = scene_->path;
        }
        if (changes) version_control_close_documents();
        run_git(s, std::move(request), s.confirmation);
      }
    }
    u.end_scroll();
    return;
  }
  if (button("Refresh status")) run_git(s, make(Op::Status), "Refresh status");
  if (!s.repository) {
    if (button("Initialize project repository")) queue(make(Op::Init), "Initialize project repository");
    u.end_scroll();
    return;
  }
  label("Branch: " + display(s.branch));
  if (button(s.branches_tab ? "Changed files" : "Branches and sync")) {
    s.branches_tab = !s.branches_tab;
    s.details.clear();
  }
  const auto action = [&](const char *what, Op op, bool enabled = true, const char *why = "") {
    if (button(what, enabled, why)) queue(make(op), what);
  };
  if (s.branches_tab) {
    action("List branches", Op::Branches);
    field("vcs_branch", s.new_branch, "Branch name");
    action("Create branch", Op::CreateBranch, !s.new_branch.empty(), "Enter a branch name.");
    action("Switch branch", Op::SwitchBranch, !s.new_branch.empty(), "Enter a branch name.");
    action("Fetch", Op::Fetch);
    action("Pull fast-forward", Op::PullFastForward);
    action("Merge upstream", Op::PullMerge);
    action("Push branch", Op::Push);
  } else {
    label("Index / working tree");
    if (s.entries.empty()) label("Working tree clean");
    const auto first = std::min(s.page * 12, s.entries.size());
    const auto end = std::min(first + 12, s.entries.size());
    for (size_t i = first; i < end; ++i) {
      const auto &entry = s.entries[i];
      const auto text = std::string{entry.index, entry.working_tree} + "  " + display(entry.path) +
                        (entry.original_path.empty() ? "" : " (from " + display(entry.original_path) + ")");
      if (u.button(row(), text, s.selected == entry.path)) {
        s.selected = entry.path;
        s.details.clear();
        s.conflict_reviewed = false;
        s.preserve_as.clear();
      }
      u.tooltip("Inspect " + display(entry.path));
    }
    if (first && button("Previous files")) --s.page;
    if (end < s.entries.size() && button("More files")) ++s.page;
    if (!s.selected.empty()) {
      const auto it = std::find_if(s.entries.begin(), s.entries.end(), [&](const auto &entry) { return entry.path == s.selected; });
      if (it != s.entries.end() && it->conflicted()) {
        action("Compare conflict", Op::ConflictVersions);
        if (s.conflict_reviewed) {
          field("vcs_preserve", s.preserve_as, "Optional unused path for the opposite version");
          const auto resolve = [&](const char *what, project_git::Side side) {
            if (!button(what, side != project_git::Side::Base || s.preserve_as.empty(), "Choose local or incoming to keep the opposite version.")) return;
            auto req = make(Op::Resolve);
            req.side = side;
            req.preserve_as = s.preserve_as;
            queue(std::move(req), what);
          };
          resolve("Use base", project_git::Side::Base);
          resolve("Use local", project_git::Side::Local);
          resolve("Use incoming", project_git::Side::Incoming);
        }
      } else {
        const auto selected_action = [&](const char *what, Op op, bool staged) {
          if (!button(what)) return;
          auto req = make(op);
          req.staged = staged;
          req.paths = {s.selected};
          queue(std::move(req), what);
        };
        selected_action("Working diff", Op::Diff, false);
        selected_action("Staged diff", Op::Diff, true);
        selected_action("Stage selected", Op::Stage, false);
        selected_action("Unstage selected", Op::Unstage, true);
      }
    }
    field("vcs_author", s.author_name, "Commit author name (optional)");
    field("vcs_email", s.author_email, "Commit author email (optional)");
    field("vcs_commit", s.message, "Commit message");
    action("Commit staged", Op::Commit, !s.message.empty(), "Enter a commit message.");
    action("History", Op::History);
  }
  const auto start = std::min(s.detail_page * 12, s.details.size());
  for (size_t i = start; i < std::min(start + 12, s.details.size()); ++i) {
    label(s.details[i]);
    u.tooltip(s.details[i]);
  }
  if (start && button("Previous output")) --s.detail_page;
  if (start + 12 < s.details.size() && button("More output")) ++s.detail_page;
  u.end_scroll();
}

}  // namespace bl
