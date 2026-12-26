// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"
#include "artist126/accounts/a126_accounts_auth.h"
#include "editor_collaboration.h"

#include <algorithm>
#include <chrono>

namespace bl {
namespace {
using Op = project_git::Operation;
using Request = project_git::Request;
using Result = project_git::Result;
using State = VersionControlState;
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
         workspace_action(op) || op == Op::Resolve;
}

void accept_status(State &s, Result result) {
  s.visual = {};
  s.thumbnails.clear();
  s.preserve_as.clear();
  if (result.ok && !s.branch.empty() && s.branch != result.branch) s.excluded.clear();
  s.candidates = visual::changes(result, {}, s.commit_scope);
  s.eligible = {s.candidates.paths.begin(), s.candidates.paths.end()};
  if (result.ok && !s.excluded.empty()) {
    std::unordered_set<std::string> keep;
    for (const auto &entry : result.entries)
      if (s.excluded.count(entry.path)) keep.insert(entry.path);
    s.excluded = std::move(keep);
  }
  s.inspected = true;
  s.merge_pending = result.ok && result.merge_pending;
  s.snapshot = result.ok ? std::move(result.snapshot) : "";
  s.repository = result.ok && result.has_repository;
  s.has_origin = result.has_origin || !result.origin_url.empty();
  s.branches = std::move(result.branches);
  if (!s.repository) s.picker_open = false;
  s.entries = std::move(result.entries);
  // Rebuild once per status, even for a large worktree. MM belongs to both views.
  s.staged.clear();
  s.unstaged.clear();
  s.conflicts.clear();
  for (size_t i = 0; i < s.entries.size(); ++i) {
    const auto &e = s.entries[i];
    if (e.conflicted()) s.conflicts.push_back(i);
    else {
      if (e.index != ' ' && e.index != '?' && e.index != '!') s.staged.push_back(i);
      if (e.working_tree != ' ' && e.working_tree != '!') s.unstaged.push_back(i);
    }
  }
  s.branch = std::move(result.branch);
  s.origin_url = std::move(result.origin_url);
  s.head_oid = std::move(result.head_oid);
  s.history_loaded = false;
  s.history.clear();
  s.history_selection.clear();
  s.history_page = 0;
  s.files = State::Files::All;
  s.page = std::min(s.page, s.entries.empty() ? size_t(0) : (s.entries.size() - 1) / 12);
  const auto selected = std::find_if(s.entries.begin(), s.entries.end(), [&](const auto &e) { return e.path == s.selected; });
  if (selected == s.entries.end()) s.selected.clear();
  s.details.clear();
  s.detail_page = 0;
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

void draw_history_graph(ui::Context &u, State &s, Recti first_row, int row_step) {
  const size_t first = s.history_page * history_page_size;
  const size_t end = std::min(first + history_page_size, s.history.size());
  const int graph_width = std::max(1, std::min(u.px(116), first_row.w / 3));
  const uint32_t colors[]{Color::hex(0x71b7ff), Color::hex(0x67ca91), Color::hex(0xf2ad65),
                          Color::hex(0xdba0fb), Color::hex(0xf684aa), Color::hex(0x68d7df)};
  std::vector<std::string> lanes;
  const auto lane_for = [&](const std::string &oid) {
    auto lane = std::find(lanes.begin(), lanes.end(), oid);
    if (lane != lanes.end()) return static_cast<size_t>(lane - lanes.begin());
    lane = std::find(lanes.begin(), lanes.end(), std::string{});
    if (lane == lanes.end()) { lanes.push_back(oid); return lanes.size() - 1; }
    *lane = oid;
    return static_cast<size_t>(lane - lanes.begin());
  };
  const auto x = [&](size_t lane) { return first_row.x + u.px(8) + static_cast<int>(lane) * u.px(10); };
  std::map<std::string, size_t> positions;
  for (size_t i = 0; i < s.history.size(); ++i) positions.emplace(s.history[i].oid, i);
  for (size_t i = 0; i < end; ++i) {
    const auto &commit = s.history[i];
    const auto incoming = lanes;
    const auto lane = lane_for(commit.oid);
    lanes[lane].clear();
    std::vector<size_t> outgoing;
    std::vector<size_t> boundary;
    for (const auto &parent : commit.parents) {
      const auto parent_position = positions.find(parent);
      if (parent_position != positions.end() && parent_position->second > i) outgoing.push_back(lane_for(parent));
      else { boundary.push_back(lane_for(parent)); }
    }
    for (auto n : boundary) lanes[n].clear();
    if (i < first) continue;
    Recti row = first_row;
    row.y += static_cast<int>(i - first) * row_step;
    const int mid = row.y + row_step / 2;
    u.canvas.push_clip({row.x, row.y, graph_width, row_step});
    for (size_t n = 0; n < incoming.size(); ++n) {
      if (incoming[n].empty()) continue;
      u.canvas.line(x(n), row.y, x(n), n == lane ? mid : row.y + row_step, colors[n % 6], u.px(2));
    }
    for (auto parent : outgoing)
      u.canvas.line(x(lane), mid, x(parent), row.y + row_step, colors[parent % 6], u.px(2));
    for (auto parent : boundary)
      u.canvas.line(x(lane), mid, x(parent), row.y + row_step - u.px(3), colors[parent % 6], u.px(2));
    u.canvas.fill_circle(x(lane), mid, u.px(commit.parents.size() > 1 ? 5 : 4), colors[lane % 6]);
    u.canvas.pop_clip();
    row.x += graph_width;
    row.w = std::max(1, row.w - graph_width);
    const auto refs = ref_labels(commit);
    const auto clipped = [&](size_t n) { return x(n) + u.px(5) >= first_row.x + graph_width; };
    bool overflow = clipped(lane) || std::any_of(outgoing.begin(), outgoing.end(), clipped) ||
                    std::any_of(boundary.begin(), boundary.end(), clipped);
    for (size_t n = 0; !overflow && n < incoming.size(); ++n)
      overflow = !incoming[n].empty() && clipped(n);
    const auto title = commit.oid.substr(0, 12) + (overflow ? "  [more lanes]  " : "  ") +
                       (refs.empty() ? "" : "[" + refs + "]  ") + display(commit.subject);
    u.push_id(commit.oid.c_str());
    if (u.button(row, title, commit.oid == s.history_selection)) s.history_selection = commit.oid;
    u.tooltip(title);
    u.pop_id();
  }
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

void run_git(State &s, Request request, std::string label, bool thumbnail_only = false) {
  const Op op = request.operation;
  if (op == Op::ConflictVersions) {
    s.visual = {};
    s.details.clear();
    s.detail_page = 0;
  }
  s.start(label, writes_tree(op) || op == Op::Stage || request.auto_stage, [run = s.git_execute, scene_path = writes_tree(op) ? s.review_path : std::string{},
                                   request = std::move(request), op, label, thumbnail_only](const std::atomic<bool> *cancel) {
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
    return [result = std::move(result), fresh = std::move(fresh), request, op, label, same_scene, thumbnail_only,
            comparison = std::move(comparison), lines = std::move(lines)](State &s) mutable {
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
      if (op == Op::Push) {
        s.failed_push = result.ok ? std::nullopt : std::optional<Request>{request};
        if (!result.ok) s.notice = "Push not confirmed. Local commits retained. " + result.error;
      }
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
      if (op == Op::Status) { accept_status(s, std::move(result)); return; }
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
        s.history_loaded = result.ok;
        s.history_limited = result.history_limited;
        s.history = result.ok ? std::move(result.history) : std::vector<project_git::HistoryCommit>{};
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
        if (op == Op::Commit && result.ok) { s.message.clear(); s.excluded.clear(); }
        if (fresh) {
          const bool both_failed = !result.ok && !fresh->ok;
          accept_status(s, std::move(*fresh));
          if (both_failed) s.notice = result.error + "  Refresh failed. " + s.notice;
        }
      }
      if (op == Op::ApplySetup && result.ok) { s.setup = false; s.setup_url.clear(); }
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
    snapshot.clear();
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
        }
        return run(q, cancel);
      };
    }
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
  if (s.project != project_root_ || (ready && !bound_project(s))) {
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
  if (!s.commit_scope.project_prefix.empty() && (s.github || s.setup)) {
    u.label(row(head), "Open the repository root project for setup and GitHub publishing.", u.theme.text);
    return;
  }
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
  if (s.picker_open && s.repository && !s.pending && !s.setup) {
    draw_branch_picker(r, [&](Op op, const std::string &name, bool remote) {
      s.new_branch = name;
      auto req = make(op);
      req.remote_branch = remote && op == Op::SwitchBranch;
      s.confirmation = (op == Op::CreateBranch ? "Create branch - " :
                        req.remote_branch ? "Track and switch to origin/" : "Switch branch - ") + display(name);
      s.pending = std::move(req);
    });
    return;
  }
  const int h = u.row_h() + u.px(4);
  const auto commit_details = s.history_tab ? history_details(s) : std::vector<std::string>{};
  const bool reviewed_conflict = s.visual.reviewed_conflict(s.selected, s.snapshot);
  int rows = 6;
  if (s.repository) rows += s.branches_tab ? 15 : 27 + static_cast<int>(std::min<size_t>(12, s.entries.size()));
  rows += static_cast<int>(std::min<size_t>(12, s.details.size())) + 2;
  if (!s.visual.path.empty()) rows += 5;
  if (reviewed_conflict) rows += 2;
  if (s.setup) rows = 11;
  if (s.history_tab && !s.setup) {
    const auto drawn = std::min(history_page_size, s.history.size() - std::min(s.history.size(), s.history_page * history_page_size));
    rows = 8 + static_cast<int>(drawn + commit_details.size());
  }
  if (s.pending) {
    rows = s.pending->operation == Op::ApplySetup ? 5 + static_cast<int>(s.setup_preview.size()) : 5;
    if (!s.commit_scope.project_prefix.empty()) ++rows;
    if (s.pending->operation == Op::Commit) rows += 2 + static_cast<int>(s.merge_pending) + static_cast<int>(std::min<size_t>(12, s.commit_files.size()));
  }
  const int offset = u.begin_scroll(u.id(s.pending ? "vcs_confirm" : s.setup ? "vcs_setup" : s.history_tab ? "vcs_history" :
                                        s.branches_tab ? "vcs_sync" : "vcs_files"), r, rows*h);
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
      else if (action == "Push branch") u.tooltip("Review sending committed history to origin. Working files and staged changes are excluded.");
      else if (action == "Commit staged") u.tooltip("Review the staged files for a local commit. No push is made.");
      else if (action == "Confirm operation") u.tooltip(s.confirmation);
      else if (action == "Cancel confirmation") u.tooltip("Return without starting the operation.");
      else u.tooltip("Applies to this project. Changes to the checkout require confirmation.");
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
    if (req.operation == Op::Commit) {
      s.confirmation += " - " + display(req.message);
      s.commit_files.clear();
      s.commit_page = 0;
      const bool finish_merge = s.merge_pending;
      if (finish_merge && !s.conflicts.empty()) {
        s.notice = "Resolve every conflict before finishing the merge.";
        return;
      }
      const bool manual = finish_merge || !s.staged.empty();
      req.auto_stage = !manual;
      req.branch = s.branch;
      req.origin_url = s.origin_url;
      for (const auto &entry : s.entries) {
        if (!finish_merge && s.excluded.count(entry.path)) continue;
        if (!finish_merge && s.conflicts.empty() && !s.eligible.count(entry.path)) continue;
        if (manual && (entry.conflicted() || entry.index == ' ' || entry.index == '?' || entry.index == '!')) continue;
        req.paths.push_back(entry.path);
        s.commit_files.push_back(std::string(1, manual ? entry.index : entry.working_tree) + "  " + display(entry.path) +
                                 (entry.original_path.empty() ? "" : " (from " + display(entry.original_path) + ")"));
      }
      if (req.paths.empty() && !finish_merge) { s.notice = "No changes selected."; return; }
      // A merge requires the entire index. Partial selections must never imply all.
      if (finish_merge || (manual && req.paths.size() == s.staged.size())) req.paths.clear();
    }
    if (req.operation == Op::SwitchBranch || req.operation == Op::CreateBranch) s.confirmation += " - " + display(req.branch);
    if (req.operation == Op::Push) {
      req.branch = s.branch;
      req.expected_head = s.head_oid;
      req.origin_url = s.origin_url;
      s.confirmation += " - " + display(s.branch) + " to " + display(s.origin_url) +
                        "  " + display(s.head_oid.substr(0, 12));
    }
    if (workspace_action(req.operation)) {
      req.branch = s.branch;
      s.confirmation += " - " + display(s.branch) + " (stops Live Link and changes project files)";
    }
    s.pending = std::move(req);
  };
  if (s.pending) {
    if (!s.commit_scope.project_prefix.empty()) {
      label("Repository  " + display(s.root));
      u.tooltip(display(s.root));
    }
    label(s.confirmation);
    u.tooltip(s.confirmation);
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
      else if (request.operation == Op::Resolve &&
               (request.path != s.selected || request.snapshot != s.snapshot || !reviewed_conflict))
        s.notice = "Conflict comparison is out of date. Refresh status and compare again.";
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
        if (workspace_action(request.operation)) livelink_stop();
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
  if (button("Refresh status")) run_git(s, make(Op::Status), "Refresh status");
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
      draw_history_graph(u, s, row(), h);
      y += static_cast<int>(count - 1) * h;
      if (first && button("Newer commits")) --s.history_page;
      if (first + count < s.history.size() && button("Older commits")) ++s.history_page;
      if (s.history_limited) label("Recent history only. Older commits or refs are available in Git.");
      for (const auto &entry : commit_details) { label(entry); u.tooltip(entry); }
    }
    u.end_scroll();
    return;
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
    if (!s.branch.empty() && !s.head_oid.empty()) {
      if (s.entries.empty()) action("Restore branch work", Op::RestoreWorkspace);
      else action("Save work with branch", Op::SaveWorkspace, s.conflicts.empty(),
                  "Resolve conflicts before saving branch work.");
    }
    const bool failed = s.failed_push && s.failed_push->branch == s.branch &&
                        s.failed_push->origin_url == s.origin_url;
    if (failed) {
      label("Push not confirmed. Fetch and review upstream before retrying.");
      u.tooltip("Keep local commits. Resolve divergence before pushing again. No force push is used.");
    }
    action("Fetch", Op::Fetch, linked, why);
    action("Pull fast-forward", Op::PullFastForward, linked, why);
    action("Merge upstream", Op::PullMerge, linked, why);
    action(failed && s.failed_push->expected_head == s.head_oid ? "Retry push" : "Push branch",
           Op::Push, linked && !s.branch.empty() && !s.snapshot.empty(),
           "Refresh and select a named branch with a GitHub origin.");
  } else {
    using Files = State::Files;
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
          if (!button(what)) return;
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
        selected_action("Working diff", Op::Diff, false);
        selected_action("Staged diff", Op::Diff, true);
        selected_action("Stage selected", Op::Stage, false);
        selected_action("Unstage selected", Op::Unstage, true);
      }
    }
    field("vcs_author", s.author_name, "Commit author name (optional)");
    field("vcs_email", s.author_email, "Commit author email (optional)");
    field("vcs_commit", s.message, "Commit message");
    const bool manual = !s.staged.empty();
    const bool any = s.eligible.size() > omitted_count;
    if (s.merge_pending) {
      action("Finish merge", Op::Commit, !s.message.empty() && s.conflicts.empty(),
             "Resolve every conflict and enter a commit message.");
    } else {
      action(manual ? "Commit staged" : "Review commit", Op::Commit,
             !s.message.empty() && (any || (manual && !s.conflicts.empty())),
             "Enter a commit message and include at least one eligible file.");
    }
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
