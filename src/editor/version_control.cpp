// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"
#include "git_change_panel.h"
#include "../core/git_stage.h"
#include "git_workflow.h"
#include "../scene/git_partial.h"
#include "../core/git_author.h"
#include "artist126/interface/a126_interface_access.h"
#include "artist126/accounts/a126_accounts_auth.h"
#include "editor_collaboration.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <sys/file.h>
#  include <unistd.h>
#endif

namespace bl {

// Keep a second editor from verifying the pre-checkout tree and removing the
// review while Git is still writing. The OS releases ownership on process exit.
class BranchReviewLock {
 public:
  explicit BranchReviewLock(const std::filesystem::path &file) {
    auto path = file;
    path += ".lock";
#ifdef _WIN32
    handle_ = CreateFileW(path.c_str(), DELETE, 0, nullptr, CREATE_NEW,
                          FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
#else
    fd_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd_ >= 0 && ::flock(fd_, LOCK_EX | LOCK_NB) != 0) {
      ::close(fd_);
      fd_ = -1;
    }
#endif
  }
  BranchReviewLock(const BranchReviewLock &) = delete;
  BranchReviewLock &operator=(const BranchReviewLock &) = delete;
#ifdef _WIN32
  ~BranchReviewLock() { if (held()) CloseHandle(handle_); }
  bool held() const { return handle_ != INVALID_HANDLE_VALUE; }
 private:
  HANDLE handle_;
#else
  ~BranchReviewLock() { if (held()) ::close(fd_); }
  bool held() const { return fd_ >= 0; }
 private:
  int fd_;
#endif
};

namespace {
using Op = project_git::Operation;
using Request = project_git::Request;
using Result = project_git::Result;
using State = VersionControlState;
namespace br = artist126::branch;
namespace stdfs = std::filesystem;
constexpr size_t max_branch_review_bytes = 16 * 1024 * 1024;

std::string branch_review_path(const std::string &prefs) {
  return prefs.empty() ? std::string{} : prefs + ".branch-review";
}

bool lock_branch_review(State &s, const std::string &prefs) {
  const auto path = branch_review_path(prefs);
  if (!path.empty()) {
    auto lock = std::make_shared<BranchReviewLock>(stdfs::u8path(path));
    if (lock->held()) {
      s.review_lock = std::move(lock);
      return true;
    }
  }
  s.notice = "Branch review busy or unavailable. Wait for other editors, then refresh.";
  return false;
}

template<class Review> std::string branch_review_text(const Review &review) {
  std::ostringstream out;
  out << "blendity-branch-review-1\n" << std::quoted(review.root) << '\n'
      << std::quoted(review.before) << '\n' << std::quoted(review.step_before) << '\n'
      << std::quoted(review.source) << '\n' << std::quoted(review.target) << '\n'
      << std::quoted(review.expected) << '\n'
      << review.restart << ' ' << review.workspace << ' ' << review.saving << ' '
      << review.scene_required << ' ' << review.port << '\n';
  for (const auto *group : {&review.saved.additions, &review.saved.changes, &review.saved.deletions}) {
    out << group->size() << '\n';
    for (const auto &path : *group) out << std::quoted(path) << '\n';
  }
  return out.str();
}

bool load_branch_review_text(const std::string &path, std::string &bytes) {
  std::error_code ec;
  const auto size = stdfs::file_size(stdfs::u8path(path), ec);
  return !ec && size > 0 && size <= max_branch_review_bytes &&
         fs::read_prefix(path, static_cast<size_t>(size) + 1, bytes) && bytes.size() == size;
}

bool branch_review_digest(const std::string &value, size_t length) {
  return value.size() == length && value.find_first_not_of("0123456789abcdef") == value.npos;
}

template<class Review> bool read_branch_review(std::istream &in, Review &review) {
  std::string format;
  in >> format >> std::quoted(review.root) >> std::quoted(review.before) >> std::quoted(review.step_before)
     >> std::quoted(review.source) >> std::quoted(review.target) >> std::quoted(review.expected)
     >> review.restart >> review.workspace >> review.saving >> review.scene_required >> review.port;
  if (!in || format != "blendity-branch-review-1" || review.root.empty() ||
      !branch_review_digest(review.before, 64) || !branch_review_digest(review.step_before, 64) ||
      !branch_review_digest(review.source, 40) || !branch_review_digest(review.target, 40) ||
      review.port < 0 || review.port > 65535) return false;
  for (auto *group : {&review.saved.additions, &review.saved.changes, &review.saved.deletions}) {
    size_t count;
    if (!(in >> count) || count > 200000) return false;
    for (size_t i = 0; i < count; ++i) {
      std::string path;
      if (!(in >> std::quoted(path)) || path.empty()) return false;
      group->push_back(std::move(path));
    }
  }
  in >> std::ws;
  return in.eof();
}

bool branch_action(Op op) {
  return op == Op::SwitchBranch || op == Op::CreateBranch || op == Op::MergeBranch;
}

br::AssetDelta workspace_edits(const State &s, bool reverse) {
  br::AssetDelta delta;
  for (const auto &e : s.entries) {
    const bool added = e.index == '?' || e.index == 'A';
    const bool deleted = e.index == 'D' || e.working_tree == 'D';
    auto &paths = added == deleted ? delta.changes :
                  added != reverse ? delta.additions : delta.deletions;
    paths.push_back(e.path);
  }
  return delta;
}

void review_branch(State &s, Request req) {
  s.start("Preview branch changes", false,
          [req, run = s.git_execute](const std::atomic<bool> *cancel) {
    auto preview = br::preview_action(req, run, cancel);
    return [req, preview = std::move(preview)](State &s) mutable {
      if (!preview.ok || s.cancelled.load() || s.snapshot != req.snapshot) {
        s.notice = preview.error.empty() ? "Refresh before reviewing this branch." : preview.error;
        return;
      }
      s.branch_preview = std::move(preview);
      s.delta_page = 0;
      s.pending = req;
      s.pending->expected_branch_tip = s.branch_preview.target;
      s.notice = "Review affected files before confirming.";
    };
  });
}
namespace visual = artist126::visualgit;
namespace scopes = artist126::git;

void draw_thumbnail(ui::Context &u, Recti box, const visual::Preview &image) {
  if (image.pixels.size() != 32 * 32) return;
  const int size = std::min(box.w, box.h);
  const int left = box.x + (box.w - size) / 2;
  for (int y = 0; y < 32; ++y) {
    for (int x = 0; x < 32; ++x) {
      const int x0 = x * size / 32, y0 = y * size / 32;
      u.canvas.fill_rect({left + x0, box.y + y0, (x + 1) * size / 32 - x0, (y + 1) * size / 32 - y0},
                         image.pixels[y * 32 + x]);
    }
  }
}

visual::Preview thumbnail(const std::string &path, const project_git::Version &version,
                          const char *title) {
  visual::Preview image;
  if (!version.present) image.label = "Absent";
  else if (version.metadata_only) image.label = "Preview unavailable (over 8 MiB)";
  else image = visual::preview(path, version.bytes);
  image.label = std::string(title) + "  " + image.label;
  return image;
}

std::string canonical_project(const std::string &path) {
  std::error_code ec;
  auto root = std::filesystem::canonical(std::filesystem::u8path(path), ec);
  return ec ? std::string{} : root.u8string();
}

bool bound_project(const State &s) {
  const auto project = std::filesystem::u8path(canonical_project(s.project));
  if (s.commit_scope.project_prefix.empty()) return project.u8string() == s.root;
  const auto root = scopes::repository_root(project);
  return !root.empty() && root.u8string() == s.root &&
         project.lexically_relative(root).generic_u8string() == s.commit_scope.project_prefix;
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

void draw_dependencies(ui::Context &u, git_change_panel::Panel &view, const std::function<Recti()> &row,
                       const git_workflow::Controls &controls) {
  const auto &review = *view.review;
  if (!review.error.empty()) { controls.label(display(review.error)); u.tooltip(display(review.error)); }
  const auto start = view.dependency_page * 5;
  const auto stop = std::min(start + 5, review.required.size());
  for (size_t i = start; i < stop; ++i) {
    const auto &dependency = review.required[i];
    const auto reason = "Requires " + display(git_change_panel::describe(dependency.change)) +
                        " - " + display(dependency.reason);
    const auto title = "Include " + display(git_change_panel::describe(dependency.change));
    const auto id = "git.dependency." + std::to_string(i);
    if (artist126::ui126::draw_accessible_control(u, row(), {id, title, reason, false, true})) {
      const auto &changes = view.scene->changes;
      const auto it = std::find_if(changes.begin(), changes.end(), [&](const auto &change) {
        return change.object_id == dependency.change.object_id && change.component == dependency.change.component &&
               change.kind == dependency.change.kind && change.before_name == dependency.change.before_name &&
               change.after_name == dependency.change.after_name;
      });
      if (it != changes.end()) {
        const auto index = static_cast<size_t>(it - changes.begin());
        if (!view.tree.checked[index]) view.toggle({{}, index, index + 1});
      }
      return;
    }
    controls.label(display(dependency.reason));
    u.tooltip(reason);
  }
  if (start && controls.button("Previous dependencies", true, "")) --view.dependency_page;
  if (stop < review.required.size() && controls.button("More dependencies", true, "")) ++view.dependency_page;
}

bool draw_selection(State &s, ui::Context &u, const std::function<Recti()> &row,
                    const git_workflow::Controls &controls) {
  auto &view = s.changes_panel;
  const auto button = [&](const char *title, bool enabled = true, const char *why = "") {
    return controls.button(title, enabled, why);
  };
  auto &tree = view.tree;
  if (button("Back to changed files")) {
    view = {};
    return false;
  }
  controls.label((view.scene ? display(view.scene->path) : "Project files") + "  /  " +
                 std::to_string(tree.counts.back()) + " selected");
  const auto first = tree.page * 12;
  const auto end = std::min(first + 12, tree.rows.size());
  for (size_t i = first; i < end; ++i) {
    const auto &item = tree.rows[i];
    const auto caption = display(tree.caption(item));
    if (item.first == item.end) {
      controls.label(caption);
      u.tooltip(caption);
      continue;
    }
    const auto id = "git.selection." + std::to_string(i);
    if (artist126::ui126::draw_accessible_control(u, row(), {id, caption,
          "Toggle this change and its children. Partial means some children are selected.", false, true}))
      view.toggle(item);
  }
  if (first && button("Previous selection rows")) --tree.page;
  if (end < tree.rows.size() && button("More selection rows")) ++tree.page;
  if (view.scene && view.scene->changes.empty()) return false;
  if (view.scene && button("Review dependencies", tree.counts.back() != 0, "Choose at least one saved change."))
    git_change_panel::review_components(s);
  if (view.review && !view.review->ready()) draw_dependencies(u, view, row, controls);
  const bool ready = tree.counts.back() && !s.snapshot.empty() && (!view.scene || (view.review && view.review->ready()));
  return button(view.action_title(), ready,
                "Select changes and review any required components first.");
}

bool thumbnail_supported(std::string_view path) {
  const auto dot = path.find_last_of('.');
  if (dot == path.npos || path.size() - dot > 6) return false;
  std::string extension(path.substr(dot));
  for (char &c : extension)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return extension == ".obj" || extension == ".mat" || extension == ".mtl" ||
         extension == ".scene" || extension == ".png" || extension == ".bmp" ||
         extension == ".tga" || extension == ".jpg" || extension == ".jpeg";
}

const visual::Panel *cached_thumbnail(const State &s, const std::string &path) {
  const auto it = std::find_if(s.thumbnails.begin(), s.thumbnails.end(),
                              [&](const auto &item) { return item.path == path; });
  return it == s.thumbnails.end() ? nullptr : &*it;
}

bool reads_only(Op op) {
  return op == Op::Status || op == Op::History || op == Op::Diff || op == Op::Branches ||
         op == Op::ConflictVersions || op == Op::HistoryGraph || op == Op::PreviewSetup || op == Op::Inventory;
}
bool workspace_action(Op op) {
  return op == Op::SaveWorkspace || op == Op::RestoreWorkspace;
}

bool writes_tree(Op op) {
  return op == Op::PullFastForward || op == Op::PullMerge || op == Op::SwitchBranch ||
         op == Op::MergeBranch || workspace_action(op) || op == Op::Resolve;
}

using StatusTicket = project_git::RepositoryState::Ticket;

void accept_status(State &s, const StatusTicket &ticket, Result result) {
  if (!s.current(ticket)) return;
  const bool valid = result.ok && !result.stale && result.has_repository;
  if (!valid || s.origin_url != result.origin_url) s.remote.reset();
  s.changes_panel = {};
  s.repository_author = valid ? result.repository_author : project_git::RepositoryAuthor{};
  s.visual = {};
  s.thumbnails.clear();
  s.preserve_as.clear();
  if (!valid || (!s.branch.empty() && s.branch != result.branch)) s.excluded.clear();
  s.candidates = valid ? visual::changes(result, {}, s.commit_scope) : visual::Changes{};
  s.eligible = {s.candidates.paths.begin(), s.candidates.paths.end()};
  if (valid && !s.excluded.empty()) {
    std::unordered_set<std::string> keep;
    for (const auto &entry : result.entries)
      if (s.excluded.count(entry.path)) keep.insert(entry.path);
    s.excluded = std::move(keep);
  }
  s.delta_ticket = 0;
  s.accept_status(ticket, std::move(result));
  if (!s.repository) s.picker_open = false;
  if (!s.branch.empty() && !s.head_oid.empty())
    s.branch_picker.model.record_visit("refs/heads/" + s.branch);
  s.history_loaded = false;
  s.history.clear();
  s.history_selection.clear();
  s.history_page = 0;
  s.history_more = false;
  s.history_anchor.clear();
  s.history_graph = {};
  s.files = State::Files::All;
  s.page = std::min(s.page, s.entries.empty() ? size_t(0) : (s.entries.size() - 1) / 12);
  const auto selected = std::find_if(s.entries.begin(), s.entries.end(), [&](const auto &e) { return e.path == s.selected; });
  if (selected == s.entries.end()) s.selected.clear();
  s.details.clear();
  s.detail_page = 0;
  if (!s.status_error.empty()) s.notice = s.status_error;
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

constexpr size_t history_page_size = 12;

std::string ref_labels(const project_git::HistoryCommit &commit) {
  std::string labels;
  for (const auto &ref : commit.refs) labels += (labels.empty() ? "" : ", ") + display(ref);
  return labels;
}

std::vector<std::string> history_details(const State &s) {
  for (const auto &commit : s.history) {
    if (commit.oid != s.history_selection) continue;
    std::vector<std::string> lines{"Commit " + commit.oid, "Author " + display(commit.author), "Date " + display(commit.date)};
    if (commit.parents.empty()) lines.emplace_back("Root commit");
    for (const auto &parent : commit.parents) lines.push_back("Parent " + parent);
    if (!commit.refs.empty()) lines.push_back("Refs " + ref_labels(commit));
    auto message = text_rows(commit.message);
    lines.insert(lines.end(), message.begin(), message.end());
    return lines;
  }
  return {};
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

// Whole-file staging carries explicit paths. Component staging uses the reviewed scene.
bool stages_components(const Request &request) {
  return request.operation == Op::Stage && request.paths.empty();
}

void run_git(State &s, Request request, std::string label, bool thumbnail_only = false) {
  if (s.busy()) return;
  const Op op = request.operation;
  const bool refresh = op == Op::Status || !reads_only(op);
  const auto ticket = refresh ? s.begin_status(s.root) : StatusTicket{};
  if (refresh && !s.current(ticket)) {
    s.notice = s.status_error;
    return;
  }
  if (op == Op::ConflictVersions) {
    s.visual = {};
    s.details.clear();
    s.detail_page = 0;
  }
  auto run = s.git_execute;
  // Whole-file staging always carries explicit paths. A component request must
  // never reach that backend, even if the review was invalidated.
  if (stages_components(request)) {
    const auto &view = s.changes_panel;
    if (!view.confirming_scene || !view.scene || !view.review || !view.review->ready() ||
        request.path != view.scene->path || request.snapshot != view.scene->snapshot ||
        request.snapshot != s.snapshot) {
      s.notice = "Scene review expired. Refresh status before staging.";
      return;
    }
    run = [source = view.scene, chosen = view.selected_changes(), run](const Request &q, const std::atomic<bool> *cancel) {
      if (q.operation == Op::Stage)
        return git_partial::stage(q, source->index, source->saved, chosen, cancel);
      return run(q, cancel);
    };
  }
  if (!reads_only(op)) s.changes_panel = {};
  s.start(label, writes_tree(op) || op == Op::Stage || request.auto_stage, [run = std::move(run), scene_path = writes_tree(op) ? s.review_path : std::string{},
                                   request = std::move(request), op, label, thumbnail_only, ticket, refresh](const std::atomic<bool> *cancel) {
    auto before = saved_scene_bytes(scene_path);
    auto result = run(request, cancel);
    const bool same_scene = before && before == saved_scene_bytes(scene_path);
    std::optional<Result> fresh;
    if (!reads_only(op) && !cancel->load()) {
      fresh = run(ticket.request(), cancel);
    }
    std::vector<std::string> lines;
    if (result.ok && op == Op::Inventory) {
      lines.reserve(result.ignored_paths.size() + 1);
      lines.push_back("Ignored files  " + std::to_string(result.ignored_paths.size()));
      for (const auto &path : result.ignored_paths) lines.push_back(display(path));
    } else if (result.ok && op != Op::Status && !thumbnail_only)
      lines = op == Op::ConflictVersions ? version_rows(result) : text_rows(result.text);
    visual::Panel comparison;
    if (op == Op::Diff && result.ok && !cancel->load()) {
      comparison.path = request.path;
      comparison.left = thumbnail(request.path, result.local, request.staged ? "HEAD" : "Index");
      comparison.right = thumbnail(request.path, result.incoming, request.staged ? "Index" : "Working");
    }
    if (op == Op::ConflictVersions && result.ok && !cancel->load()) {
      comparison.path = request.path;
      comparison.conflict_snapshot = result.snapshot;
      comparison.base = {result.base.present, result.base.metadata_only};
      comparison.local = {result.local.present, result.local.metadata_only};
      comparison.incoming = {result.incoming.present, result.incoming.metadata_only};
      comparison.left = thumbnail(request.path, result.local, "Local");
      comparison.right = thumbnail(request.path, result.incoming, "Incoming");
    }
    result.base = result.local = result.incoming = {};
    return [result = std::move(result), fresh = std::move(fresh), request, op, label, same_scene, thumbnail_only, ticket, refresh,
            comparison = std::move(comparison), lines = std::move(lines)](State &s) mutable {
      if (refresh && !s.current(ticket)) return;
      if (op == Op::Diff && result.ok &&
          (result.snapshot != request.snapshot || request.snapshot != s.snapshot ||
           request.path != s.selected || s.cancelled.load())) {
        s.visual = {};
        s.notice = s.cancelled.load() ? "Comparison canceled." : "Changes are out of date. Refresh status.";
        return;
      }
      if (thumbnail_only) {
        if (!result.ok) {
          s.notice = s.cancelled.load() ? "Thumbnail canceled." : result.error;
          return;
        }
        constexpr size_t cache_capacity = 24;
        if (s.thumbnails.size() == cache_capacity) s.thumbnails.pop_front();
        s.thumbnails.push_back(comparison);
        s.visual = std::move(comparison);
        s.notice.clear();
        return;
      }
      if (op == Op::Diff || !reads_only(op)) s.visual = std::move(comparison);
      if (same_scene) s.review_path.clear();
      s.notice = result.ok ? label + " complete." : result.error;
      if (op == Op::ConflictVersions) {
        if (s.cancelled.load()) {
          s.notice = "Conflict comparison canceled. Compare again to review your choices.";
          return;
        }
        if (!result.ok) return;
        if (result.snapshot != request.snapshot || !comparison.reviewed_conflict(s.selected, s.snapshot)) {
          s.notice = "Conflict comparison is out of date. Refresh status and compare again.";
          return;
        }
        s.visual = std::move(comparison);
      }
      if (op == Op::Status) {
        if (s.cancelled.load()) {
          result = {};
          result.error = "Status canceled. Refresh before making changes.";
        }
        accept_status(s, ticket, std::move(result));
        return;
      }
      if (op == Op::PreviewSetup) {
        if (!result.ok) return;
        s.setup_preview = std::move(lines);
        s.confirmation = result.has_repository ? "Set up this project's repository" : "Initialize this project's repository";
        if (!request.origin_url.empty()) s.setup_preview.push_back("Set origin to " + request.origin_url);
        s.setup_preview.push_back("Local setup only. Review and commit files before a separate push.");
        auto apply = request;
        apply.snapshot = std::move(result.snapshot);
        apply.operation = Op::ApplySetup;
        s.pending = std::move(apply);
        return;
      }
      if (op == Op::HistoryGraph) {
        if (request.history_offset) {
          if (!result.ok) {
            if (result.stale) s.history_more = false;
            return;
          }
          if (request.history_offset != s.history.size() || result.history_anchor != s.history_anchor) return;
          s.history_graph.append(result.history);
          for (auto &commit : result.history) s.history.push_back(std::move(commit));
          s.history_more = result.history_more;
          if (request.history_offset < s.history.size()) ++s.history_page;
          return;
        }
        s.history_loaded = result.ok;
        s.history_limited = result.history_limited;
        s.history_more = result.ok && result.history_more;
        s.history_anchor = std::move(result.history_anchor);
        s.history = result.ok ? std::move(result.history) : std::vector<project_git::HistoryCommit>{};
        s.history_graph = {};
        s.history_graph.append(s.history);
        s.history_page = 0;
        const auto selected = std::find_if(s.history.begin(), s.history.end(), [&](const auto &commit) {
          return commit.oid == s.history_selection;
        });
        if (selected == s.history.end()) s.history_selection.clear();
        else s.history_page = static_cast<size_t>(selected - s.history.begin()) / history_page_size;
        return;
      }
      if (!reads_only(op)) {
        s.snapshot.clear();
        s.history_loaded = false;
        s.history.clear();
        s.history_selection.clear();
        s.history_page = 0;
        s.history_more = false;
        s.history_anchor.clear();
        s.history_graph = {};
        if (op == Op::Commit && result.ok) { s.message.clear(); s.excluded.clear(); }
        if (fresh) {
          const bool both_failed = !result.ok && !fresh->ok;
          accept_status(s, ticket, std::move(*fresh));
          if (both_failed) s.notice = result.error + "  Refresh failed. " + s.notice;
        } else {
          Result unknown;
          unknown.error = "Operation interrupted. Refresh status before retrying.";
          accept_status(s, ticket, std::move(unknown));
        }
      }
      git_workflow::record_result(s, request, result);
      if ((op == Op::Stage || op == Op::Unstage) && !result.ok)
        s.notice = "Refresh status and review the index before retrying. " + s.notice;
      if (op == Op::ApplySetup && result.ok) { s.setup = false; s.setup_url.clear(); }
      s.details = std::move(lines);
      s.detail_page = 0;
    };
  });
}

}  // namespace

bool Editor::write_branch_review(const BranchReview &review, bool continuing) {
  const auto file = branch_review_path(prefs_path_);
  if (file.empty()) return false;
  const auto bytes = branch_review_text(review);
  if (bytes.size() > max_branch_review_bytes) return false;
  for (const auto *group : {&review.saved.additions, &review.saved.changes, &review.saved.deletions}) {
    if (group->size() > 200000) return false;
  }
  if (continuing) {
    std::string prior;
    if (!load_branch_review_text(file, prior) || prior != branch_review_text(branch_review_)) return false;
  }
  const auto path = stdfs::u8path(file);
  const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto staging = stdfs::u8path(file + ".stage-" + std::to_string(unique));
  const auto temporary = staging / "review";
  std::error_code ec;
  if (!stdfs::create_directory(staging, ec)) return false;
  std::ofstream out(temporary, std::ios::binary);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  out.close();
  bool installed = false;
  if (out) {
    if (continuing) stdfs::rename(temporary, path, ec);
    else stdfs::create_hard_link(temporary, path, ec);  // Never replace another editor's paused review.
    installed = !ec;
  }
  stdfs::remove(temporary, ec);
  stdfs::remove(staging, ec);
  return installed;
}

void Editor::restore_branch_review() {
  if (branch_ticket_ || prefs_path_.empty()) return;
  const auto path = branch_review_path(prefs_path_);
  std::error_code ec;
  if (!stdfs::exists(stdfs::u8path(path), ec) && !ec) return;
  branch_ticket_ = branch_gate_.begin();
  branch_gate_.drained(branch_ticket_);
  std::string bytes;
  BranchReview review;
  if (load_branch_review_text(path, bytes)) {
    std::istringstream input(bytes);
    if (read_branch_review(input, review)) {
      branch_review_ = std::move(review);
      auto &state = version_control_state();
      state.branch_preview.ok = true;
      state.notice = "Live Link paused. Review the saved checkout before syncing.";
      return;
    }
  }
  branch_gate_.fail(branch_ticket_);
  version_control_state().notice =
      "Live Link paused because the saved branch review could not be read. Inspect " + path;
}

bool Editor::clear_branch_review() {
  const auto file = branch_review_path(prefs_path_);
  std::string current;
  if (!load_branch_review_text(file, current) || current != branch_review_text(branch_review_)) return false;
  std::error_code ec;
  return stdfs::remove(stdfs::u8path(file), ec) && !ec;
}

VersionControlState::~VersionControlState() {
  cancel();
  if (busy()) job.wait();
}

void VersionControlState::start(const std::string &name, bool changes_worktree, Work work) {
  if (busy() || root.empty()) return;
  if (!project.empty() && !bound_project(*this)) {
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
    clear_status();
    changes_panel = {};
    repository_author = {};
    remote.reset();
    notice = "The operation stopped unexpectedly. Refresh before retrying.";
  }
}

VersionControlState &Editor::version_control_state() {
  if (!version_control_) {
    version_control_ = std::make_shared<State>();
    version_control_->project = project_root_;
    version_control_->root = canonical_project(project_root_);
    auto &s = *version_control_;
    const auto enclosing = scopes::repository_root(std::filesystem::u8path(s.root));
    if (!enclosing.empty() && enclosing.u8string() != s.root) s.containing_repository = enclosing.u8string();
    s.commit_scope.feature = "modeling";
    s.commit_scope.scope = scopes::scope_from_setting(artist_local_.get(
        artist126::settings::Scope::Repository, s.root, "commit")).value_or(scopes::Scope::All);
    if (!headless_ || prefs_for_test_) {
      auto prefs = std::filesystem::u8path(prefs_path_).parent_path();
      version_control_->git_execute = [prefs, run = version_control_->git_execute](
          const Request &q, const std::atomic<bool> *cancel) -> Result {
        if (q.operation == Op::Push || q.operation == Op::Fetch) {
          Request inspect;
          inspect.root = q.root;
          auto status = run(inspect, cancel);
          if (!status.ok) return status;
          const auto preferred = artist126::accounts::load_preference(prefs, status.origin_url);
          if (!preferred.empty()) {
            const auto verified = artist126::accounts::Cli().active(cancel);
            if (verified.state != project_github::State::Ok ||
                !artist126::accounts::matches_preference(verified.active, preferred)) {
              Result refused;
              refused.error = "Check GitHub and switch to the preferred repository account first.";
              return refused;
            }
          }
          if (q.operation == Op::Push) {
            const auto query = [cancel](const auto &args) { return artist126::accounts::Cli().run(args, cancel); };
            if (!q.verified_account || status.origin_url != q.origin_url ||
                project_git::check_push_access(status.origin_url, q.verified_account->login, query) !=
                    project_git::PushAccess::Allowed) {
              Result refused;
              refused.error = "Check the signed-in account and repository write access, then refresh.";
              return refused;
            }
          }
        }
        return run(q, cancel);
      };
    }
    if (version_control_->root.empty()) version_control_->notice = "The project directory is unavailable.";
    else if (branch_ticket_ && version_control_->root == branch_review_.root)
      version_control_->branch_preview.ok = true;
    else if (branch_ticket_ && !branch_review_.root.empty())
      version_control_->notice = "Live Link paused for a branch review in " + branch_review_.root;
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
  if (s.project != project_root_ || (ready && !bound_project(s))) {
    s.cancel();
    if (s.busy() && !ready) return;
    s.poll(false);
    version_control_.reset();
    return;
  }
  if (!s.busy() || ready) s.poll(true);
  if (s.resume_ticket) {
    const auto ticket = std::exchange(s.resume_ticket, 0);
    if (ticket == branch_ticket_ && s.resume_scene == scene_ident_ && branch_review_.root == s.root && s.review_path.empty() &&
        !scene_dirty_ && !pending_change_ && !playing_ && !file_jobs_running() && !blend_job_ &&
        (!branch_review_.scene_required || (scene_ && !scene_->path.empty()))) {
      const auto gate = branch_gate_.state();
      const bool original = s.resume_original && s.checkout_snapshot == branch_review_.before;

      const bool saved = s.resume_saved && s.checkout_snapshot == branch_review_.step_before &&
                         s.checkout_snapshot != branch_review_.before && s.entries.empty();
      const bool ready_sync = !s.resume_original && (!s.resume_saved || saved) &&
          (gate == br::State::AwaitingSync || ((branch_review_.workspace || saved) && gate == br::State::Checkout));
      if ((original && gate != br::State::Live) || ready_sync) {
        if (!clear_branch_review()) {
          s.notice = "Could not clear the saved branch review. Live Link remains paused.";
        } else {
          if (original) {
            branch_gate_.fail(ticket);
            branch_gate_.rollback(ticket, true);
          } else {
            if (gate == br::State::Checkout) branch_gate_.ready(ticket, {});
            branch_gate_.sync(ticket);
          }
          branch_ticket_ = 0;
          const auto restart = branch_review_.restart;
          const auto port = branch_review_.port;
          branch_review_ = {};
          s.notice = restart && !livelink_start(port) ? livelink_error_ : "Branch review complete.";
        }
      }
    }
  }
  if (!s.busy()) s.review_lock.reset();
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
  s.setup = false;
  s.pending.reset();
  dock_open(WindowKind::VersionControl);
}

void Editor::draw_version_control(const Recti &r) {
  auto &s = version_control_state();
  auto &u = ui_;
  const int h = u.row_h() + u.px(3);
  auto row = [&](int i) { return Recti{r.x + u.px(4), r.y + i*h, r.w - u.px(8), h - u.px(2)}; };
  // Share spare space after reserving each label's measured width. At the
  // narrowest sizes keep the project tab on its own row above GitHub and Setup.
  const auto need = [&](const char *text) { return u.font.text_width(text) + u.px(8); };
  Recti project = row(0);
  const int git = need("Project Git"), github = need("GitHub"), setup = need("Setup");
  const bool compact = project.w < git + github + need("Repository Setup");
  const int last = compact ? setup : need("Repository Setup");
  const bool split = project.w < git + github + last;
  const bool stack = project.w < github + last;
  const int tabs = stack ? 3 : split ? 2 : 1;
  Recti remote = row(split ? 1 : 0), settings = row(tabs - 1);
  if (!stack) {
    const int spare = (project.w - github - last - (split ? 0 : git)) / (split ? 2 : 3);
    if (!split) {
      project.w = git + spare;
      remote.x = project.right();
    }
    remote.w = github + spare;
    settings.w = settings.right() - remote.right();
    settings.x = remote.right();
  }
  if (u.button(project, "Project Git", !s.github && !s.setup)) {
    if (s.setup) s.pending.reset();
    if (s.github) s.leave_github_review();
    s.github = s.setup = s.picker_open = false;
  }
  u.tooltip("Inspect changes, commits and branches in this project.");
  if (u.button(remote, "GitHub", s.github)) { s.github = true; s.setup = s.picker_open = false; s.pending.reset(); }
  u.tooltip("Clone or publish a project, and browse or open GitHub pull requests.");
  if (u.button(settings, compact ? "Setup" : "Repository Setup", s.setup)) {
    if (!s.setup) s.pending.reset();
    if (s.github) s.leave_github_review();
    s.setup = true;
    s.picker_open = false;
    s.github = false;
  }
  u.tooltip("Initialize project history or link an existing GitHub repository.");
  const auto directory = display(std::filesystem::u8path(s.root).generic_u8string());
  const auto destination = s.repository ? display(fs::filename(s.root)) + "  /  " + display(s.branch) +
      (s.head_oid.empty() ? "" : "  " + s.head_oid.substr(0, 8)) : directory;
  u.label(row(tabs), destination, u.theme.text_dim);
  u.tooltip("Project " + directory + (s.branch.empty() ? "" : "\nBranch " + display(s.branch)) +
            (s.origin_url.empty() ? "" : "\nOrigin " + display(s.origin_url)));
  u.label(row(tabs + 1), display(s.notice), u.theme.text_bright);
  u.tooltip(s.notice);
  if (s.busy()) {
    if (s.label == "GitHub browser sign-in") {
      u.label(row(tabs + 3), "Wait for a new XXXX-XXXX code. Paste it only on github.com/login/device.");
      if (u.button(row(tabs + 4), "Reopen GitHub Device Page") && !headless_)
        fs::open_external(project_github::device_login_url);
    }
    if (u.button(row(tabs + 2), "Cancel Operation")) s.cancel();
    u.tooltip("Request cancellation of the current command. Check its result before retrying.");
    return;
  }
  if (s.root.empty() || s.project != project_root_) return;
  int head = tabs + 2;
  if (!s.review_path.empty()) {
    u.label(row(head++), "Git may have changed " + display(fs::filename(s.review_path)), u.theme.text_bright);
    if (u.button(row(head++), "Reload Scene from Disk")) {
      const auto path = s.review_path;
      if (!fs::exists(path)) s.notice = branch_ticket_ ?
          "Scene deleted on disk. Open a saved scene from this branch before syncing." :
          "The scene was deleted on disk. Keep the editor copy to save it again.";
      else defer([this, path, scene = s.review_scene] {
        if (version_control_ && scene_ident_ == scene && version_control_->review_path == path)
          open_scene_asked(path);
      });
    }
    u.tooltip("Open the version saved on disk and review any unsaved editor changes first.");
    if (branch_ticket_) {
      u.label(row(head++), "Reload or open a saved scene from this branch before syncing.");
    } else {
      if (u.button(row(head++), "Keep Editor Copy for Next Save")) s.review_path.clear();
      u.tooltip("Keep the current scene open so you can save it again.");
    }
  }
  Recti body{r.x, r.y + head*h, r.w, r.h - head*h};
  if (body.h <= 0) return;
  if (!s.commit_scope.project_prefix.empty() && (s.github || s.setup)) {
    u.label(row(head), "Open the repository root project for setup and GitHub publishing.", u.theme.text);
    return;
  }
  if (s.github) draw_version_control_github(body);
  else draw_version_control_git(body);
}

void Editor::refresh_branch_picker() {
  auto &s = version_control_state();
  Request request;
  request.root = std::filesystem::u8path(s.root);
  run_git(s, std::move(request), "Read branches");
}

void Editor::review_picker_branch(Op op, const std::string &name, bool remote) {
  auto &s = version_control_state();
  s.new_branch = name;
  Request req;
  req.operation = op;
  req.root = std::filesystem::u8path(s.root);
  req.snapshot = s.snapshot;
  req.branch = name;
  req.remote_branch = remote && op == Op::SwitchBranch;
  s.confirmation = (op == Op::CreateBranch ? "Create branch - " :
                    req.remote_branch ? "Track and switch to origin/" : "Switch branch - ") + display(name);
  review_branch(s, std::move(req));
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

  const bool paused_saved = branch_ticket_ && branch_review_.root == s.root && branch_review_.saving &&
                            !branch_review_.workspace && !s.checkout_snapshot.empty() && s.entries.empty() &&
                            s.checkout_snapshot == branch_review_.step_before && s.checkout_snapshot != branch_review_.before;
  const bool can_choose_branch = branch_review_.saving && (branch_review_.workspace || paused_saved);
  if (branch_ticket_ && branch_review_.root == s.root && !s.setup && !s.pending) {
    if (!can_choose_branch || !s.entries.empty()) s.picker_open = false;
    if (branch_review_.workspace && s.delta_ticket != branch_ticket_ && !s.snapshot.empty() &&
        !s.checkout_snapshot.empty() && s.checkout_snapshot != branch_review_.step_before &&
        s.head_oid == branch_review_.target && s.branch == branch_review_.expected && s.review_path.empty() &&
        s.conflicts.empty() && (!branch_review_.saving || s.entries.empty())) {
      if (!branch_review_.saving) s.branch_preview.delta = workspace_edits(s, false);
      s.delta_ticket = branch_ticket_;
    }
    if (!branch_review_.workspace && branch_gate_.state() == br::State::Checkout && s.review_path.empty() &&
        !s.snapshot.empty() && !s.checkout_snapshot.empty() && s.head_oid == branch_review_.target && s.branch == branch_review_.expected && s.entries.empty() &&
        s.checkout_snapshot != branch_review_.step_before && s.delta_ticket != branch_ticket_ && s.branch_preview.ok) {
      s.branch_preview.ok = false;
      s.start("Review checked-out files", false,
              [req = make(Op::Status), source = branch_review_.source, ticket = branch_ticket_,
               run = s.git_execute](const std::atomic<bool> *cancel) {
        auto result = br::actual_delta(req, source, run, cancel);
        return [ticket, result = std::move(result)](State &s) mutable {
          s.notice = result.ok ? "Live Link paused. Review changes before syncing." : result.error;
          s.branch_preview = std::move(result);
          s.delta_page = 0;
          s.delta_ticket = ticket;
        };
      });
      return;
    }
    if (!branch_review_.workspace && branch_gate_.state() == br::State::Checkout && s.delta_ticket == branch_ticket_ && s.branch_preview.ok &&
        s.branch_preview.source == branch_review_.source && s.branch_preview.target == branch_review_.target && s.review_path.empty())
      branch_gate_.ready(branch_ticket_, s.branch_preview.delta);
  }
  if (s.picker_open && !s.picker_popup_open && s.repository && !s.pending && !s.setup) {
    draw_branch_picker(r, [this](Op op, const std::string &name, bool remote) {
      review_picker_branch(op, name, remote);
    });
    return;
  }
  const int h = u.row_h() + u.px(4);
  const auto commit_details = s.history_tab ? history_details(s) : std::vector<std::string>{};
  const bool reviewed_conflict = s.visual.reviewed_conflict(s.selected, s.snapshot);
  int rows = 6;
  if (s.repository) rows += s.branches_tab ? 21 : 41 + static_cast<int>(std::min<size_t>(12, s.entries.size()));
  rows += static_cast<int>(std::min<size_t>(12, s.details.size())) + 2;
  if (!s.visual.path.empty()) rows += 5;
  if (reviewed_conflict) rows += 2;
  if (s.setup) rows = 11;
  if (s.history_tab && !s.setup) {
    const auto drawn = std::min(history_page_size, s.history.size() - std::min(s.history.size(), s.history_page * history_page_size));
    rows = 8 + static_cast<int>(drawn + commit_details.size());
  }
  if (!s.changes_panel.tree.rows.empty() && !s.branches_tab && !s.history_tab && !s.setup) rows = 42;
  if (s.pending) {
    rows = s.pending->operation == Op::ApplySetup ? 5 + static_cast<int>(s.setup_preview.size()) : 5;
    if (branch_action(s.pending->operation)) rows += 16;
    if (!s.commit_scope.project_prefix.empty()) ++rows;
    if (s.pending->operation == Op::Stage || s.pending->operation == Op::Unstage) rows += 14;
    if (s.pending->operation == Op::Commit) rows += 2 + static_cast<int>(s.merge_pending) + static_cast<int>(std::min<size_t>(12, s.commit_files.size()));
  }
  if (branch_ticket_ && branch_review_.root == s.root) rows += 40;
  const int offset = u.begin_scroll(u.id(s.pending ? "vcs_confirm" : s.setup ? "vcs_setup" : s.history_tab ? "vcs_history" :
                                        s.branches_tab ? "vcs_sync" : !s.changes_panel.tree.rows.empty() ? "vcs_selection" : "vcs_files"), r, rows*h);
  int y = r.y - offset;
  auto row = [&] {
    Recti cell{r.x + u.px(4), y, std::max(1, r.w - u.px(20)), h - u.px(3)};
    y += h;
    return cell;
  };
  const auto label = [&](const std::string &text) { u.label(row(), text, u.theme.text); };
  const auto button = [&](const char *text, bool enabled = true, const char *why = "") {
    const auto rect = row();
    // Disabled Git operations remain keyboard stops so the reason can be read.
    if (!enabled) return u.button_enabled(rect, text, false, why);
    const std::string action(text);
    std::string help = "Applies to this project. Changes to the checkout require confirmation.";
    if (action == "Refresh status") help = "Read the current branch, index and project files again.";
    else if (action == "Initialize project repository") help = "Start a local history in this folder and ignore generated output.";
    else if (action == "Push branch") help = "Review sending committed history to origin. Working files and staged changes are excluded.";
    else if (action == "Commit staged") help = "Review the staged files for a local commit. No push is made.";
    else if (action == "Confirm operation") help = s.confirmation;
    else if (action == "Cancel confirmation") help = "Return without starting the operation.";
    const std::string id = "git." + action + (action == "Confirm operation" ? "." + s.confirmation : "");
    return artist126::ui126::draw_accessible_control(u, rect, {id, action, help, false, true});
  };
  const auto field = [&](const char *id, std::string &value, const char *hint) {
    u.text_field(u.id(id), row(), value, nullptr, hint);
  };
  const auto show_delta = [&](const br::AssetDelta &d) {
    label("Added " + std::to_string(d.additions.size()) + "   Edited " +
          std::to_string(d.changes.size()) + "   Removed " + std::to_string(d.deletions.size()));
    const auto total = d.additions.size() + d.changes.size() + d.deletions.size();
    if (s.delta_page * 12 >= total) s.delta_page = 0;
    const auto first = s.delta_page * 12;
    size_t base = 0;
    const auto group = [&](const char *prefix, const std::vector<std::string> &paths) {
      for (size_t i = first > base ? first - base : 0; i < paths.size() && base + i < first + 12; ++i) {
        label(prefix + display(paths[i]));
        u.tooltip(paths[i]);
      }
      base += paths.size();
    };
    group("+ ", d.additions);
    group("~ ", d.changes);
    group("- ", d.deletions);
    if (first && button("Previous changes")) --s.delta_page;
    if (first + 12 < total && button("More changes")) ++s.delta_page;
  };
  if (branch_ticket_ && branch_review_.root == s.root && !s.setup && !s.pending &&
      !(branch_review_.workspace && !branch_review_.saving && !s.conflicts.empty())) {
    label("Live Link paused for branch review");
    const bool reviewed = s.review_path.empty() && !scene_dirty_ && !pending_change_ &&
                          (!branch_review_.scene_required || (scene_ && !scene_->path.empty())) &&
                          !playing_ && !file_jobs_running() && !blend_job_ && !s.snapshot.empty() &&
                          !s.checkout_snapshot.empty() && s.conflicts.empty() &&
                          (s.entries.empty() || (branch_review_.workspace && !branch_review_.saving) ||
                           s.checkout_snapshot == branch_review_.before);
    const bool restored = reviewed && s.checkout_snapshot == branch_review_.before;

    const bool ready = reviewed && (paused_saved ||
                       ((branch_review_.workspace ? s.delta_ticket == branch_ticket_ :
                         branch_gate_.state() == br::State::AwaitingSync) &&
                        s.head_oid == branch_review_.target && s.branch == branch_review_.expected));
    if (!paused_saved && (ready || restored) && branch_review_.saving && !branch_review_.workspace) {
      label("Work set aside before checkout");
      u.push_id("saved-work");
      std::swap(s.delta_page, branch_saved_page_);
      show_delta(branch_review_.saved);
      std::swap(s.delta_page, branch_saved_page_);
      u.pop_id();
      label("Branch changes");
    }
    if (ready) {

      if (paused_saved || (branch_review_.workspace && branch_review_.saving)) show_delta(branch_review_.saved);
      else if (branch_review_.workspace) show_delta(s.branch_preview.delta);
      else if (const auto preview = branch_gate_.preview_view()) show_delta(*preview);
    }
    else if (!restored) label("Review the scene or restore the original checkout, then refresh.");
    if (ready && can_choose_branch && button("Choose branch while paused")) {
      s.picker_open = true;
    } else if (button("Refresh branch status")) {
      s.branch_preview.ok = true;
      s.delta_ticket = 0;
      run_git(s, make(Op::Status), "Check branch");
    } else if ((ready && button("Sync branch changes")) ||
               (restored && button("Resume restored branch"))) {
      if (!lock_branch_review(s, prefs_path_)) { u.end_scroll(); return; }
      s.resume_scene = scene_ident_;
      s.start("Verify branch before resuming", false,
              [req = make(Op::Status), run = s.git_execute, restored, paused_saved,
               ticket = branch_ticket_](const std::atomic<bool> *cancel) {
        auto current = run(req, cancel);
        return [req, restored, paused_saved, ticket, current = std::move(current)](State &s) {
          if (!current.ok || s.cancelled.load() || current.snapshot != req.snapshot) {
            s.notice = "Branch changed or verification stopped. Refresh before syncing.";
            s.snapshot.clear();
            return;
          }
          s.resume_ticket = ticket;
          s.resume_original = restored;
          s.resume_saved = paused_saved;
        };
      });
    }
    u.end_scroll();
    return;
  }
  auto &view = s.changes_panel;
  const auto author = project_git::resolve_author(s.repository_author, s.verified_account);
  const git_workflow::Identity identity{author.name, author.email,
      s.verified_account ? s.verified_account->login : "", {}};
  const auto queue = [&](Request req, const char *what) {
    view.confirming_scene = false;
    if (req.operation == Op::Stage || req.operation == Op::Unstage) {
      s.commit_files.clear();
      s.commit_page = 0;
      for (const auto &path : req.paths) s.commit_files.push_back(display(path));
    }
    if (reads_only(req.operation)) return run_git(s, std::move(req), what);
    s.confirmation = what;
    if (!req.path.empty() && (req.operation == Op::Stage || req.operation == Op::Unstage || req.operation == Op::Resolve))
      s.confirmation += " - " + display(req.path);
    if (branch_action(req.operation)) s.confirmation += " - " + display(req.branch);
    if (workspace_action(req.operation)) {
      req.branch = s.branch;
      s.confirmation += " - " + display(s.branch) + " (stops Live Link and changes project files)";
    }
    if (branch_action(req.operation)) return review_branch(s, std::move(req));
    s.pending = std::move(req);
  };
  if (s.pending) {
    if (!s.commit_scope.project_prefix.empty()) {
      label("Repository  " + display(s.root));
      u.tooltip(display(s.root));
    }
    label(s.confirmation);
    if (branch_action(s.pending->operation)) show_delta(s.branch_preview.delta);
    u.tooltip(s.confirmation);
    if ((s.pending->operation == Op::Stage || s.pending->operation == Op::Unstage) && !s.commit_files.empty()) {
      const auto first = std::min(s.commit_page * 12, s.commit_files.size());
      const auto end = std::min(first + 12, s.commit_files.size());
      for (size_t i = first; i < end; ++i) {
        label(s.commit_files[i]);
        u.tooltip(s.commit_files[i]);
      }
      if (first && button("Previous changes")) --s.commit_page;
      if (end < s.commit_files.size() && button("More changes")) ++s.commit_page;
    }
    if (s.pending->operation == Op::Commit) {
      if (s.merge_pending) {
        label("Full index. Includes all staged files, regardless of scope or exclusions.");
        u.tooltip("Commit scope and file exclusions do not apply when finishing a merge.");
      }
      label(std::to_string(s.commit_files.size()) + (s.pending->auto_stage ? " working files for this local commit" : " staged files for this local commit"));
      const size_t first = s.commit_page * 12;
      for (size_t i = first; i < std::min(first + 12, s.commit_files.size()); ++i) {
        const Recti line = row();
        u.label(line, s.commit_files[i]);
        u.tooltip(s.commit_files[i]);
        if (u.record_buttons) u.button_rects["vcs:staged:" + s.commit_files[i]] = line;
      }
      if (first && button("Previous staged files")) --s.commit_page;
      if (first + 12 < s.commit_files.size() && button("More staged files")) ++s.commit_page;
    }
    if (s.pending->operation == Op::Push) {
      label("Committed history only. No staged or working changes.");
      u.tooltip(s.confirmation);
    }
    if (s.pending->operation == Op::ApplySetup) {
      for (const auto &entry : s.setup_preview) { label(entry); u.tooltip(entry); }
    }
    if (writes_tree(s.pending->operation) && (!board_file_.empty() || !paper_name_.empty())) {
      label("Closes saved Board and Paper documents. Reopen after checkout.");
      u.tooltip("Reopen any saved Board or Paper document after checkout.");
    }
    if (button("Cancel confirmation")) s.pending.reset();
    else if (button("Confirm operation")) {
      Request request = std::move(*s.pending);
      s.pending.reset();
      const bool changes = writes_tree(request.operation);
      const bool holds_files = changes || request.operation == Op::Stage || request.auto_stage;
      if (!bound_project(s)) s.notice = "Project directory changed. Reopen Version Control.";
      else if (auto error = git_workflow::confirmation_error(s, request, identity); !error.empty())
        s.notice = error;
      else if (request.operation == Op::Resolve &&
               (request.path != s.selected || request.snapshot != s.snapshot || !reviewed_conflict))
        s.notice = "Conflict comparison is out of date. Refresh status and compare again.";
      else if (branch_ticket_ && changes &&
               !(branch_review_.workspace && !branch_review_.saving && branch_review_.root == s.root &&
                 !s.conflicts.empty() && request.operation == Op::Resolve) &&
               !(can_choose_branch && branch_review_.root == s.root &&
                 request.operation == Op::SwitchBranch && s.entries.empty() &&
                 (paused_saved || s.delta_ticket == branch_ticket_)))
        s.notice = "Review the paused branch before another checkout.";
      else if (holds_files && (!version_control_documents_ready() || file_jobs_running() || blend_job_ || dialog_ == Dialog::SaveAs || collab_follow_ || collab_dirty_ || collab_capture_serial_))
        s.notice = "Finish pending saves and collaboration work before changing repository files.";
      else if ((changes || stages_components(request)) &&
               (scene_dirty_ || pending_change_ || playing_ || !s.review_path.empty()))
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
        if (request.operation == Op::Push || request.operation == Op::Commit)
          request.verified_account = s.verified_account;
        request.confirmed = true;
        request.editor_ready = true;
        const bool workspace = workspace_action(request.operation);
        if (changes && (branch_action(request.operation) || workspace)) {
          const bool continuing = branch_ticket_ != 0;
          if (s.checkout_snapshot.empty() || (!continuing && branch_gate_.state() != br::State::Live)) {
            s.notice = "Refresh the checkout status before changing branches.";
            u.end_scroll();
            return;
          }
          auto review = continuing ? branch_review_ : BranchReview{};
          review.root = s.root;
          review.step_before = s.checkout_snapshot;
          review.workspace = workspace;
          if (!continuing) {
            review.before = s.checkout_snapshot;
            review.saving = request.operation == Op::SaveWorkspace;
            review.restart = livelink_ && livelink_->running();
            review.scene_required = scene_ && !scene_->path.empty();
            review.port = livelink_requested_port_;
          }
          if (workspace && review.saving) {
            review.saved = workspace_edits(s, true);
            branch_saved_page_ = 0;
          }
          review.source = workspace ? s.head_oid : s.branch_preview.source;
          review.target = workspace ? s.head_oid : s.branch_preview.target;
          review.expected = request.operation == Op::SwitchBranch ? request.branch : s.branch;
          if (!lock_branch_review(s, prefs_path_)) { u.end_scroll(); return; }
          if (!write_branch_review(review, continuing)) {
            s.notice = "Could not save the branch review beside Preferences. Checkout has not started.";
            u.end_scroll();
            return;
          }
          branch_review_ = std::move(review);
          if (!continuing) branch_ticket_ = branch_gate_.begin();
          s.delta_ticket = 0;
          livelink_stop();
          branch_gate_.drained(branch_ticket_);
          s.delta_page = 0;
          s.snapshot.clear();
          s.checkout_snapshot.clear();
        }
        if (branch_ticket_ && request.operation == Op::Resolve) {
          if (!lock_branch_review(s, prefs_path_)) { u.end_scroll(); return; }
          std::string current;
          if (!load_branch_review_text(branch_review_path(prefs_path_), current) ||
              current != branch_review_text(branch_review_)) {
            s.notice = "The saved branch review changed. Refresh before resolving conflicts.";
            u.end_scroll();
            return;
          }
        }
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
  if (s.setup) {
    label(s.repository ? "This project has a Git repository." : "Start Git history for this project.");
    label("Project  " + display(s.root));
    u.tooltip(display(s.root));
    if (!s.has_origin) {
      label("Existing GitHub repository URL (optional)");
      field("vcs_setup_url", s.setup_url, "https://github.com/owner/repository");
    } else {
      label(s.origin_url.empty() ? "Origin configured outside GitHub HTTPS" : "Origin  " + display(s.origin_url));
      if (button("Refresh status")) run_git(s, make(Op::Status), "Refresh status");
    }
    if (button("Preview repository setup")) {
      auto request = make(Op::PreviewSetup);
      if (!s.has_origin) request.origin_url = s.setup_url;
      run_git(s, std::move(request), "Preview repository setup");
    }
    u.end_scroll();
    return;
  }
  if (button("Refresh status")) {
    run_git(s, make(Op::Status), "Refresh status");
    u.end_scroll();
    return;
  }
  if (!s.repository) {
    if (!s.containing_repository.empty()) {
      label("Containing Git repository  " + display(s.containing_repository));
      u.tooltip(display(s.containing_repository));
      if (button("Review containing repository")) {
        const auto project = std::filesystem::u8path(canonical_project(s.project));
        const auto root = scopes::repository_root(project);
        if (root.empty() || root.u8string() != s.containing_repository) {
          s.notice = "Repository changed. Reopen Version Control.";
        } else {
          s.clear_status();
          s.remote.reset();
          s.failed_push.reset();
          s.excluded.clear();
          s.selected.clear();
          s.repository_author = {};
          s.changes_panel = {};
          s.root = root.u8string();
          s.commit_scope.project_prefix = project.lexically_relative(root).generic_u8string();
          s.commit_scope.scope = scopes::scope_from_setting(artist_local_.get(
              artist126::settings::Scope::Repository, s.root, "commit")).value_or(scopes::Scope::All);
          run_git(s, make(Op::Status), "Inspect containing repository");
        }
      }
    } else if (button("Initialize project repository")) s.setup = true;
    u.end_scroll();
    return;
  }
  const auto branch = "Branch  " + display(s.branch.empty() ? "Detached HEAD" : s.branch);
  if (u.button(row(), branch)) {
    s.picker_open = true;
    u.end_scroll();
    return;
  }
  u.tooltip("Search local and remote branches, switch or create a branch.");
  if (s.history_tab) {
    if (button("Changed files")) { s.history_tab = false; s.branches_tab = false; }
    if (button("Refresh history")) run_git(s, make(Op::HistoryGraph), "Refresh history");
    if (!s.history_loaded) label("Refresh history to load the commit graph.");
    else if (s.history.empty()) label("No commits yet.");
    else {
      const size_t first = s.history_page * history_page_size;
      const auto count = std::min(history_page_size, s.history.size() - first);
      artist126::branch::draw_history(u, s.history_graph, s.history, first, count, row(), h, s.history_selection);
      y += static_cast<int>(count - 1) * h;
      if (first && button("Newer commits")) --s.history_page;
      if (first + count < s.history.size() && button("Older commits")) ++s.history_page;
      else if (first + count == s.history.size() && s.history_more && button("Load older commits")) {
        auto request = make(Op::HistoryGraph);
        request.history_offset = s.history.size();
        request.history_anchor = s.history_anchor;
        run_git(s, std::move(request), "Load older commits");
      }
      if (s.history_limited) label("Some refs are available only in Git.");
      for (const auto &entry : commit_details) { label(entry); u.tooltip(entry); }
    }
    u.end_scroll();
    return;
  }
  if (!s.branches_tab) {
    const bool manual = !s.author_name.empty() || !s.author_email.empty();
    const auto &name = manual ? s.author_name : identity.name;
    const auto &email = manual ? s.author_email : identity.email;
    const auto by = name.empty() || email.empty() ? std::string("Author  Enter name and email below") :
                    "Author  " + display(name) + " <" + display(email) + ">";
    const auto summary = [&](const std::string &text) {
      const auto line = row();
      u.label(line, text, u.theme.text);
      u.tooltip(text);
      if (u.record_buttons) u.button_rects["vcs:summary:" + text] = line;
    };
    summary(by);
    summary(identity.account.empty() ? "Push account  Sign in on GitHub" : "Push account  " + display(identity.account));
    summary(std::to_string(s.entries.size()) + " changes  /  " + std::to_string(s.staged.size()) +
            " staged  /  " + std::to_string(s.unstaged.size()) + " unstaged");
  }
  if (button(s.branches_tab ? "Changed files" : "Branches and sync")) {
    s.branches_tab = !s.branches_tab;
    s.details.clear();
  }
  const auto action = [&](const char *what, Op op, bool enabled = true, const char *why = "") {
    if (button(what, enabled, why)) queue(make(op), what);
  };
  if (s.branches_tab) {
    label(!s.has_origin ? "No origin configured" : s.origin_url.empty() ? "Origin outside GitHub HTTPS" :
          "Origin  " + display(s.origin_url));
    if (!s.origin_url.empty()) u.tooltip(display(s.origin_url));
    if (s.commit_scope.project_prefix.empty() && !s.has_origin && button("Link repository")) s.setup = true;
    const bool linked = !s.origin_url.empty();
    if (s.commit_scope.project_prefix.empty() && linked && button("GitHub tools")) s.github = true;
    const char *why = "Link a GitHub HTTPS origin in Repository Setup to sync.";
    field("vcs_merge_local", s.new_branch, "Local branch to merge");
    action("Merge local branch", Op::MergeBranch, !s.new_branch.empty(), "Choose a local branch.");
    if (!s.branch.empty() && !s.head_oid.empty()) {
      if (s.entries.empty()) action("Restore branch work", Op::RestoreWorkspace);
      else action("Save work with branch", Op::SaveWorkspace, s.conflicts.empty(),
                  "Resolve conflicts before saving branch work.");
    }
    action("Fetch", Op::Fetch, linked, why);
    action("Pull fast-forward", Op::PullFastForward, linked, why);
    action("Merge upstream", Op::PullMerge, linked, why);
    git_workflow::draw_push(s, identity, {button, field, label});
  } else {
    using Files = State::Files;
    if (!view.tree.rows.empty()) {
      if (draw_selection(s, u, row, {button, field, label})) {
        auto request = make(view.operation);
        request.path = view.scene ? view.scene->path : "";
        request.paths = view.selected_files();
        queue(std::move(request), view.action_title());
        view.confirming_scene = bool(view.scene);
        for (const auto &change : view.selected_changes())
          s.commit_files.push_back(display(git_change_panel::describe(change)));
      }
      u.end_scroll();
      return;
    }
    if (button("Select project files", !s.unstaged.empty() && !s.snapshot.empty() && !s.merge_pending,
               "Refresh status and finish any merge before choosing unstaged files."))
      git_change_panel::open_files(s, Op::Stage);
    if (button("Select staged files", !s.staged.empty() && !s.snapshot.empty() && !s.merge_pending,
               "Refresh status and finish any merge before choosing staged files."))
      git_change_panel::open_files(s, Op::Unstage);
    action("Inspect ignored files", Op::Inventory);
    const auto mode = s.commit_scope.scope;
    const std::string mode_label = "Commit scope  " + std::string(scopes::scope_setting(mode));
    if (button(mode_label.c_str())) {
      const auto next = mode == scopes::Scope::All ? scopes::Scope::Project :
                        mode == scopes::Scope::Project ? scopes::Scope::Feature : scopes::Scope::All;
      if (edit_artist_setting(artist126::settings::Scope::Repository, s.root, "commit",
                              std::string(scopes::scope_setting(next)))) {
        s.commit_scope.scope = next;
        run_git(s, make(Op::Status), "Refresh commit scope");
      } else s.notice = "Could not save the repository commit scope.";
    }
    u.tooltip("Cycle all changes, active project and feature. Manual staging takes priority.");
    if (mode == scopes::Scope::Feature && button(("Feature  " + s.commit_scope.feature).c_str())) {
      auto &feature = s.commit_scope.feature;
      feature = feature == "modeling" ? "materials" : feature == "materials" ? "lighting" : "modeling";
      run_git(s, make(Op::Status), "Refresh feature selection");
    }
    const std::vector<std::string> filters{"All " + std::to_string(s.entries.size()),
        "Staged " + std::to_string(s.staged.size()), "Unstaged " + std::to_string(s.unstaged.size()),
        "Conflicts " + std::to_string(s.conflicts.size())};
    ui::Layout lay{{r.x + u.px(4), y, std::max(1, r.w - u.px(20)), r.h}, y, 0, h - u.px(3), u.px(3)};
    const auto cells = u.button_cells(lay, filters);
    for (size_t i = 0; i < filters.size(); ++i) {
      if (u.button(cells[i], filters[i], i == static_cast<size_t>(s.files))) {
        s.files = static_cast<Files>(i);
        s.page = 0;
        s.selected.clear();
        s.visual = {};
        s.details.clear();
        s.preserve_as.clear();
      }
    }
    y = lay.y;
    const auto *subset = s.files == Files::Staged ? &s.staged : s.files == Files::Unstaged ? &s.unstaged :
                         s.files == Files::Conflicts ? &s.conflicts : nullptr;
    const size_t count = subset ? subset->size() : s.entries.size();
    const size_t omitted_count = std::count_if(s.excluded.begin(), s.excluded.end(),
        [&](const auto &path) { return s.eligible.count(path); });
    if (s.merge_pending) label("Merge pending  /  " + std::to_string(s.staged.size()) + " staged");
    else if (s.entries.empty()) label("Working tree clean");
    else if (!count) label("No files in this view");
    else {
      label(s.candidates.error.empty() ?
            std::to_string(s.candidates.paths.size() - omitted_count) +
              (s.candidates.manual ? " staged for commit" : " changes for commit") +
              "  /  " + std::to_string(omitted_count) + " excluded" : s.candidates.error);
    }
    const auto first = std::min(s.page * 12, count);
    const auto end = std::min(first + 12, count);
    std::string previous_group;
    for (size_t i = first; i < end; ++i) {
      const size_t index = subset ? (*subset)[i] :
          (s.candidates.grouped.size() == count ? s.candidates.grouped[i] : i);
      const auto &entry = s.entries[index];
      const auto group = visual::group_label(entry.path);
      if (!subset && group != previous_group) label(group);
      previous_group = group;
      const auto text = std::string{entry.index, entry.working_tree} + "  " + display(entry.path) +
                        (entry.original_path.empty() ? "" : " (from " + display(entry.original_path) + ")");
      auto file = row();
      const bool selected = s.selected == entry.path;
      const auto *comparison = selected && s.visual.path == entry.path ? &s.visual : cached_thumbnail(s, entry.path);
      if (comparison) {
        const auto &image = comparison->right.pixels.empty() ? comparison->left : comparison->right;
        if (!image.pixels.empty()) {
          draw_thumbnail(u, {file.x, file.y, file.h, file.h}, image);
          file.x += file.h;
          file.w = std::max(1, file.w - file.h);
        }
      }
      if (u.button(file, !s.merge_pending && s.excluded.count(entry.path) ? "[Excluded] " + text : text, selected)) {
        s.selected = entry.path;
        s.visual = {};
        s.details.clear();
        s.detail_page = 0;
        s.preserve_as.clear();
        if (const auto *cached = cached_thumbnail(s, entry.path)) {
          s.visual = *cached;
        } else if (!entry.conflicted() && entry.index != '!' && entry.working_tree != '!' &&
                   thumbnail_supported(entry.path)) {
          auto request = make(Op::Diff);
          request.paths = {entry.path};
          request.staged = entry.index != ' ' && entry.index != '?';
          run_git(s, std::move(request), "Load thumbnail", true);
        }
      }
      u.tooltip("Inspect " + display(entry.path));
    }
    if (first && button("Previous files")) --s.page;
    if (end < count && button("More files")) ++s.page;
    if (!s.selected.empty()) {
      const auto it = std::find_if(s.entries.begin(), s.entries.end(), [&](const auto &entry) { return entry.path == s.selected; });
      if (it != s.entries.end() && it->conflicted()) {
        action("Compare conflict", Op::ConflictVersions);
        if (s.visual.reviewed_conflict(s.selected, s.snapshot)) {
          const auto &base = s.visual.base;
          const auto &local = s.visual.local;
          const auto &incoming = s.visual.incoming;
          if (local.present && incoming.present) label("Preserve both versions with an unused copy path");
          else if (local.present || incoming.present) label("Keep a copy when choosing a deletion");
          if (!local.present || !incoming.present || !base.present) {
            const std::string deletions = std::string("Deletes file when choosing") +
                (!base.present ? "  Base" : "") + (!local.present ? "  Local" : "") +
                (!incoming.present ? "  Incoming" : "");
            label(deletions);
            u.tooltip(deletions);
          }
          field("vcs_preserve", s.preserve_as, "Optional unused path for the opposite version");
          const auto resolve = [&](const char *what, project_git::Side side, const visual::ConflictSide &chosen,
                                   const visual::ConflictSide &other) {
            const bool copy = !s.preserve_as.empty();
            const char *why = chosen.metadata_only || (copy && other.metadata_only) ? "Resolution exceeds the 8 MiB limit." :
                copy && (side == project_git::Side::Base || !other.present) ? "This choice has no opposite version to preserve." : "";
            if (!button(what, !*why, why)) return;
            auto req = make(Op::Resolve);
            req.side = side;
            req.preserve_as = s.preserve_as;
            const auto copy_path = display(req.preserve_as);
            queue(std::move(req), what);
            if (!chosen.present) s.confirmation += " (delete file)";
            if (copy) s.confirmation += (chosen.present ? " (preserve both, copy opposite version to " :
                                                         " (keep opposite version at ") + copy_path + ")";
          };
          resolve("Use base", project_git::Side::Base, base, {});
          resolve("Use local", project_git::Side::Local, local, incoming);
          resolve("Use incoming", project_git::Side::Incoming, incoming, local);
        }
      } else {
        const auto selected_action = [&](const char *what, Op op, bool staged) {
          const auto &prefix = s.commit_scope.project_prefix;
          const bool in_project = prefix.empty() || s.selected.rfind(prefix + "/", 0) == 0;
          const bool available = op == Op::Diff || (in_project && it != s.entries.end() &&
              !s.snapshot.empty() && project_git::stage_eligible(*it, op, s.ignored_paths));
          if (!button(what, available, "Choose a changed, non-ignored project file on this side of the index.")) return;
          auto req = make(op);
          req.staged = staged;
          req.paths = {s.selected};
          queue(std::move(req), what);
        };
        const bool excluded = s.excluded.count(s.selected) != 0;
        if (!s.merge_pending && s.eligible.count(s.selected) &&
            button(excluded ? "Include in commit" : "Exclude from commit")) {
          if (excluded) s.excluded.erase(s.selected);
          else s.excluded.insert(s.selected);
        }
        if (it != s.entries.end() && !s.merge_pending &&
            (it->working_tree == 'M' || (it->index == 'M' && it->working_tree == ' ')) &&
            std::filesystem::u8path(it->path).extension() == ".scene" && button("Choose scene components"))
          git_change_panel::open_components(s, make(Op::Diff));
        selected_action("Working diff", Op::Diff, false);
        selected_action("Staged diff", Op::Diff, true);
        selected_action("Stage selected", Op::Stage, false);
        selected_action("Unstage selected", Op::Unstage, true);
      }
    }
    git_workflow::draw_commit(s, identity, {button, field, label});
    git_workflow::draw_push(s, identity, {button, field, label});
  }
  if (button("History")) {
    s.history_tab = true;
    run_git(s, make(Op::HistoryGraph), "Refresh history");
  }
  if (!s.branches_tab && !s.visual.path.empty() && s.visual.path == s.selected) {
    const auto header = row();
    const int width = header.w / 2;
    int x = header.x;
    for (const auto *side : {&s.visual.left, &s.visual.right}) {
      u.label({x, header.y, width, header.h}, side->label, u.theme.text);
      u.tooltip(side->label);
      draw_thumbnail(u, {x, y, width, 4 * h}, *side);
      x += width;
    }
    y += 4 * h;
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
