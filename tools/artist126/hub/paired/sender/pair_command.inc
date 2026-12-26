// SPDX-License-Identifier: GPL-2.0-or-later
// Verification builds only. Include inside Editor::livelink_command after verb.
if (verb == "pair" && t.size() == 3 && t[2] == "enable") {
  if (!headless_ || !scene_ || playing_ || !livelink_ || !livelink_->running() ||
      livelink_workspace_.token.empty() || collaboration_view_only() || version_control_save_blocked()) return;
  livelink_->revision_context(fs::join(fs::parent(prefs_path_), "ll126-revisions"), project_root_,
                              scene_->path, livelink_workspace_.token, scene_ident_);
  const auto code = livelink_->enable_pairing();
  if (!code.empty()) {
    std::printf("PAIR126 %s\n", code.c_str());
    std::fflush(stdout);
  }
  return;
}
