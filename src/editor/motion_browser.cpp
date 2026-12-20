// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "../scene/motion_library.h"
#include <filesystem>

namespace bl {
struct Editor::MotionBrowser {
  std::string root, search, message, packet;
  std::vector<motions::Move> moves;
  motions::Move pending;
  int selected = -1;
};

void Editor::open_motion_library() {
  auto view = std::make_shared<MotionBrowser>();
  view->root = project_root_;
  view->moves = motions::installed(project_root_);
  motion_browser_ = std::move(view);
  ui_.redraw = true;
}

void Editor::draw_motion_library(const Recti &r) {
  auto &u = ui_;
  auto state = motion_browser_;
  auto &b = *state;
  if (b.root != project_root_) return motion_browser_.reset();
  const int pad = u.px(5), h = u.row_h(), step = h+pad;
  const int w = std::max(0,r.w-u.px(14)-pad*2);
  int scroll = u.begin_scroll(u.id("motion_browser"),r,(8+int(b.moves.size())*2)*step);
  ui::Layout layout{{r.x+pad,r.y,w,r.h},r.y+pad-scroll,0,h,pad};
  auto text = [&](const std::string &s) { u.label(layout.row(),s); u.tooltip(s); };
  auto button = [&](const char *name,const std::string &hint) {
    bool pressed = u.button(layout.row(),name);
    u.tooltip(hint);
    return pressed;
  };
  if (button("Back to Animation","Close the library without changing the active clip.")) {
    motion_browser_.reset();
    u.end_scroll();
    return;
  }
  if (!b.message.empty()) text(b.message);
  if (!b.packet.empty()) {
    text(b.pending.name+" / "+b.pending.category+" / "+b.pending.source);
    text(strprintf("%.2fs / %zu bytes / declared CC0-1.0",b.pending.frames/30.0,b.pending.bytes));
    text("Verify the author's rights first. Save under Assets/Motions.");
    if (button("Install Motion","Save a new motion packet in the local project.")) {
      if (version_control_mutating() || collaboration_view_only()) b.message = "Project writes unavailable.";
      else if (motions::install(project_root_,b.packet,b.message)) {
        b.packet.clear();
        b.moves = motions::installed(project_root_);
        invalidate_project_listing();
      }
    }
    if (button("Cancel Import","Discard this packet without saving.")) b.packet.clear();
    u.end_scroll();
    return;
  }
  if (button("Review Local Pack","Select one .blmotion packet, up to 64 KiB. Review before saving.")) {
    defer([this,state] {
      if (state!=motion_browser_ || state->root!=project_root_) return;
      std::string path, bytes;
      if (pick_open_path("Review Local Pack",assets_dir_,{{"Blendity motion",{".blmotion"}}},path)!=PathPick::Chosen) return;
      std::error_code ec;
      if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(std::filesystem::u8path(path),ec)) ||
          ec || !fs::read_prefix(path,65537,bytes) || !motions::parse(bytes,state->pending)) {
        state->message = "Invalid packet. Choose a CC0-1.0 .blmotion up to 64 KiB.";
        return;
      }
      state->packet = std::move(bytes);
      state->message.clear();
    });
  }
  if (button("Open Mixamo","Open Adobe's website in a browser. Review its terms and use File > Import for your own downloads."))
    fs::open_external("https://www.mixamo.com/");
  u.text_field(u.id("motion_search"),layout.row(),b.search,nullptr,"Name, category, source or seconds");
  u.tooltip("Combine keywords such as walk Blendity or 1.50s.");
  int shown = 0;
  for (size_t i=0;i<b.moves.size();++i) {
    const auto &m = b.moves[i];
    if (!motions::matches(m,b.search)) continue;
    ++shown;
    u.push_id(int(i+1));
    const std::string line = m.name+" / "+m.category+" / "+m.source;
    if (u.button(layout.row(),line,int(i)==b.selected)) b.selected = int(i);
    u.tooltip(line);
    text(strprintf("%.2fs   %zu bytes   %s   %s",m.frames/30.0,m.bytes,m.license.c_str(),m.bundled?"Built in":"Installed"));
    u.pop_id();
  }
  if (!shown) text("No matching moves. Clear the search.");
  u.end_scroll();
}
}  // namespace bl
