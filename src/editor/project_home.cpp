// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "version_control.h"
#include "../core/project_files.h"
#include "../core/jobs.h"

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

void Editor::project_home() {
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
  u.label(u.popup_row(), project_root_, u.theme.text_dim);
  if (action("New Project...")) return choose_project(true);
  if (action("Open Project...")) return choose_project(false);
  if (action("Save Project")) return save_project();
  if (action("Set Up GitHub...")) return project_github_setup();
  if (action("Clone from GitHub...")) return open_version_control_clone();
  u.label(u.popup_row(), "Recovery copies (UTC)  -  changed scenes every 10 minutes", u.theme.text_dim);
  if (recovery_files_.empty()) u.label(u.popup_row(), "No recovery copies yet.");
  for (size_t i = 0; i < recovery_files_.size() && i < 4; ++i) {
    auto path = recovery_files_[i];
    if (action(fs::filename(path))) {
      defer([this, path] { open_scene_asked(path); });
      return;
    }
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
          project_files::checkpoint(root, snapshot->name, save_scene_text(*snapshot), error);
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
