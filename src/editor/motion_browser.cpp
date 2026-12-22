// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "../scene/motion_library.h"
#include <filesystem>
#include <algorithm>
#include <cmath>

namespace bl {
struct Editor::MotionBrowser {
  std::string root, search, message, packet;
  std::vector<motions::Move> moves;
  motions::Move pending;
  int selected = -1;
  motions::Audition audition;
  bool selected_rig = false, loop = true, in_place = false, running = false;
  uint64_t ident = 0, revision = 0;
  float frame = 0, speed = 1;
  double last = 0;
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
  int scroll = u.begin_scroll(u.id(b.selected<0?"motion_browser":"motion_audition"),r,b.selected>=0 ? 17*step+u.px(200) : (8+int(b.moves.size())*2)*step);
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
  auto audition = [&](bool selected) {
    auto *g = selected ? anim_root() : nullptr;
    b.selected_rig = selected;
    b.running = false;
    b.frame = 0;
    b.ident = scene_->serial;
    b.revision = notice_revision_;
    motions::audition(b.moves[b.selected],selected ? scene_.get() : nullptr,g ? g->id : 0,
                      b.in_place,b.audition,b.message);
  };
  if (b.selected>=0) {
    auto &a = b.audition;
    auto *root = anim_root();
    if (b.selected_rig && a.target && (!root || root->id!=a.target->id || scene_->serial!=b.ident || notice_revision_!=b.revision)) {
      a={};
      b.running=false;
      b.message="Target changed. Audition again.";
    }
    text(b.moves[b.selected].name + " / isolated preview");
    if (button("Neutral Rig","Play on an isolated starter skeleton.")) audition(false);
    if (button("Selected Rig","Retarget to a copy of the selected humanoid. The scene stays unchanged.")) audition(true);
    text("To remap, return to Animation and use Puppet > Handle Bones.");
    if (a.target) {
      text(a.target->name+" / hover for mapped bones");
      u.tooltip(a.mapping);
      if (b.running) {
        const double dt=std::clamp(double(u.time)-b.last,0.0,0.25);
        b.last=u.time;
        b.frame+=float(dt)*a.clip.frame_rate*b.speed;
        if (b.frame>=a.clip.length) {
          if (b.loop) b.frame=std::fmod(b.frame,a.clip.length);
          else { b.frame=a.clip.length; b.running=false; }
        }
        u.redraw=true;
      }
      apply_clip(a.clip,*a.target,b.frame);
      const Recti view=layout.row(u.px(200));
      u.canvas.fill_rect(view,u.theme.bar);
      auto projected=[&](GameObject *g) {
        auto v=(g->world_position()-a.center)*(std::min(view.w,view.h)*0.8f/a.scale);
        return Vec2(view.x+view.w*0.5f+0.87f*v.x+0.5f*v.z,view.y+view.h*0.5f-v.y+0.13f*v.z);
      };
      for (const auto &link:a.links) {
        auto p=projected(link.first), q=projected(link.second);
        if (!(p.x>=view.x && p.x<view.right() && p.y>=view.y && p.y<view.bottom() &&
              q.x>=view.x && q.x<view.right() && q.y>=view.y && q.y<view.bottom())) continue;
        u.canvas.line(p.x,p.y,q.x,q.y,u.theme.text_bright,2);
        u.canvas.fill_circle(q.x,q.y,3,u.theme.text);
      }
      text(strprintf("Frame %.1f / %.0f    Speed %.2fx",b.frame,a.clip.length,b.speed));
      if (u.slider(u.id("motion_frame"),layout.row(),b.frame,0,a.clip.length)) b.running=false;
      u.tooltip("Scrub the isolated pose. Moving this pauses playback.");
      if (button(b.running?"Pause Motion":"Play Motion","Play or pause this preview only.")) {
        b.running=!b.running;
        if (b.running && b.frame>=a.clip.length) b.frame=0;
        b.last=u.time;
      }
      u.slider(u.id("motion_speed"),layout.row(),b.speed,0.1f,2.f);
      u.tooltip("Change preview speed from 0.1x to 2x.");
      if (button(b.loop?"Loop On":"Loop Off","Toggle repetition after the last frame.")) b.loop=!b.loop;
      if (button(b.in_place?"In Place":"With Travel","Switch between in-place and forward hip travel.")) {
        b.in_place=!b.in_place;
        audition(b.selected_rig);
        u.end_scroll();
        return;
      }
      const char *why = !b.selected_rig ? "Choose Selected Rig before saving." :
                        playing_ || version_control_mutating() || collaboration_view_only() ? "Project writes unavailable." : nullptr;
      if (u.button_enabled(layout.row(),"Save New Clip",!why,why)) {
        std::string path;
        if (motions::save_new_clip(project_root_,a.clip,path)) {
          b.message="Saved "+path;
          anim_clip_paths_listed_=-100;
          invalidate_project_listing();
        } else b.message="Unable to save a new local clip.";
      }
      u.tooltip("Write a new file under Assets/Animations. Assign it separately.");
    }
    if (button("Cancel Audition","Discard the preview. Previously saved files stay in the project.")) {
      b.selected=-1;
      a={};
      b.running=false;
      b.message.clear();
    }
    u.end_scroll();
    return;
  }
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
    if (u.button(layout.row(),line,int(i)==b.selected)) { b.selected = int(i); audition(false); u.redraw=true; }
    u.tooltip(line+"\nAudition on a neutral skeleton. No clip is assigned.");
    text(strprintf("%.2fs   %zu bytes   %s   %s",m.frames/30.0,m.bytes,m.license.c_str(),m.bundled?"Built in":"Installed"));
    u.pop_id();
  }
  if (!shown) text("No matching moves. Clear the search.");
  u.end_scroll();
}
}  // namespace bl
