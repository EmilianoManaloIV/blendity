// SPDX-License-Identifier: GPL-2.0-or-later
// The Animation window (task 0059, ADR 0029): Unity's dopesheet. The clip of the selected object's Animation
// component, its tracks down the left, their keys as diamonds along a ruler on the right. Preview poses the scene
// without an undo step (and puts it back after); Record turns edits of the animated objects into keys at the playhead.
#include "../scene/body_physics.h"  // (round 408: find_armature)
#include "../scene/humanoid.h"  // (round 408)
#include "../scene/retarget.h"  // (round 408)
#include "editor.h"
#include "animation_context.h"

#include "../scene/animation.h"
#include "../scene/scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace bl {

/* Round 335: what an object can animate, by group (defined with the Add Property menu). */
static std::vector<std::tuple<std::string, std::string, int>> anim_properties_of(GameObject &g, bool is_root);

using ui::Icon;

namespace {

const char *kAxisNames[] = {"x", "y", "z"};

/* The numbers of a component a track can animate: its float, int, bool, vector and colour fields ("Field", axes). */
struct NumericFields : Reflector {
  std::vector<std::pair<std::string, int>> out;  // (field, how many axes)
  void field(const char *n, float &, float, float, float) override { out.push_back({n, 1}); }
  void field(const char *n, int &, int, int) override { out.push_back({n, 1}); }
  void field(const char *n, bool &) override { out.push_back({n, 1}); }
  void field(const char *n, Vec3 &) override { out.push_back({n, 3}); }
  void color(const char *n, Vec3 &) override { out.push_back({n, 3}); }
  void enumeration(const char *n, int &, const char *const *, int) override { out.push_back({n, 1}); }  // (round 335: a list's choice too)
  void text(const char *, std::string &) override {}
  void mesh(const char *, MeshPtr &) override {}
};

/* What Record compares by: the object (by id: a rename or a move in the Hierarchy isn't a change), the number. */
std::string shown_key(uint64_t id, const std::string &property, int axis) { return std::to_string(id) + "|" + property + "|" + std::to_string(axis); }

/* A number that moved since it was shown (the tolerance a float edit through the Inspector's text field can't reach). */
bool differs(float shown, float v) { return std::fabs(shown - v) > 1e-5f * (1.0f + std::fabs(v)); }

const char *const kVectorProps[3] = {"Position", "Rotation", "Scale"};

/* Round 472: an object's nine Record numbers - Position, Rotation (the Euler hint), Scale, each x y z - as
 * read_anim_value reads them. */
void read_transform_values(const GameObject &g, float out[9]) {
  const Transform &t = g.local();
  for (int a = 0; a < 3; a++) out[a] = t.position[a], out[3 + a] = t.euler_hint[a], out[6 + a] = t.scale[a];
}

/* The object's numbers read and its transform_version remembered: what was shown, for Record to compare with. */
void take_shown(AnimEditorState::ShownObject &s, const GameObject &g, uint64_t pass) {
  s.obj = &g, s.version = g.transform_version, s.pass = pass;
  read_transform_values(g, s.v);
}

/* The objects under the root that were not seen in `pass` (gone from the subtree) forgotten. */
void prune_shown(AnimEditorState &a, size_t in_subtree, uint64_t pass) {
  if (a.shown_objects.size() <= in_subtree) return;
  for (auto it = a.shown_objects.begin(); it != a.shown_objects.end();) it = it->second.pass == pass ? std::next(it) : a.shown_objects.erase(it);
}

/* A file name from an object's name: no folders, nothing Windows refuses. */
std::string file_safe(std::string n) {
  for (char &ch : n)
    if (std::strchr("/\\:*?\"<>|", ch)) ch = '_';
  while (!n.empty() && (n.front() == '.' || n.front() == ' ')) n.erase(n.begin());
  return n.empty() ? std::string("Clip") : n;
}

/* Every object at and below `root`. */
std::vector<GameObject *> subtree(GameObject *root) {
  std::vector<GameObject *> out, stack{root};
  while (!stack.empty()) {
    GameObject *g = stack.back();
    stack.pop_back();
    out.push_back(g);
    for (GameObject *c : g->children) stack.push_back(c);
  }
  return out;
}

/* Round 541 (review): a path keyed as a quaternion ("RotationQ" tracks) - what Record, Insert Keyframe, Add Property, Set Key and
 * `anim key` then key for its rotation instead of Euler angles. */
bool has_quat_track(AnimationClip &clip, const std::string &path) {
  for (int a = 0; a < 4; a++)
    if (clip.find(path, "RotationQ", a)) return true;
  return false;
}

/* The quaternion keyed at `frame` on all four components, in the hemisphere of the curve there (a key and its negative are one
 * rotation: the curve must not take the long way between them). */
void key_quaternion(AnimationClip &clip, const std::string &path, Quat q, float frame) {
  const float now_q[4] = {q.x, q.y, q.z, q.w};
  float along = 0.0f;  // (the dot product with what the curve gives there)
  for (int a = 0; a < 4; a++) {
    const AnimTrack *t = clip.find(path, "RotationQ", a);
    along += (t && !t->keys.empty() ? t->sample(frame) : a == 3 ? 1.0f : 0.0f) * now_q[a];
  }
  const float sign = along < 0.0f ? -1.0f : 1.0f;
  for (int a = 0; a < 4; a++) clip.track(path, "RotationQ", a).set_key(frame, sign * now_q[a]);
}

}  // namespace

/* ---------------------------------------------------------------- what is animated */

/* The object the window animates: the nearest one at or above the active object with an Animation component, else
 * the active object itself (which can then get a clip). */
GameObject *Editor::anim_root() {
  for (GameObject *a = active_object(); a; a = a->parent)
    if (a->get<Animation>()) return a;
  GameObject *rig = rig_root_of(active_object());  // (a character: its rig root, Unity's animated root)
  return rig ? rig : active_object();
}

AnimationClipPtr Editor::anim_clip() {
  GameObject *root = anim_root();
  const Animation *an = root ? root->get<Animation>() : nullptr;
  return an ? clip_asset(an->clip) : nullptr;
}

/* Create New Clip: Assets/Animations/<root's name>.anim (a free name), and an Animation component playing it. */
AnimationClipPtr Editor::anim_new_clip(GameObject *root, const std::string &name_in) {
  if (!root) {
    Log::warn("Animation: select an object to animate");
    return nullptr;
  }
  if (playing_) return nullptr;
  const std::string base = file_safe(name_in.empty() ? root->name : name_in);
  std::string path = "Assets/Animations/" + base + ".anim";
  for (int k = 1; fs::exists(resolve_asset_path(path)); k++) path = strprintf("Assets/Animations/%s %d.anim", base.c_str(), k);
  AnimationClipPtr c = create_clip_asset(path, fs::stem(path));
  if (!c) {
    Log::warn("Animation: couldn't write %s", path.c_str());
    return nullptr;
  }
  Animation *an = root->get<Animation>();
  if (!an) an = root->add<Animation>();
  an->clip = path;
  anim_.root = root->id;
  anim_clip_paths_listed_ = -100;
  invalidate_project_listing();
  mark_changed("Create Animation Clip");
  Log::info("Animation: %s on '%s'", path.c_str(), root->name.c_str());
  return c;
}

/* ---------------------------------------------------------------- preview and record */

/* Round 472: what's shown, remembered by object - an object not written since it was remembered (its transform_version)
 * is not read again; the root or clip changed: all of them are. The shape weights and the tracks' components' numbers
 * are looked at again whole (anim_snapshot_others). */
void Editor::anim_snapshot_shown() {
  GameObject *root = anim_root();
  AnimationClipPtr clip = anim_clip();
  const uint64_t root_id = root ? root->id : 0;
  if (!root || anim_.shown_root != root_id || anim_.shown_clip != clip.get()) anim_.shown_objects.clear(), anim_.other_clip = nullptr;
  anim_.shown_root = root_id;
  anim_.shown_clip = clip.get();
  anim_.shown.clear();
  if (!root) return;
  const std::vector<GameObject *> walk = subtree(root);
  const uint64_t pass = ++anim_.shown_pass;
  uint64_t reads = 0;
  for (GameObject *g : walk) {
    AnimEditorState::ShownObject &s = anim_.shown_objects[g->id];
    s.pass = pass;
    if (s.obj == g && s.version == g->transform_version) continue;
    take_shown(s, *g, pass);
    reads++;
  }
  prune_shown(anim_, walk.size(), pass);
  record_reads_last_ = reads;
  prof_.record_reads += reads;
  anim_snapshot_others(*root, clip.get(), walk);
}

/* The shape weights (round 406: for Record to make their tracks) and every number of the clip's other tracks (a
 * component's field, a material's, Active), as they are now, keyed by a built string as before. */
void Editor::anim_snapshot_others(GameObject &root, const AnimationClip *clip, const std::vector<GameObject *> &walk) {
  anim_.shown.clear();
  for (GameObject *g : walk) {
    const MeshFilter *mf = g->mesh_filter();
    const MeshRenderer *mr = g->get<MeshRenderer>();
    for (size_t k = 0; mf && mf->mesh && mr && k < mf->mesh->shape_keys.size(); k++)
      anim_.shown[shown_key(g->id, "MeshRenderer.BlendShape/" + mf->mesh->shape_keys[k].name, 0)] = mr->shape_weight(mf->mesh->shape_keys[k].name);
  }
  if (!clip) return;
  for (const uint32_t i : anim_other_tracks(*clip)) {
    if (i >= clip->tracks.size()) continue;
    const AnimTrack &t = clip->tracks[i];
    GameObject *g = anim_target(root, t.path);
    float v = 0.0f;
    if (g && read_anim_value(*g, t.property, t.axis, v)) anim_.shown[shown_key(g->id, t.property, t.axis)] = v;
  }
}

/* The clip's tracks that are not Position, Rotation or Scale (their indices), worked out again when the clip's layout or
 * number of tracks differs from what they were last worked out for - not on every key Record writes. */
const std::vector<uint32_t> &Editor::anim_other_tracks(const AnimationClip &clip) {
  if (anim_.other_clip == &clip && anim_.other_layout == clip.layout && anim_.other_count == clip.tracks.size()) return anim_.other_tracks;
  anim_.other_tracks.clear();
  for (size_t i = 0; i < clip.tracks.size(); i++)
    if (!is_transform_property(clip.tracks[i].property) && clip.tracks[i].property != "RotationQ") anim_.other_tracks.push_back((uint32_t)i);  // (round 541: a quaternion is a Transform's, Record keys it with the object)
  anim_.other_clip = &clip, anim_.other_layout = clip.layout, anim_.other_count = clip.tracks.size();
  return anim_.other_tracks;
}

/* Round 340: on 2s or 3s (the root's Animation's Hold), a mark on the ruler at each frame a new pose is drawn on, so
 * the frames held between them read as held. */
void Editor::anim_apply_held(const AnimationClip &clip, GameObject &root, float frame) {
  const Animation *a = root.get<Animation>();
  apply_clip(clip, root, frame, a ? a->hold : 1, a && a->hold_camera, anim_.hold_from);
}

float Editor::anim_key_frame(const GameObject *g) {
  const float frame = std::round(anim_.frame);
  GameObject *root = anim_root();
  const Animation *a = root ? root->get<Animation>() : nullptr;
  if (!a || a->hold <= 1) return frame;
  if (g && !a->hold_camera && camera_rig(*g)) return frame;
  return hold_frame_from(anim_.hold_from, frame, a->hold);
}

void Editor::draw_anim_holds(const Recti &ruler, const Recti &sheet, float end, const GameObject &root) {
  const Animation *a = root.get<Animation>();
  if (!a || a->hold <= 1) return;
  auto &u = ui_;
  int marks = 0;
  /* (The frames in view only: a long clip's marks aren't walked from 0 every redraw.) */
  const float first_shown = anim_.view_span > 0.0f ? std::max(0.0f, anim_.view_start) : 0.0f;
  const float last_shown = anim_.view_span > 0.0f ? std::min(end, anim_.view_start + anim_.view_span) : end;
  const int from = (int)std::floor(first_shown / (float)a->hold) * a->hold;
  for (int f = from; f <= (int)std::ceil(last_shown) && f - from < 200000; f += a->hold) {
    const int x = anim_x_of(sheet, (float)f, end);
    if (x < ruler.x || x > ruler.right()) continue;
    u.canvas.fill_rect({x - u.px(1), ruler.bottom() - u.px(5), u.px(3), u.px(5)}, u.theme.accent);
    marks++;
  }
  if (u.record_buttons) u.button_rects[strprintf("anim_holds:%d:%d", a->hold, marks)] = ruler;  // (tests: the hold and the marks drawn)
}

/* The clip at the playhead onto the scene (Preview only), IK after it, and what's shown remembered for Record. */
void Editor::anim_apply() {
  BL_ZONE("anim apply");
  ProfileScope scope{prof_.ms_anim_apply, {}};  // (round 468)
  GameObject *root = anim_root();
  AnimationClipPtr clip = anim_clip();
  if (anim_.preview && root && clip) {
    anim_apply_held(*clip, *root, anim_.frame);  // (round 340: Preview holds as Play does - on 2s, 3s)
    solve_constraints(*scene_);
    // Preview is temporary. Real edits, including recorded keys, go through mark_changed.
    ui_.redraw = true;
  }
  /* What's shown, remembered for Record to tell an edit from the clip. Task 0206: only while Record is on - looking up
   * every animated number of a thousand objects each frame of playback cost more than playing them; Record turned on
   * remembers them then, and anything else looks again before it records. */
  if (anim_.record) anim_snapshot_shown();
  else anim_.shown_root = 0, anim_.shown_objects.clear();  // (round 472: Record off holds nothing of the last look)
}

void Editor::anim_set_frame(float f) {
  anim_.frame = std::max(0.0f, std::round(f));
  anim_apply();
}

/* Preview on: the pose now is kept to put back. Off: it's put back (scrubbing never dirties the scene, as in Unity). */
void Editor::anim_set_preview(bool on) {
  if (on == anim_.preview) return;
  GameObject *root = anim_root();
  if (on && (playing_ || !root)) {
    if (playing_) refuse("Animation: Preview and Record are for editing; Stop Play first", "stop", "Stop Play");
    return;
  }
  if (on) {
    seq_set_preview(false);  // (one thing poses the scene at a time)
    /* What the clip can move: the objects below its root, and the bones IK turns after it (a chain driven by an
     * animated target may sit outside the root). */
    anim_.saved_pose.clear();
    for (GameObject *g : subtree(root)) anim_.saved_pose.push_back({g->id, g->local()});
    scene_->for_each([&](GameObject &g) {
      if (g.get<Bone>() && ik_drives(*scene_, g)) anim_.saved_pose.push_back({g.id, g.local()});
    });
    /* Every number a track could drive (round 335's review: a track Record or Insert Keyframe makes while previewing
     * goes back too); put back on Preview off only where a track is by then - an edit not keyed stays. */
    anim_.saved_values.clear();
    for (GameObject *g : subtree(root))
      for (const auto &[group, prop, axes] : anim_properties_of(*g, g == root)) {
        if (is_transform_property(prop)) continue;  // (saved_pose has those)
        for (int a = 0; a < axes; a++) {
          float v = 0.0f;
          if (read_anim_value(*g, prop, a, v)) anim_.saved_values.push_back({g->id, prop, a, v});
        }
      }
    anim_.preview = true;
    anim_apply();
    return;
  }
  anim_.preview = anim_.record = anim_.playing = false;
  commit_undo();  // (edits made while previewing are their own steps, before the pose goes back)
  for (const auto &[id, t] : anim_.saved_pose)
    if (GameObject *g = scene_->find(id)) g->set_local(t);
  AnimationClipPtr clip_now = anim_clip();
  GameObject *root_now = anim_root();
  for (const auto &[id, prop, axis, v] : anim_.saved_values) {
    GameObject *g = scene_->find(id);
    if (!g || !clip_now || !root_now || !clip_now->find(anim_path(*root_now, *g), prop, axis)) continue;  // (not animated: as it was left)
    write_anim_value(*g, prop, axis, v);
  }
  anim_.saved_pose.clear();
  anim_.saved_values.clear();
  solve_constraints(*scene_);
  refresh_stable_scene();  // (the next step's "before" is the scene's own pose, not the previewed one)
  ui_.redraw = true;
}

/* Another scene (New, Open): the objects the state names are gone; nothing to put back. */
void Editor::anim_reset() {
  anim_ = AnimEditorState{};
  clip_before_.clear();
}

/* A clip's text before its first edit since the last undo step (as note_texture_edit). */
void Editor::note_clip_edit(AnimationClip &c) {
  if (c.asset_path.empty()) return;
  for (const auto &kv : clip_before_)
    if (kv.first == c.asset_path) return;
  prof_.clip_serialisations++;  // (round 468)
  clip_before_.push_back({c.asset_path, save_clip_text(c)});
}

void Editor::restore_clip_texts(const std::vector<std::pair<std::string, std::string>> &texts, std::vector<std::pair<std::string, std::string>> *current) {
  for (const auto &kv : texts) {
    if (fs::extension(kv.first) == ".seq") {  // (a sequence's text: task 0062)
      SequencePtr s = sequence_asset(kv.first);
      if (!s) continue;
      if (current) current->push_back({kv.first, save_sequence_text(*s)});
      const std::string keep_path = s->asset_path, keep_name = s->name;
      load_sequence_text(kv.second, *s);
      s->asset_path = keep_path, s->name = keep_name;
      continue;
    }
    AnimationClipPtr c = clip_asset(kv.first);
    if (!c) continue;  // renamed or deleted since
    if (current) current->push_back({kv.first, save_clip_text(*c)});
    const std::string keep_path = c->asset_path, keep_name = c->name;
    load_clip_text(kv.second, *c);
    c->asset_path = keep_path, c->name = keep_name;
  }
}

/* Record: every number of the animated objects that differs from what was shown becomes a key at the playhead (a
 * vector property keys all three axes, as Unity does). Called from mark_changed. */
bool Editor::anim_changed(uint64_t id, const std::string &property, int axis, float v) const {
  const auto it = anim_.shown.find(shown_key(id, property, axis));
  return it != anim_.shown.end() && differs(it->second, v);  // (not shown before: not a change)
}

/* A vector property (0 Position, 1 Rotation, 2 Scale) keyed (all three axes, as Unity) when one of its numbers `now`
 * differs from `shown` (both an object's nine, see read_transform_values). Rotations take the turn nearest the one
 * shown, so a gizmo's -170 after 170 keys 190, not a spin the long way round. */
bool Editor::anim_record_vector(AnimationClip &clip, const std::string &path, int prop, const float *shown, const float *now, float frame) {
  bool changed = false;
  for (int a = 0; a < 3; a++) changed = changed || differs(shown[prop * 3 + a], now[prop * 3 + a]);
  if (!changed) return false;
  note_clip_edit(clip);  // (round 472: the clip's text before the step's first key, taken now and once)
  for (int a = 0; a < 3; a++) {
    float v = now[prop * 3 + a];
    if (prop == 1) v = shown[3 + a] + std::remainder(v - shown[3 + a], 360.0f);
    clip.track(path, kVectorProps[prop], a).set_key(frame, v);
  }
  return true;
}

/* Round 472: one object written since it was shown. Bones IK turns are left to IK; the rest keyed where a number moved
 * (the path and IK checks only for an object that did move). */
bool Editor::anim_record_object(AnimationClip &clip, GameObject &root, GameObject &g, const float *shown, const float *now) {
  bool moved = false;
  for (int i = 0; i < 9; i++) moved = moved || differs(shown[i], now[i]);
  if (!moved || (g.get<Bone>() && ik_drives(*scene_, g))) return false;
  const std::string path = anim_path(root, g);
  bool keyed = false;
  for (int prop = 0; prop < 3; prop++) {
    const bool quat = prop == 1 && clip.find(path, "RotationQ", 0) != nullptr;  // (round 541: a path keyed as a quaternion is recorded as one)
    keyed = (quat ? anim_record_quat(clip, path, g, shown, now, anim_key_frame(&g)) : anim_record_vector(clip, path, prop, shown, now, anim_key_frame(&g))) || keyed;  // (round 340: on 2s, the drawn frame)
  }
  return keyed;
}

/* Round 541 (ADR 0148): the rotation of a path keyed as "RotationQ" - the four components at the frame, in the hemisphere of
 * the curve there (a key and its negative are one rotation: the curve must not take the long way between them). */
bool Editor::anim_record_quat(AnimationClip &clip, const std::string &path, const GameObject &g, const float *shown, const float *now, float frame) {
  bool changed = false;
  for (int a = 0; a < 3; a++) changed = changed || differs(shown[3 + a], now[3 + a]);
  if (!changed) return false;
  note_clip_edit(clip);
  key_quaternion(clip, path, g.local().rotation, frame);
  return true;
}

/* Record: what changed since it was shown becomes keys at the playhead (a whole frame). Bones IK turns are left to
 * IK (their targets are what gets keyed); objects new under the root, or a root or clip changed since the last look,
 * just get looked at. Called from mark_changed.
 * Round 472: an object whose transform_version is what it was when it was shown is passed over - no number read, no
 * path built, no IK asked - and only the objects that were written are remembered again; the clip's text is taken once
 * per undo step (note_clip_edit), when the step's first key is about to be written. */
void Editor::anim_record_changes() {
  GameObject *root = anim_root();
  AnimationClipPtr clip = anim_clip();
  if (!anim_.record || !anim_.preview || !root || !clip || playing_) return;
  if (anim_.shown_root != root->id || anim_.shown_clip != clip.get()) return anim_snapshot_shown();
  BL_ZONE("record changes");
  ProfileScope scope{prof_.ms_record, {}};  // (round 468: the Record pass whole, the clip's text it serialises counted)
  const std::vector<GameObject *> walk = subtree(root);
  const uint64_t pass = ++anim_.shown_pass;
  uint64_t reads = 0;
  bool keyed = false;
  for (GameObject *g : walk) {
    AnimEditorState::ShownObject &s = anim_.shown_objects[g->id];
    const bool new_here = s.obj == nullptr;  // (not shown before: not a change - it is just looked at)
    s.pass = pass;
    if (!new_here && s.obj == g && s.version == g->transform_version) continue;
    float now[9];
    read_transform_values(*g, now);
    reads++;
    if (!new_here) keyed = anim_record_object(*clip, *root, *g, s.v, now) || keyed;
    take_shown(s, *g, pass);
  }
  prune_shown(anim_, walk.size(), pass);
  anim_record_shape_weights(*clip, *root, walk, keyed);  // (round 406: a weight moved makes its BlendShape track, as Unity's Record)
  for (const uint32_t i : anim_other_tracks(*clip)) {  // the components' numbers already animated
    if (i >= clip->tracks.size()) continue;
    AnimTrack &t = clip->tracks[i];
    GameObject *g = anim_target(*root, t.path);
    float v = 0.0f;
    if (!g || !read_anim_value(*g, t.property, t.axis, v) || !anim_changed(g->id, t.property, t.axis, v)) continue;
    note_clip_edit(*clip);
    t.set_key(anim_key_frame(g), v);
    keyed = true;
  }
  if (keyed) clip->touch_keys();  // (the tracks' layout is what it was, or the tracks made counted themselves)
  record_reads_last_ = reads;
  prof_.record_reads += reads;
  anim_snapshot_others(*root, clip.get(), walk);
}

/* Round 408 (task 0385): the scene's humanoid rigs apart from the one animated - each a root an Armature sits under. */
std::vector<GameObject *> Editor::retarget_targets() {
  std::vector<GameObject *> out;
  GameObject *root = anim_root();
  scene_->for_each([&](GameObject &g) {
    if (!g.get<Armature>() || !humanoid::map(*scene_, g).valid()) return;
    GameObject *top = rig_root_of(&g);  // (the character's root, as anim_root reads it)
    if (!top) top = &g;
    if (top == root || (root && body::find_armature(*root) == &g) || std::find(out.begin(), out.end(), top) != out.end()) return;
    out.push_back(top);
  });
  return out;
}

bool Editor::retarget_open_clip(GameObject &target_root) {
  GameObject *root = anim_root();
  const AnimationClipPtr clip = anim_clip();
  if (playing_) return refuse("Retarget: not while Play runs", "stop", "Stop Play"), false;
  if (!root || !clip) return refuse("Retarget: open a clip on the rig it was made for first", "window Animation", "Animation"), false;
  if (&target_root == root) return Log::warn("Retarget: %s is the clip's own rig", target_root.name.c_str()), false;
  AnimationClip out;
  RetargetResult r;
  if (!retarget_clip(*scene_, *clip, *root, target_root, out, r)) {
    for (const std::string &n : r.notes) Log::warn("Retarget: %s", n.c_str());
    return false;
  }
  const std::string base = fs::stem(clip->asset_path.empty() ? clip->name : clip->asset_path), who = file_safe(target_root.name);
  std::string path = fs::join(fs::parent(clip->asset_path.empty() ? std::string("Assets/Animations/x") : clip->asset_path), base + " (" + who + ").anim");
  for (int k = 2; fs::exists(resolve_asset_path(path)); k++) path = fs::join(fs::parent(path), base + strprintf(" (%s %d).anim", who.c_str(), k));
  const AnimationClipPtr made = create_clip_asset(path, base + " (" + target_root.name + ")");
  if (!made) return Log::warn("Retarget: couldn't write %s", path.c_str()), false;
  const std::string name = made->name;
  *made = out;
  made->name = name, made->asset_path = path;
  made->touch();
  for (const std::string &n : r.notes) Log::warn("Retarget: %s", n.c_str());
  Log::info("Retarget: %s plays %s - %d part(s) over %d frame(s), the hips' moves x %.2f (saved as %s)", target_root.name.c_str(), clip->name.c_str(), r.parts, r.frames, r.hip_scale, path.c_str());
  select(target_root.id);
  anim_pick_clip(&target_root, path);  // (the target's Animation component made and set, the window on it)
  mark_changed("Retarget Clip");
  return true;
}

/* Round 406: Record on a shape weight that moved since it was shown - the BlendShape track made when missing (the
 * tracks that exist are keyed with the other components' numbers). */
void Editor::anim_record_shape_weights(AnimationClip &clip, GameObject &root, const std::vector<GameObject *> &walk, bool &keyed) {
  for (GameObject *g : walk) {
    const MeshFilter *mf = g->mesh_filter();
    const MeshRenderer *mr = g->get<MeshRenderer>();
    if (!mf || !mf->mesh || !mr) continue;
    std::string path;  // (round 472: built for an object whose weight moved, not for every one with shape keys)
    bool have_path = false;
    for (const ShapeKey &k : mf->mesh->shape_keys) {
      const std::string prop = "MeshRenderer.BlendShape/" + k.name;
      const float v = mr->shape_weight(k.name);
      if (!anim_changed(g->id, prop, 0, v)) continue;
      if (!have_path) path = anim_path(root, *g), have_path = true;
      note_clip_edit(clip);
      clip.track(path, prop, 0).set_key(anim_key_frame(g), v);
      keyed = true;
    }
  }
}

/* Playback in Preview: the playhead runs at the clip's frame rate and loops at its end. */
void Editor::anim_tick() {
  if (!anim_.playing || !anim_.preview) return;
  AnimationClipPtr clip = anim_clip();
  if (!clip) {
    anim_.playing = false;
    return;
  }
  const float end = std::max(1.0f, clip->end_frame());
  const float f = anim_.play_from + (float)(clock_now() - anim_.play_clock) * clip->frame_rate;
  anim_.frame = std::fmod(f, end);
  anim_apply();
  ui_.redraw = true;
}

/* ---------------------------------------------------------------- editing keys */

void Editor::anim_edit_keys(const char *label, const std::function<void(AnimationClip &)> &edit) {
  AnimationClipPtr clip = anim_clip();
  if (!clip || playing_) return;  // (Play's changes are thrown away on Stop; a clip's would not be)
  note_clip_edit(*clip);
  edit(*clip);
  clip->touch();
  mark_changed(label);
  anim_apply();
}

/* Task 0258: the keymap's Set Key - a key at the playhead on every track (Unity's K adds one on each animated property). */
void Editor::anim_key_all() {
  if (playing_) return refuse("Set Key: not while Play runs", "stop", "stop Play");  // (Play's edits are discarded: a key would go with them)
  AnimationClipPtr clip = anim_clip();
  if (!clip) return refuse("Set Key: select an animated object (or Create a clip in the Animation window)", "window Animation", "open Animation");
  if (clip->tracks.empty()) return refuse("Set Key: the clip has no tracks yet - turn Record on and move the object", "anim record on", "Record");
  GameObject *root = anim_root();
  anim_edit_keys("Set Key", [&](AnimationClip &c) {
    std::vector<std::pair<std::string, GameObject *>> quats;  // (round 541: a RotationQ path keyed whole, after the loop - it may add tracks)
    for (AnimTrack &t : c.tracks) {
      GameObject *g = root ? anim_target(*root, t.path) : nullptr;
      const float frame = anim_key_frame(g);  // (round 340: on 2s, the drawn frame the playhead shows)
      if (g && t.property == "RotationQ") {
        if (std::none_of(quats.begin(), quats.end(), [&](const std::pair<std::string, GameObject *> &p) { return p.first == t.path; })) quats.push_back({t.path, g});
        continue;
      }
      float v = t.sample(frame);
      if (g) read_anim_value(*g, t.property, t.axis, v);
      t.set_key(frame, v);
    }
    for (const auto &q : quats) key_quaternion(c, q.first, q.second->local().rotation, anim_key_frame(q.second));
  });
}

void Editor::anim_toggle_play() {
  if (!anim_clip()) return refuse("Play the clip: select an animated object first", "window Animation", "open Animation");
  anim_.playing = !anim_.playing;
  if (anim_.playing) anim_set_preview(true), anim_.play_from = anim_.frame, anim_.play_clock = clock_now();
}

void Editor::anim_toggle_record() {
  if (anim_.record) {
    anim_.record = false;
    return;
  }
  if (playing_) return refuse("Record: not while Play runs", "stop", "stop Play");
  anim_set_preview(true);  // (Preview must be on to record; it refuses with no animated object)
  if (!anim_.preview) return refuse("Record: select an animated object first (Create a clip in the Animation window)", "window Animation", "open Animation");
  anim_.record = true;
  anim_snapshot_shown();
}

/* A key at the playhead on `t` with the number's value now (the curve's value when its object is missing). */
void Editor::anim_add_key(size_t track, float frame) {
  GameObject *root = anim_root();
  anim_edit_keys("Add Key", [&](AnimationClip &c) {
    if (track >= c.tracks.size()) return;
    AnimTrack &t = c.tracks[track];
    GameObject *g = root ? anim_target(*root, t.path) : nullptr;
    const float at = std::fabs(frame - std::round(anim_.frame)) < 1e-4f ? anim_key_frame(g) : frame;  // (round 340: at the playhead on 2s, the drawn frame)
    float v = t.sample(at);
    if (g) read_anim_value(*g, t.property, t.axis, v);
    t.set_key(at, v);
  });
}

void Editor::anim_delete_selected() {
  if (anim_.selected.empty()) return;
  const auto sel = anim_.selected;
  anim_edit_keys("Delete Keys", [&](AnimationClip &c) {
    for (const auto &[track, frame] : sel) {
      if (track < 0 || (size_t)track >= c.tracks.size()) continue;
      AnimTrack &t = c.tracks[(size_t)track];
      const int k = t.key_at(frame);
      if (k >= 0) t.keys.erase(t.keys.begin() + k);
    }
  });
  anim_.selected.clear();
}

/* The selected keys `delta` frames later (whole frames; a key landing on another replaces it). */
void Editor::anim_move_selected(float delta) {
  if (anim_.selected.empty() || delta == 0.0f) return;
  auto sel = anim_.selected;
  anim_edit_keys("Move Keys", [&](AnimationClip &c) {
    std::vector<std::pair<int, AnimKey>> taken;
    for (const auto &[track, frame] : sel) {
      if (track < 0 || (size_t)track >= c.tracks.size()) continue;
      AnimTrack &t = c.tracks[(size_t)track];
      const int k = t.key_at(frame);
      if (k < 0) continue;
      taken.push_back({track, t.keys[(size_t)k]});
      t.keys.erase(t.keys.begin() + k);
    }
    for (auto &[track, key] : taken) {
      key.frame = std::max(0.0f, key.frame + delta);
      c.tracks[(size_t)track].put_key(key);  // (its tangents too)
    }
  });
  for (auto &s : anim_.selected) s.second = std::max(0.0f, s.second + delta);
}

void Editor::anim_set_interp(int interp) {
  const auto sel = anim_.selected;
  anim_edit_keys("Key Interpolation", [&](AnimationClip &c) {
    for (const auto &[track, frame] : sel) {
      if (track < 0 || (size_t)track >= c.tracks.size()) continue;
      const int k = c.tracks[(size_t)track].key_at(frame);
      if (k >= 0) c.tracks[(size_t)track].keys[(size_t)k].interp = interp;
    }
  });
}

void Editor::anim_copy() {
  AnimationClipPtr clip = anim_clip();
  if (!clip || anim_.selected.empty()) return;
  anim_.clipboard.clear();
  float first = 1e30f;
  for (const auto &s : anim_.selected) first = std::min(first, s.second);
  for (const auto &[track, frame] : anim_.selected) {
    if (track < 0 || (size_t)track >= clip->tracks.size()) continue;
    const int k = clip->tracks[(size_t)track].key_at(frame);
    if (k < 0) continue;
    const AnimTrack &tr = clip->tracks[(size_t)track];
    AnimKey key = tr.keys[(size_t)k];
    key.frame -= first;
    anim_.clipboard.push_back({tr.path, tr.property, tr.axis, key});
  }
}

void Editor::anim_paste() {
  if (anim_.clipboard.empty()) return;
  const auto board = anim_.clipboard;
  const float at = anim_.frame;
  anim_edit_keys("Paste Keys", [&](AnimationClip &c) {
    for (const auto &[path, property, axis, key] : board) {
      AnimKey k = key;
      k.frame += at;
      c.track(path, property, axis).put_key(k);
    }
  });
}

/* Add Property: Position / Rotation / Scale or a component's number of `g`, a key at the playhead with its value. */
void Editor::anim_add_property(GameObject *g, const std::string &property, int axes) {
  GameObject *root = anim_root();
  if (!root || !g) return;
  const std::string path = anim_path(*root, *g);
  anim_edit_keys("Add Property", [&](AnimationClip &c) {
    if (property == "Rotation" && has_quat_track(c, path)) return key_quaternion(c, path, g->local().rotation, anim_.frame);  // (round 541)
    const int interp = anim_value_stepped(*g, property) ? AnimConstant : AnimAuto;  // (a switch, a list, Active: no blend between)
    for (int a = 0; a < axes; a++) {
      float v = 0.0f;
      read_anim_value(*g, property, a, v);
      c.track(path, property, a).set_key(anim_.frame, v, interp);
    }
  });
}

std::vector<float> Editor::anim_key_frames() {
  std::vector<float> fs;
  if (AnimationClipPtr clip = anim_clip())
    for (const AnimTrack &t : clip->tracks)
      for (const AnimKey &k : t.keys) fs.push_back(k.frame);
  std::sort(fs.begin(), fs.end());
  fs.erase(std::unique(fs.begin(), fs.end()), fs.end());
  return fs;
}

void Editor::anim_step_key(int dir) {
  std::vector<float> fs = anim_key_frames();
  AnimationClipPtr clip = anim_clip();
  if (anim_wrap_ && clip) {  // (Wrap Playhead: keys outside the clip's frames are ignored, and the jump goes round the end)
    const float end = clip->end_frame();
    fs.erase(std::remove_if(fs.begin(), fs.end(), [&](float f) { return f < 0.0f || f > end; }), fs.end());
  }
  float to = anim_.frame;
  bool found = false;
  for (float f : fs) {
    if (dir > 0 && f > anim_.frame + 0.01f) return anim_set_frame(f);
    if (dir < 0 && f < anim_.frame - 0.01f) to = f, found = true;
  }
  if (anim_wrap_ && !found && !fs.empty()) to = dir > 0 ? fs.front() : fs.back();  // (past the last key: the first; before the first: the last)
  if (dir < 0 || anim_wrap_) anim_set_frame(to);
}

/* A frame step (round 541): clamps at frame 0, or with Wrap Playhead on goes round inside 0..the clip's end frame. */
void Editor::anim_step_frame(int delta) {
  AnimationClipPtr clip = anim_clip();
  int to = (int)std::lround(anim_.frame) + delta;
  if (anim_wrap_ && clip) {
    const int span = std::max(1, (int)std::lround(clip->end_frame())) + 1;
    to = ((to % span) + span) % span;
  }
  anim_set_frame((float)std::max(0, to));
}

/* The ruler pressed (round 541, as Blender's scrubbing does): playback that runs is paused and remembered, so the playhead follows
 * the mouse instead of fighting the clock; released (or Esc) it runs again from where it was left. Playback that was not running
 * is left alone. */
void Editor::anim_scrub_begin() {
  if (!anim_.playing) return;
  anim_.playing = false;
  anim_.scrub_resume = true;
}

void Editor::anim_scrub_end() {
  if (!anim_.scrub_resume) return;
  anim_.scrub_resume = false;
  anim_.playing = true;
  anim_.play_from = anim_.frame;
  anim_.play_clock = clock_now();
}

/* ---------------------------------------------------------------- the window */

const std::vector<std::string> &Editor::anim_clip_paths() {
  if (anim_clip_paths_listed_ >= 0.0) return anim_clip_paths_;  // (invalidate_project_listing walks it again)
  anim_clip_paths_listed_ = now_seconds();
  anim_clip_paths_.clear();
  std::vector<std::string> dirs{assets_dir_};
  while (!dirs.empty()) {
    const std::string d = dirs.back();
    dirs.pop_back();
    for (const DirEntry &de : fs::list(d)) {
      const std::string p = fs::join(d, de.name);
      if (de.is_dir) dirs.push_back(p);
      else if (fs::extension(de.name) == ".anim") anim_clip_paths_.push_back(make_asset_relative(p));
    }
  }
  for (std::string &p : anim_clip_paths_) std::replace(p.begin(), p.end(), '\\', '/');
  std::sort(anim_clip_paths_.begin(), anim_clip_paths_.end());
  return anim_clip_paths_;
}

/* The toolbar wraps a whole group onto the next row when it doesn't fit (round 324: in a narrow Rigging & Animation
 * tab the physics and AI tools ran off the window's edge). The rows used are kept for the window's next frame. */
void Editor::draw_anim_toolbar(const Recti &bar, GameObject *root) {
  auto &u = ui_;
  const int step = u.row_h() + u.px(6), left = bar.x + u.px(4), right = bar.right() - u.px(4);
  int x = left, y = bar.y + u.px(3), rows = 1;
  const int bh = step - u.px(6);
  auto group = [&](int w) {  // (the next group's width: on a new row unless it fits, or the row is empty)
    if (x + w <= right || x == left) return;
    x = left, y += step, rows++;
  };
  auto button = [&](int w, const char *label, bool on, const char *tip, const char *name = nullptr, const char *why = nullptr) {
    const Recti b{x, y, w, bh};
    x += w + u.px(3);
    if (name && u.record_buttons) u.button_rects[name] = b;  // (round 510: two transport buttons were both ">" in the record)
    const bool hit = u.button_enabled(b, label, !why, why, on);
    u.tooltip(tip);
    return hit;
  };
  group(u.px(64 + 28 + 26 * 4 + 46 + 56 + 60) + u.px(3) * 7);  // (Preview, Record, the transport and the frame)
  if (button(u.px(64), "Preview", anim_.preview, "Shows the clip at the playhead on the scene; turning it off puts the scene back.",
             "anim:Preview")) anim_set_preview(!anim_.preview);
  const Recti rec{x, y, u.px(28), bh};
  if (button(u.px(28), "", anim_.record, "Record (Unity's red button): changes to the animated objects become keys at the playhead.")) anim_toggle_record();
  u.canvas.fill_circle((float)(rec.x + rec.w / 2), (float)(rec.y + rec.h / 2), (float)u.px(5), anim_.record ? Color::hex(0xFF3B3B) : Color::hex(0x884444));
  /* Round 510 (finding 13): Play was ">" and so was Next key. Play says its word (and Pause while it runs); the arrows
   * stay the key steps, each with its own name in the record and a tooltip that ends a sentence. */
  if (button(u.px(26), "|<", false, "Go to the first frame of the clip.", "anim:First Frame")) anim_set_frame(0.0f);
  if (button(u.px(26), "<", false, "Go to the previous key of the animated objects.", "anim:Previous Key")) anim_step_key(-1);
  AnimationClipPtr clip = anim_clip();
  const char *need_clip = !root ? "Select an object to animate." : !clip ? "Choose or create an Animation Clip first." : nullptr;
  const char *stop = playing_ ? "Stop scene Play first." : nullptr;
  if (button(u.px(46), anim_.playing ? "Pause" : "Play", anim_.playing, "Play the clip in the Scene view (Preview); again to pause it.",
             "anim:Play", anim_.playing ? nullptr : stop ? stop : need_clip)) anim_toggle_play();
  if (button(u.px(26), ">", false, "Go to the next key of the animated objects.", "anim:Next Key")) anim_step_key(1);
  if (button(u.px(26), ">|", false, "Go to the last frame of the clip.", "anim:Last Frame") && clip) anim_set_frame(clip->end_frame());
  int fr = (int)anim_.frame;
  if (u.int_field(u.id("anim_frame"), {x, y, u.px(56), bh}, fr, 0, 100000)) anim_set_frame((float)fr);
  draw_puppet_menu();
  x += u.px(60);
  group(u.px(148));
  if (button(u.px(144), "Motion Library", false, "Browse offline moves or review a local motion pack.")) open_motion_library();
  /* The clip menu: the clip assets, then Create New Clip. */
  if (!root) return finish_anim_toolbar(rows);
  group(u.px(154 + 99 + 39));  // (the clip, Add Property, Fit)
  std::vector<std::string> names{"(no clip)"};
  const std::vector<std::string> &paths = anim_clip_paths();
  int cur = 0;
  for (size_t i = 0; i < paths.size(); i++) {
    names.push_back(fs::stem(paths[i]));
    if (clip && clip->asset_path == paths[i]) cur = (int)i + 1;
  }
  names.push_back("Create New Clip...");
  std::vector<const char *> cn;
  for (const std::string &n : names) cn.push_back(n.c_str());
  int pick = cur;
  if (u.combo(u.id("anim_clip"), {x, y, u.px(150), bh}, pick, cn.data(), (int)cn.size()) && pick != cur) anim_pick_clip(root, pick == (int)names.size() - 1 ? "" : pick ? paths[(size_t)pick - 1] : "-");
  x += u.px(154);
  if (button(u.px(96), "Add Property", false, "Animate a property of the selected object (or the root): its Transform, Active, any component's number, switch or color, a material slot's fields - with a search.", nullptr, stop ? stop : need_clip) && clip)
    anim_prop_search_.clear(), u.open_popup(u.id("anim_add_prop"), {x - u.px(99), y + bh, 0, 0});
  {
    const Recti fb{x, y, u.px(36), bh};
    if (u.record_buttons) u.button_rects["anim:Fit"] = fb;
    if (button(u.px(36), "Fit", false, "The whole clip in view (Home). Ctrl+wheel or a pinch zooms the time, Shift+wheel, two fingers or the middle button pans it.")) anim_view_fit();
  }
  group(u.px(44 + 52) + u.px(3) * 2);  // (round 541: the Key menu and Wrap Playhead)
  {
    const Recti kb{x, y, u.px(44), bh};
    if (button(u.px(44), "Key", false, "Blender 5.3's animation tools: convert the selected bones' rotation between Euler and Quaternion, copy and paste motion in world space,\n"
                                       "copy and paste a pose.", "anim:Key"))
      u.open_popup(u.id("anim_key_menu"), {kb.x, y + bh, 0, 0});
    draw_anim_key_menu();
  }
  if (button(u.px(52), "Wrap", anim_wrap_, "Wrap Playhead: frame steps (Left / Right) and the key jumps (, and .) go round the clip instead of stopping at its ends.", "anim:Wrap")) anim_wrap_ = !anim_wrap_;
  group(u.px(73 + 75 + 79 + 67));  // (Puppet, Retarget, Dopesheet, Curves)
  {  // (tasks 0281-0284: Puppet Posing's tools in one menu - the toolbar is already wider than most windows)
    const Recti pb{x, y, u.px(70), bh};
    const bool any = trails_.show || trails_.onion > 0 || zoe_.on || anim_.smooth;
    if (button(u.px(70), "Puppet", any, "Puppet Posing's tools: motion trails, onion skin, the Zoetrope, Motion Check, the smooth brush,\n"
                                        "Lock in Place, and how far a pose edit reaches."))
      u.open_popup(u.id("anim_puppet"), {pb.x, y + bh, 0, 0});
  }
  {  // (round 408: Mecanim's move of a clip between humanoids)
    const Recti rb{x, y, u.px(72), bh};
    if (u.record_buttons) u.button_rects["anim:Retarget"] = rb;
    if (button(u.px(72), "Retarget", false, "Play this clip on another humanoid rig: a clip of that rig's own, by what each body part does (Unity's Humanoid\n"
                                            "retargeting) - the hips' move scaled to its height, an A pose's arm drop taken out.")) {
      retarget_targets_ = retarget_targets();  // (found once as the menu opens: the map's analysis isn't a per-frame cost)
      u.open_popup(u.id("anim_retarget"), {rb.x, y + bh, 0, 0});
    }
    u.popup(u.id("anim_retarget"), u.px(240), [this] {
      if (retarget_targets_.empty()) return ui_.menu_label("No other humanoid rig in the scene");
      ui_.menu_label("Retarget to");
      for (GameObject *t : retarget_targets_)
        if (scene_->find(t->id) && ui_.menu_item(t->name)) retarget_open_clip(*t);
    });
  }
  if (button(u.px(76), "Dopesheet", !anim_.curves, "The keys as diamonds along the time line (Unity's Dopesheet).")) anim_.curves = false;
  if (button(u.px(64), "Curves", anim_.curves,
             "Each property's value over time: drag keys in time and value, and their tangent handles to shape the curve.\n"
             "Click track names to pick which curves show; F frames them; the wheel zooms the values.")) {
    anim_.curves = true;
    anim_.v_framed.clear();
  }
  if (assist_on(Assist::Walk)) {
    group(u.px(83));
    const std::string problem = stop ? stop : walk_rig().problem;
    if (button(u.px(80), "Walk Cycle", false,
               "A walking or running cycle made from the rig with the Rigging window's Walk Cycle settings (a preset and its numbers):\n"
               "keys on the hips, the feet's IK targets, spine and arms, feet never sliding. Ordinary keys, one undo step.",
               nullptr, problem.empty() ? nullptr : problem.c_str()))
      walk_generate();
  }
  if (assist_on(Assist::Ai)) group(u.px(380)), draw_ai_toolbar(x, y, bh);  // (AI Inbetween, its span, the style, Fit to Clips)
  if (!assist_on(Assist::Physics)) return finish_anim_toolbar(rows);  // (Preferences > Animation Assistants: the physics tools off)
  /* Round 559: the physics tools wrap one by one, each as wide as its word (and its busy word, "Solving...") needs: as one
   * group they ran past the window's edge on a row of their own (1024 x 1.5, where AutoPosing was cut and Ragdoll lost). */
  auto wide = [&](int base, const char *a, const char *b = "") { return std::max(u.px(base), std::max(u.font.text_width(a), u.font.text_width(b)) + u.px(12)); };
  auto own = [&](int w) { group(w + u.px(3)); return w; };
  if (button(own(wide(118, "Center of Mass")), "Center of Mass", body_.show_com,
             "Physics (Cascadeur's center of mass): the body's center of mass over the whole clip in the Scene view, where it is\n"
             "at the playhead and straight below it. Each bone weighs what its share of the skinned mesh does (Armature > Body Mass)."))
    body_command({"body", "show", body_.show_com ? "off" : "on"});
  const char *body_reason = need_clip ? need_clip : body::find_armature(*root) ? nullptr : "Choose a clip on a character with a skeleton.";
  const char *edit_reason = stop ? stop : body_reason;
  if (button(own(wide(76, "Contacts")), "Contacts", false,
             "Find where the feet and hands rest (low and still) and mark those frames as contacts under the ruler (Cascadeur's\n"
             "fulcrum points). Contacts set by hand (Puppet > Contacts) are kept, and Pin there holds them still.", nullptr, edit_reason))
    body_contacts_command({"body", "contacts", "find"});
  if (button(own(wide(60, "Flight")), "Flight", body_.ghost && body_.kind == "Flight",
             "Physics in the air (Cascadeur's AutoPhysics): between contacts the center of mass follows a parabola under gravity\n"
             "and the spin keeps its angular momentum. Shows the corrected body as a ghost; frames green (fine), blue (changed),\n"
             "red (impossible: change the timing or the poses). Apply writes it into the clip.",
             nullptr, body_.ghost && body_.kind == "Flight" ? nullptr : body_reason))
    body_flight_command({"body", "flight", body_.ghost && body_.kind == "Flight" ? "off" : "show"});
  const bool solving = body_.solve && body_.solve->kind == "AutoPhysics", shown = body_.ghost && body_.kind == "AutoPhysics";
  if (button(own(wide(86, "AutoPhysics", "Solving...")), solving ? "Solving..." : "AutoPhysics", shown || solving,
             "The whole clip made physically possible (Cascadeur's AutoPhysics): the center of mass and the spin moved as little as\n"
             "they can while the contacts' forces stay inside their friction and gravity does the rest - the take-offs and landings\n"
             "too, not only the air. Needs contacts. Solved in the background; shown as a ghost with the frames' colors, then Apply.",
             nullptr, shown || solving ? nullptr : edit_reason))
    body_physics_command({"body", "physics", shown || solving ? "off" : "show"});
  if (button(own(wide(86, "AutoPosing")), "AutoPosing", autopose_.on,
             "Drag a hand, a foot, the head or the hips with the move gizmo and the whole body follows (Cascadeur's AutoPosing):\n"
             "the spine and limbs bend within their limits, the feet stay on the ground, the center of mass stays over them. Keys\n"
             "at the playhead on release. Puppet > Lock the Selected Bone keeps one still."))
    autopose_command({"autopose", autopose_.on ? "off" : "on"});
  if (ragdoll::available()) {
    const bool rag_shown = body_.ghost && body_.kind == "Ragdoll", rag_busy = body_.solve && body_.solve->kind == "Ragdoll";
    if (button(own(wide(70, "Ragdoll", "Simulating...")), rag_busy ? "Simulating..." : "Ragdoll", rag_shown || rag_busy,
               "The clip played by an active ragdoll (Jolt): a capsule a bone, its joints' motors following the clip, so hits and\n"
               "falls react physically. Hits, limp (motors off: a fall) and strong at the playhead: Puppet > Ragdoll Events.\n"
               "Simulated in the background, shown as a ghost, then Apply.", nullptr, rag_shown || rag_busy ? nullptr : edit_reason))
      body_ragdoll_command({"body", "ragdoll", rag_shown || rag_busy ? "off" : "show"});
  }
  if (body_.ghost && button(own(wide(54, "Apply")), "Apply", false, "Write the corrected motion into the clip (one undo step)."))
    body_flight_command({"body", "flight", "apply"});
  finish_anim_toolbar(rows);
}

/* The rows the toolbar needed: the window is laid out by them on its next frame (another frame now when they changed). */
void Editor::finish_anim_toolbar(int rows) {
  if (rows == anim_bar_rows_) return;
  anim_bar_rows_ = rows;
  ui_.redraw = true;
}

/* The clip menu's choice: a clip asset for the root's Animation, none ("-"), or a new clip (""). */
void Editor::anim_pick_clip(GameObject *root, const std::string &path) {
  if (path.empty()) {
    anim_new_clip(root, "");
    return;
  }
  anim_set_preview(false);
  Animation *an = root->get<Animation>();
  if (!an) an = root->add<Animation>();
  an->clip = path == "-" ? std::string() : path;
  anim_.root = root->id;
  anim_clip_changed();
  mark_changed("Animation Clip");
}

/* Round 335: what an object can animate, by group - the object (Active), its Transform, each component's numbers,
 * switches, lists and colours, and each material slot's: {group, property, axes}. */
static std::vector<std::tuple<std::string, std::string, int>> anim_properties_of(GameObject &g, bool is_root) {
  std::vector<std::tuple<std::string, std::string, int>> out;
  if (!is_root) out.emplace_back("Object", "Active", 1);  // (the root's own: off, its Animation would stop and never turn it back on)
  for (const char *prop : {"Position", "Rotation", "Scale"}) out.emplace_back("Transform", prop, 3);
  for (auto &c : g.components) {
    NumericFields nf;
    c->reflect(nf);
    for (const auto &[field, axes] : nf.out) out.emplace_back(c->type_name(), std::string(c->type_name()) + "." + field, axes);
  }
  MeshRenderer *mr = g.mesh_renderer();
  for (size_t s = 0; mr && s < mr->materials.size(); s++) {
    if (!mr->materials[s]) continue;
    NumericFields nf;
    mr->materials[s]->reflect(nf);
    const std::string group = strprintf("Material %zu (%s)", s, mr->materials[s]->name.c_str());
    for (const auto &[field, axes] : nf.out) out.emplace_back(group, strprintf("Material %zu.", s) + field, axes);
  }
  return out;
}

void Editor::draw_anim_add_property(GameObject *root) {
  auto &u = ui_;
  GameObject *a = active_object();
  bool under = false;
  for (GameObject *x = a; x && !under; x = x->parent) under = x == root;
  GameObject *g = under ? a : root;
  if (!root) return;
  /* Round 406: Unity's tree - the objects under the root, one unfolded (the selected one to begin with), its
   * components as groups and their properties under them; a search looks through every object. */
  if (!anim_.prop_object) anim_.prop_object = g ? g->id : root->id;  // (0: not chosen yet; UINT64_MAX: all folded)
  if (anim_.prop_object != UINT64_MAX && !scene_->find(anim_.prop_object)) anim_.prop_object = g ? g->id : root->id;
  u.popup(u.id("anim_add_prop"), u.px(300), [this, root] {  // (round 335: a search, and the properties by group)
    auto &u = ui_;
    const Recti sr = u.popup_row(u.row_h() + u.px(6));
    const ui::Id sid = u.id("anim_prop_search");
    if (!u.editing(sid) && anim_prop_search_.empty()) u.begin_edit(sid, "", false);
    u.text_field(sid, sr.shrink(u.px(3)), anim_prop_search_, nullptr, "Search properties");
    if (u.in.key_pressed[platform::KEY_ESCAPE]) {  // (the search keeps the focus: Esc is the menu's)
      u.in.key_pressed[platform::KEY_ESCAPE] = false;
      u.stop_editing();
      return u.close_popups();
    }
    const std::string f = to_lower(anim_prop_search_);
    int shown = 0;
    for (GameObject *o : subtree(root)) {
      const bool open = !f.empty() || o->id == anim_.prop_object;
      if (f.empty()) {
        const Recti orow = u.popup_row(u.row_h() + u.px(2));
        int depth = 0;
        for (GameObject *x = o->parent; x && x != root->parent; x = x->parent) depth++;
        const Recti ob{orow.x + u.px(4) + depth * u.px(10), orow.y, orow.w - u.px(8) - depth * u.px(10), orow.h};
        if (u.record_buttons) u.button_rects["anim_prop_obj:" + o->name] = ob;
        if (u.button(ob, (open ? "v " : "> ") + o->name, open)) anim_.prop_object = open ? UINT64_MAX : o->id;
        u.tooltip("The object's animatable properties (Unity's Add Property tree): click to unfold.");
      }
      if (!open) continue;
      std::string group;
      for (const auto &[grp, prop, axes] : anim_properties_of(*o, o == root)) {
        if (!f.empty() && to_lower(prop).find(f) == std::string::npos && to_lower(grp).find(f) == std::string::npos && to_lower(o->name).find(f) == std::string::npos) continue;
        if (grp != group) u.menu_label(group = f.empty() ? grp : o->name + " > " + grp);
        shown++;
        if (!u.menu_item(o->name + " : " + prop)) continue;
        u.stop_editing();
        anim_add_property(o, prop, axes);
      }
    }
    if (!shown) u.menu_label("No property matches");
  });
}

/* Round 335: keying from the Inspector. */
void Editor::anim_field_cache_refresh() {
  AnimFieldCache &k = anim_field_cache_;
  if (k.ui_frame == ui_.frame_number()) return;
  k.ui_frame = ui_.frame_number();
  GameObject *root = anim_root();
  AnimationClipPtr clip = anim_clip();
  const float frame = std::round(anim_.frame);
  if (k.root == root && k.clip == clip.get() && clip && k.version == clip->version && k.frame == frame) return;
  k.root = root, k.clip = clip.get(), k.version = clip ? clip->version : 0, k.frame = frame;
  k.state.clear();
  for (const AnimTrack &t : clip ? clip->tracks : std::vector<AnimTrack>()) {
    if (t.keys.empty()) continue;
    int &s = k.state[t.path + "|" + t.property];
    s = std::max(s, t.key_at(frame) >= 0 ? 2 : 1);
  }
}

bool Editor::anim_keyable(const GameObject *g) {
  anim_field_cache_refresh();
  const GameObject *root = anim_field_cache_.root;
  if (!g || !root || !anim_field_cache_.clip) return false;
  for (const GameObject *x = g; x; x = x->parent)
    if (x == root) return true;
  return false;
}

void Editor::anim_key_property(GameObject *g, const std::string &property, int axes) {
  if (playing_) return refuse("Insert Keyframe: not while Play runs", "stop", "stop Play");  // (Play's edits are discarded: a key would go with them)
  if (!anim_keyable(g)) return;
  const std::string path = anim_path(*anim_root(), *g);
  const float frame = std::round(anim_.frame);
  const int interp = anim_value_stepped(*g, property) ? AnimConstant : AnimAuto;  // (a switch, a list, Active: no blend between)
  anim_edit_keys("Insert Keyframe", [&](AnimationClip &c) {
    if (property == "Rotation" && has_quat_track(c, path)) return key_quaternion(c, path, g->local().rotation, frame);  // (round 541)
    for (int a = 0; a < std::max(1, axes); a++) {
      float v = 0.0f;
      if (read_anim_value(*g, property, a, v)) c.track(path, property, a).set_key(frame, v, interp);
    }
  });
}

void Editor::anim_unkey_property(GameObject *g, const std::string &property, int axes) {
  if (!anim_keyable(g)) return;
  const std::string path = anim_path(*anim_root(), *g);
  const float frame = std::round(anim_.frame);
  anim_edit_keys("Delete Keyframe", [&](AnimationClip &c) {
    const bool quat = property == "Rotation" && has_quat_track(c, path);  // (round 541)
    for (int a = 0; a < (quat ? 4 : std::max(1, axes)); a++) {
      AnimTrack *t = c.find(path, quat ? "RotationQ" : property, a);
      const int k = t ? t->key_at(frame) : -1;
      if (k < 0) continue;
      t->keys.erase(t->keys.begin() + k);
      if (t->keys.empty()) c.tracks.erase(c.tracks.begin() + (t - c.tracks.data()));  // (its last key: the track goes too)
    }
  });
}

int Editor::anim_property_state(GameObject *g, const std::string &property) {
  if (!anim_keyable(g)) return 0;
  const std::string path = anim_path(*anim_field_cache_.root, *g);
  auto it = anim_field_cache_.state.find(path + "|" + property);
  if (it == anim_field_cache_.state.end() && property == "Rotation") it = anim_field_cache_.state.find(path + "|RotationQ");  // (round 541: keyed as a quaternion)
  return it == anim_field_cache_.state.end() ? 0 : it->second;
}

/* Frames and x through the view window (task 0267): span 0 shows the whole clip, as before. */
float Editor::anim_frame_at(const Recti &sheet, int x, float end) const {
  const float span = anim_.view_span > 0.0f ? anim_.view_span : end, start = anim_.view_span > 0.0f ? anim_.view_start : 0.0f;
  return start + (float)(x - sheet.x) / (float)std::max(1, sheet.w) * span;
}
int Editor::anim_x_of(const Recti &sheet, float frame, float end) const {
  const float span = anim_.view_span > 0.0f ? anim_.view_span : end, start = anim_.view_span > 0.0f ? anim_.view_start : 0.0f;
  const double x = (double)sheet.x + (double)(frame - start) / (double)span * (double)sheet.w;
  return (int)std::lround(std::max(-1.0e6, std::min(1.0e6, x)));  // (a key far outside a deep zoom stays an int)
}

/* Zoom the time by `factor` (below 1: closer) keeping the frame under `about_x` where it is; 2 frames to 4 clips wide. */
void Editor::anim_view_zoom(const Recti &sheet, float end, float factor, int about_x) {
  const float at = anim_frame_at(sheet, about_x, end);
  const float span0 = anim_.view_span > 0.0f ? anim_.view_span : end;
  const float span = std::max(2.0f, std::min(end * 4.0f, span0 * factor));
  const float t = (float)(about_x - sheet.x) / (float)std::max(1, sheet.w);
  anim_.view_span = span;
  anim_.view_start = at - t * span;
  ui_.redraw = true;
}

/* Task 0267: the time line's own navigation, before the rows take the wheel - Ctrl+wheel (or the wheel over the ruler)
 * and a two-finger pinch zoom about the pointer; Shift+wheel, a sideways wheel, two fingers and the middle button pan;
 * Home fits the clip. The plain wheel over the rows still scrolls them. */
void Editor::anim_view_input(const Recti &ruler, const Recti &sheet, float end) {
  auto &u = ui_;
  auto &in = u.in;
  const bool over = u.hovered(sheet) || u.hovered(ruler);
  if (anim_.view_panning) {
    if (!in.down[2]) anim_.view_panning = false;
    const float span = anim_.view_span > 0.0f ? anim_.view_span : end;
    if (anim_.view_span <= 0.0f) anim_.view_span = end;
    anim_.view_start -= (float)(in.mx - anim_.view_pan_x) / (float)std::max(1, sheet.w) * span;
    anim_.view_pan_x = in.mx;
    u.redraw = true;
  }
  if (!over) return;
  if (in.pressed[2]) anim_.view_panning = true, anim_.view_pan_x = in.mx;
  if (in.wheel_y != 0.0f && (in.ctrl() || u.hovered(ruler))) {
    anim_view_zoom(sheet, end, in.wheel_y > 0.0f ? 0.8f : 1.25f, in.mx);
    in.wheel_y = 0.0f;
  }
  if (in.touch_zoom != 1.0f && std::isfinite(in.touch_zoom) && in.touch_zoom > 0.0f) anim_view_zoom(sheet, end, 1.0f / in.touch_zoom, in.mx);
  float pan_px = in.touch_pan_x;
  if (in.wheel_y != 0.0f && in.shift()) pan_px += in.wheel_y * (float)u.px(40), in.wheel_y = 0.0f;
  if (in.wheel_x != 0.0f) pan_px += in.wheel_x * (float)u.px(40), in.wheel_x = 0.0f;
  if (pan_px != 0.0f && std::isfinite(pan_px)) {
    const float span = anim_.view_span > 0.0f ? anim_.view_span : end;
    if (anim_.view_span <= 0.0f) anim_.view_span = end;
    anim_.view_start -= pan_px / (float)std::max(1, sheet.w) * span;
    u.redraw = true;
  }
  if (in.key_pressed[platform::KEY_HOME] && !u.wants_keyboard()) anim_view_fit(), in.key_pressed[platform::KEY_HOME] = false;
}

/* The key under (mx, my) in the sheet: its track and frame. */
/* The dopesheet's rows (task 0069): a vector property's axes under one row ("Lid : Position", Unity's), unfolded into
 * .x / .y / .z rows when expanded; a lone number one row. The Curves view lists every track on its own. */
std::vector<Editor::AnimRow> Editor::anim_rows(const AnimationClip &clip) const {
  std::vector<AnimRow> rows;
  if (anim_.curves) {  // (the Curves view: a row a track)
    for (size_t t = 0; t < clip.tracks.size(); t++) rows.push_back({{(int)t}, clip.tracks[t].label(), false, 0});
    return rows;
  }
  /* Round 406: Unity's layout - the summary row, then an object row per path with its property rows under it. */
  if (!clip.tracks.empty()) {
    AnimRow s{{}, "Summary", true, 0};
    for (size_t t = 0; t < clip.tracks.size(); t++) s.tracks.push_back((int)t);
    s.key = "summary", s.open = true;
    rows.push_back(s);
  }
  /* The paths in the order first seen, each with its tracks wherever the clip holds them (Record and Add Property
   * append at the end); the properties under a path the same way. */
  std::vector<std::string> paths;
  std::map<std::string, std::vector<int>> by_path;
  for (size_t t = 0; t < clip.tracks.size(); t++) {
    if (!by_path.count(clip.tracks[t].path)) paths.push_back(clip.tracks[t].path);
    by_path[clip.tracks[t].path].push_back((int)t);
  }
  for (const std::string &path : paths) {
    const std::vector<int> &ts = by_path[path];
    const std::string who = path.empty() ? std::string("(root)") : path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
    AnimRow o{ts, who, true, 0};
    o.key = "object|" + path, o.open = anim_.folded_objects.count(path) == 0;
    rows.push_back(o);
    if (!o.open) continue;
    std::vector<std::string> props;
    std::map<std::string, std::vector<int>> by_prop;
    for (int t : ts) {
      if (!by_prop.count(clip.tracks[(size_t)t].property)) props.push_back(clip.tracks[(size_t)t].property);
      by_prop[clip.tracks[(size_t)t].property].push_back(t);
    }
    for (const std::string &prop : props) {
      const std::vector<int> &ps = by_prop[prop];
      if (ps.size() == 1) {
        rows.push_back({{ps[0]}, clip.tracks[(size_t)ps[0]].label(), false, 1});
        continue;
      }
      const std::string key = path + "|" + prop;
      AnimRow g{ps, (path.empty() ? std::string("(root)") : path) + " : " + anim_property_label(prop), true, 1};  // (round 541: "Rotation (Quaternion)")
      g.key = key, g.open = anim_.expanded.count(key) != 0;
      rows.push_back(g);
      if (!g.open) continue;
      for (int k : ps) rows.push_back({{k}, "    ." + std::string(1, "xyzw"[std::max(0, std::min(3, clip.tracks[(size_t)k].axis))]), false, 2});
    }
  }
  return rows;
}

/* Round 472: the rows kept while nothing they are made of changes (see AnimRowLayout). A caller holds the returned layout
 * while it draws: a change makes a new one and leaves the held one as it was. */
std::shared_ptr<Editor::AnimRowLayout> Editor::anim_row_layout(const AnimationClip &clip) const {
  const std::shared_ptr<AnimRowLayout> &have = anim_layout_;
  if (have && have->clip == &clip && have->version == clip.version && have->tracks == clip.tracks.size() && have->curves == anim_.curves &&
      have->asset_path == clip.asset_path && have->expanded == anim_.expanded && have->folded == anim_.folded_objects)
    return have;
  auto made = std::make_shared<AnimRowLayout>();
  made->clip = &clip, made->version = clip.version, made->tracks = clip.tracks.size(), made->asset_path = clip.asset_path;
  made->curves = anim_.curves, made->expanded = anim_.expanded, made->folded = anim_.folded_objects;
  made->rows = anim_rows(clip);
  made->keys.resize(made->rows.size());
  anim_row_builds_++;
  anim_layout_ = made;
  return made;
}

/* A row's frames and the keys on each, worked out once for the layout. */
Editor::AnimRowKeys &Editor::anim_row_keys_kept(const AnimationClip &clip, AnimRowLayout &layout, size_t row) const {
  AnimRowKeys &k = layout.keys[row];
  if (k.built) return k;
  if (layout.tracks != clip.tracks.size()) return k.built = true, k;  // (tracks went since the layout was made, this frame: it shows none)
  const AnimRow &r = layout.rows[row];
  k.frames = anim_row_frames(clip, r);
  k.at.reserve(k.frames.size());
  for (float f : k.frames) k.at.push_back(anim_row_keys(clip, r, f));
  k.built = true;
  return k;
}

/* A fold arrow clicked: an object row folds (open by default), a property group unfolds (folded by default). */
void Editor::anim_toggle_row(const AnimRow &row) {
  if (row.summary()) return;
  if (row.object()) {
    const std::string path = row.key.substr(7);
    if (row.open) anim_.folded_objects.insert(path);
    else anim_.folded_objects.erase(path);
    return;
  }
  if (row.open) anim_.expanded.erase(row.key);
  else anim_.expanded.insert(row.key);
}

/* Round 406: what a single row's value field shows - the live number on the scene while previewing (what Record would
 * key), else the track at the playhead; a BlendShape in 0-100 as Unity shows it. */
float Editor::anim_row_value(const AnimationClip &clip, const AnimRow &row, GameObject *root) const {
  if (row.tracks.size() != 1) return 0.0f;
  const AnimTrack &t = clip.tracks[(size_t)row.tracks[0]];
  float v = t.sample(anim_.frame);
  GameObject *g = root ? anim_target(*root, t.path) : nullptr;
  if (g && anim_.preview) read_anim_value(*g, t.property, t.axis, v);
  return t.property.rfind("MeshRenderer.BlendShape/", 0) == 0 ? v * 100.0f : v;
}

void Editor::anim_set_row_value(const AnimRow &row, float v) {
  AnimationClipPtr clip = anim_clip();
  if (!clip || row.tracks.size() != 1 || (size_t)row.tracks[0] >= clip->tracks.size()) return;
  const size_t track = (size_t)row.tracks[0];
  const bool shape = clip->tracks[track].property.rfind("MeshRenderer.BlendShape/", 0) == 0;
  const float value = shape ? v / 100.0f : v;
  GameObject *root = anim_root();
  anim_edit_keys("Key Value", [&](AnimationClip &c) {
    if (track >= c.tracks.size()) return;
    GameObject *g = root ? anim_target(*root, c.tracks[track].path) : nullptr;
    c.tracks[track].set_key(anim_key_frame(g), value);
  });
}

/* The row's key button (Unity's): every track of the row keyed at the playhead with its current value. */
void Editor::anim_key_row(const AnimRow &row) {
  if (playing_) return refuse("Add Key: not while Play runs", "stop", "stop Play");
  GameObject *root = anim_root();
  anim_edit_keys("Add Key", [&](AnimationClip &c) {
    for (int ti : row.tracks) {
      if (ti < 0 || (size_t)ti >= c.tracks.size()) continue;
      AnimTrack &t = c.tracks[(size_t)ti];
      GameObject *g = root ? anim_target(*root, t.path) : nullptr;
      const float frame = anim_key_frame(g);
      float v = t.sample(frame);
      if (g) read_anim_value(*g, t.property, t.axis, v);
      t.set_key(frame, v);
    }
  });
}

/* The keys a row shows at `frame`: on a group row, each of its tracks' key there. */
std::vector<std::pair<int, float>> Editor::anim_row_keys(const AnimationClip &clip, const AnimRow &row, float frame) const {
  std::vector<std::pair<int, float>> out;
  for (int t : row.tracks) {
    const int k = clip.tracks[(size_t)t].key_at(frame);
    if (k >= 0) out.push_back({t, clip.tracks[(size_t)t].keys[(size_t)k].frame});
  }
  return out;
}

/* The frames a row has keys on (a group: any of its tracks'). */
std::vector<float> Editor::anim_row_frames(const AnimationClip &clip, const AnimRow &row) const {
  std::vector<float> fs;
  for (int t : row.tracks)  // (round 406: sorted and made unique - a summary row holds every key of the clip)
    for (const AnimKey &k : clip.tracks[(size_t)t].keys) fs.push_back(k.frame);
  std::sort(fs.begin(), fs.end());
  fs.erase(std::unique(fs.begin(), fs.end(), [](float a, float b) { return std::fabs(a - b) < 0.01f; }), fs.end());
  std::sort(fs.begin(), fs.end());
  return fs;
}

/* The diamond under (mx, my): the keys it stands for (a group row's: all its axes' at that frame). */
bool Editor::anim_key_under(const AnimationClip &clip, const Recti &sheet, int row_h, float end, int mx, int my, std::vector<std::pair<int, float>> &keys) {
  const std::shared_ptr<AnimRowLayout> layout = anim_row_layout(clip);  // (round 472: kept rows and keys)
  const int r = (my - sheet.y) / std::max(1, row_h) + anim_.scroll;
  if (my < sheet.y || r < 0 || (size_t)r >= layout->rows.size()) return false;
  const AnimRowKeys &row = anim_row_keys_kept(clip, *layout, (size_t)r);
  for (size_t i = 0; i < row.frames.size(); i++) {
    if (std::abs(anim_x_of(sheet, row.frames[i], end) - mx) > ui_.px(9)) continue;  // (task 0258: an 18 px target - 4.8 mm at 96 DPI, under 7 mm still; 10 px before)
    keys = row.at[i];
    return !keys.empty();
  }
  return false;
}

bool Editor::anim_all_selected(const std::vector<std::pair<int, float>> &keys) const {
  return std::all_of(keys.begin(), keys.end(), [&](const auto &k) { return anim_selected(k.first, k.second); });
}

/* Box select (task 0069): every diamond the box touches (its row overlapping the box, its square within it), keys of a
 * group row standing for their axes. Shift adds, Ctrl takes away. */
std::vector<std::pair<int, float>> Editor::anim_box_keys(const AnimationClip &clip, const Recti &sheet, int row_h, float end, const Recti &box) const {
  std::vector<std::pair<int, float>> out;
  const std::shared_ptr<AnimRowLayout> layout = anim_row_layout(clip);  // (round 472)
  const int half = ui_.px(9);  // (task 0258)
  for (size_t r = (size_t)std::max(0, anim_.scroll); r < layout->rows.size(); r++) {
    const int y0 = sheet.y + ((int)r - anim_.scroll) * row_h;
    if (y0 > sheet.bottom()) break;
    if (y0 + row_h < box.y || y0 > box.bottom()) continue;
    const AnimRowKeys &row = anim_row_keys_kept(clip, *layout, r);
    for (size_t i = 0; i < row.frames.size(); i++) {
      const int x = anim_x_of(sheet, row.frames[i], end);
      if (x + half < box.x || x - half > box.right()) continue;
      for (const auto &k : row.at[i]) out.push_back(k);
    }
  }
  return out;
}

bool Editor::anim_selected(int track, float frame) const {
  for (const auto &s : anim_.selected)
    if (s.first == track && std::fabs(s.second - frame) < 0.01f) return true;
  return false;
}

/* Mouse and keys over the dopesheet. */
void Editor::anim_sheet_input(const AnimationClip &clip, const Recti &ruler, const Recti &sheet, int row_h, float end) {
  auto &u = ui_;
  auto &in = u.in;
  const int mx = in.mx, my = in.my;
  if (anim_.drag == 1 && in.down[0]) anim_set_frame(anim_frame_at(sheet, mx, end));
  if (!in.down[0] && anim_.drag) anim_end_drag(clip, sheet, row_h, end);
  if (u.hovered(ruler) && in.pressed[0]) {
    anim_.drag = 1;
    anim_set_frame(anim_frame_at(sheet, mx, end));
    return;
  }
  if (!u.hovered(sheet)) return;
  std::vector<std::pair<int, float>> keys;
  const bool on_key = anim_key_under(clip, sheet, row_h, end, mx, my, keys);
  if (in.double_clicked[0] && !on_key) return anim_add_row_key(clip, sheet, row_h, end, mx, my);
  if ((in.pressed[1] || (in.pressed[0] && in.alt())) && on_key) {  // (task 0258: Alt+click opens the tangent menu too)
    if (!anim_all_selected(keys)) anim_.selected = keys;
    u.open_popup(u.id("anim_key_ctx"), {mx, my, 0, 0});
    return;
  }
  if (!in.pressed[0]) return;
  anim_.drag_x = mx, anim_.drag_y = my;
  if (!on_key) {
    if (!in.shift() && !in.ctrl()) anim_.selected.clear();
    anim_.drag = 3;
    return;
  }
  anim_.drag = 2;
  if (!in.shift()) {
    if (!anim_all_selected(keys)) anim_.selected = keys;
    return;
  }
  const bool all = anim_all_selected(keys);
  for (const auto &k : keys) anim_select_key(k.first, k.second, !all);
}

/* A key on (or off) the selection. */
void Editor::anim_select_key(int track, float frame, bool on) {
  auto it = std::find_if(anim_.selected.begin(), anim_.selected.end(), [&](const auto &s) { return s.first == track && std::fabs(s.second - frame) < 0.01f; });
  if (on && it == anim_.selected.end()) anim_.selected.push_back({track, frame});
  if (!on && it != anim_.selected.end()) anim_.selected.erase(it);
}

/* A double-click on a row: a key at that frame on each of its tracks (a group row keys all its axes). */
void Editor::anim_add_row_key(const AnimationClip &clip, const Recti &sheet, int row_h, float end, int mx, int my) {
  const std::shared_ptr<AnimRowLayout> layout = anim_row_layout(clip);  // (round 472)
  const int r = (my - sheet.y) / std::max(1, row_h) + anim_.scroll;
  if (r < 0 || (size_t)r >= layout->rows.size()) return;
  const float f = std::max(0.0f, std::round(anim_frame_at(sheet, mx, end)));  // (task 0267: left of frame 0 when panned: frame 0)
  const std::vector<int> tracks = layout->rows[(size_t)r].tracks;  // (a copy: each key added changes the clip, and the layout with it)
  for (int t : tracks) anim_add_key((size_t)t, f);
}

void Editor::anim_end_drag(const AnimationClip &clip, const Recti &sheet, int row_h, float end) {
  const int kind = anim_.drag;
  anim_.drag = 0;
  const int mx = ui_.in.mx, my = ui_.in.my;
  if (kind == 2) {
    anim_move_selected(std::round(anim_frame_at(sheet, mx, end) - anim_frame_at(sheet, anim_.drag_x, end)));
    return;
  }
  if (kind != 3) return;
  const Recti box{std::min(mx, anim_.drag_x), std::min(my, anim_.drag_y), std::abs(mx - anim_.drag_x), std::abs(my - anim_.drag_y)};
  for (const auto &k : anim_box_keys(clip, sheet, row_h, end, box)) anim_select_key(k.first, k.second, !ui_.in.ctrl());
}

/* The ruler: frame numbers every so many frames. */
void Editor::draw_anim_ruler(const Recti &ruler, const Recti &sheet, float end, bool sequence) {
  auto &u = ui_;
  // Sequence lanes and their hit tests always use the whole sequence, independent of clip zoom.
  const bool zoomed = !sequence && anim_.view_span > 0.0f;
  const float span = zoomed ? anim_.view_span : end, start = zoomed ? anim_.view_start : 0.0f;  // (task 0267)
  const int step = std::max(1, (int)std::ceil(span / std::max(1.0f, (float)ruler.w / (float)u.px(50)) / 5.0f) * 5);
  u.canvas.push_clip(ruler);
  const int first = std::max(0, (int)std::floor(start / (float)step) * step);
  for (int f = first; f <= (int)(start + span) && f <= (int)end * 4; f += step) {
    const int fx = sequence ? seq_x_of(sheet, (float)f, end) : anim_x_of(sheet, (float)f, end);
    if (sequence && u.record_buttons) u.button_rects["seq:tick:" + std::to_string(f)] = {fx, ruler.y, 1, ruler.h};
    u.canvas.vline(fx, ruler.y + ruler.h / 2, ruler.bottom(), Color::hex(0x666666));
    u.label({fx + u.px(2), ruler.y, u.px(40), ruler.h}, std::to_string(f), u.theme.text_dim);
  }
  u.canvas.pop_clip();
}

/* The rows: names on the left (missing objects in yellow; a group's Ã¢â€“Â¸ unfolds its axes); in the Dopesheet their keys
 * on the right - while a box is dragged, the keys it would take light up, and selected keys being dragged show where
 * they will land; in the Curves view a click on a name picks it to show (Ctrl+click adds). The wheel over them scrolls. */
void Editor::draw_anim_rows(const AnimationClip &clip, GameObject *root, const Recti &list, const Recti &body, const Recti &sheet, int row_h, float end) {
  auto &u = ui_;
  auto &in = u.in;
  const std::shared_ptr<AnimRowLayout> layout = anim_row_layout(clip);  // (round 472: not worked out again while only the playhead moves)
  const std::vector<AnimRow> &rows = layout->rows;
  if (u.record_buttons) anim_row_values_for_test_.clear();
  const int fit = std::max(1, list.h / std::max(1, row_h));
  const Recti scroll_area = anim_.curves ? list : body;
  if (u.hovered(scroll_area) && in.wheel_y != 0.0f) anim_.scroll -= (int)in.wheel_y, in.wheel_y = 0.0f;
  anim_.scroll = std::max(0, std::min(anim_.scroll, (int)rows.size() - fit));
  std::vector<std::pair<int, float>> boxed;
  if (anim_.drag == 3 && !anim_.curves) {
    const Recti box{std::min(in.mx, anim_.drag_x), std::min(in.my, anim_.drag_y), std::abs(in.mx - anim_.drag_x), std::abs(in.my - anim_.drag_y)};
    boxed = anim_box_keys(clip, sheet, row_h, end, box);
  }
  const float shift = anim_.drag == 2 ? std::round(anim_frame_at(sheet, in.mx, end) - anim_frame_at(sheet, anim_.drag_x, end)) : 0.0f;
  for (size_t r = (size_t)anim_.scroll; r < rows.size(); r++) {
    const AnimRow &row = rows[r];
    const Recti lr{list.x, list.y + ((int)r - anim_.scroll) * row_h, list.w, row_h};
    if (lr.y > body.bottom()) break;
    draw_anim_row_name(clip, root, row, lr, body, sheet, (int)r);
    if (anim_.curves) continue;
    u.canvas.push_clip(sheet);  // (task 0267: zoomed or panned, keys outside the view stay in the sheet)
    const AnimRowKeys &kept = anim_row_keys_kept(clip, *layout, r);
    for (size_t fi = 0; fi < kept.frames.size(); fi++) {
      const float f = kept.frames[fi];
      const std::vector<std::pair<int, float>> &ks = kept.at[fi];
      const bool sel = anim_all_selected(ks);
      const bool lit = !boxed.empty() && std::any_of(ks.begin(), ks.end(), [&](const auto &k) {
        return std::any_of(boxed.begin(), boxed.end(), [&](const auto &b) { return b.first == k.first && std::fabs(b.second - k.second) < 0.01f; });
      });
      const float cx = (float)anim_x_of(sheet, f + (sel ? shift : 0.0f), end), cy = (float)(lr.y + row_h / 2);
      const float s = (float)u.px(row.group ? 6 : 5);
      const uint32_t c = sel || lit ? u.theme.key_selected : row.group ? u.theme.key_group : u.theme.key;
      u.canvas.fill_triangle(Vec2(cx - s, cy), Vec2(cx, cy - s), Vec2(cx + s, cy), c);
      u.canvas.fill_triangle(Vec2(cx - s, cy), Vec2(cx + s, cy), Vec2(cx, cy + s), c);
      if (sel || lit) {  // (task 0269: a selected key by its outline too, not the colour alone)
        const float o = s + (float)u.px(2);
        u.canvas.line(cx - o, cy, cx, cy - o, u.theme.text_bright, 1.5f), u.canvas.line(cx, cy - o, cx + o, cy, u.theme.text_bright, 1.5f);
        u.canvas.line(cx + o, cy, cx, cy + o, u.theme.text_bright, 1.5f), u.canvas.line(cx, cy + o, cx - o, cy, u.theme.text_bright, 1.5f);
      }
    }
    u.canvas.pop_clip();
  }
}

/* A row's name: a group's fold arrow (click to unfold its axes), a missing object's in yellow; in the Curves view a
 * click picks the track. */
void Editor::draw_anim_row_name(const AnimationClip &clip, GameObject *root, const AnimRow &row, const Recti &lr, const Recti &body, const Recti &sheet,
                                int index) {
  auto &u = ui_;
  auto &in = u.in;
  const int t = row.tracks.empty() ? -1 : row.tracks[0];
  const bool picked = row.tracks.size() == 1 && std::find(anim_.curve_tracks.begin(), anim_.curve_tracks.end(), t) != anim_.curve_tracks.end();
  if (anim_.curves && picked) u.canvas.fill_rect(lr, u.theme.selection);
  else if (index % 2) u.canvas.fill_rect({body.x, lr.y, anim_.curves ? lr.w : body.w, lr.h}, u.theme.row_alt);
  const bool missing = t >= 0 && !row.summary() && !row.object() && anim_target(*root, clip.tracks[(size_t)t].path) == nullptr;
  int x = lr.x + u.px(6) + row.depth * u.px(10);
  if (row.group && !row.summary()) {  // (the summary row has nothing to fold)
    const Recti arrow{x, lr.y, u.px(14), lr.h};
    u.draw_icon(row.open ? Icon::ArrowDown : Icon::ArrowRight, {arrow.x, arrow.y + u.px(3), lr.h - u.px(6), lr.h - u.px(6)}, u.theme.text_dim);
    if (!row.summary() && u.hovered({lr.x, lr.y, x + u.px(16) - lr.x, lr.h}) && in.pressed[0]) {
      anim_toggle_row(row);
      in.pressed[0] = false;
    }
    x += u.px(16);
  }
  /* Round 406 (Unity's rows): a key button on every row, a value field on a single track's. */
  const int kw = u.px(18), vw = anim_.curves || row.tracks.size() != 1 ? 0 : u.px(56);
  const Recti kb{lr.right() - kw - u.px(2), lr.y + u.px(2), kw, lr.h - u.px(4)};
  const Recti vf{kb.x - vw - u.px(3), lr.y + u.px(1), vw, lr.h - u.px(2)};
  const int label_right = (vw ? vf.x : kb.x) - u.px(4);
  u.label({x, lr.y, label_right - x, lr.h}, row.label, missing ? u.theme.warning : row.summary() || row.object() ? u.theme.text_bright : u.theme.text);
  if (u.record_buttons) u.button_rects["anim_track:" + row.label] = lr;  // (tests)
  if (!anim_.curves) {
    if (u.record_buttons) u.button_rects["anim_key:" + row.label] = kb;
    if (u.button(kb, "", false, Icon::Plus)) anim_key_row(row);
    u.tooltip(row.summary() ? "A key of every track at the playhead (Unity's Add Keyframe)." : row.object() ? "A key of each of this object's tracks at the playhead." : "A key of this track at the playhead with its current value.");
  }
  if (vw) {
    float v = anim_row_value(clip, row, root);
    if (u.record_buttons) anim_row_values_for_test_[row.label] = v;
    const float before = v;
    const bool shape = t >= 0 && clip.tracks[(size_t)t].property.rfind("MeshRenderer.BlendShape/", 0) == 0;
    if (u.float_field(u.id("anim_val:" + row.label), vf, v, shape ? 0.5f : 0.01f, shape ? 0.0f : -1e30f, shape ? 100.0f : 1e30f, shape ? "%.0f" : "%.3g") && v != before) anim_set_row_value(row, v);
    u.tooltip(shape ? "The shape's weight at the playhead, 0-100 (Unity's); typing keys it." : "The value at the playhead; typing keys it (Unity's value field).");
  }
  if (anim_.curves && t >= 0 && u.hovered(lr) && in.pressed[0]) anim_pick_curve(t, in.ctrl());
  (void)sheet;
}

/* A track name clicked in the Curves view: shown alone (Ctrl: added or taken away); the axis frames to it. */
void Editor::anim_pick_curve(int track, bool add) {
  auto it = std::find(anim_.curve_tracks.begin(), anim_.curve_tracks.end(), track);
  if (!add) anim_.curve_tracks = {track};
  else if (it != anim_.curve_tracks.end()) anim_.curve_tracks.erase(it);
  else anim_.curve_tracks.push_back(track);
  anim_.v_framed.clear();
  anim_.selected.erase(std::remove_if(anim_.selected.begin(), anim_.selected.end(),
                                      [&](const auto &s) { return std::find(anim_.curve_tracks.begin(), anim_.curve_tracks.end(), s.first) == anim_.curve_tracks.end(); }),
                       anim_.selected.end());
}

void Editor::draw_animation_window(const Recti &r) {
  auto &u = ui_;
  auto &in = u.in;
  if (u.hovered(r) && in.pressed[0]) focused_ = WindowKind::Animation;
  if (motion_browser_) return draw_motion_library(r);
  GameObject *root = anim_root();
  const int bh = (u.row_h() + u.px(6)) * std::max(1, anim_bar_rows_);  // (round 324: as many rows as the toolbar wrapped to)
  const Recti bar{r.x, r.y, r.w, bh};
  u.canvas.fill_rect(bar, u.theme.header);
  draw_anim_toolbar(bar, root);
  AnimationClipPtr clip = anim_clip();
  const Recti body{r.x, bar.bottom(), r.w, r.h - bh};
  if (!root || !clip) anim_drag_cancel(), anim_scrub_end();  // (nothing to drag in; a drag under way is dropped, not committed later)
  if (!root) {
    u.label({body.x + u.px(10), body.y + u.px(10), body.w, u.row_h()}, "Select an object to animate.", u.theme.text_dim);
    return;
  }
  if (!clip) {
    u.label({body.x + u.px(10), body.y + u.px(10), body.w - u.px(20), u.row_h()}, "To begin animating " + root->name + ", create an Animation Clip.",
            u.theme.text_dim);
    const bool create = u.button({body.x + u.px(10), body.y + u.px(16) + u.row_h(), u.px(110), u.row_h() + u.px(4)}, "Create");
    u.tooltip("Make an empty Animation Clip on this object; the properties to key are added in the window afterwards.");  // (round 509)
    if (create) anim_new_clip(root, "");
    return;
  }
  draw_anim_add_property(root);
  Recti body2 = body;  // (task 0283: the Zoetrope's strip above the sheet when on)
  if (zoe_.on && body.h > u.px(220)) {
    draw_zoetrope({body.x, body.y, body.w, u.px(130)});
    body2 = {body.x, body.y + u.px(130), body.w, body.h - u.px(130)};
  }
  const int row_h = u.row_h(), list_w = std::max(u.px(170), r.w * 3 / 10);
  const Recti list{body2.x, body2.y + row_h, list_w, body2.h - row_h}, ruler{body2.x + list_w, body2.y, body2.w - list_w - u.px(8), row_h};
  const Recti sheet{ruler.x, ruler.bottom(), ruler.w, body2.h - row_h};
  const float end = std::max(30.0f, clip->end_frame()) * 1.1f;
  if (anim_.view_for != clip.get()) anim_view_fit(), anim_.view_for = clip.get();  // (another clip: the whole of it)
  anim_view_input(ruler, sheet, end);  // (task 0267: before the rows take the wheel)
  if (anim_.view_span > 0.0f) anim_.view_start = std::max(-anim_.view_span, std::min(end * 4.0f, anim_.view_start));  // (always some of the clip in reach)
  u.canvas.fill_rect({body2.x, body2.y, body2.w, row_h}, u.theme.strip);
  std::string target = "Root " + animation_context::object(*root);
  if (GameObject *g = active_object(); g && g->get<Bone>()) target += "  Bone " + animation_context::object(*g);
  const std::string context = "Clip " + clip->name + "  " + target;
  animation_context::label(u, {body2.x + u.px(4), ruler.y, list_w - u.px(8), row_h}, "anim",
                           animation_context::playhead(anim_.frame, anim_.playing, anim_.preview) +
                               (anim_.record ? "  Record  " : "  ") + context, context + "\n" + clip->asset_path);
  draw_anim_ruler(ruler, sheet, end);
  draw_anim_holds(ruler, sheet, end, *root);
  draw_body_strip(ruler, end);  // (contacts and the flight's frames under the ruler: tasks 0116, 0117)
  draw_anim_rows(*clip, root, list, body2, sheet, row_h, end);
  anim_.sheet = sheet, anim_.sheet_end = end;
  anim_.ruler = ruler, anim_.drawn_at = frames_;  // (round 468: `perf drag ruler` needs both)
  anim_.ruler_hot = u.hovered(ruler);             // (and whether a press at the mouse would be the ruler's: no menu over it)
  if (anim_.curves) draw_anim_curves(*clip, sheet, end);
  /* The playhead (red while recording). */
  const int px = anim_x_of(sheet, anim_.frame, end);
  if (px >= sheet.x && px <= sheet.right()) u.canvas.vline(px, ruler.y, body.bottom(), anim_.record ? Color::hex(0xFF3B3B) : u.theme.playhead);  // (task 0267: in view)
  if (anim_.drag == 3) u.canvas.rect_outline({std::min(in.mx, anim_.drag_x), std::min(in.my, anim_.drag_y), std::abs(in.mx - anim_.drag_x), std::abs(in.my - anim_.drag_y)}, u.theme.focus);
  if (u.record_buttons) u.button_rects["anim_sheet"] = sheet, u.button_rects["anim_ruler"] = ruler;  // (tests)
  if (anim_.curves) anim_curve_input(*clip, ruler, sheet, end);
  else if (!anim_smooth_brush(sheet, end)) anim_sheet_input(*clip, ruler, sheet, row_h, end);  // (task 0284: the brush first when on)
  /* Round 541: scrubbing the ruler (either view) pauses playback and release (or Esc) starts it again. */
  if (anim_.drag == 1 && in.key_pressed[platform::KEY_ESCAPE]) in.key_pressed[platform::KEY_ESCAPE] = false, anim_.drag = 0;
  if (anim_.drag == 1) anim_scrub_begin();
  else anim_scrub_end();
  u.popup(u.id("anim_key_ctx"), u.px(220), [this] {
    if (ui_.menu_item("Clamped Auto")) anim_set_tangent(TanAuto);
    if (ui_.menu_item("Free Smooth")) anim_set_tangent(TanFree);
    if (ui_.menu_item("Flat")) anim_set_tangent(TanFlat);
    if (ui_.menu_item("Broken")) anim_set_tangent(TanBroken);
    draw_key_slope_fields();  // (task 0291)
    ui_.menu_separator();
    if (ui_.menu_item("Auto (curve)")) anim_set_interp(AnimAuto);
    if (ui_.menu_item("Linear")) anim_set_interp(AnimLinear);
    if (ui_.menu_item("Constant")) anim_set_interp(AnimConstant);
    ui_.menu_separator();
    // Preserve the height and the position of the tangent fields on repeat edits.
    if (ui_.button(ui_.popup_row(), "Delete Keys")) {
      ui_.close_popups();
      anim_delete_selected();
    }
  });
  if (!u.hovered(r) || u.wants_keyboard()) return;
  if (in.key_pressed[platform::KEY_DELETE] || in.key_pressed[platform::KEY_BACKSPACE]) {
    anim_delete_selected();
    in.key_pressed[platform::KEY_DELETE] = in.key_pressed[platform::KEY_BACKSPACE] = false;
  }
  if (in.key_pressed[platform::KEY_C] && (in.chord_mods(platform::KEY_C) & platform::MOD_CTRL))  // (round 548: the chord as its key went down, not the frame's last event's)
    anim_copy(), in.key_pressed[platform::KEY_C] = false;
  if (in.key_pressed[platform::KEY_V] && (in.chord_mods(platform::KEY_V) & platform::MOD_CTRL)) anim_paste(), in.key_pressed[platform::KEY_V] = false;
  /* Round 406: Unity's Animation window keys over the sheet - K a key of every track at the playhead, comma / full
   * stop the previous / next key (Space stays the keymap's Wheel; Unity's Space is on the transport button). */
  if (in.chord(platform::KEY_K, 0)) anim_key_all(), in.key_pressed[platform::KEY_K] = false;
  if (in.chord(platform::KEY_COMMA, 0)) anim_step_key(-1), in.key_pressed[platform::KEY_COMMA] = false;
  if (in.chord(platform::KEY_PERIOD, 0)) anim_step_key(1), in.key_pressed[platform::KEY_PERIOD] = false;
  /* Round 541: Left / Right over the window step a frame (Blender's arrows); with Wrap Playhead on they go round the clip. */
  if (in.chord(platform::KEY_LEFT, 0)) anim_step_frame(-1), in.key_pressed[platform::KEY_LEFT] = false;
  if (in.chord(platform::KEY_RIGHT, 0)) anim_step_frame(1), in.key_pressed[platform::KEY_RIGHT] = false;
}

/* ---------------------------------------------------------------- console */

/* anim tangent <object|.> <property> <axis> <frame> auto|free|flat|broken [in] [out]: the mode and slopes in one undo
 * step (slopes kept to +-1e6). */
void Editor::anim_tangent_command(const std::vector<std::string> &t, AnimationClip &clip, const std::string &path, const std::string &prop, int axis, float frame) {
  const std::string how = to_lower(t.size() > 6 ? t[6] : "auto");
  const int mode = how == "free" ? TanFree : how == "flat" ? TanFlat : how == "broken" ? TanBroken : how == "auto" ? TanAuto : -1;
  if (mode < 0) return Log::warn("anim tangent: auto, free, flat or broken, not '%s'", how.c_str());
  AnimTrack *tr = clip.find(path, prop, axis);
  const int k = tr ? tr->key_at(frame) : -1;
  if (k < 0) return Log::warn("anim tangent: no key on frame %g of %s.%d", frame, prop.c_str(), axis);
  const size_t index = (size_t)(tr - clip.tracks.data());
  auto slope = [&](size_t i, float def) {
    const float v = t.size() > i ? (float)std::atof(t[i].c_str()) : def;
    return std::isfinite(v) ? std::max(-1e6f, std::min(1e6f, v)) : def;
  };
  const float in = slope(7, tr->in_tangent((size_t)k)), out = slope(8, t.size() > 7 ? in : tr->out_tangent((size_t)k));
  anim_set_key_tangent(index, frame, mode, in, out);
}

/* A key's tangent mode and slopes in one undo step - the console's `anim tangent` and the key menu's In / Out fields
 * (task 0291). Free keeps one slope both sides. */
void Editor::anim_set_key_tangent(size_t index, float frame, int mode, float in, float out) {
  anim_edit_keys("Key Tangents", [&](AnimationClip &c) {
    if (index >= c.tracks.size()) return;
    AnimTrack &track = c.tracks[index];
    const int k = track.key_at(frame);
    if (k < 0) return;
    AnimKey &key = track.keys[(size_t)k];
    key.tangent = mode, key.in_slope = in, key.out_slope = mode == TanFree ? in : out;
    if (mode == TanFree || mode == TanBroken) key.interp = AnimAuto;
  });
}

/* The key menu's slopes (task 0291): with one key selected, its In and Out slopes as numbers (values a frame). A typed
 * slope makes a Clamped Auto or Flat key Broken; a Free key keeps both sides one. */
void Editor::draw_key_slope_fields() {
  if (anim_.selected.size() != 1) return;
  AnimationClipPtr clip = anim_clip();
  const auto [track, frame] = *anim_.selected.begin();
  if (!clip || track < 0 || (size_t)track >= clip->tracks.size()) return;
  const AnimTrack &t = clip->tracks[(size_t)track];
  const int k = t.key_at(frame);
  if (k < 0) return;
  auto &u = ui_;
  const int mode = t.keys[(size_t)k].tangent;
  float in = t.in_tangent((size_t)k), out = t.out_tangent((size_t)k);
  Recti r = u.popup_row(u.row_h() + u.px(4));
  const int half = (r.w - u.px(16)) / 2;
  u.label({r.x + u.px(8), r.y, u.px(24), r.h}, "In");
  const Recti fi{r.x + u.px(32), r.y + u.px(2), half - u.px(28), r.h - u.px(4)}, fo{r.x + u.px(40) + half, r.y + u.px(2), half - u.px(36), r.h - u.px(4)};
  if (u.record_buttons) u.button_rects["key:in"] = fi, u.button_rects["key:out"] = fo;
  const bool in_changed = u.float_field(u.id("key_in_slope"), fi, in, 0.01f, -1e6f, 1e6f);
  u.label({r.x + u.px(12) + half, r.y, u.px(28), r.h}, "Out");
  const bool out_changed = u.float_field(u.id("key_out_slope"), fo, out, 0.01f, -1e6f, 1e6f);
  u.tooltip("The key's slopes in value per frame, coming in and going out; typing one breaks a Clamped Auto key (Free keeps both one).");
  if (!in_changed && !out_changed) return;
  const int to = mode == TanFree ? TanFree : TanBroken;
  const float both = out_changed ? out : in;  // (a Free key: the side typed, both ways)
  anim_set_key_tangent((size_t)track, frame, to, to == TanFree ? both : in, to == TanFree ? both : out);
}

/* Puppet Posing's menu (tasks 0281-0284): toggles ticked, actions, Reach as a submenu. */
/* Round 541 (task 0521): the Key menu - Blender 5.3's Convert Rotation, world-space copy / paste, and the pose tools. */
void Editor::draw_anim_key_menu() {
  ui_.popup(ui_.id("anim_key_menu"), ui_.px(320), [this] {
    auto &u = ui_;
    u.menu_label("Rotation");
    const std::string convert = shortcut_text("pose.rotation_convert");
    if (u.menu_item("Convert to Quaternion", convert.c_str())) anim_rotation_convert(1, false);
    /* (Round 559: the chord comes from the keymap, so a preset that moves it, or none, is told the truth.) */
    const std::string convert_tip = convert.empty() ? std::string() : "\n" + convert + " in the Scene view with bones selected turns each the other way.";
    u.tooltip("The selected bones' Euler rotation keys rewritten as quaternion keys (no gimbal lock, the short way round), the same poses." + convert_tip);
    if (u.menu_item("Convert to Euler")) anim_rotation_convert(2, false);
    u.tooltip("Quaternion keys back to Euler keys, kept continuous (no 360 degree jump between neighbours).");
    if (u.menu_item("Convert to Quaternion, a Key Every Frame")) anim_rotation_convert(1, true);
    if (u.menu_item("Convert to Euler, a Key Every Frame")) anim_rotation_convert(2, true);
    u.menu_separator();
    u.menu_label("World Space");
    if (u.menu_item("Copy World-Space Animation")) anim_world_copy(false, 0.0f, 0.0f);
    u.tooltip("The selected objects' or bones' world transforms sampled on every frame of the clip.");
    if (u.menu_item("Paste World-Space Animation")) anim_world_paste(false);
    u.tooltip("Keys on every frame, on the original frames, so the selection moves as the copied ones did whatever it hangs from. One source goes on\n"
              "every selected object; otherwise sources and targets pair by name.");
    if (u.menu_item("Paste World-Space Animation from the Playhead")) anim_world_paste(true);
    u.menu_separator();
    u.menu_label("Pose");
    if (u.menu_item("Copy Pose", shortcut_text("pose.copy").c_str())) pose_copy();
    if (u.menu_item("Paste Pose", shortcut_text("pose.paste").c_str())) pose_paste_step(1.0f, false, false);
    const std::string adjust = shortcut_text("edit.adjust_last");  // (F9; Ctrl+F9 in Maya's preset, whose F9 is Vertex mode)
    u.tooltip("The copied pose on the bones of those names." + (adjust.empty() ? std::string() : " " + adjust + " afterwards: Influence and Flipped."));
    if (u.menu_item("Paste Pose Flipped", shortcut_text("pose.paste_flipped").c_str())) pose_paste_step(1.0f, true, false);
    u.tooltip("Onto the bone on the other side (.L / .R, Left / Right), mirrored: Position X and the rotation's Y and Z negated.");
    if (u.menu_item("Align to Transform Orientation", shortcut_text("pose.align").c_str())) pose_align();
    u.tooltip("Each selected bone's rotation becomes the transform orientation's axes (Global: the world's; Local: the active one's); position and scale stay.");
  });
}

void Editor::draw_puppet_menu() {
  ui_.popup(ui_.id("anim_puppet"), ui_.px(220), [this] {
    auto &u = ui_;
    if (u.menu_item("Motion Trails", nullptr, trails_.show)) trail_command({"anim", "trails", trails_.show ? "off" : "on"});
    u.tooltip("The selected hands', feet', head's or hips' paths (the hands when none is selected), 30 frames each side; drag a key dot\n"
              "to pose that frame, Alt-drag it sideways to move the key in time.");
    if (u.menu_item("Onion Skin", nullptr, trails_.onion > 0)) trail_command({"anim", "onion", trails_.onion > 0 ? "off" : "2"});
    u.tooltip("The poses 2 and 4 frames before (blue) and after (green) the playhead as ghosts.");
    if (u.menu_item("Zoetrope", nullptr, zoe_.on)) zoetrope_command({"anim", "zoetrope", zoe_.on ? "off" : "on"});
    u.tooltip("Seven frames around the playhead side by side; drag a hand, a foot, the head or the hips in one to pose that frame.");
    u.menu_separator();
    if (u.menu_item("Motion Check")) motion_check_run();
    u.tooltip("Sliding feet, pops and shaking found in the clip, each with its frames and a Fix.");
    if (u.menu_item("Smooth Brush", nullptr, anim_.smooth)) anim_.smooth = !anim_.smooth;
    u.tooltip("Drag over the dope sheet to even the selected bones' keys (all the rig's when none is selected) near the pointer.");
    if (u.menu_item("Lock in Place")) anim_lock_selected();
    u.tooltip("The selected hand or foot held where it is from the playhead to the rig's next key, the body solved to it.");
    u.menu_separator();
    if (u.menu_item("Use the Pose Prior", nullptr, autopose_.use_prior)) autopose_command({"autopose", "prior", autopose_.use_prior ? "off" : "on"});
    u.tooltip("AutoPosing's drags of a hand, a foot, the head or the hips ask the AI download's pose prior first (a body as motion\n"
              "capture would put it), then IK makes it exact. Off, or not installed: IK alone.");
    u.submenu(strprintf("Reach: %d frames", autopose_.reach), u.px(160), [this] {
      for (int r : {0, 3, 6, 12, 24})
        if (ui_.menu_item(r ? strprintf("%d frames each side", r) : std::string("The playhead's key only"), nullptr, autopose_.reach == r))
          autopose_command({"autopose", "reach", std::to_string(r)});
    });
    draw_puppet_body_items();  // (task 0289)
    u.menu_separator();
    u.submenu("Handle Bones", u.px(280), [this] { draw_puppet_handle_items(); });
    u.submenu("FK / IK", u.px(300), [this] { draw_puppet_fkik_items(); });  // (round 348)
    u.tooltip("Each limb IK (its handle places the hand or foot) or FK (turn its bones for arcs and swings), switched without\n"
              "the pose jumping; keyed at the playhead with Record on.");
    u.tooltip("Which bone each Puppet Posing handle drags - the hands, the feet, the head, the hips. Found from the rig; when it\n"
              "picks the wrong bone, select the right one and choose Use the Selected Bone (kept with the armature).");
  });
}

/* The selected bone (the active object when it is one), or null. */
GameObject *Editor::selected_bone() {
  GameObject *g = active_object();
  return g && g->get<Bone>() ? g : nullptr;
}

/* Task 0289: what only `autopose lock`, `body contacts` and `body ragdoll` did - a bone locked for AutoPosing, contacts
 * and ragdoll events at the playhead on the selected bone. */
void Editor::draw_puppet_body_items() {
  auto &u = ui_;
  GameObject *b = selected_bone();
  const bool locked = b && std::find(autopose_.locks.begin(), autopose_.locks.end(), b->id) != autopose_.locks.end();
  u.menu_separator();
  if (u.menu_item("Lock the Selected Bone", nullptr, locked, b != nullptr)) autopose_set_lock(*b, !locked);
  u.tooltip("AutoPosing leaves a locked bone where it is while the rest of the body follows a drag (select a bone first).");
  if (!assist_on(Assist::Physics)) return;
  const std::string here = strprintf("%.0f", anim_.frame), later = strprintf("%.0f", anim_.frame + 9.0f);
  u.submenu("Contacts", u.px(330), [this, b, here, later] {
    if (ui_.menu_item("Find Contacts")) body_contacts_command({"body", "contacts", "find"});
    if (ui_.menu_item("Pin Contacts")) body_contacts_command({"body", "contacts", "pin"});
    ui_.tooltip("Hold the contacts still: the feet and hands planted where they rest.");
    if (ui_.menu_item("Add One Here (the selected bone, 10 frames)", nullptr, false, b != nullptr)) body_contacts_command({"body", "contacts", "add", b->name, here, later});
    if (ui_.menu_item("Remove the One Here (the selected bone)", nullptr, false, b != nullptr)) body_contacts_command({"body", "contacts", "remove", b->name, here});
    if (ui_.menu_item("Clear Contacts")) body_contacts_command({"body", "contacts", "clear"});
  });
  u.tooltip("The bars under the ruler: where a foot or a hand rests. Find marks them; set by hand they stay.");
  if (!ragdoll::available()) return;
  u.submenu("Ragdoll Events", u.px(260), [this, b, here] { draw_ragdoll_event_items(b, here); });
  u.tooltip("Hits, falls and recoveries in the clip for the Ragdoll (a 30 N s push, turned with the character; limp; strong), and how\n"
            "hard its motors follow the clip.");
}

/* The Ragdoll Events submenu (task 0289): a hit from the character's front, back, sides or below - turned with its root -
 * then limp, strong, clear and the motors' strength. */
void Editor::draw_ragdoll_event_items(GameObject *b, const std::string &here) {
  ui_.submenu("Hit the Selected Bone Here", ui_.px(180), [this, b, here] {
    static const char *const kFrom[] = {"From the Front", "From Behind", "From the Left", "From the Right", "From Below"};
    static const Vec3 kPush[] = {{0, 0, -30}, {0, 0, 30}, {30, 0, 0}, {-30, 0, 0}, {0, 30, 0}};
    const GameObject *root = anim_root();
    for (int k = 0; k < 5; k++) {
      if (!ui_.menu_item(kFrom[k], nullptr, false, b != nullptr)) continue;
      const Vec3 v = root ? root->world_rotation().rotate(kPush[k]) : kPush[k];
      body_ragdoll_command({"body", "ragdoll", "hit", b->name, here, strprintf("%g", v.x), strprintf("%g", v.y), strprintf("%g", v.z)});
    }
  });
  if (ui_.menu_item("Go Limp Here")) body_ragdoll_command({"body", "ragdoll", "limp", here});
  ui_.tooltip("The motors off from the playhead: the body falls as a rag.");
  if (ui_.menu_item("Get Strong Here")) body_ragdoll_command({"body", "ragdoll", "strong", here});
  if (ui_.menu_item("Clear Events")) body_ragdoll_command({"body", "ragdoll", "clear"});
  ui_.menu_separator();
  for (const char *s : {"0.25", "0.5", "0.75", "1"})
    if (ui_.menu_item(strprintf("Simulate, the Motors at %.0f%%", 100.0 * std::atof(s)))) body_ragdoll_command({"body", "ragdoll", "show", s});
}

/* anim new [name] | key <object> <property> <axis> <frame> [value] | interp <object> <property> <axis> <frame>
 * auto|linear|constant | frame <n> | preview on|off | record on|off | play | stop (task 0059). The object is by name;
 * "." is the root. */
void Editor::anim_command(const std::vector<std::string> &t) {
  auto arg = [&](size_t i, const std::string &def) { return t.size() > i ? t[i] : def; };
  const std::string verb = to_lower(arg(1, ""));
  auto on = [&](size_t i) { return to_lower(arg(i, "on")) != "off"; };
  if (verb == "new") return (void)anim_new_clip(anim_root(), arg(2, ""));
  if (verb == "retarget") {  // anim retarget <target root> (round 408): the open clip onto another rig
    GameObject *target = scene_->find_by_name(arg(2, ""));
    if (!target) return Log::warn("anim retarget <object>: no object '%s' (the root of the rig to animate)", arg(2, "").c_str());
    return (void)retarget_open_clip(*target);
  }
  if (verb == "frame") return anim_set_frame((float)std::atof(arg(2, "0").c_str()));
  /* Round 541 (task 0521): step <frames> | wrap on|off | rotation quaternion|euler [bake] | worldcopy [start end] | worldpaste [start]. */
  if (verb == "step") return anim_step_frame(std::atoi(arg(2, "1").c_str()));
  if (verb == "wrap") return (void)(anim_wrap_ = on(2));
  if (verb == "rotation") {
    const std::string to = to_lower(arg(2, ""));
    if (to != "quaternion" && to != "euler") return Log::warn("anim rotation quaternion|euler [bake]");
    return anim_rotation_convert(to == "quaternion" ? 1 : 2, to_lower(arg(3, "")) == "bake");
  }
  if (verb == "worldcopy") {
    if (t.size() == 3 || t.size() > 4) return Log::warn("anim worldcopy [start end]: both frames, or none for the clip's whole range");
    return anim_world_copy(t.size() == 4, (float)std::atof(arg(2, "0").c_str()), (float)std::atof(arg(3, "0").c_str()));
  }
  if (verb == "worldpaste") return anim_world_paste(to_lower(arg(2, "")) == "start");
  if (trail_command(t)) return;  // (anim trails on|off | onion off|<n> [step]: task 0282)
  if (zoetrope_command(t)) return;  // (anim zoetrope on|off [step]: task 0283)
  if (anim_motion_command(t)) return;  // (anim smooth | lock: task 0284)
  if (verb == "preview") return anim_set_preview(on(2));
  if (verb == "record") {
    anim_.record = on(2);
    if (anim_.record) anim_set_preview(true), anim_snapshot_shown();
    return;
  }
  if (verb == "play") {
    anim_set_preview(true);
    anim_.playing = true, anim_.play_from = anim_.frame, anim_.play_clock = clock_now();
    return;
  }
  if (verb == "stop") return (void)(anim_.playing = anim_.scrub_resume = false);  // (a scrub held meanwhile: its release does not start it again)
  GameObject *root = anim_root();
  AnimationClipPtr clip = anim_clip();
  if ((verb == "key" || verb == "interp" || verb == "tangent") && root && clip && t.size() >= 6) {
    GameObject *g = arg(2, ".") == "." ? root : scene_->find_by_name(t[2]);
    bool under = false;
    for (GameObject *x = g; x && !under; x = x->parent) under = x == root;
    if (!g || !under) return Log::warn("anim %s: no object '%s' below '%s'", verb.c_str(), t[2].c_str(), root->name.c_str());
    const std::string path = anim_path(*root, *g), prop = t[3];
    if (prop.empty()) return Log::warn("anim %s: which property? (quote one with spaces: \"Material 0.Roughness\")", verb.c_str());
    const int axis = std::max(0, std::min(prop == "RotationQ" ? 3 : 2, std::atoi(t[4].c_str())));  // (round 541: a quaternion's w is axis 3)
    const float frame = (float)std::atof(t[5].c_str());
    if (verb == "tangent") return anim_tangent_command(t, *clip, path, prop, axis, frame);
    if (verb == "interp") {
      const std::string how = to_lower(arg(6, "auto"));
      const int k = how == "linear" ? AnimLinear : how == "constant" ? AnimConstant : AnimAuto;
      AnimTrack *tr = clip->find(path, prop, axis);
      if (tr && tr->key_at(frame) >= 0) anim_.selected = {{(int)(tr - clip->tracks.data()), frame}}, anim_set_interp(k);
      return;
    }
    float v = 0.0f;
    if (t.size() <= 6 && (prop == "Rotation" || prop == "RotationQ") && has_quat_track(*clip, path))  // (round 541: no value on a path keyed as a quaternion: the whole rotation, in its curve's hemisphere)
      return anim_edit_keys("Add Key", [&](AnimationClip &c) { key_quaternion(c, path, g->local().rotation, frame); });
    if (t.size() > 6) v = (float)std::atof(t[6].c_str());
    else read_anim_value(*g, prop, axis, v);
    anim_edit_keys("Add Key", [&](AnimationClip &c) { c.track(path, prop, axis).set_key(frame, v); });
    return;
  }
  Log::warn("anim new [name] | key <object|.> <property> <axis> <frame> [value] | interp <object|.> <property> <axis> <frame> "
            "auto|linear|constant | frame <n> | step <n> | wrap on|off | rotation quaternion|euler [bake] | worldcopy [start end] | worldpaste [start] | "
            "preview on|off | record on|off | play | stop");
}

}  // namespace bl
