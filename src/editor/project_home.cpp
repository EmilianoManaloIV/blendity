// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"
#include "../core/project_files.h"
#include "../core/jobs.h"
#include "../core/profiling.h"
#include "../core/net.h"

#include <algorithm>
#include <filesystem>

namespace bl {
void Editor::choose_project(bool create) {
  defer([this, create] {
    std::string path, error;
    auto result = pick_folder(create ? "Choose an empty project folder" : "Open Project", fs::parent(project_root_), path);
    if (result == PathPick::Unavailable) return Log::warn("Folder picker unavailable. Start Blendity with --project followed by the folder.");
    if (result != PathPick::Chosen || path.empty()) return;
    if (create && !project_files::create(path, error)) return Log::warn("%s", error.c_str());
    if (!fs::is_dir(fs::join(path, "Assets"))) return Log::warn("Choose the project folder containing Assets.");
    const auto self = editor_executable();
    if (headless_ || self.empty() || !sys::start_program({self, "--project", path, "--project-home"}))
      Log::warn("Could not launch the editor. Open with --project \"%s\".", path.c_str());
  });
}

void Editor::project_github_setup() {
  auto &state = version_control_state();
  state.pending.reset();
  state.setup_preview.clear();
  state.setup = true;
  state.github = state.clone = state.history_tab = false;
  dock_open(WindowKind::VersionControl);
}

void Editor::save_project() {
  if (playing_ || open_job_ || after_save_ || collab_follow_ || version_control_save_blocked())
    return Log::warn("Finish Play, shared editing or the current file operation before saving this project.");
  save_job_wait();
  if (project_files::inside_assets(project_root_, scene_->path)) return save_scene_cmd(false);
  // Untitled, recovered and external scenes get their own project file.
  std::string name = scene_->name;
  if (name.empty() || name.size() > 96 || name.find_first_of("/\\:*?\"<>|\r\n") != name.npos) name = "Untitled";
  std::string path, error;
  if (!project_files::reserve_scene(project_root_, name, path, error)) return Log::warn("%s", error.c_str());
  save_scene_to(path);
}

// One file per project so a second editor never saves a stale copy of the entire list.
static std::string bookmark_dir(const std::string &prefs) {
  return fs::join(fs::parent(prefs), "project-bookmarks");
}

void Editor::remember_project(const std::string &root) {
  if (prefs_path_.empty() || (headless_ && !prefs_for_test_) || !fs::is_dir(fs::join(root, "Assets"))) return;
  const auto path = fs::normalize(root);
  if (!std::filesystem::u8path(path).is_absolute()) return;
  const auto dir = bookmark_dir(prefs_path_);
  const auto file = fs::join(dir, net::sha256(path) + ".path");
  if (!fs::make_dirs(dir) || !project_files::remember_bookmark(file, path)) Log::warn("Could not remember the project in Blendity Hub.");
}

void Editor::load_bookmarks() {
  BL_ZONE("load_bookmarks");
  bookmarks_.clear();
  if (prefs_path_.empty() || (headless_ && !prefs_for_test_)) return;
  const auto dir = bookmark_dir(prefs_path_);
  for (const auto &entry : fs::list(dir)) {
    if (entry.is_dir || entry.size > 32768 || fs::extension(entry.name) != ".path") continue;
    const auto file = fs::join(dir, entry.name);
    std::string path;
    if (!fs::read_prefix(file, 32769, path) || entry.name != net::sha256(path) + ".path" ||
        path.find('\0') != path.npos || !std::filesystem::u8path(path).is_absolute()) continue;
    bookmarks_.push_back({path, file, fs::exists(file + ".pin"), entry.mtime});
  }
  std::sort(bookmarks_.begin(), bookmarks_.end(), [](const ProjectBookmark &a, const ProjectBookmark &b) {
    if (a.pinned != b.pinned) return a.pinned;
    if (a.opened != b.opened) return a.opened > b.opened;
    return a.path < b.path;
  });
}

void Editor::draw_bookmarks() {
  auto &u = ui_;
  const int pad = u.px(8), h = u.row_h();
  const size_t count = bookmarks_.size(), page_size = 3;
  const size_t pages = count ? (count - 1) / page_size + 1 : 1;
  bookmark_page_ = std::min(bookmark_page_, pages - 1);
  Recti top = u.popup_row();
  u.label({top.x + pad, top.y, top.w - u.px(180), h},
          strprintf("Projects   %d     /     Pinned first, then recent", (int)count), u.theme.text_bright);
  if (pages > 1) {
    if (u.button({top.right() - u.px(172), top.y, u.px(80), h}, "Previous"))
      bookmark_page_ = (bookmark_page_ + pages - 1) % pages;
    if (u.button({top.right() - u.px(88), top.y, u.px(80), h}, "Next"))
      bookmark_page_ = (bookmark_page_ + 1) % pages;
  }
  const size_t start = bookmark_page_ * page_size;
  for (size_t i = start; i < count && i < start + page_size; ++i) {
    const auto &b = bookmarks_[i];
    Recti row = u.popup_row(2 * h + u.px(4));
    u.canvas.fill_rect(row, i % 2 ? u.theme.field : u.theme.well);
    Recti name{row.x + pad, row.y + u.px(2), row.w - u.px(248), h};
    u.label(name, fs::filename(b.path), b.pinned ? u.theme.text_bright : u.theme.text);
    name.y += h;
    u.label(name, b.path, u.theme.text_dim);
    u.mark_widget(name);
    u.tooltip(b.path);
    u.push_id(b.file.c_str());
    const int y = row.y + (row.h - h) / 2;
    const bool current = b.path == project_root_;
    bool open = u.button({row.right() - u.px(230), y, u.px(80), h}, current ? "Continue" : "Open", current);
    u.tooltip(current ? "Continue in this editor." : "Open in a separate editor.");
    bool pin = u.button({row.right() - u.px(146), y, u.px(64), h}, b.pinned ? "Unpin" : "Pin", b.pinned);
    bool forget = u.button({row.right() - u.px(78), y, u.px(70), h}, "Forget");
    u.tooltip("Remove this bookmark. All project files stay in place.");
    u.pop_id();
    if (open) {
      if (current) {
        u.close_popups();
        dialog_ = Dialog::None;
      } else if (!fs::is_dir(fs::join(b.path, "Assets"))) {
        hub_message_ = "Folder unavailable. Check the drive or use Open Project to locate it.";
      } else if (headless_ || editor_executable().empty() ||
                 !sys::start_program({editor_executable(), "--project", b.path})) {
        hub_message_ = "Could not open the project in another editor.";
      } else hub_message_ = "Opening in a separate editor...";
      return;
    }
    if (!pin && !forget) continue;
    const auto marker = b.file + ".pin";
    bool ok = true;
    if (forget || b.pinned) {
      if (fs::exists(marker)) ok = fs::remove_file(marker);
      if (ok && forget) ok = fs::remove_file(b.file);
    } else ok = fs::write_file(marker, "1");
    hub_message_ = ok ? "" : "Could not change this bookmark. Check preference folder permissions.";
    if (pin && !b.pinned) bookmark_page_ = 0;
    load_bookmarks();
    return;
  }
}

void Editor::project_home() {
  hub_message_.clear();
  hub_save_hint_ = project_files::inside_assets(project_root_, scene_->path)
                ? "Updates the current scene and edited assets.\n" + scene_->path
                : "Creates a separate scene file with a free name under\n" + fs::join(assets_dir_, "Scenes");
  bookmark_page_ = 0;
  load_bookmarks();
  project_home_pending_ = false;
  recovery_files_ = project_files::history(project_root_);
  dialog_ = Dialog::ProjectHome;
}

void Editor::draw_project_home() {
  auto &u = ui_;
  auto action = [&](const std::string &name) {
    if (!u.menu_item(name)) return false;
    u.close_popups();
    dialog_ = Dialog::None;
    return true;
  };
  Recti builds = u.popup_row();
  const auto status = upd_.check ? "Checking..." : upd_.check_failed ? "Check failed" :
                      upd_.list.empty() ? "No release data" : !update_release(releases::build_tag()) ? "Build unlisted" :
                      upd_.offer.empty() ? "No newer build found" :
                      "Available: " + upd_.offer;
  u.label({builds.x + u.px(8), builds.y, builds.w - u.px(292), builds.h},
          "Blendity " + releases::build_label() + "    " + status);
  if (u.button({builds.right() - u.px(278), builds.y, u.px(152), builds.h}, "Check for Updates") && !headless_)
    start_update_check(true);
  u.tooltip("Ask GitHub for available builds and release notes.");
  if (u.button({builds.right() - u.px(122), builds.y, u.px(114), builds.h}, "Changelog")) {
    u.close_popups();
    if (headless_ && upd_.list.empty()) dialog_ = Dialog::History;
    else update_command({"update", "history"});
    return;
  }
  u.tooltip("View Version History and release notes. Loads from GitHub if needed.");
  draw_bookmarks();
  if (dialog_ != Dialog::ProjectHome) return;
  if (!hub_message_.empty()) u.label(u.popup_row(), hub_message_, u.theme.text_bright);
  u.label(u.popup_row(), "Current project    " + project_root_, u.theme.text_dim);
  u.tooltip(project_root_);
  if (!unavailable_entry_.empty()) {
    const std::string note = "Scene unavailable: " + unavailable_entry_;
    u.label(u.popup_row(), note, u.theme.warning);
    u.tooltip(note + "\nRestore the missing scene and reopen this project, or open a different scene.");
    u.label(u.popup_row(), "Save Project will change the entry scene. Restore the file first to keep it.", u.theme.warning);
  }
  if (action("New Project...")) return choose_project(true);
  u.tooltip("Choose an empty folder. A new editor opens there and the current scene stays open.");
  if (action("Open Project...")) return choose_project(false);
  u.tooltip("Choose a folder containing Assets. A separate editor opens its last local scene.");
  if (action("Save Project")) return save_project();
  u.tooltip(hub_save_hint_);
  if (action("Set Up GitHub...")) return project_github_setup();
  if (action("Clone from GitHub...")) return open_version_control_clone();
  u.label(u.popup_row(), "Recovery copies (UTC)  -  changed scenes every 10 minutes", u.theme.text_dim);
  if (recovery_files_.empty()) u.label(u.popup_row(), "No recovery copies yet.");
  else u.label(u.popup_row(), "Open an unsaved copy. Save Project keeps it in a new file.", u.theme.text_dim);
  for (size_t i = 0; i < recovery_files_.size() && i < 4; ++i) {
    auto path = recovery_files_[i];
    if (action(fs::filename(path))) {
      defer([this, path] { open_scene_asked(path); });
      return;
    }
    u.tooltip(path);
  }
  if (recovery_files_.size() > 4 && action("Browse older copies..."))
    defer([this] {
      std::string path;
      if (pick_open_path("Recovery copies", fs::join(project_root_, ".blendity-recovery"), {{"Scene", {".scene"}}}, path) == PathPick::Chosen
          && project_files::recovery_path(project_root_, path)) open_scene_asked(path);
    });
  if (action("Close")) return;
}

void Editor::project_recovery_tick(double now) {
  if (recovery_job_.valid()) {
    if (recovery_job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    auto error = recovery_job_.get();
    if (!error.empty()) Log::warn("Recovery copy failed: %s", error.c_str());
  }
  if (recovery_due_ < 0) recovery_due_ = now + project_files::interval_seconds;
  if (now < recovery_due_ || !scene_ || !scene_dirty_ || playing_ || collab_follow_ || save_job_ || open_job_ ||
      anim_.preview || seqr_.preview || sculpt_stroking_ || ui_.any_active() || project_root_.empty()) return;
  if (eye_test_root_) return;
  bool editing_shape = false;
  scene_->for_each([&](GameObject &g) {
    auto *mr = g.get<MeshRenderer>();
    if (mr && !mr->edit_shape.empty()) editing_shape = true;
  });
  if (editing_shape) { recovery_due_ = now + 2; return; }
  recovery_due_ = now + project_files::interval_seconds;
  try {
    auto task = [snapshot = scene_->clone(), root = project_root_] {
      std::string error;
      try {
        JobSystem::global().run_background([&] {
          project_files::checkpoint(root, snapshot->name, save_scene_text(*snapshot, true), error);
        });
      } catch (...) { error = "Could not serialize the recovery scene."; }
      return error;
    };
    if (jobs_async()) recovery_job_ = std::async(std::launch::async, std::move(task));
    else {
      auto error = task();
      if (!error.empty()) Log::warn("Recovery copy failed: %s", error.c_str());
    }
  } catch (...) { Log::warn("Could not start recovery. Save Project to keep your changes."); }
}
}  // namespace bl
