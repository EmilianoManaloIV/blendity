// SPDX-License-Identifier: GPL-2.0-or-later
// The Sequencer window (task 0062, ADR 0030): Premiere's timeline for animation clips. The sequence of the selected
// object's Sequencer component: tracks of clip bars along a ruler (drag a .anim from the Project window onto a track,
// drag a bar to move it, its ends to trim it; overlaps crossfade), the selected bar's settings, and the triggers that
// jump to a clip in Play. Preview poses the scene without an undo step, as the Animation window's.
#include "editor.h"
#include "animation_context.h"
#include "../scene/humanoid.h"
#include "../scene/body_physics.h"
#include "../scene/motion_library.h"

#include "../scene/sequence.h"
#include "../scene/scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace bl {

namespace {

std::string seq_file_safe(std::string n) {
  for (char &ch : n)
    if (std::strchr("/\\:*?\"<>|", ch)) ch = '_';
  while (!n.empty() && (n.front() == '.' || n.front() == ' ')) n.erase(n.begin());
  return n.empty() ? std::string("Sequence") : n;
}

std::vector<GameObject *> seq_subtree(GameObject *root) {
  std::vector<GameObject *> out, stack{root};
  while (!stack.empty()) {
    GameObject *g = stack.back();
    stack.pop_back();
    out.push_back(g);
    for (GameObject *c : g->children) stack.push_back(c);
  }
  return out;
}

/* A bar's colour from its clip's name: the same clip is the same colour wherever it is. */
uint32_t bar_colour(const std::string &clip) {
  uint32_t h = 2166136261u;
  for (char c : clip) h = (h ^ (uint8_t)c) * 16777619u;
  static const uint32_t kColours[] = {0x3F6FA8, 0x4E8A55, 0x8A5A9E, 0xA0723A, 0x3E8C8C, 0x9A4B5C};
  return Color::hex(kColours[h % 6]);
}

}  // namespace

/* ---------------------------------------------------------------- what is sequenced */

GameObject *Editor::seq_root() {
  for (GameObject *a = active_object(); a; a = a->parent)
    if (a->get<Sequencer>()) return a;
  GameObject *rig = rig_root_of(active_object());
  return rig ? rig : active_object();
}

/* The window's sequence: the scene's (task 0070) - one timeline for the whole scene, each bar naming its object. */
SequencePtr Editor::seq_sequence() {
  if (!scene_->sequence.empty()) return sequence_asset(scene_->sequence);
  /* No scene sequence: a selected object's own Sequencer component's (made before task 0070), so it stays editable. */
  GameObject *root = seq_root();
  const Sequencer *c = root ? root->get<Sequencer>() : nullptr;
  return c && !c->sequence.empty() ? sequence_asset(c->sequence) : nullptr;
}

/* Create New Sequence: Assets/Animations/<scene> Sequence.seq (a free name), the scene's sequence. */
SequencePtr Editor::seq_new(GameObject *root, const std::string &name_in) {
  (void)root;
  if (playing_) return nullptr;
  const std::string scene_name = scene_->path.empty() ? std::string("Scene") : fs::stem(scene_->path);
  const std::string base = seq_file_safe(name_in.empty() ? scene_name + " Sequence" : name_in);
  std::string path = "Assets/Animations/" + base + ".seq";
  for (int k = 1; fs::exists(resolve_asset_path(path)); k++) path = strprintf("Assets/Animations/%s %d.seq", base.c_str(), k);
  SequencePtr s = create_sequence_asset(path, fs::stem(path));
  if (!s) {
    Log::warn("Sequencer: couldn't write %s", path.c_str());
    return nullptr;
  }
  scene_->sequence = path;
  seqr_.selected_name.clear();
  invalidate_project_listing();
  mark_changed("Create Sequence");
  Log::info("Sequencer: %s is the scene's sequence (each clip names the object it plays on)", path.c_str());
  return s;
}

/* A sequence's text before its first edit since the last undo step (beside the clips': the undo state tells them apart
 * by extension). */
void Editor::note_sequence_edit(Sequence &s) {
  if (s.asset_path.empty()) return;
  for (const auto &kv : clip_before_)
    if (kv.first == s.asset_path) return;
  clip_before_.push_back({s.asset_path, save_sequence_text(s)});
}

bool Editor::seq_edit(const char *label, const std::function<void(Sequence &)> &edit) {
  SequencePtr s = seq_sequence();
  if (!s || playing_) return false;  // (Play's changes are thrown away on Stop; an asset's would not be)
  note_sequence_edit(*s);
  edit(*s);
  for (SeqTrack &t : s->tracks) t.sort();
  s->touch();
  mark_changed(label);
  if (seqr_.preview) seq_remember_new_targets(*s);  // (an object the sequence now moves: put back too when Preview ends)
  seq_apply();
  return true;
}

/* ---------------------------------------------------------------- preview */

void Editor::seq_apply() {
  if (!seqr_.preview) return;
  GameObject *root = scene_->find(seqr_.root);  // (bars without an object: the one Preview started on)
  SequencePtr s = seq_sequence();
  if (!s) return;
  AnimValues v;
  sample_sequence(*s, seqr_.frame, v, scene_.get());
  apply_anim_values(v, root);
  seq_camera_cut();  // (round 364)
  solve_constraints(*scene_);
  ui_.redraw = true;
}

void Editor::seq_set_frame(float f) {
  seqr_.frame = std::isfinite(f) ? std::max(0.0f, std::min(1e6f, std::round(f))) : 0.0f;
  seq_apply();
}

/* What Preview puts back: the transforms below every bar's object and the default root (and the bones IK turns), and
 * the component numbers any clip of the sequence animates. */
void Editor::seq_save_pose(GameObject *root) {
  seqr_.saved_pose.clear();
  std::vector<GameObject *> tops;
  if (root) tops.push_back(root);
  if (SequencePtr q = seq_sequence())
    for (const SeqTrack &t : q->tracks)
      for (const SeqInstance &i : t.items)
        if (GameObject *g = i.target.empty() ? nullptr : scene_->find_by_name(i.target); g && std::find(tops.begin(), tops.end(), g) == tops.end()) tops.push_back(g);
  for (GameObject *top : tops)
    for (GameObject *g : seq_subtree(top)) seqr_.saved_pose.push_back({g->id, g->local()});
  scene_->for_each([&](GameObject &g) {
    if (g.get<Bone>() && ik_drives(*scene_, g)) seqr_.saved_pose.push_back({g.id, g.local()});
  });
  seqr_.saved_values.clear();
  SequencePtr s = seq_sequence();
  if (!s) return;
  AnimValues names, now;
  sample_sequence(*s, 0.0f, names, scene_.get());
  for (const SeqTrack &t : s->tracks)
    for (const SeqInstance &i : t.items) sample_sequence(*s, i.start, names, scene_.get());
  read_anim_values(names, root, now);
  for (const AnimValue &v : now.values) {
    if (is_transform_property(v.track->property)) continue;
    GameObject *from = v.target ? v.target : root;
    if (GameObject *g = from ? anim_target(*from, v.track->path) : nullptr) seqr_.saved_values.push_back({g->id, v.track->property, v.track->axis, v.value});
  }
}

/* Preview on and the sequence now moves an object it didn't: that object's pose is kept to put back as well. */
void Editor::seq_remember_new_targets(const Sequence &s) {
  std::unordered_set<uint64_t> kept;
  for (const auto &p : seqr_.saved_pose) kept.insert(p.first);
  for (const SeqTrack &t : s.tracks)
    for (const SeqInstance &i : t.items) {
      GameObject *g = i.target.empty() ? nullptr : scene_->find_by_name(i.target);
      if (!g || kept.count(g->id)) continue;
      for (GameObject *k : seq_subtree(g))
        if (kept.insert(k->id).second) seqr_.saved_pose.push_back({k->id, k->local()});
    }
}

/* Preview on: the pose now is kept to put back (the Animation window's Preview steps aside: one thing poses the scene
 * at a time). Off: it's put back. */
void Editor::seq_set_preview(bool on) {
  if (on == seqr_.preview) return;
  GameObject *root = seq_root();
  if (on && (playing_ || !seq_sequence())) {
    if (playing_) refuse("Sequencer: Preview is for editing; Stop Play first", "stop", "Stop Play");
    return;
  }
  if (on) {
    anim_set_preview(false);
    seq_save_pose(root);
    seqr_.saved_camera = scene_->active_camera;  // (round 364: a cut's camera put back after)
    seqr_.cut_on = false;
    seqr_.preview = true;
    seqr_.root = root ? root->id : 0;  // (none selected: bars play on their own objects only)
    seq_apply();
    return;
  }
  seqr_.preview = seqr_.playing = false;
  commit_undo();
  for (const auto &[id, t] : seqr_.saved_pose)
    if (GameObject *g = scene_->find(id)) g->set_local(t);
  for (const auto &[id, prop, axis, v] : seqr_.saved_values)
    if (GameObject *g = scene_->find(id)) write_anim_value(*g, prop, axis, v);
  seqr_.saved_pose.clear();
  seqr_.saved_values.clear();
  scene_->active_camera = seqr_.saved_camera;
  solve_constraints(*scene_);
  refresh_stable_scene();
  ui_.redraw = true;
}

void Editor::seq_tick() {
  if (!seqr_.playing || !seqr_.preview) return;
  SequencePtr s = seq_sequence();
  if (!s) {
    seqr_.playing = false;
    return;
  }
  const float end = std::max(1.0f, s->end_frame());
  seqr_.frame = std::fmod(seqr_.play_from + (float)(now_seconds() - seqr_.play_clock) * s->frame_rate, end);
  seq_apply();
  ui_.redraw = true;
}

/* Another scene, or the sequence changed under the window (undo): nothing it holds is still true. */
void Editor::seq_reset() {
  seqr_ = SeqEditorState{};
}

void Editor::seq_drag_cancel() {
  seqr_.drag = 0;
}

/* ---------------------------------------------------------------- editing */

/* A clip onto a track at a frame (a new instance named after the clip). */
bool Editor::seq_add_clip(const std::string &clip_in, int track, float start, const std::string &target_in) {
  std::string clip = clip_in;
  std::replace(clip.begin(), clip.end(), '\\', '/');
  if (!clip_asset(clip)) {
    Log::warn("Sequencer: no clip %s", clip.c_str());
    return false;
  }
  SequencePtr s = seq_sequence();
  if (!s || !std::isfinite(start)) return false;
  /* The object it plays on: the one named, else the selected character (its rig root) or object. */
  GameObject *sel = seq_root();
  const std::string target = !target_in.empty() ? target_in : sel ? sel->name : std::string();
  if (target.empty()) Log::warn("Sequencer: the clip plays on no object yet - set its Object below the tracks (drag one from the Hierarchy)");
  if (track < 0 || track > (int)s->tracks.size()) {  // (the next track up is made; further is a typo)
    Log::warn("Sequencer: track %d isn't there (0 to %zu)", track, s->tracks.size());
    return false;
  }
  return seq_edit("Add Clip to Sequence", [&](Sequence &q) {
    if (track == (int)q.tracks.size()) {
      q.tracks.emplace_back();
      q.tracks.back().name = "Track " + std::to_string(q.tracks.size());
    }
    SeqInstance i;
    i.clip = clip, i.start = std::max(0.0f, std::round(start)), i.name = q.unique_name(fs::stem(clip));
    i.target = target;
    q.tracks[(size_t)track].items.push_back(i);
    seqr_.selected_name = i.name;
  });
}

/* A track to another place (its name dragged, or `seq trackmove`): its clips go with it. */
bool Editor::seq_move_track(int from, int to) {
  SequencePtr s = seq_sequence();
  const int n = s ? (int)s->tracks.size() : 0;
  if (from < 0 || from >= n || to < 0 || to >= n || from == to) return false;
  return seq_edit("Move Track", [from, to](Sequence &q) {
    SeqTrack t = std::move(q.tracks[(size_t)from]);
    q.tracks.erase(q.tracks.begin() + from);
    q.tracks.insert(q.tracks.begin() + to, std::move(t));
  });
}

/* The selected instance: its track and index, found again by name (sorting moves it). */
SeqInstance *Editor::seq_selected(Sequence &s, int *track, int *index) {
  if (seqr_.selected_name.empty()) return nullptr;
  return s.find(seqr_.selected_name, track, index);
}

bool Editor::seq_move(const std::string &name, int track, float start) {
  SequencePtr s = seq_sequence();
  int t = -1, k = -1;
  if (!s || !s->find(name, &t, &k) || track < 0 || track >= (int)s->tracks.size() || !std::isfinite(start)) return false;
  return seq_edit("Move Clip", [&](Sequence &q) {
    SeqInstance i = q.tracks[(size_t)t].items[(size_t)k];
    q.tracks[(size_t)t].items.erase(q.tracks[(size_t)t].items.begin() + k);
    i.start = std::max(0.0f, std::round(start));
    q.tracks[(size_t)track].items.push_back(i);
  });
}

/* Trimmed to clip frames [in, out] (out < 0: the clip's end); at least a frame long. */
bool Editor::seq_trim(const std::string &name, float trim_in, float trim_out, float start) {
  SequencePtr s = seq_sequence();
  SeqInstance *i = s ? s->find(name) : nullptr;
  if (!i || !std::isfinite(trim_in) || !std::isfinite(trim_out) || !std::isfinite(start)) return false;
  const bool card = i->kind != (int)SeqKind::Clip;  // (a card or a cut: as long as it's made - review 364)
  const float end = card ? 1e6f : clip_asset(i->clip) ? clip_asset(i->clip)->end_frame() : 60.0f;
  return seq_edit(card ? "Trim Card" : "Trim Clip", [&](Sequence &q) {
    SeqInstance *x = q.find(name);
    x->trim_in = std::max(0.0f, std::min(std::round(trim_in), end - 1.0f));
    x->trim_out = trim_out < 0.0f ? -1.0f : std::max(x->trim_in + 1.0f, std::min(std::round(trim_out), end));
    x->start = std::max(0.0f, std::round(start));
  });
}

void Editor::seq_delete_selected() {
  SequencePtr s = seq_sequence();
  int t = -1, k = -1;
  if (!s || !seq_selected(*s, &t, &k)) return;
  seq_edit("Delete Clip", [&](Sequence &q) { q.tracks[(size_t)t].items.erase(q.tracks[(size_t)t].items.begin() + k); });
  seqr_.selected_name.clear();
}

/* ---------------------------------------------------------------- the window */

float Editor::seq_frame_at(const Recti &lanes, int x, float end) const { return (float)(x - lanes.x) / (float)std::max(1, lanes.w) * end; }
int Editor::seq_x_of(const Recti &lanes, float frame, float end) const { return lanes.x + (int)std::lround(frame / end * (float)lanes.w); }

/* The bar under (mx, my): its instance name, and which part (0 the middle, 1 the left end, 2 the right end). */
bool Editor::seq_bar_under(const Sequence &s, const Recti &lanes, int lane_h, float end, int mx, int my, std::string &name, int &part) {
  const int t = (my - lanes.y) / std::max(1, lane_h);
  if (my < lanes.y || t < 0 || t >= (int)s.tracks.size()) return false;
  bool hit = false;
  for (const SeqInstance &i : s.tracks[(size_t)t].items) {  // (the last hit: a later bar is drawn on top, as Premiere's)
    const int x0 = seq_x_of(lanes, i.start, end), x1 = seq_x_of(lanes, i.start + i.duration(clip_asset(i.clip).get()), end);
    const int g = std::max(2, std::min(ui_.px(6), (x1 - x0) / 3));  // (a short bar's grips shrink with it)
    if (mx < x0 - g / 2 || mx > x1 + g / 2) continue;
    name = i.name, hit = true;
    part = 0;
    if (mx <= x0 + g) part = 1;
    else if (mx >= x1 - g) part = 2;
  }
  return hit;
}

/* Round 510: the toolbar wraps item by item onto the next row when a pane is too narrow for one (it ran past a 1024x640
 * x1.5 side pane and was cut there). The rows needed come from the pane's width alone, so the window can reserve them
 * before the toolbar is drawn and the body below starts under the last. */
namespace {
struct SeqBarFlow {
  int left, right, x, y, step, rows = 1;
  SeqBarFlow(ui::Context &u, const Recti &bar) : left(bar.x + u.px(4)), right(bar.right() - u.px(4)), x(left), y(bar.y + u.px(3)), step(u.row_h() + u.px(6)) {}
  void need(int w) {  // (the next item's advance: on a new row unless it fits, or the row is empty)
    if (x + w <= right || x == left) return;
    x = left, y += step, rows++;
  }
};
void seq_bar_items(ui::Context &u, SeqBarFlow &f) {  // (the advances the drawn toolbar takes, in order)
  for (int w : {u.px(64) + u.px(3), u.px(26) + u.px(3), u.px(30) + u.px(3), u.px(60)}) f.need(w), f.x += w;
  f.need(u.px(80) + u.px(4));  // (the sequence menu takes what is left of its row, up to 160 px)
  f.x += std::max(1, std::min(u.px(160), f.right - f.x)) + u.px(4);
  f.need(u.px(76) + u.px(3));
  f.x += u.px(76) + u.px(3);
  f.need(u.px(120) + u.px(3));
}
int seq_toolbar_height(ui::Context &u, int width) {
  SeqBarFlow f(u, {0, 0, width, 0});
  seq_bar_items(u, f);
  return f.rows * f.step;
}
}  // namespace

void Editor::draw_seq_toolbar(const Recti &bar, GameObject *root) {
  auto &u = ui_;
  SeqBarFlow flow(u, bar);
  int &x = flow.x;
  const int bh = flow.step - u.px(6);
  auto button = [&](int w, const char *label, bool on, const char *tip, const char *why = nullptr) {
    flow.need(w + u.px(3));
    const Recti b{x, flow.y, w, bh};
    x += w + u.px(3);
    const bool hit = u.button_enabled(b, label, !why, why, on);
    u.tooltip(tip);
    return hit;
  };
  SequencePtr s = seq_sequence();
  const char *why = playing_ ? "Stop scene Play first." : !s ? "Choose or create a sequence first." : nullptr;
  if (button(u.px(64), "Preview", seqr_.preview, "Shows the sequence at the playhead on the scene; turning it off puts the scene back.", seqr_.preview ? nullptr : why)) seq_set_preview(!seqr_.preview);
  if (button(u.px(26), "|<", false, "First frame")) seq_set_frame(0.0f);
  if (button(u.px(30), seqr_.playing ? "||" : ">", seqr_.playing, "Play the sequence in the Scene view (Preview). Click again to pause.", seqr_.playing ? nullptr : why)) {
    seqr_.playing = !seqr_.playing;
    if (seqr_.playing) seq_set_preview(true), seqr_.play_from = seqr_.frame, seqr_.play_clock = now_seconds();
  }
  int fr = (int)seqr_.frame;
  flow.need(u.px(60));
  if (u.int_field(u.id("seq_frame"), {x, flow.y, u.px(56), bh}, fr, 0, 1000000)) seq_set_frame((float)fr);
  x += u.px(60);
  /* The sequence menu (the scene's sequence): the sequence assets, then Create New Sequence. */
  std::vector<std::string> names{"(no sequence)"};
  const std::vector<std::string> &paths = seq_paths();
  int cur = 0;
  for (size_t i = 0; i < paths.size(); i++) {
    names.push_back(fs::stem(paths[i]));
    if (s && s->asset_path == paths[i]) cur = (int)i + 1;
  }
  names.push_back("Create New Sequence...");
  std::vector<const char *> cn;
  for (const std::string &n : names) cn.push_back(n.c_str());
  int pick = cur;
  flow.need(u.px(80) + u.px(4));
  const int cw = std::max(1, std::min(u.px(160), flow.right - x));  // (task 0293: inside a narrow pane; round 510: a row of its own when it would be under 80 px)
  if (u.combo(u.id("seq_pick"), {x, flow.y, cw, bh}, pick, cn.data(), (int)cn.size()) && pick != cur) {
    if (pick == (int)names.size() - 1) seq_new(root, "");
    else seq_pick(root, pick ? paths[(size_t)pick - 1] : "");
  }
  x += cw + u.px(4);
  if (button(u.px(76), "Add Track", false, "A new track on top: its clips win over the ones below for the numbers they animate.", why) && s)
    seq_edit("Add Track", [](Sequence &q) {
      q.tracks.emplace_back();
      q.tracks.back().name = "Track " + std::to_string(q.tracks.size());
    });
  int track=0;
  auto *selected = s ? seq_selected(*s,&track) : nullptr;
  const char *reason = why ? why : !selected || selected->kind!=(int)SeqKind::Clip ? "Select an animation bar first." :
                       collaboration_view_only() ? "This shared scene is read-only." : nullptr;
  const int width=u.px(120);
  flow.need(width+u.px(3));
  const Recti anchor{x,flow.y,width,bh};
  if (button(width,"Motion Layer",s && selected && s->tracks[track].layer.mask,
             "Edit this track's motion mask and mix. Other bars on it share these settings.",reason))
    u.open_popup(u.id("seq_layer"),anchor);
  u.popup(u.id("seq_layer"),u.px(304),[this] {
    auto &ui=ui_;
    auto current=seq_sequence();
    int ti=0;
    auto *bar=current ? seq_selected(*current,&ti) : nullptr;
    if (!bar || bar->kind!=(int)SeqKind::Clip || playing_ || collaboration_view_only()) {
      ui.close_popups();
      return;
    }
    const std::string bar_name=bar->name;
    const auto &track=current->tracks[ti];
    auto layer=track.layer;
    auto *target=bar->target.empty() ? nullptr : scene_->find_by_name(bar->target);
    auto *arm = target ? body::find_armature(*target) : nullptr;
    std::string problem;
    if (!arm) problem="Set Object to a named humanoid.";
    else {
      auto map=humanoid::rest_map(*scene_,*const_cast<GameObject *>(arm));
      if (!map.valid()) problem=map.problem;
      int named=0;
      scene_->for_each([&](GameObject &g){ if (g.name==target->name) ++named; });
      if (named!=1) problem="Use a unique target name.";
    }
    for (const auto &entry:track.items)
      if (entry.kind==(int)SeqKind::Clip && entry.target!=bar->target) problem="Keep one named humanoid per motion layer.";
    bool base=false;
    for (const auto &other:current->tracks) if (&other!=&track && !other.layer.mask)
      for (const auto &i:other.items)
        if (i.kind==(int)SeqKind::Clip && i.target==bar->target) base=true;
    if (problem.empty() && !base) problem="Keep a separate base track for this character.";
    const bool supported=problem.empty();
    ui.label(ui.popup_row(),track.name+" / "+(target ? target->name : "Set Object first"));
    ui.tooltip("Changes apply to all clip bars on this track. Keep the walk on a separate base track.");
    const std::string note=supported ? "Both clips need matching XYZ Euler tracks." : problem;
    ui.label(ui.popup_row(),note);
    ui.tooltip(note);
    auto store=[&](const char *label) {
      seq_edit(label,[&](Sequence &q){q.tracks[ti].layer=layer;});
    };
    if (ui.menu_item("Base Track",nullptr,!layer.mask)) {
      layer={};
      store("Base Track");
      return;
    }
    for (int mask=1;mask<=3;++mask) {
      const char *label=mask==1?"Upper Body":mask==2?"Lower Body":"Custom Mask";
      if (ui.menu_item(label,nullptr,layer.mask==mask,supported,ui::Icon::None,problem.c_str())) {
        layer.mask=mask;
        store("Motion Mask");
        return;
      }
      ui.tooltip(supported?"Only keyed bone rotations. Travel and hips always come from the base.":
                           "Assign every clip on this track to the same named humanoid.");
    }
    if (!layer.mask) return;
    if (layer.mask==3) {
      ui.submenu("Custom Bones",ui.px(220),[this,bar_name] {
        auto q=seq_sequence();
        int index=0;
        auto *i=q ? seq_selected(*q,&index) : nullptr;
        if (!i || i->name!=bar_name || playing_ || collaboration_view_only()) return;
        const auto &l=q->tracks[index].layer;
        for (int role=humanoid::Spine;role<humanoid::kParts;++role) {
          const auto bit=1u<<role;
          if (ui_.menu_item(humanoid::kPartNames[role],nullptr,(l.custom&bit)!=0)) {
            seq_edit("Custom Motion Mask",[&](Sequence &s){s.tracks[index].layer.custom^=bit;});
            return;
          }
        }
      });
      ui.tooltip("Include individual body parts. Hips stay with the base.");
    }
    auto toggle=[&](const char *name,bool &flag,const char *hint) {
      if (ui.menu_item(name,nullptr,flag)) { flag=!flag; store(name); return true; }
      ui.tooltip(hint);
      return false;
    };
    if (toggle("Additive",layer.additive,"Apply the turn from rest to the base pose. Off uses override.") ||
        toggle("Mute",layer.mute,"Ignore this motion layer.") ||
        toggle("Solo",layer.solo,"Keep the base and only soloed motion layers.")) return;
    auto field=[&](const char *name,float &value,float limit) {
      auto row=ui.popup_row();
      ui.label({row.x,row.y,row.w/2,row.h},name);
      if (ui.float_field(ui.id(name),{row.x+row.w/2,row.y,row.w/2,row.h},value,limit==1?0.01f:1.f,0,limit)) {
        store(name);
        return true;
      }
      ui.tooltip(limit==1?"Influence from 0 to 1.":"Sequence frames from the clip edge.");
      return false;
    };
    if (field("Layer Weight",layer.weight,1) || field("Fade In",layer.fade_in,3600) || field("Fade Out",layer.fade_out,3600)) return;
    if (ui.menu_item("Bake New Clip",nullptr,false,supported && !version_control_mutating(),ui::Icon::None,
                     supported ? "Wait for the project operation." : problem.c_str())) {
      AnimationClip result;
      std::string error,path;
      if (!bake_motion_layers(*current,*scene_,*target,result,error)) Log::warn("%s",error.c_str());
      else if (!motions::save_new_clip(project_root_,result,path)) Log::warn("Could not write a new animation asset.");
      else {
        anim_clip_paths_listed_=-100;
        invalidate_project_listing();
        Log::info("Baked %s before IK. The sequence is unchanged.",path.c_str());
      }
    }
    ui.tooltip("Sample one character before IK into Assets/Animations. No existing asset changes.");
  });
}

/* The sequence menu's choice: the scene's sequence, or none (""). */
void Editor::seq_pick(GameObject *root, const std::string &path) {
  (void)root;
  seq_set_preview(false);
  scene_->sequence = path;
  seqr_.selected_name.clear();
  seq_drag_cancel();
  mark_changed("Sequence");
}

const std::vector<std::string> &Editor::seq_paths() {
  if (seq_paths_listed_ >= 0.0) return seq_paths_;
  seq_paths_listed_ = now_seconds();
  seq_paths_.clear();
  std::vector<std::string> dirs{assets_dir_};
  while (!dirs.empty()) {
    const std::string d = dirs.back();
    dirs.pop_back();
    for (const DirEntry &de : fs::list(d)) {
      const std::string p = fs::join(d, de.name);
      if (de.is_dir) dirs.push_back(p);
      else if (fs::extension(de.name) == ".seq") seq_paths_.push_back(make_asset_relative(p));
    }
  }
  for (std::string &p : seq_paths_) std::replace(p.begin(), p.end(), '\\', '/');
  std::sort(seq_paths_.begin(), seq_paths_.end());
  return seq_paths_;
}

/* The bars: each instance from its start for its length, its name on it; where two on a track overlap, the crossfade
 * as a cross; the dragged bar where it would land. */
void Editor::draw_seq_lanes(const Sequence &s, const Recti &list, const Recti &lanes, int lane_h, float end) {
  auto &u = ui_;
  auto &in = u.in;
  for (size_t t = 0; t < s.tracks.size(); t++) {
    const SeqTrack &tr = s.tracks[t];
    const int ly = lanes.y + (int)t * lane_h;
    const Recti row = Recti{lanes.x, ly, lanes.w, lane_h}.intersect(u.canvas.clip());
    if (ly >= u.canvas.clip().bottom()) break;
    // Slots count from the first track, even when its name has scrolled out of view.
    const Recti name_r{list.x + u.px(6), ly, list.w - u.px(8), lane_h};
    if (!playing_) stack_drag_item("tracks", (int)t, name_r, {list.x, ly, list.w, lane_h});
    if (row.empty()) continue;
    if (t % 2) u.canvas.fill_rect({list.x, ly, list.w + lanes.w + u.px(8), lane_h}, u.theme.row_alt);
    u.label(name_r, tr.name, u.theme.text);
    if (u.record_buttons) u.button_rects["seq_track" + std::to_string(t)] = name_r;  // (tests)
    drop_seq_tracks_.push_back({row, (int)t});
    for (size_t k = 0; k < tr.items.size(); k++) {
      const SeqInstance &i = tr.items[k];
      const AnimationClipPtr c = clip_asset(i.clip);
      const int x0 = seq_x_of(lanes, i.start, end), x1 = seq_x_of(lanes, i.start + i.duration(c.get()), end);
      const Recti b{x0, ly + u.px(3), std::max(u.px(4), x1 - x0), lane_h - u.px(6)};
      const bool card = i.kind != (int)SeqKind::Clip;  // (round 364: a picture or a camera cut)
      static const uint32_t kCardColour[] = {0, Color::hex(0x3F6E8C), Color::hex(0x6E5A8C), Color::hex(0x3C7A52), Color::hex(0x8C6A3F)};
      u.canvas.fill_rect(b, card ? kCardColour[std::clamp(i.kind, 1, 4)] : c ? bar_colour(i.clip) : Color::hex(0x7A6A2A));
      if (i.name == seqr_.selected_name) u.canvas.rect_outline(b, u.theme.focus, u.px(2));
      static const char *const kCardWhat[] = {"", " [image]", " [paper]", " [camera cut]", " [sound]"};
      const std::string who = card ? std::string(kCardWhat[std::clamp(i.kind, 1, 4)]) : i.target.empty() ? std::string(" -> (no object)") : " -> " + i.target;  // (the clip, then what it plays on)
      const bool there = card ? seq_card_there(i) : c != nullptr;  // (review 364: a moved file or a renamed camera said)
      u.label({b.x + u.px(4), b.y, b.w - u.px(6), b.h}, (there ? i.name : i.name + " (missing)") + who, u.theme.text_bright);
      if (u.record_buttons) u.button_rects["seq_bar:" + i.name] = b;  // (tests)
      if (k == 0) continue;
      /* The overlap with the one before: a cross over it (Premiere's cross dissolve). */
      const SeqInstance &p = tr.items[k - 1];
      const float p_end = p.start + p.duration(clip_asset(p.clip).get());
      if (p_end <= i.start) continue;
      const int ox1 = seq_x_of(lanes, std::min(p_end, i.start + i.duration(c.get())), end);
      const uint32_t cross = Color::hex(0xE0E0E0);
      u.canvas.line((float)x0, (float)b.y, (float)ox1, (float)b.bottom(), cross);
      u.canvas.line((float)x0, (float)b.bottom(), (float)ox1, (float)b.y, cross);
    }
  }
  if (seqr_.drag < 2 || seqr_.drag > 4) return;
  /* The dragged bar's outline where it would land. */
  SeqInstance ghost;
  int track = 0;
  if (!seq_drag_result(s, lanes, lane_h, end, in.mx, in.my, ghost, track)) return;
  const AnimationClipPtr c = clip_asset(ghost.clip);
  const int gy = lanes.y + track * lane_h + u.px(3);
  const int gx0 = seq_x_of(lanes, ghost.start, end), gx1 = seq_x_of(lanes, ghost.start + ghost.duration(c.get()), end);
  u.canvas.rect_outline({gx0, gy, std::max(u.px(4), gx1 - gx0), lane_h - u.px(6)}, u.theme.playhead, u.px(2));
}

/* What the drag under way would make of the dragged instance: moved (to the lane under the mouse) or trimmed. */
bool Editor::seq_drag_result(const Sequence &s, const Recti &lanes, int lane_h, float end, int mx, int my, SeqInstance &out, int &track) const {
  const SeqInstance *i = s.find(seqr_.drag_name);
  if (!i || seqr_.drag_seq != s.asset_path) return false;
  out = *i;
  track = seqr_.drag_track;
  const float df = std::round(seq_frame_at(lanes, mx, end) - seq_frame_at(lanes, seqr_.drag_x, end));
  const AnimationClipPtr c = clip_asset(i->clip);
  const bool card = i->kind != (int)SeqKind::Clip;  // (review 364: no clip's end, no speed)
  const float clip_end = card ? 1e6f : c ? c->end_frame() : 60.0f, sp = card ? 1.0f : std::max(1e-3f, std::fabs(i->speed));
  if (seqr_.drag == 2) {
    out.start = std::max(0.0f, i->start + df);
    track = std::max(0, std::min((int)s.tracks.size() - 1, (my - lanes.y) / std::max(1, lane_h)));
    return true;
  }
  if (seqr_.drag == 3) {  // the left end: the in point and the start move together
    const float din = std::max(-i->trim_in, std::min(df * sp, i->clip_out(c.get()) - 1.0f - i->trim_in));
    out.trim_in = i->trim_in + din;
    out.start = std::max(0.0f, i->start + din / sp);
    return true;
  }
  const float out_now = i->clip_out(c.get());  // the right end: the out point
  out.trim_out = std::max(i->trim_in + 1.0f, std::min(clip_end, out_now + df * sp));
  return true;
}

void Editor::seq_lanes_input(const Sequence &s, const Recti &ruler, const Recti &lanes, int lane_h, float end) {
  auto &u = ui_;
  auto &in = u.in;
  const int mx = in.mx, my = in.my;
  if (seqr_.drag == 1 && in.down[0] && u.hovered(ruler)) seq_set_frame(seq_frame_at(lanes, mx, end));
  if (seqr_.drag >= 2 && !in.down[0] && !u.hovered(lanes)) seq_drag_cancel();
  if (!in.down[0] && seqr_.drag) seq_end_drag(s, lanes, lane_h, end);
  if (u.hovered(ruler) && in.pressed[0]) {
    seqr_.drag = 1;
    seq_set_frame(seq_frame_at(lanes, mx, end));
    return;
  }
  if (!u.hovered(lanes)) return;
  std::string name;
  int part = 0;
  const bool on_bar = seq_bar_under(s, lanes, lane_h, end, mx, my, name, part);
  if (in.pressed[1] && on_bar) {
    seqr_.selected_name = name;
    u.open_popup(u.id("seq_bar_ctx"), {mx, my, 0, 0});
    return;
  }
  if (!in.pressed[0]) return;
  if (!on_bar) {
    seqr_.selected_name.clear();
    return;
  }
  seqr_.selected_name = name;
  int t = -1;
  const_cast<Sequence &>(s).find(name, &t);
  seqr_.drag = part == 1 ? 3 : part == 2 ? 4 : 2;
  seqr_.drag_name = name, seqr_.drag_seq = s.asset_path, seqr_.drag_track = t;
  seqr_.drag_x = mx, seqr_.drag_y = my;
}

void Editor::seq_end_drag(const Sequence &s, const Recti &lanes, int lane_h, float end) {
  const int kind = seqr_.drag;
  SeqInstance done;
  int track = 0;
  const bool ok = kind >= 2 && seq_drag_result(s, lanes, lane_h, end, ui_.in.mx, ui_.in.my, done, track);
  seq_drag_cancel();
  if (!ok || (ui_.in.mx == seqr_.drag_x && ui_.in.my == seqr_.drag_y)) return;  // (a click: nothing moved)
  if (kind == 2) seq_move(done.name, track, done.start);
  else seq_trim(done.name, done.trim_in, done.trim_out, done.start);
}

/* The selected bar's settings (Premiere's Effect Controls, roughly): name, speed, in and out. */
void Editor::draw_seq_details(Sequence &s, const Recti &r) {
  auto &u = ui_;
  SeqInstance *i = seq_selected(s);
  int x = r.x + u.px(6);
  int y = r.y + u.px(3);
  const int h = u.row_h();
  if (!i) {
    u.label({x, y, r.w, h}, "Drag a clip (.anim) from the Project window onto a track; click a bar for its settings.", u.theme.text_dim);
    return;
  }
  const SeqInstance before = *i;
  auto label = [&](const char *text, int w) {
    u.label({x, y, w, h}, text, u.theme.text_dim);
    x += w;
  };
  // Reserve room for trim and navigation before allocating the two flexible fields.
  const int shrink = std::max(0, u.px(746) - r.w);
  const int target_shrink = std::min(u.px(110), shrink);
  const int name_w = std::max(u.px(56), u.px(120) - (shrink - target_shrink));
  label("Name", u.px(40));
  std::string name = i->name;
  bool committed = false;
  u.text_field(u.id("seq_name"), {x, y, name_w, h}, name, &committed);
  x += name_w + u.px(6);
  if (committed && name != before.name && !name.empty()) seq_rename(before.name, name);
  const bool clip_bar = before.kind == (int)SeqKind::Clip;  // (review 364: a card or a cut has no object or speed)
  float speed = i->speed, tin = i->trim_in, tout = i->clip_out(clip_asset(i->clip).get());
  bool sp = false;
  float volume = i->volume;
  bool vol = false;
  if (!clip_bar) {
    const bool sound = before.kind == (int)SeqKind::Audio;
    label(sound ? "Plays" : "Shows", u.px(50));
    u.label({x, y, u.px(sound ? 170 : 276) - target_shrink, h}, before.media, u.theme.text);  // (a card's path the whole width - review 365)
    x += u.px(176) - target_shrink;
  }
  if (before.kind == (int)SeqKind::Audio) {  // (round 365: a sound's volume where a clip's speed is)
    label("Volume", u.px(50));
    vol = u.float_field(u.id("seq_volume"), {x, y, u.px(50), h}, volume, 0.05f, 0.0f, 4.0f);
    x += u.px(56);
  }
  if (!clip_bar && before.kind != (int)SeqKind::Audio) x += u.px(106);
  if (clip_bar) {
    label("Object", u.px(50));
    std::string target = i->target;
    if (object_field("seq_target", {x, y, u.px(170) - target_shrink, h}, target, nullptr))
      seq_edit("Clip Object", [&](Sequence &q) {
        if (SeqInstance *k = q.find(before.name)) k->target = target;
      });
    x += u.px(176) - target_shrink;
    label("Speed", u.px(44));
    sp = u.float_field(u.id("seq_speed"), {x, y, u.px(56), h}, speed, 0.01f, 0.05f, 10.0f);
    x += u.px(62);
  }
  if (r.w < u.px(580)) {
    x = r.x + u.px(6);
    y += h + u.px(2);
  }
  label("In", u.px(22));
  const bool ti = u.float_field(u.id("seq_in"), {x, y, u.px(56), h}, tin, 1.0f, 0.0f, 1e6f, "%.0f");
  x += u.px(62);
  label("Out", u.px(30));
  const bool to = u.float_field(u.id("seq_out"), {x, y, u.px(56), h}, tout, 1.0f, 0.0f, 1e6f, "%.0f");
  x += u.px(62);
  if (sp && std::isfinite(speed)) seq_edit("Clip Speed", [&](Sequence &q) { q.find(before.name)->speed = std::max(0.05f, std::min(10.0f, speed)); });
  if (ti || to) seq_trim(before.name, tin, to ? tout : before.trim_out, before.start);
  if (vol) seq_set_volume(before.name, volume);
  if (u.button({x, y, u.px(60), h}, "Go To")) seq_set_frame(before.start);
}

/* A sound bar's volume (round 365): 0 silent to 4; other bars refused. */
bool Editor::seq_set_volume(const std::string &name, float volume) {
  SequencePtr s = seq_sequence();
  const SeqInstance *i = s ? s->find(name) : nullptr;
  if (!i || i->kind != (int)SeqKind::Audio || !std::isfinite(volume)) return Log::warn("Sequencer: no sound named '%s'", name.c_str()), false;
  return seq_edit("Sound Volume", [&](Sequence &q) { q.find(name)->volume = std::clamp(volume, 0.0f, 4.0f); });
}

bool Editor::seq_rename(const std::string &from, const std::string &to) {
  SequencePtr s = seq_sequence();
  if (!s || !s->find(from) || to.empty() || from == to) return false;
  if (s->find(to)) {
    Log::warn("Sequencer: there is already a clip named '%s'", to.c_str());
    return false;
  }
  return seq_edit("Rename Clip", [&](Sequence &q) {
    q.find(from)->name = to;
    for (SeqTrigger &g : q.triggers)
      if (g.instance == from) g.instance = to;  // (triggers follow the name)
    if (seqr_.selected_name == from) seqr_.selected_name = to;
  });
}

/* The key pressed while a trigger's key button waits (task 0291): the first of the keys a trigger can use, as
 * `trigger_key_code` reads them; Esc stops waiting. */
void Editor::seq_capture_trigger_key(size_t k) {
  auto &in = ui_.in;
  if (in.key_pressed[platform::KEY_ESCAPE] || in.key_down[platform::KEY_ESCAPE]) {  // (a popup may have taken the press: the key held counts)
    in.key_pressed[platform::KEY_ESCAPE] = false;
    seq_key_capture_ = -1;
    return;
  }
  in.text.clear();  // (the key is the trigger's, not a field's)
  if (in.ctrl() || in.alt()) return;  // (Ctrl+S saves, it isn't the S key)
  static std::vector<std::string> names;
  if (names.empty()) {
    for (char c = 'A'; c <= 'Z'; c++) names.push_back(std::string(1, c));
    for (char c = '0'; c <= '9'; c++) names.push_back(std::string(1, c));
    names.push_back("Space");
    for (int f = 1; f <= 12; f++) names.push_back("F" + std::to_string(f));
  }
  for (const std::string &n : names) {
    const int code = trigger_key_code(n);
    if (code <= 0 || !in.key_pressed[code]) continue;
    in.key_pressed[code] = false;
    seq_key_capture_ = -1;
    seq_edit("Trigger Key", [&](Sequence &q) {
      if (k < q.triggers.size()) q.triggers[k].key = n;
    });
    return;
  }
}

/* The triggers: a key, the clip it jumps to, the blend time; Add Trigger. */
void Editor::draw_seq_triggers(Sequence &s, const Recti &r) {
  auto &u = ui_;
  const int h = u.row_h();
  int y = r.y + u.px(3);
  u.label({r.x + u.px(6), y, r.w, h}, "Triggers (in Play, the key jumps to the clip, blending over the seconds)", u.theme.text_dim);
  y += h + u.px(2);
  std::vector<std::string> names;
  for (const SeqTrack &t : s.tracks)
    for (const SeqInstance &i : t.items) names.push_back(i.name);
  std::vector<const char *> cn;
  for (const std::string &n : names) cn.push_back(n.c_str());
  if (seq_key_capture_ >= (int)s.triggers.size()) seq_key_capture_ = -1;  // (the trigger it waited for is gone)
  if (seq_key_capture_ >= 0) {
    const int key_y = y + seq_key_capture_ * (h + u.px(2));
    const Recti key{r.x + u.px(6), key_y, u.px(56), h};
    if (key.intersect(u.canvas.clip()).empty()) seq_key_capture_ = -1;
  }
  for (size_t k = 0; k < s.triggers.size(); k++, y += h + u.px(2)) {
    if (y >= u.canvas.clip().bottom()) break;
    if (y + h <= u.canvas.clip().y) continue;
    const SeqTrigger g = s.triggers[k];
    int x = r.x + u.px(6);
    const Recti kb{x, y, u.px(56), h};  // (task 0291: the key captured by a press, not typed)
    if (u.record_buttons) u.button_rects["seq:key " + std::to_string(k)] = kb;
    const bool capturing = seq_key_capture_ == (int)k;
    if (u.button(kb, capturing ? "Press..." : g.key, capturing)) seq_key_capture_ = capturing ? -1 : (int)k;
    else if (capturing && u.in.pressed[0] && !u.hovered(kb)) seq_key_capture_ = -1;  // (a click elsewhere: no longer waiting)
    u.tooltip("Click, then press the key: a letter, a digit, Space or a function key (Esc keeps the old one).");
    x += u.px(62);
    if (seq_key_capture_ == (int)k) seq_capture_trigger_key(k);  // (not if a click elsewhere just cancelled it)
    int pick = (int)(std::find(names.begin(), names.end(), g.instance) - names.begin());
    if (!cn.empty() && u.combo(u.id("seq_tclip" + std::to_string(k)), {x, y, u.px(140), h}, pick, cn.data(), (int)cn.size()) && pick < (int)names.size())
      seq_edit("Trigger Clip", [&](Sequence &q) { q.triggers[k].instance = names[(size_t)pick]; });
    x += u.px(146);
    float blend = g.blend;
    if (u.float_field(u.id("seq_tblend" + std::to_string(k)), {x, y, u.px(56), h}, blend, 0.01f, 0.0f, 10.0f)) seq_edit("Trigger Blend", [&](Sequence &q) { q.triggers[k].blend = blend; });
    x += u.px(62);
    if (u.button({x, y, u.px(24), h}, "x")) {
      seq_key_capture_ = -1;  // (the list changes: no capture carries to another trigger)
      seq_edit("Remove Trigger", [&](Sequence &q) { q.triggers.erase(q.triggers.begin() + (std::ptrdiff_t)k); });
      break;
    }
  }
  if (u.button({r.x + u.px(6), y, u.px(100), h}, "Add Trigger") && !names.empty()) {
    if (seq_edit("Add Trigger", [&](Sequence &q) {
          q.triggers.push_back({std::to_string(std::min<size_t>(9, q.triggers.size() + 1)), names[0], 0.25f});
        })) {
      // Keep the button in reach when a new row pushes it below the dock.
      const int overflow = y + 2 * h + u.px(2) - u.canvas.clip().bottom();
      const auto scroll = u.id("seq_body");
      if (overflow > 0) u.scroll_to(scroll, u.scroll_offset(scroll) + overflow);
    }
  }
}

void Editor::draw_sequencer_window(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  if (u.hovered(r) && in.pressed[0]) focused_ = WindowKind::Sequencer;
  seqr_.drawn = true;
  seq_hovered_ = u.hovered(r);  // (review 391: its keymap actions act here)
  if (seqr_.drag >= 2 && in.key_pressed[platform::KEY_ESCAPE]) seq_drag_cancel(), in.key_pressed[platform::KEY_ESCAPE] = false;  // (as Premiere: Esc drops a drag)
  GameObject *root = seq_root();
  const int bh = seq_toolbar_height(u, r.w);
  const Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.header);
  draw_seq_toolbar(bar, root);
  SequencePtr s = seq_sequence();
  const Recti body{r.x, bar.bottom(), r.w, r.h - bh};
  if (!s) {
    seq_drag_cancel();
    u.label({body.x + u.px(10), body.y + u.px(10), body.w - u.px(20), u.row_h()},
            "The scene has no sequence: create one, then drag clips onto its tracks (each plays on the object you choose).", u.theme.text_dim);
    if (u.button({body.x + u.px(10), body.y + u.px(16) + u.row_h(), u.px(110), u.row_h() + u.px(4)}, "Create")) seq_new(root, "");
    u.tooltip("A sequence for this scene: tracks of clips played one after another, with triggers that jump between them in Play.");
    return;
  }
  const int row_h = u.row_h(), lane_h = row_h + u.px(10);
  const int trig_h = ((int)s->triggers.size() + 2) * (row_h + u.px(2)) + u.px(6);
  const bool selected = seq_selected(*s) != nullptr;
  const auto details_height = [&](int width) {
    return row_h + u.px(8) + (width < u.px(580) && selected ? row_h + u.px(2) : 0);
  };
  // Allow for the scrollbar before deciding whether the clip settings wrap.
  const int min_lanes = lane_h * std::max(1, (int)s->tracks.size());
  const bool overflow = row_h + min_lanes + details_height(body.w) + trig_h > body.h;
  const int width = body.w - (overflow ? u.px(10) : 0);
  const int det_h = details_height(width);
  const int lanes_h = std::max(min_lanes, body.h - row_h - det_h - trig_h);
  const int content_h = row_h + lanes_h + det_h + trig_h;
  const int offset = u.begin_scroll(u.id("seq_body"), body, content_h);
  const int list_w = std::max(u.px(110), width / 6);
  const Recti ruler{body.x + list_w, body.y - offset, width - list_w - u.px(8), row_h};
  const Recti lanes{ruler.x, ruler.bottom(), ruler.w, lanes_h};
  const Recti list{body.x, lanes.y, list_w, lanes.h};
  const Recti details{body.x, lanes.bottom(), width, det_h}, triggers{body.x, details.bottom(), width, trig_h};
  const float end = std::max(60.0f, s->end_frame()) * 1.15f;
  u.canvas.fill_rect({body.x, ruler.y, width, row_h}, u.theme.strip);
  std::string context = "Sequence " + s->name;
  if (const SeqInstance *item = seq_selected(*s)) {
    context += "  Selected " + item->name;
    if (!item->clip.empty()) context += "  Clip " + item->clip;
    if (!item->target.empty()) context += "  Target " + item->target;
  }
  animation_context::label(u, {body.x + u.px(4), ruler.y, list_w - u.px(8), row_h}, "seq",
                           animation_context::playhead(seqr_.frame, seqr_.playing, seqr_.preview) + "  " + context, context + "\n" + s->asset_path);
  draw_anim_ruler(ruler, lanes, end, true);
  draw_seq_lanes(*s, list, lanes, lane_h, end);
  int from = 0, to = 0;
  if (stack_drag_.list == "tracks" && !in.down[0] && !u.hovered({list.x, list.y, width, list.h})) stack_drag_cancel();
  if (stack_drag_end("tracks", from, to)) seq_move_track(from, to);
  seqr_.lanes = lanes, seqr_.lane_h = lane_h, seqr_.end = end;
  const int px = seq_x_of(lanes, seqr_.frame, end);
  u.canvas.vline(px, ruler.y, lanes.bottom(), u.theme.playhead);
  if (u.record_buttons) u.button_rects["seq_lanes"] = lanes, u.button_rects["seq_ruler"] = ruler;  // (tests)
  seq_lanes_input(*s, ruler, lanes, lane_h, end);
  u.canvas.fill_rect(details, u.theme.strip);
  draw_seq_details(*s, details);
  draw_seq_triggers(*s, triggers);
  u.end_scroll();
  u.popup(u.id("seq_bar_ctx"), u.px(160), [this] {
    SequencePtr q = seq_sequence();
    SeqInstance *i = q ? seq_selected(*q) : nullptr;
    if (!i) return;
    const std::string name = i->name;
    const float start = i->start;
    if (ui_.menu_item("Go To")) seq_set_frame(start);
    for (float sp : {0.5f, 1.0f, 2.0f})
      if (i->kind == (int)SeqKind::Clip && ui_.menu_item(strprintf("Speed %gx", sp), nullptr, std::fabs(i->speed - sp) < 1e-4f))
        seq_edit("Clip Speed", [&](Sequence &x) { x.find(name)->speed = sp; });
    ui_.menu_separator();
    if (ui_.menu_item("Add Edit at the Playhead", key("seq.add_edit").c_str())) seq_blade(seqr_.frame, -1);
    ui_.tooltip("Every bar under the playhead cut in two there (Premiere's Add Edit).");
    if (ui_.menu_item("Delete", "Del")) seq_delete_selected();
    if (ui_.menu_item("Ripple Delete", key("seq.ripple").c_str())) seq_ripple(name);
    ui_.tooltip("Delete the bar and move the later bars on its track left to close the gap (Premiere's Ripple Delete).");
  });
  if (!u.hovered(r) || u.wants_keyboard()) return;
  if ((in.chord_mods(platform::KEY_DELETE) & platform::MOD_SHIFT) && in.key_pressed[platform::KEY_DELETE]) return;  // (round 548: Shift as Delete went down)  // (round 391: Ripple Delete's - the keymap's seq.ripple)
  if (in.key_pressed[platform::KEY_DELETE] || in.key_pressed[platform::KEY_BACKSPACE]) {
    seq_delete_selected();
    in.key_pressed[platform::KEY_DELETE] = in.key_pressed[platform::KEY_BACKSPACE] = false;
  }
}

/* A .anim dropped from the Project window: onto the track under the mouse, starting where it was dropped. */
bool Editor::seq_drop_clip(const std::string &abs_path, int mx, int my) {
  for (const auto &[rect, track] : drop_seq_tracks_) {
    if (!rect.contains(mx, my)) continue;
    return seq_add_clip(make_asset_relative(abs_path), track, seq_frame_at(seqr_.lanes, mx, seqr_.end));
  }
  return false;  // (dropped elsewhere: a drag let go of)
}

/* An image or a paper dropped from the Project window onto a lane (round 364): a card there, two seconds long. False
 * when it fell elsewhere. */
bool Editor::seq_drop_card(const std::string &abs_path, int mx, int my) {
  for (const auto &[rect, track] : drop_seq_tracks_) {
    if (!rect.contains(mx, my)) continue;
    const std::string ext = fs::extension(abs_path);
    const int kind = ext == ".paper" ? (int)SeqKind::Paper : ext == ".wav" ? (int)SeqKind::Audio : (int)SeqKind::Image;
    if (seq_is_video_file(abs_path)) return seq_add_video(make_asset_relative(abs_path), track, seq_frame_at(seqr_.lanes, mx, seqr_.end), -1.0f);  // (round 391: its own length)
    SequencePtr s = seq_sequence();
    const float frames = kind == (int)SeqKind::Audio ? -1.0f : s ? std::max(1.0f, std::round(2.0f * s->frame_rate)) : 60.0f;  // (a sound: its own length)
    return seq_add_card(kind, make_asset_relative(abs_path), track, seq_frame_at(seqr_.lanes, mx, seqr_.end), frames);
  }
  return false;
}

/* ---------------------------------------------------------------- console */

/* seq new [name] | add <clip> <track> <start> | move <clip> <track> <start> | trim <clip> <in> <out> | speed <clip> <s> |
 * rename <clip> <name> | remove <clip> | track | trigger <key> <clip> [blend] | jump <clip> [blend] | frame <n> |
 * preview on|off | play | stop | image|paper|cut <file|camera> <track> <start> [frames] | sound <file.wav> <track>
 * <start> [frames] | volume <bar> <v>. Clips are named by their instance names. */
void Editor::seq_command(const std::vector<std::string> &t) {
  auto arg = [&](size_t i, const std::string &def) { return t.size() > i ? t[i] : def; };
  auto num = [&](size_t i, float def) { return t.size() > i ? (float)std::atof(t[i].c_str()) : def; };
  auto index = [&](size_t i) {  // a track number: -1 when it isn't one (NaN, huge)
    const double v = t.size() > i ? std::atof(t[i].c_str()) : -1.0;
    return std::isfinite(v) && v >= 0.0 && v < 1e6 ? (int)v : -1;
  };
  const std::string verb = to_lower(arg(1, ""));
  if (verb == "new") return (void)seq_new(seq_root(), arg(2, ""));
  if (verb == "frame") return seq_set_frame(num(2, 0.0f));
  if (verb == "preview") return seq_set_preview(to_lower(arg(2, "on")) != "off");
  if (verb == "play") {
    seq_set_preview(true);
    seqr_.playing = true, seqr_.play_from = seqr_.frame, seqr_.play_clock = now_seconds();
    return;
  }
  if (verb == "stop") return (void)(seqr_.playing = false);
  if (verb == "jump") return seq_jump_command(arg(2, ""), num(3, -1.0f));
  SequencePtr s = seq_sequence();
  if (!s) return Log::warn("seq %s: the scene has no sequence (seq new)", verb.c_str());
  if (verb == "add" && t.size() >= 5) return (void)seq_add_clip(t[2], index(3), num(4, 0), arg(5, ""));
  /* seq image|paper|cut <file or camera> <track> <start> [frames] (round 364). */
  if (verb == "sound" && t.size() >= 5) return (void)seq_add_card((int)SeqKind::Audio, t[2], index(3), num(4, 0), num(5, -1.0f));  // (round 365)
  if (verb == "volume" && t.size() >= 4) return (void)seq_set_volume(t[2], num(3, 1.0f));
  if ((verb == "image" || verb == "paper" || verb == "cut") && t.size() >= 5)
    return (void)seq_add_card(verb == "image" ? (int)SeqKind::Image : verb == "paper" ? (int)SeqKind::Paper : (int)SeqKind::Camera, verb == "paper" ? seq_paper_by_name(t[2]) : t[2],
                              index(3), num(4, 0), num(5, 60.0f));  // (round 391: a paper by its name too)
  if (verb == "video" && t.size() >= 5) return (void)seq_add_video(t[2], index(3), num(4, 0), num(5, -1.0f));  // (round 391)
  if (verb == "blade" && t.size() >= 3) return (void)seq_blade(num(2, -1.0f), t.size() > 3 ? index(3) : -1);
  if (verb == "ripple" && t.size() >= 3) return (void)seq_ripple(t[2]);
  if (verb == "key" && t.size() >= 6) return (void)seq_key(t[2], t[3], num(4, 0.0f), num(5, 0.0f), false);
  if (verb == "unkey" && t.size() >= 4) return (void)seq_key(t[2], t[3], t.size() > 4 ? num(4, 0.0f) : NAN, 0.0f, true);
  if (verb == "object" && t.size() >= 4 && s->find(t[2])) {  // seq object <clip> <object>: what it plays on
    seq_edit("Clip Object", [&](Sequence &q) { q.find(t[2])->target = t[3]; });
    return;
  }
  if (verb == "move" && t.size() >= 5) return (void)seq_move(t[2], index(3), num(4, 0));
  if (verb == "trim" && t.size() >= 5) {
    const SeqInstance *i = s->find(t[2]);
    if (i) seq_trim(t[2], num(3, 0), num(4, -1), i->start);
    return;
  }
  if (verb == "speed" && t.size() >= 4 && s->find(t[2])) {
    const float sp = num(3, 1.0f);
    if (std::isfinite(sp) && sp > 0.0f) seq_edit("Clip Speed", [&](Sequence &q) { q.find(t[2])->speed = std::max(0.05f, std::min(10.0f, sp)); });
    return;
  }
  if (verb == "rename" && t.size() >= 4) return (void)seq_rename(t[2], t[3]);
  if (verb == "remove" && t.size() >= 3 && s->find(t[2])) {
    seqr_.selected_name = t[2];
    return seq_delete_selected();
  }
  if (verb == "trackmove" && t.size() >= 4) return (void)seq_move_track(index(2), index(3));
  if (verb == "track")
    return (void)seq_edit("Add Track", [](Sequence &q) {
      q.tracks.emplace_back();
      q.tracks.back().name = "Track " + std::to_string(q.tracks.size());
    });
  if (verb == "trigger" && t.size() >= 4) {
    if (!s->find(t[3])) return Log::warn("seq trigger: no clip named '%s' in the sequence", t[3].c_str());
    if (!trigger_key_code(t[2])) return Log::warn("seq trigger: a key is a letter, a digit, Space or F1-F12, not '%s'", t[2].c_str());
    const float blend = std::max(0.0f, std::min(10.0f, num(4, 0.25f)));
    seq_edit("Add Trigger", [&](Sequence &q) { q.triggers.push_back({t[2], t[3], std::isfinite(blend) ? blend : 0.25f}); });
    return;
  }
  Log::warn("seq new [name] | add <clip.anim> <track> <start> [object] | image|paper|cut <file or camera> <track> <start> [frames] | object <name> <object> | move <name> <track> <start> | trim <name> <in> <out> | "
            "speed <name> <s> | rename <name> <new> | remove <name> | track | trigger <key> <name> [blend] | jump <name> [blend] | "
            "frame <n> | preview on|off | play | stop | video <file> <track> <start> [frames] | blade <frame> [track] | ripple <name> | "
            "key <name> opacity|x|y|scale|rotation <frame> <value> | unkey <name> <channel> [frame]");
}

/* seq jump <clip> [blend] (Play): the scene's sequence jumps (else the Sequencer of the selected object, or the scene's
 * first), as its trigger would. */
void Editor::seq_jump_command(const std::string &name, float blend) {
  if (!playing_) return Log::warn("seq jump: in Play only (Ctrl+P)");
  Sequencer *c = scene_->director ? static_cast<Sequencer *>(scene_->director.get()) : nullptr;
  if (c) {  // (the scene's sequence, if the clip is one of its bars)
    const SequencePtr ds = sequence_asset(c->sequence);
    if (!ds || !ds->find(name)) c = nullptr;
  }
  for (GameObject *a = active_object(); a && !c; a = a->parent) c = a->get<Sequencer>();
  if (!c) scene_->for_each([&](GameObject &g) {
      if (!c) c = g.get<Sequencer>();
    });
  if (!c) return Log::warn("seq jump: no Sequencer in the scene");
  const SequencePtr s = sequence_asset(c->sequence);
  float b = blend;
  if (!(b >= 0.0f) && s)  // (no blend given: the trigger's for that clip, else a quarter second)
    for (const SeqTrigger &g : s->triggers)
      if (g.instance == name) b = g.blend;
  if (!c->jump(name, b >= 0.0f ? b : 0.25f)) Log::warn("seq jump: no clip named '%s' in the sequence", name.c_str());
}

}  // namespace bl
