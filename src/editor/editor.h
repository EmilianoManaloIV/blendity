// SPDX-License-Identifier: GPL-2.0-or-later
// The editor application: Unity's window layout and workflow driving
// Blender-style data and tools.
//
//   Unity window   Blender editor (blender/source/blender/editors/...)
//   ------------   -------------------------------------------------
//   Scene view     3D Viewport            space_view3d
//   Game view      Camera view / render   space_view3d (camera), render
//   Hierarchy      Outliner               space_outliner
//   Inspector      Properties             space_buttons
//   Project        File/Asset Browser     space_file, asset
//   Console        Info / Python Console  space_info, space_console
//   Toolbar        Top bar + tool header  space_topbar
//   Status bar     Status bar             space_statusbar
//   Docking        Screen areas           screen (area split / join)
#pragma once
#include <limits>
#include "../scene/colliders.h"
#include "ac123/controller.h"
#include "vg124/integration.h"

#include "../research/sketch_lift.h"
#include <cstdlib>
#include <algorithm>
#include <unordered_map>
#include "../core/core.h"
#include "../core/pacer.h"
#include "../platform/platform.h"
#include "../render/camera_filter.h"
#include "../render/dof.h"
#include "../render/texture_bake.h"
#include "../render/pathtracer.h"
#include "../render/raster.h"
#include "../render/gsplat_raster.h"  // (round 532: RenderJob::splats)
#include "../render/lightmapper.h"
#include "../render/voxel_gi.h"
#include "artist126/probes/a126_probes_1201.h"
#include "artist126/probes/a126_probes_1200.h"
#include "artist126/probes/a126_probes_1199.h"
#include "../render/probe_volume.h"
#include "../render/light_volume_bake.h"
#include "../render/reflection_probe.h"  // (round 401)
#include "../render/unity_lightmaps.h"
#include "../render/realtime_lightmap.h"
#include "../render/voxel_gi_gpu.h"
#include "../render/gpu_raster.h"
#include "../render/xr.h"
#include "../render/xr_nav.h"
#include "../scene/budget.h"
#include "../scene/unity_package.h"
#include "../scene/godot_scene.h"
#include "../scene/unity_scene.h"
#include "../scene/avatar_eyes.h"
#include "../scene/avatar_fix.h"
#include "../scene/avatar_tools.h"
#include "../scene/visemes.h"
#include "../scene/export.h"
#include "../scene/import.h"
#include "../scene/source_content.h"
#include "../scene/scene.h"
#include "artist126/components/a126_components_review.h"
#include "../scene/blockout_object.h"  // (round 477)
#include "blockout_pick.h"             // (round 496: DrawnPiece, the Draw Piece tool's preview)
#include "../scene/pose_counts.h"
#include "../scene/board.h"
#include "../scene/quad_remesh.h"
#include "../scene/dyntopo.h"
#include "../render/mesh_maps.h"
#include "../texture/procedural_texture.h"
#include "../texture/paint_layer.h"
#include "../scene/animation.h"
#include "../scene/sequence.h"
#include "../scene/auto_rig.h"
#include "../scene/skin_weights.h"
#include "../scene/skin_render.h"  // (round 519: SkinBinding, the card's weights and boxes)
#include "paint_automask.h"  // (task 0525: what Weight Paint and Vertex Paint share)
#include "ui.h"
#include "artist126/interface/a126_interface_access.h"
#include "livelink.h"
#include "artist126/recoverywire/a126_recoverywire_manifest.h"
#include "artist126/branch/a126_branch_barrier.h"
#include "ll125/ll125_workspace.h"
#include "artist126/lighting/a126_lighting_timing.h"
#if __has_include("ll125/ll125_compare_ui.h")
#include "ll125/ll125_compare_ui.h"
#endif
#if __has_include("ll125/ll125_bake_ui.h")
#include "ll125/ll125_bake_ui.h"
#endif
#include "../scene/partfield.h"
#include "../image/edit_doc.h"

#include <atomic>
#include <mutex>
#include "../core/releases.h"
#include "../render/moonray.h"
#include "../render/moonray_export.h"
#include "../scene/body_physics.h"
#include "../scene/spring_bones.h"
#include "../scene/ragdoll.h"
#include "../scene/autopose.h"
#include "../scene/gait.h"
#include "../scene/footsteps.h"
#include "../scene/locomotion.h"
#include "../scene/inbetween.h"
#include "../scene/motion_check.h"
#include <array>
#include <functional>
#include <thread>
#include <tuple>
#include <map>
#include <memory>
#include <set>
#include <future>
#include <deque>
#include <string>
#include <unordered_set>
#include <vector>

#include "brush_slots.h"
#include "view_keeps.h"

#include "artist126/settings/a126_settings_store.h"

namespace bl {

bool surface_stack_writes_emission(const ProceduralTexture &pt);
struct VersionControlState;
namespace vg124 { class VolumeAudioOutput; }
namespace project_git { enum class Operation; }
namespace ll125 { enum class BridgeAction; }
namespace collab {
class EditorCollaboration;
struct SceneBase;
}

namespace video {
struct Reader;  // (render/video_decode.h: round 391)
}

/* FFmpeg's arguments to make an MP4 of numbered PNGs (task 0074). */
std::vector<std::string> ffmpeg_png_to_mp4_args(const std::string &ffmpeg, const std::string &dir, float fps, const std::string &out,
                                                const std::string &wav = "", int preset = 0);  // (round 391: video::Preset)

/* A key with modifiers (platform::Mod bits): one binding of a shortcut. */
struct KeyChord {
  int key = 0;
  int mods = 0;
  bool operator==(const KeyChord &o) const { return key == o.key && mods == o.mods; }
};
// ADR 0192. Recompute at dispatch. Empty reason means available.
struct ActionAvailability {
  std::string reason, next_step, lesson;
  bool enabled() const { return reason.empty(); }
  std::string explanation() const { return enabled() ? std::string() : reason + " " + next_step; }
};

/* One command the palette finds (task 0189): a keymap action (`action`) or a console line (`command`). */
struct PaletteEntry {
  std::string name, category, help, command, action;
};

struct ShortcutAction {
  const char *id;
  const char *label;
  const char *category;
  int context;  // 0 anywhere, 1 Edit Mode, 2 the Scene view, 3 the Scene view in Edit Mode
};
using Keymap = std::unordered_map<std::string, std::vector<KeyChord>>;
const std::vector<ShortcutAction> &shortcut_actions();
const std::vector<std::string> &console_command_names();  // (round 411: every console verb, for the inventory sweep)
constexpr int kKeymapPresetCount = 7;
extern const char *const kKeymapPresets[kKeymapPresetCount];  // Unity, Unreal, Blender, Maya, 3ds Max, SketchUp, Adobe (task 0261)
/* The editor's feel (task 0063): another program's keys and Scene view mouse navigation. */
enum class NavStyle { Unity, Unreal, Blender, Maya };
constexpr int kEditorFeelCount = 4;
extern const char *const kEditorFeels[kEditorFeelCount];
Keymap keymap_preset(const std::string &name, bool blender_transform_keys = false);
std::string chord_text(const KeyChord &c);
/* The preferences' separators (| ; , = > : %) inside a name, as %XX and back (the Wheel's sets, the panels, the user actions). */
std::string pref_escape(const std::string &s);
std::string pref_unescape(const std::string &s);
KeyChord parse_chord(const std::string &text);
/* Other actions bound to chord c in a context that overlaps action id's. */
std::vector<std::string> keymap_conflicts(const Keymap &k, const std::string &id, const KeyChord &c);

constexpr int kDrawShapeCount = 6;
extern const char *const kDrawShapes[kDrawShapeCount];  // draw_tool.cpp: Polyline, Rectangle, Circle, Arc, Polygon, Guide
extern const char *const kRectModes[3];    // Corner, Center, 3 Points (Plasticity)
extern const char *const kCircleModes[3];  // Center, 2 Points, 3 Points

/* Weight Paint's brush (task 0046): radius in screen pixels (at UI scale 1). */
/* The automasking (task 0519, Blender 5.3) comes from PaintAutomaskFields, shared with Vertex Paint (task 0525). */
struct WeightBrush : PaintAutomaskFields {
  int mode = 0;  // kWeightBrushModes
  float radius = 50.0f, strength = 0.5f, weight = 1.0f;
  int falloff = 0;  // kWeightFalloffs
  bool mirror_x = false, front_only = true;
};
extern const char *const kWeightBrushModes[4];  // Add Weight, Subtract, Set Weight, Blur (task 0046; names task 0519)
extern const char *const kWeightFalloffs[6];
/* Vertex Paint's brush (task 0525, Blender's vertex paint brushes): radius in screen pixels (at UI scale 1); colour
 * linear RGB. */
struct VertexBrush : PaintAutomaskFields {
  int tool = 0;   // kVertexPaintTools: Draw, Blur, Average, Smear
  int blend = 0;  // kVertexPaintBlends: Mix, Add, Subtract, Multiply, Lighten, Darken
  Vec3 color{1.0f, 0.0f, 0.0f};
  float alpha = 1.0f;  // the colour's alpha (what Mix paints into the layer's alpha)
  float radius = 50.0f, strength = 1.0f;
  int falloff = 0;  // kWeightFalloffs
  bool mirror_x = false, front_only = true;
};
struct ToolTargets;  // (vertex_paint.cpp: what Blur, Average and Smear move towards)
extern const char *const kVertexPaintTools[4];
extern const char *const kVertexPaintBlends[6];
/* Sculpt Mode's brush (task 0236). */
struct SculptBrush {
  int kind = 0;  // kSculptBrushes: Draw, Smooth, Grab, Clay Buildup, Inflate, Flatten, Pinch, Crease, Scrape, Snake Hook, Mask
  float radius = 50.0f, strength = 0.5f;
  int falloff = 0;  // kWeightFalloffs
  bool carve = false, front_only = true;
  int pressure = 1;  // kSculptPressure: Off, Strength, Size
  /* Task 0237: symmetry across the object's planes and around its Y axis, the lazy mouse's tether, the alpha, the
   * stroke type. */
  bool sym_x = false, sym_y = false, sym_z = false;
  int radial = 1;        // (dabs around the Y axis; 1: none)
  float lazy = 0.0f;     // (px: the pointer drags the brush on a string this long; 0 off)
  std::string alpha;     // (an image's path: its luminance shapes the dab; empty: none)
  bool alpha_turn = true;  // (the alpha turned to the stroke's direction; off: as the image lies)
  int stroke = 0;        // kSculptStrokes: Dots, Drag Dot, Drag Rect, Freehand, Spray
  bool tilt = false;     // (round 368: a pen's tilt leans Clay / Flatten / Scrape's plane and turns the alpha; off at first, as a resting pen leans)
  float tilt_strength = 1.0f;  // (how much of the lean: 1 the pen's own angle, capped at 60 degrees)
};
extern const char *const kSculptBrushes[11];
extern const char *const kSculptPressure[3];
extern const char *const kSculptStrokes[5];
Vec3 weight_color(float w);  // Blender's weight colours: blue 0, green 0.5, red 1

/* (Saved layouts store a window's kind as its number: new kinds go just before Count.) */
enum class WindowKind { Scene, Game, Hierarchy, Inspector, Project, Console, Learn, Research, Profiler, Render, UVEditor, Materials, Tools, Lighting, Textures, Rigging, Animation, Sequencer, LiveLink, Editing, MyTools, Draw, Layers, History, Board, Avatar, VersionControl, Network, Count };
const char *window_title(WindowKind k);
/* The Hierarchy's drop zones (task 0255): 1 before, 2 after, 0 into - the outer thirds and the middle of a row. */
int hier_drop_mode(int ry, int rh);
/* A sculpt polygroup's colour (task 0269, editor/sculpt.cpp): Okabe-Ito's eight, then lighter and darker tiers. */
Vec3 sculpt_group_color(int g);
/* The module registry (task 0235, editor/modules.cpp): a window kind's row. */
struct Module {
  WindowKind kind;
  const char *name;
  ui::Icon icon;
  const char *group;  // (the tab group: Views, Scene, Assets, Output, Learn, Tools, Shading, Rigging & Animation, Yours)
  uint32_t stages;    // (Editor::Focus bits: the layouts whose stage shows it)
  bool duplicates;    // (a second window may hold one of its own: task 0232)
  bool folds;         // (its group folds into one tab in a leaf)
  const char *shortcut;  // (a keymap action id - the Window menu shows the preset's chord for it; nullptr none)
};
const Module &module_of(WindowKind k);
const Module *modules(int &count);

/* What frames cost and did (Profiler window, stress suite, tests): milliseconds in the expensive parts
 * and how often they ran. */
struct FrameProfile {
  bool detailed_mark = false;
  double ms_input_events = 0, ms_job_landing = 0;
  double ms_scene3d = 0, ms_overlays = 0, ms_game = 0, ms_preview = 0, ms_shadow = 0, ms_ui = 0, ms_present = 0;
  uint64_t frames = 0, shadow_renders = 0, view_renders = 0, view_cache_hits = 0, cache_mismatches = 0;
  uint64_t views_held = 0;  // task 0103: the Game view or Camera Preview kept its last picture during a drag
  uint64_t cheap_shadows = 0;  // task 0104: shadow maps asked for at half size while you moved (cached ones too)
  uint64_t filter_target_resizes = 0, filter_stack_builds = 0;  // task 0024: both should stay still in a steady frame
  /* Task 0083: parts inside the times above (not subtracted from them): an Edit Mode drag's writes to the mesh,
   * the overlapping-vertices check, the "Lighting out of date" key, snapping's searches, gathering the views'
   * draw items (render meshes built on the way included) and the scene hashes - and how often the costly ones ran. */
  double ms_edit_apply = 0, ms_overlap = 0, ms_lighting_key = 0, ms_snap_pick = 0, ms_collect = 0, ms_hash = 0;
  /* Task 0165: an Edit Mode operator's own time - its one mesh copy, the operation, the selection flushed, Auto
   * Smooth's check - inside the command that ran it (not a view's time). */
  double ms_edit_op = 0;
  /* Round 411 (ADR 0105): the deferred callbacks' time (an import's busy step, a dialog's opening) - run after the
   * frame's own work but counted in the frame, so a stall there shows in the Profiler and the stress rows. */
  double ms_deferred = 0;
  double ms_undo = 0;  // task 0185: undo / redo restoring a state (the scene swapped in, assets relinked and saved); inside ms_ui when the UI ran it
  /* Round 468 (task 0444): the parts of a posing frame, nested in the times above as the ones before them are - Record's
   * changes (and the clip texts it wrote), the Animation window's apply, the trails, AutoPosing's frame, the Puppet
   * controls (drawn and hit), the rig overlay, the meshes sent to the card, and an undo step kept (its parts inside it). */
  double ms_record = 0, ms_anim_apply = 0, ms_trails = 0, ms_autopose = 0, ms_puppet = 0, ms_rig_overlay = 0, ms_mesh_uploads = 0;
  double ms_commit = 0, ms_commit_settle = 0, ms_commit_clone = 0, ms_commit_assets = 0;
  uint64_t clip_serialisations = 0, undo_steps = 0;
  uint64_t record_reads = 0;  // round 472: objects whose numbers Record read (not the ones it passed over: nothing written since they were shown)
  uint64_t overlap_checks = 0, lightmap_key_hashes = 0, scene_hashes = 0;
  uint64_t items_kept = 0;  // round 436: gathers answered from the kept draw items
  uint64_t instance_rows_kept = 0, instance_rows_built = 0, see_lists_kept = 0;  // round 471: items whose instances were copied / made again in a GPU view's gather; see-through lists copied
  uint64_t instances_kept = 0, instances_built = 0, mesh_deferred = 0;  // round 458: GPU views that kept / gathered their instance array; meshes left waiting for the card
  double ms_render_start = 0, ms_render_land = 0;  // round 437: F12's start (the snapshot) and each frame's poll and landing
  double ms_window[32] = {};  // round 436: each docked window's own drawing (WindowKind order; the views' rendering inside theirs)
  uint64_t scene_hash_reuses = 0, scene_hash_misses = 0;  // round 435 (ADR 0115): scene hashes kept while nothing changed; checks that found a change the counter missed
  uint64_t overlap_reused = 0, overlap_local = 0, overlap_background = 0;  // task 0108: checks skipped, done locally, on a worker
  uint64_t overlap_marker_hits = 0, overlap_marker_fallbacks = 0;
  double ms_overlap_marker_compare = 0, ms_overlap_marker_copy = 0, ms_overlap_marker_draw = 0;
  /* Task 0096: views drawn on the GPU, views the GPU was wanted for but couldn't draw (the CPU did), meshes sent to it
   * whole and updated in place, and the GPU path's time (render and read-back, inside the views' times). */
  uint64_t gpu_views = 0, gpu_fallbacks = 0, gpu_mesh_uploads = 0, gpu_mesh_updates = 0;
  uint64_t gpu_upload_bytes = 0;  // task 0098: what the meshes sent to the card took
  /* Round 519 (ADR 0146): skinned meshes the card poses - drawn from the card's, palettes sent (a changed one), skins sent
   * to the card (their rest vertices and weights, once), and skinned meshes that were posed on the CPU instead. */
  uint64_t skin_items = 0, skin_palettes = 0, skin_uploads = 0, skin_cpu = 0;
  /* Round 521: a skin's rest moved by shape keys - the updates sent (ranges of vertices, not the skin again), their ranges and vertices. */
  uint64_t skin_rest_updates = 0, skin_rest_ranges = 0, skin_rest_vertices = 0, skin_rest_tris = 0;  // (tris: index ranges, a quad's diagonal that flipped)
  uint64_t gpu_mesh_partial = 0, gpu_partial_bytes = 0;  // task 0099: updates that sent only what moved, and their bytes
  uint64_t gpu_cage_frames = 0, gpu_cage_bytes = 0;      // task 0100: Scene view frames whose cage the card drew; what it sent
  uint64_t gpu_texture_uploads = 0;                       // task 0101: textures sent to the card
  uint64_t gpu_overlay_frames = 0;                        // task 0192: Scene view frames whose overlays the card drew
  uint64_t gpu_approximated = 0;                          // round 414 (ADR 0108): instances the card drew approximately (noted per view) rather than refusing the view
  uint64_t gpu_corner_uploads = 0;                        // round 415 (ADR 0109): corner blocks built and sent to the card (none while nothing changes)
  uint64_t lights_culled = 0;                             // round 415: point and spot lights left out of a view's list (their range sphere outside its frustum)
  uint64_t filters_on_card = 0;                           // round 416 (ADR 0110): views whose camera filters ran on the card (no read-back)
  /* Round 415 (ADR 0109): the CPU's share of the GPU path - the instances gathered (materials evaluated, textures looked
   * up), the baked-lit triangles' corners, the see-through triangles (transformed, culled, sorted), and the render call
   * (the frame written to the card's buffers, recorded, submitted; the readback and the wait are in ms_gpu_readback). */
  double ms_gpu_instances = 0, ms_gpu_corners = 0, ms_gpu_see = 0, ms_gpu_render = 0;  // (ms_gpu_render: the render call whole - and, when the picture is copied back this frame, the fence wait inside it, which ms_gpu_readback also holds; ms_gpu_corners holds the lightmap pages' uploads too)
  uint64_t gpu_face_dot_frames = 0;                       // task 0192: Edit Mode frames whose Face mode dots the card drew
  uint64_t gpu_cage_vert_builds = 0;                      // task 0205: frames whose cage vertices (and Face mode's dots) were worked out again
  double ms_sculpt = 0;  // round 508 (part D): the Sculpt brush's own dabs (gather, brush, moves, delta), inside ms_ui
  double ms_gpu = 0;
  /* Task 0159: inside ms_gpu, the card's own time in each pass (the raster device's timestamps) and the read-back's
   * wall time; what is left of ms_gpu is the wait (submitting, the fence, the driver). 0 on a card without timestamps. */
  double ms_gpu_shadow = 0, ms_gpu_gbuffer = 0, ms_gpu_lighting = 0, ms_gpu_readback = 0;  // (readback since task 0160: the submission's wall time beyond the passes - the copies out and the fence wait)
  double gpu_busy_ms() const { return ms_gpu_shadow + ms_gpu_gbuffer + ms_gpu_lighting; }
  FrameProfile operator-(const FrameProfile &o) const {  // (task 0159: the GPU fields over a span of frames; `bench`)
    FrameProfile d;
    d.ms_gpu = ms_gpu - o.ms_gpu, d.ms_gpu_readback = ms_gpu_readback - o.ms_gpu_readback;
    d.ms_gpu_shadow = ms_gpu_shadow - o.ms_gpu_shadow, d.ms_gpu_gbuffer = ms_gpu_gbuffer - o.ms_gpu_gbuffer, d.ms_gpu_lighting = ms_gpu_lighting - o.ms_gpu_lighting;
    d.gpu_views = gpu_views - o.gpu_views;
    return d;
  }
  void add(const FrameProfile &o) {
    ms_scene3d += o.ms_scene3d, ms_overlays += o.ms_overlays, ms_game += o.ms_game, ms_preview += o.ms_preview, ms_shadow += o.ms_shadow;
    ms_ui += o.ms_ui, ms_present += o.ms_present;
    frames += o.frames, shadow_renders += o.shadow_renders, view_renders += o.view_renders;
    view_cache_hits += o.view_cache_hits, cache_mismatches += o.cache_mismatches;
    views_held += o.views_held, cheap_shadows += o.cheap_shadows;
    filter_target_resizes += o.filter_target_resizes, filter_stack_builds += o.filter_stack_builds;
    ms_edit_apply += o.ms_edit_apply, ms_overlap += o.ms_overlap, ms_lighting_key += o.ms_lighting_key, ms_snap_pick += o.ms_snap_pick;
    ms_edit_op += o.ms_edit_op, ms_undo += o.ms_undo;
    ms_record += o.ms_record, ms_anim_apply += o.ms_anim_apply, ms_trails += o.ms_trails, ms_autopose += o.ms_autopose;
    ms_puppet += o.ms_puppet, ms_rig_overlay += o.ms_rig_overlay, ms_mesh_uploads += o.ms_mesh_uploads;
    ms_commit += o.ms_commit, ms_commit_settle += o.ms_commit_settle, ms_commit_clone += o.ms_commit_clone, ms_commit_assets += o.ms_commit_assets;
    clip_serialisations += o.clip_serialisations, undo_steps += o.undo_steps, record_reads += o.record_reads;
    ms_collect += o.ms_collect, ms_hash += o.ms_hash;
    ms_input_events += o.ms_input_events, ms_job_landing += o.ms_job_landing;
    overlap_checks += o.overlap_checks, lightmap_key_hashes += o.lightmap_key_hashes, scene_hashes += o.scene_hashes;
    scene_hash_reuses += o.scene_hash_reuses, scene_hash_misses += o.scene_hash_misses, items_kept += o.items_kept;
    instances_kept += o.instances_kept, instances_built += o.instances_built, mesh_deferred += o.mesh_deferred;
    instance_rows_kept += o.instance_rows_kept, instance_rows_built += o.instance_rows_built, see_lists_kept += o.see_lists_kept;
    for (int k = 0; k < 32; k++) ms_window[k] += o.ms_window[k];
    ms_render_start += o.ms_render_start, ms_render_land += o.ms_render_land;
    overlap_reused += o.overlap_reused, overlap_local += o.overlap_local, overlap_background += o.overlap_background;
    overlap_marker_hits += o.overlap_marker_hits, overlap_marker_fallbacks += o.overlap_marker_fallbacks;
    ms_overlap_marker_compare += o.ms_overlap_marker_compare;
    ms_overlap_marker_copy += o.ms_overlap_marker_copy;
    ms_overlap_marker_draw += o.ms_overlap_marker_draw;
    gpu_views += o.gpu_views, gpu_fallbacks += o.gpu_fallbacks, gpu_mesh_uploads += o.gpu_mesh_uploads, gpu_mesh_updates += o.gpu_mesh_updates;
    gpu_approximated += o.gpu_approximated, gpu_corner_uploads += o.gpu_corner_uploads, lights_culled += o.lights_culled, filters_on_card += o.filters_on_card;
    ms_gpu_instances += o.ms_gpu_instances, ms_gpu_corners += o.ms_gpu_corners, ms_gpu_see += o.ms_gpu_see, ms_gpu_render += o.ms_gpu_render;
    gpu_upload_bytes += o.gpu_upload_bytes;
    skin_items += o.skin_items, skin_palettes += o.skin_palettes, skin_uploads += o.skin_uploads, skin_cpu += o.skin_cpu;
    skin_rest_updates += o.skin_rest_updates, skin_rest_ranges += o.skin_rest_ranges, skin_rest_vertices += o.skin_rest_vertices, skin_rest_tris += o.skin_rest_tris;
    gpu_mesh_partial += o.gpu_mesh_partial, gpu_partial_bytes += o.gpu_partial_bytes;
    gpu_cage_frames += o.gpu_cage_frames, gpu_cage_bytes += o.gpu_cage_bytes;
    gpu_texture_uploads += o.gpu_texture_uploads;
    gpu_overlay_frames += o.gpu_overlay_frames, gpu_face_dot_frames += o.gpu_face_dot_frames;
    gpu_cage_vert_builds += o.gpu_cage_vert_builds;
    ms_gpu += o.ms_gpu, ms_sculpt += o.ms_sculpt;
    ms_gpu_shadow +=o.ms_gpu_shadow, ms_gpu_gbuffer += o.ms_gpu_gbuffer, ms_gpu_lighting += o.ms_gpu_lighting, ms_gpu_readback += o.ms_gpu_readback;
  }
};
/* Adds the time to the end of its scope to a FrameProfile field. */
struct ProfileScope {
  double &ms;
  ScopedTimer t;
  ~ProfileScope() { ms += t.ms(); }
};
ui::Icon window_icon(WindowKind k);

/* Round 468 (task 0444, perf_script.cpp): the last `perf drag`'s numbers - the press, the first move, the move frames'
 * mean and longest, the release and the frame after, in ms; the totals (FrameProfile, PoseCounts, MeshCounts) at the start
 * and the end of the move frames; the points it pressed and ended at (a test replays the same events by hand). */
struct PerfDragResult {
  bool ok = false;
  std::string what, error;
  int frames = 0;  // the move frames the mean is over (all but the first; the first alone when there is one)
  double ms_press = 0, ms_first = 0, ms_mean = 0, ms_longest = 0, ms_release = 0, ms_after = 0;
  int press_x = 0, press_y = 0, end_x = 0, end_y = 0;
  FrameProfile before, after;
  PoseCounts pose_before, pose_after;
  MeshCounts mesh_before, mesh_after;
};
/* Where a script asks the Move / Rotate gizmo for a handle's press point (scene_view.cpp's gizmo_update fills it). */
struct GizmoProbe {
  int want = -1;                  // the handle asked for (-1: no script is asking)
  bool drawn = false, found = false;
  float x = 0, y = 0, dx = 1, dy = 0;  // the point in window pixels, and the screen direction a drag along it takes
};
int perf_gizmo_handle(const std::string &word);  // x y z free rx ry rz -> the gizmo's handle number, -1 unknown (scene_view.cpp)
/* The scripted drag's state (a small state machine the frame steps: Editor::perf_script_before / _after). */
struct PerfScript {
  enum Kind { None, Gizmo, Puppet, Key, Ruler, At };
  enum Stage { Probe, Aim, Press, Move, Release, After, Abort, Done };
  bool active = false, loop = false, button_down = false, stop_asked = false, queued = false, sent = false, esc = false;
  bool focus_lost = false;  // the main window lost focus while it played: handed on once it has ended (it would let go of the script's button)
  Kind kind = None;
  Stage stage = Done;
  std::string what;  // "gizmo rz", "puppet lhand", "key g", "ruler", "at"
  int frames = 30, mods = 0, handle = -1, key = 0;
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // where it presses, where the moves end
  float dir_x = 1, dir_y = 0, pixels = 0;
  float dx = 0, dy = 0, from = 0, to = 0;
  int move_i = 0, step = 1, cx = 0, cy = 0;  // move frames played, the loop's direction, the last point sent
  int moves_done = 0;
  double ms_press = 0, ms_first = 0, ms_sum = 0, ms_longest = 0, ms_release = 0, ms_after = 0;
  int sum_frames = 0;
  bool prior_ran = false;  // a Puppet drag: the pose prior ran in the last move frame
  double prior_ms = 0;
  FrameProfile acc_moves, acc_release;
  FrameProfile before_total;
  PoseCounts pose_before;
  MeshCounts mesh_before;
};

/* The internal image a filtered render draws at the stack's resolution before scaling up into its view;
 * one per view, so two filtered views of different sizes don't reallocate it every frame (task 0024). */
struct FilterTarget {
  Image img;
  RenderTarget rt;
};

enum class Tool { View, Move, Rotate, Scale, Transform };
enum class EditElement { Vertex, Edge, Face };
/* One Edit Mode operator: which selection modes offer it (1 vertex, 2 edge, 4 face). */
uint64_t light_stack_key(const GameObject &g, bool render);
class LightBakeKeys {
 public:
  explicit LightBakeKeys(const Scene &scene);
  uint64_t key(uint64_t owner, size_t ordinal) const;
 private:
  std::unordered_map<uint64_t, uint64_t> overflow_;
};
void append_render_lights(std::vector<RenderLight> &out, const GameObject &g, const RenderLight &base, bool render);
RenderLight to_render_light(const GameObject &g, const Light &l, bool gamma_intensity = false);  // render_view.cpp (gamma: Unity's built-in pipeline's colour x intensity in gamma - re-check 401)
struct EditOpInfo {
  const char *op, *label, *keys, *tip;
  int elements;
};
const std::vector<EditOpInfo> &edit_op_table();
const EditOpInfo *find_edit_op(const std::string &op);
/* The tool groups the Edit Mode tools are laid out in (Select first), and an operator's group. */
constexpr int kEditGroupCount = 8;
extern const char *const kEditGroups[kEditGroupCount];
int edit_op_group(const std::string &op);
/* Operators shown as the two halves of one button: {first, second, short first label, short second label, row label}. */
struct EditOpPair {
  const char *a, *b, *label_a, *label_b, *label;
};
const std::vector<EditOpPair> &edit_op_pairs();
constexpr int kOriginModeCount = 9;
extern const char *const kOriginModes[kOriginModeCount];
/* Scene view draw modes. Unity: Shaded / Wireframe / Shaded Wireframe.
 * Blender: Wireframe / Solid / Material Preview / Rendered. */
/* The Scene view's draw modes, in the dropdown's order. (Its path-traced Rendered mode was removed in task
 * 0019: too slow for an editing view. Path tracing lives in F12, the Render window and the Camera
 * Preview's Rendered toggle.) */
enum class Shading { Wireframe = 0, Solid = 1, Shaded = 2, ShadedWireframe = 3 };

/* Scene view camera: pivot + orientation + distance, exactly how Unity's
 * SceneView camera is parameterised (Blender's RegionView3D uses ofs/viewquat/dist). */
struct SceneCamera {
  Vec3 pivot{0, 0.5f, 0};
  float yaw = -35.0f, pitch = 28.0f, distance = 9.0f;
  float fov = 60.0f;
  bool ortho = false;
  float fly_speed = 1.0f;
  /* smooth transitions (frame selected, axis snapping) */
  bool animating = false;
  double anim_start = 0;
  Vec3 from_pivot, to_pivot;
  float from_yaw = 0, to_yaw = 0, from_pitch = 0, to_pitch = 0, from_dist = 0, to_dist = 0;

  Quat rotation() const { return Quat::euler({pitch, yaw, 0}); }
  Vec3 forward() const { return rotation().rotate({0, 0, 1}); }
  Vec3 right() const { return rotation().rotate({1, 0, 0}); }
  Vec3 up() const { return rotation().rotate({0, 1, 0}); }
  Vec3 position() const { return pivot - forward() * distance; }
  Mat4 view() const { return Mat4::look_at(position(), pivot, up()); }
  Mat4 proj(float aspect) const;
  void animate_to(Vec3 pivot, float yaw, float pitch, float dist, double now);
  bool update(double now);  // returns true while animating
};

/* Dock layout tree (Unity's docking / Blender's screen areas). */
struct DockNode {
  bool split = false;
  bool vertical = false;  // children stacked top/bottom
  float ratio = 0.5f;
  std::unique_ptr<DockNode> a, b;
  std::vector<WindowKind> tabs;
  int active = 0;
  Recti rect;
  DockNode *parent = nullptr;
};

/* A window's own view state (task 0232, ADR 0070): the Scene view's camera, place, navigation, shading and overlays,
 * the Game view's place, the Inspector's pin, and the targets the views draw into - swapped into the editor's members
 * with the window's UI (swap_window_state), so a second Scene view or Inspector in another window has its own. Made
 * from the main window's when the window first draws (a duplicate copies the window it came from). */
struct EditorViewState {
  SceneCamera cam;
  Recti scene_rect, game_rect, cam_preview_rect, last_op_rect;
  bool scene_hovered = false, scene_drawn = false;
  int drag = 0, drag_button = 0, drag_x = 0, drag_y = 0;  // (Editor::Drag, as an int)
  double fly_last = 0;
  float fly_accel = 1.0f;
  Shading shading = Shading::Shaded;
  bool scene_lighting = true, show_grid = true, show_gizmos = true, show_stats = true;
  bool show_bones = true, show_rig_controls = true, show_icons = true, show_points = true, show_origins = true, show_footprints = true, show_outline = true;
  RenderTarget scene_rt, game_rt;
  Renderer3D scene_r3d, game_r3d;
  FilterTarget scene_ft, scene_vs, game_ft, game_vs;
  int scene_planes_slot = -1, scene_planes_w = 0, scene_planes_h = 0;
  bool scene_on_gpu = false;
  uint64_t pilot_cam = 0;
  SceneCamera pilot_saved_cam;
  int gizmo_nav = 0, gizmo_nav_hot = -1, gizmo_nav_x = 0, gizmo_nav_y = 0;  // (Editor::GizmoNav as an int)
  Vec3 gizmo_pivot;
  Quat gizmo_orient;
  bool alt_click = false, alt_click_ring = false, finger_orbit = false, barrel_nav = false;
  float cam_yaw_before = 1e9f, cam_pitch_before = 1e9f, cam_fov_before = 1e9f;  // (the sketch guide's last camera)
  uint64_t inspector_lock = 0;  // the object an Inspector keeps showing (0: it follows the selection)
  int inspector_content_h = 0;
};

/* A window beside the main one (task 0187, ADR 0059): its OS window, framebuffer, UI context and dock root, swapped
 * into the editor's while it draws (editor_windows.cpp). */
struct EditorWindow {
  int id = 0;
  platform::Window *os = nullptr;  // (null headless)
  std::unique_ptr<EditorViewState> view;  // (task 0232: null until the window first draws, or a duplicate's copy)
  Image fb;
  ui::Context ui;
  std::unique_ptr<DockNode> dock;
  std::vector<platform::Event> pending;  // its events, gathered by the run loop or a test
  std::vector<uint64_t> present_bands;
  int present_w = 0, present_h = 0;
  bool present_all = true;
  float dpi = 1.0f;
  float scale_for_test = 0.0f;  // (tests: a UI scale of its own, as a display at another DPI gives)
  int x = 0, y = 0, monitor = 0;
  bool close = false;
  bool changed = false;  // (it had events this frame: the main window redraws after it)
  bool frame_begun = false;  // the held Play gizmo may need this window's current input before the main window draws
  bool render_only = false, fullscreen = false, tablet = false;  // (task 0188)
  Recti saved_rect{0, 0, 0, 0};  // (headless full screen's way back)
  /* Task 0193: presented by the card (Editor::card_*). */
  bool card_present = false, card_off = false, card_ui_stale = false;
  int card_win = -1;
  std::string card_reason;
  std::vector<gpu::Raster::PresentView> card_views, card_views_shown;
};
void collect_dock_tabs(const DockNode *n, std::vector<WindowKind> &out);

/* A tab moved between windows, asked for while drawing and done between frames. */
struct WindowMove {
  enum Kind { NewWindow, Main, Monitor, ToWindow } kind = NewWindow;  // ToWindow: into window `window_id`'s dock at (x, y) (task 0232)
  WindowKind tab = WindowKind::Count;
  int x = 0, y = 0, w = 0, h = 0, monitor = 0;
  int window_id = 0;      // ToWindow: the target (0 the main window)
  bool duplicate = false;  // NewWindow: a second instance, the first staying where it is (task 0232)
  int source = 0;          // NewWindow with duplicate: the window whose view state it copies (0 the main one)
};

const char *trash_name();  // "Recycle Bin" on Windows, else "Trash" (project_window.cpp)

/* A "Delete ...?" question (the Materials, Textures and Project windows; Editor::ask_delete): a title, the names
 * listed under it when there are several, notes, then the confirm button and Cancel. */
struct DeleteQuestion {
  const char *id = "";
  Recti at;
  int width = 380;  // unscaled pixels
  std::string title;
  std::vector<std::string> names;
  std::vector<std::string> notes;
  const char *confirm = "Delete";
  std::function<void()> on_delete, on_close;  // on_close: answered either way, or clicked away
};

/* The import preview's shadings (task 0152): As Imported, PBR, then the toon styles (from toon_style_names, so a new
 * style joins by itself); a console word's index (asis, pbr, a style's name in any spelling, soft, gg), -1 for none. */
const std::vector<std::string> &import_shading_names();
int import_shading_index(const std::string &word);
/* What finish_import does about outlines: the file's own (none from the preview), none at all, or one of this
 * width on every mesh. */
enum class ImportOutline { Keep, Off, Set };

/* The Animation window's state (task 0059): which clip, the playhead, Preview and Record, the selected keys. */
struct AnimEditorState {
  uint64_t root = 0;  // the object last animated (its Animation component's clip is edited)
  bool smooth = false;     // (task 0284: a drag over the sheet is the smooth brush)
  bool smooth_stroke = false;  // the press began on the sheet
  int smooth_last_x = -100000; // where it was last applied
  int smooth_radius = 3;   // frames each side the brush evens
  float frame = 0.0f;
  bool preview = false, record = false, playing = false;
  double play_clock = 0.0;
  float play_from = 0.0f;
  std::vector<std::pair<int, float>> selected;  // (track, key frame)
  std::set<std::string> expanded;  // the dopesheet's unfolded groups ("path|property", task 0069)
  std::set<std::string> folded_objects;  // round 406: the object rows folded (open by default, as Unity's)
  uint64_t prop_object = 0;              // round 406: the object unfolded in the Add Property tree
  std::vector<std::pair<uint64_t, Transform>> saved_pose;  // every object's transform before Preview (put back after)
  std::vector<std::tuple<uint64_t, std::string, int, float>> saved_values;  // the animated component numbers likewise
  /* What Record compares with. Round 472: an object's Position / Rotation / Scale as last shown are kept by object id with
   * the object's transform_version then, so an object that has not been written since is skipped without reading
   * anything; the shape weights and the other tracks' numbers stay in `shown`, keyed by a built string as before. */
  struct ShownObject {
    const GameObject *obj = nullptr;  // (another object under the same id - a scene restored: looked at again)
    uint64_t version = 0;             // its transform_version when the numbers were read
    uint64_t pass = 0;                // the Record pass that last saw it in the subtree (the ones not seen are dropped)
    float v[9] = {};                  // Position x y z, Rotation x y z (Euler hint), Scale x y z
  };
  std::unordered_map<uint64_t, ShownObject> shown_objects;
  uint64_t shown_pass = 0;
  std::unordered_map<std::string, float> shown;  // shape weights and the components' tracked numbers as last shown
  uint64_t shown_root = 0;  // the root and clip `shown` was taken for (another one: look again before recording)
  const AnimationClip *shown_clip = nullptr;
  /* The tracks that are not Position / Rotation / Scale (indices), kept for the clip's layout and number of tracks. */
  std::vector<uint32_t> other_tracks;
  const AnimationClip *other_clip = nullptr;
  uint64_t other_layout = 0;
  size_t other_count = 0;
  int drag = 0;  // 1 scrubbing the ruler, 2 moving keys, 3 a box
  bool scrub_resume = false;  // (round 541: playback was running when the ruler was pressed - it starts again on release)
  int drag_x = 0, drag_y = 0;
  int scroll = 0;  // the first track row shown
  float view_start = 0.0f, view_span = 0.0f;  // (task 0267: the frames the sheet shows; span 0: the whole clip)
  float hold_from = 0.0f;  // (round 340: the frame the hold counts from - a render range's first; 0 otherwise)
  int view_pan_x = 0;  // (a middle-button pan's last x)
  const void *view_for = nullptr;  // (the clip the view was set for)
  bool view_panning = false;
  /* The Curves view (task 0061). */
  bool curves = false;
  float v_min = -1.0f, v_max = 1.0f;  // the value axis
  std::string v_framed;  // the clip the axis was framed for (another: framed again)
  std::vector<int> curve_tracks;  // the tracks shown (none picked: all)
  AnimationClip drag_clip;  // a drag's edited copy, drawn while it lasts
  bool drag_clip_on = false;
  int drag_track = -1, drag_side = 0;  // a tangent handle being dragged: its track, its key's frame, before / after
  float drag_key = 0.0f;
  std::string drag_clip_path;     // the clip a drag edits: committed only into it
  float drag_df = 0.0f, drag_dv = 0.0f;  // what the last preview moved the keys by (the commit and the selection use it)
  Recti sheet;  // where the sheet was last drawn, and the frames across it (tests find keys by them)
  float sheet_end = 1.0f;
  Recti ruler;          // round 468: the ruler's rect as last drawn (`perf drag ruler` presses on it)
  int drawn_at = -10;   // round 468: Editor::frames_ when the window last drew its sheet (a script needs it open)
  bool ruler_hot = false;  // round 468: the mouse was on the ruler, nothing over it, when it last drew (a press there is the ruler's)
  std::vector<std::tuple<std::string, std::string, int, AnimKey>> clipboard;  // (path, property, axis, key from the first copied)
};

/* The Sequencer window's state (task 0062): the playhead, Preview, the selected bar (by name: sorting moves it), a drag. */
struct SeqEditorState {
  uint64_t root = 0;
  float frame = 0.0f;
  bool preview = false, playing = false;
  double play_clock = 0.0;
  float play_from = 0.0f;
  std::string selected_name;
  int drag = 0;  // 1 the playhead, 2 a bar moved, 3 its left end trimmed, 4 its right end
  std::string drag_name, drag_seq;  // the bar dragged, in which sequence (another one: the drag is dropped)
  int drag_track = 0, drag_x = 0, drag_y = 0;
  std::vector<std::pair<uint64_t, Transform>> saved_pose;  // as the Animation window's Preview
  std::vector<std::tuple<uint64_t, std::string, int, float>> saved_values;
  uint64_t saved_camera = 0;  // (round 364: the scene's camera before Preview's cuts)
  bool cut_on = false;        // (a cut's camera is on: out of it, saved_camera again)
  Recti lanes{0, 0, 0, 0};  // where the lanes were last drawn and the frames across them (drops, tests)
  int lane_h = 1;
  float end = 60.0f;
  bool drawn = false;  // the window drew this frame (a drag lives only while it does)
};

/* The marker auto-rig being placed (task 0058): which mesh, which kind, the markers so far. */
struct AutoRigSession {
  bool active = false;
  RigKind kind = RigKind::Humanoid;
  uint64_t mesh = 0;
  MarkerMap markers;
  std::vector<std::string> order;  // the ones placed by hand, in order (Remove Last)
  bool symmetry = true;
  std::string dragging;  // a marker being dragged in the Scene view
  std::string view = "Front";  // the orthographic view placing in (task 0068): Front, Back, Left, Right, Top
};

/* A skin-weight solve (task 0057): a copy of the mesh in, its new groups out, on a worker thread when the mesh is
 * large (Editor::run_skin_job). */
struct SkinWeightJob {
  using Solve = std::function<bool(Mesh &, const InpaintOptions &, InpaintReport *, std::string *)>;
  uint64_t object = 0;    // the mesh's GameObject
  uint64_t source = 0;    // a transfer's source (its Skin modifier is copied to a target without one)
  uint64_t topology = 0;  // meshops::topology_key at the start: a mesh edited meanwhile drops the result
  std::string label;      // the undo step's name
  std::vector<std::string> groups;  // the groups it makes
  Mesh result;
  Solve solve;
  std::thread worker;
  std::atomic<float> progress{0.0f};
  std::atomic<bool> cancel{false}, done{false};
  bool ok = false;
  std::string error;
  InpaintReport report;
  uint64_t positions = 0;  // a hash of the mesh's positions at the start (vertices moved meanwhile: dropped too)
  void run();
  ~SkinWeightJob();
};

struct FieldEdit;  // an Inspector edit (panels.cpp), applied to other objects and materials

/* A multi-selection in a list of assets (task 0053): the Hierarchy's clicks (Ctrl toggles, Shift selects the range
 * from the last click in the order shown, Ctrl+Shift adds that range, a plain click selects one), Ctrl+A all shown. */
template<class T> struct MultiSelect {
  std::vector<T> items;
  T anchor{};
  bool has(const T &v) const { return std::find(items.begin(), items.end(), v) != items.end(); }
  void only(const T &v) {
    items.assign(1, v);
    anchor = v;
  }
  void add(const T &v) {
    if (!has(v)) items.push_back(v);
  }
  void toggle(const T &v) {
    auto it = std::find(items.begin(), items.end(), v);
    if (it != items.end()) items.erase(it);
    else items.push_back(v);
    anchor = v;
  }
  void click(const std::vector<T> &shown, size_t i, bool ctrl, bool shift) {
    if (i >= shown.size()) return;
    if (shift) range_to(shown, i, ctrl);
    else if (ctrl) toggle(shown[i]);
    else only(shown[i]);
  }
  /* Shift: everything from the last click to shown[i] (`keep`, Ctrl+Shift: added to the selection). The anchor stays, so
   * Shift+clicks again measure from it. */
  void range_to(const std::vector<T> &shown, size_t i, bool keep) {
    const auto a = std::find(shown.begin(), shown.end(), anchor);
    if (a == shown.end()) {  // the last click is gone or hidden: this one starts the range
      if (keep) {
        add(shown[i]);
        anchor = shown[i];
      }
      else only(shown[i]);
      return;
    }
    if (!keep) items.clear();
    const size_t ai = (size_t)(a - shown.begin());
    for (size_t k = std::min(ai, i); k <= std::max(ai, i); k++) add(shown[k]);
  }
  /* Each frame: only what is shown (deleted ones and a search's hidden ones drop), and `current` (the one being
   * edited) in it; nothing current, nothing selected. */
  void sync(const std::vector<T> &shown, const T &current) {
    keep_only(shown);
    if (current == T{}) {
      items.clear();
      return;
    }
    if (!has(current) && std::find(shown.begin(), shown.end(), current) != shown.end()) only(current);
  }
  void all(const std::vector<T> &shown) {
    items = shown;
    if (!shown.empty()) anchor = shown.front();
  }
  /* Ctrl+A: everything shown; returns the last of it (to edit), or null when nothing is shown. */
  const T *select_all(const std::vector<T> &shown) {
    if (shown.empty()) return nullptr;
    all(shown);
    return &items.back();
  }
  /* Drop what isn't shown any more (deleted, renamed away, hidden by a search: what Delete would remove is what the user sees). */
  void keep_only(const std::vector<T> &all) {
    items.erase(std::remove_if(items.begin(), items.end(), [&](const T &v) { return std::find(all.begin(), all.end(), v) == all.end(); }),
                items.end());
  }
};

/* The selection's colours in the Scene view (Unity's orange; a child of the selection a browner one). */
inline constexpr uint32_t kSelectOrange = Color::hex(0xF7941D), kChildOrange = Color::hex(0xC28A4A);

/* Edit Mode's selection at a state (task 0167): what undo gives back with the mesh, as Blender does. */
struct EditSelection {
  uint64_t obj = 0;  // 0: none recorded
  std::vector<uint8_t> verts, faces;
  std::vector<uint64_t> edges;
};
/* A sculpt stroke's undo step (task 0236, ADR 0074): the touched vertices' positions before and after, applied in
 * place to the object's mesh instead of swapping the scene. */
struct SculptDelta {
  uint64_t obj = 0;
  std::vector<uint32_t> ids;
  std::vector<Vec3> before, after;
  bool mask = false;  // (task 0238: a mask stroke - the floats below instead of the positions)
  std::vector<float> mask_before, mask_after;
  void clear() { ids.clear(), before.clear(), after.clear(), mask_before.clear(), mask_after.clear(); }  // (the kind kept)
};
enum SculptMaskMode { kMaskNone = 0, kMaskAdd, kMaskTake, kMaskBlur };  // (task 0238: what a mask stroke does)

/* Task 0245 (ADR 0081): a paint stroke's step - the 64 x 64 tiles it touched, before and after, applied in place. */
struct PaintDelta {
  struct Pixels {
    std::vector<uint32_t> color, emit;
    std::vector<uint8_t> rough, metal, height, cover, channels;
  };
  struct Tile {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    Pixels before, after;
  };
  std::string asset;  // the surface's .ptex
  int layer = -1;     // the Paint layer's index
  int stamp_before = 0, stamp_after = 0;
  std::vector<Tile> tiles;
};
struct PaintBrush {
  Vec3 color{0.8f, 0.1f, 0.1f}, emission{0.0f, 0.0f, 0.0f};
  float roughness = 0.5f, metallic = 0.0f, height = 0.5f;
  int channels = 0xF;  // the PaintChannel bits a dab writes (colour, roughness, metallic, height; emission on request)
  float radius = 20.0f, hardness = 0.5f, opacity = 1.0f, flow = 1.0f, spacing = 0.25f, lazy = 0.0f;
  int pressure = 1;  // 0 nothing, 1 opacity, 2 size
  bool erase = false, sym_x = false, sym_y = false, sym_z = false;
  /* The painterly brush (task 0247, ADR 0083). */
  int tip = 0;             // 0 Round, 1 Flat (an ellipse turned to the drag), 2 Bristle (small stamps from the stroke's seed)
  float tip_ratio = 0.3f;  // the Flat tip's width across the drag over its length
  int bristles = 12;
  int mode = 0;            // 0 Paint, 1 Smudge (the paint pulled along the drag), 2 Blend (the 3 x 3 mean)
  float wet = 0.0f;        // how much of the colour picked up under the last dab the brush carries
  float jitter_h = 0.0f, jitter_s = 0.0f, jitter_v = 0.0f;
  float grain_scale = 1.0f;
  /* Round 540 (Blender 5.3's curve_hardness / curve_spacing): off at first, so nothing changes until they are turned on. On,
   * a dab's hardness is hardness * curve(pressure) and the step between dabs spacing * (1.5 - curve(pressure)). */
  bool hardness_pressure = false, spacing_pressure = false;
  std::vector<Vec2> hardness_curve{Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f)}, spacing_curve{Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f)};
};

bool sketch_inside_polygon(const std::vector<Vec2> &poly, Vec2 p);
int sketch_brush_find_preset(const std::string &name);  // (round 389: shared by Delete and Free Transform)
std::vector<SketchPoint> sketch_densified(const std::vector<SketchPoint> &pts);
std::string sketch_blend_list();  // (round 388: the blend modes' names, for messages)
std::string line_rest_words(const std::vector<std::string> &t, size_t k);
constexpr int kVrPaletteSize = 8;  // (round 385: VR sketching's colours)
Vec3 vr_palette_colour(int i);

struct UndoState {
  std::string linked_scope;
  std::vector<uint64_t> linked_deletes;
  std::unique_ptr<Scene> scene;
  std::shared_ptr<SculptDelta> delta;  // (set: a delta step; `scene` is empty)
  std::shared_ptr<PaintDelta> paint;   // (set: a paint step - tiles in place; task 0245)
  std::vector<uint64_t> selection;
  uint64_t active = 0;
  EditSelection edit_sel;  // Edit Mode's selection at this state (task 0167)
  std::string label;
  std::vector<std::pair<std::string, std::string>> textures;  // texture assets' texts at this state (path, text)
  std::vector<std::pair<std::string, std::string>> clips;     // animation clips' texts likewise (task 0059)
  size_t bytes = 0;  // what only this state held when it was stored (its own meshes, objects, texts): the undo budget
};

/* A camera's composition guides as screen lines over its frame, Blender's construction (task 0033). */
std::vector<std::pair<Vec2, Vec2>> camera_guide_lines(const Camera &c, const Recti &frame);

/* Round 451 (task 0427): a comparison's split of F12's rasterized render by Blendity's lighting components (the Unity
 * comparison sets BLENDITY_RENDER_COMPONENTS for one render per component): comma-separated `direct` (the realtime
 * lights' direct light alone - no lightmaps, probes, Light Volumes, reflection probes or sky), `indirect` (the realtime
 * lights off), `noprobes` (the probe volume and the Light Volumes off), `noreflections` (the reflection probes off).
 * Returns the words it applied ("" for none). */
std::string apply_render_components(const std::string &spec, LightingEnv &env, std::vector<DrawItem> &items);
/* `lighting save <dir> overwrite`: the folder without its last word. */
std::string trim_overwrite_word(const std::string &s);

enum class CollisionType { Trigger, Primitive, Mesh, Bounds };

struct BlockoutJoinPreview;
struct BlockoutReview;
struct BlockoutUnion;

class Editor {
  friend class ac123::Controller;
  ac123::Controller auto_colliders_;
  vg124::EditorState volumes_;
  std::shared_ptr<vg124::VolumeAudioOutput> volume_audio_;
  void start_volume_audio(bool preview);
  friend vg124::EditorState &vg124::editor_state(Editor &);
  friend void vg124::open_editor(Editor &, vg124::EditorPage, vg124::GroupId);
  friend void vg124::close_editor(Editor &);
  friend struct NoticeTests;
  friend struct RenderStatusTests;
  friend struct GpuViewOpenTests;
  friend struct ProjectDestinationTests;
  friend struct LibraryDownloadTests;
  // ADR 0193. Only numeric references and fixed catalogue entries survive the originating frame.
  struct NoticeRef {
    uint64_t project = 0, scene = 0, target = 0, revision = 0, mesh = 0, version = 0, deform = 0;
    uint64_t selection = 0, job = 0, pose = 0, structure = 0;
    bool playing = false, edit = false, writable = false;
  };
  enum class NoticeEnd { Action, Applied, Cancelled, Failed, Superseded, CancelRequested, Ended };
  struct Notice {
    uint64_t id;
    NoticeRef ref;
    NoticeEnd end;
    const char *title;
    const char *command;
  };
  std::vector<Notice> notices_;
  uint64_t notice_serial_ = 0, notice_revision_ = 0;
  bool console_actions_ = false;
  NoticeRef notice_context(GameObject *target) const;
  uint64_t remember_notice(NoticeRef ref, NoticeEnd end, const char *title, const char *action = nullptr);
  uint64_t remember_action(const std::string &cmd);
  uint64_t notice_job(const std::string &cmd, bool capture = false);
  Notice *notice_find(uint64_t id);
  bool notice_ready(const Notice &notice);
  void notice_request(uint64_t id);
  void draw_notices(const Recti &list);

 public:
  Editor();
  ~Editor();
  // Editor thread, once per committed inventory. nullopt means verified journal absence.
  bool asset_sync_complete(artist126::recoverywire::Manifest manifest, uint64_t utc_now,
                           std::optional<std::string_view> checkpoint);
  bool init(int argc, char **argv);
  int run();

  /* Headless entry points used by tests and --screenshot. */
  ac123::Controller &auto_colliders() { return auto_colliders_; }
  const ac123::Controller &auto_colliders() const { return auto_colliders_; }
  bool set_collision_enabled(uint64_t owner, bool enabled);
  bool auto_fit_collision(uint64_t owner, std::string &result);
  bool set_collision_type(uint64_t owner, CollisionType type, bool enabled, std::string &error);
  void init_headless(int width, int height);
  /* Task 0187: windows beside the main one (headless: framebuffers without OS windows). */
  int open_window_for_test(WindowKind k, int w, int h);
  void step_window_headless(int id, std::vector<platform::Event> events);
  size_t window_count_for_test() const { return windows_.size() + 1; }
  EditorWindow *window_for_test(int id) { return editor_window(id); }
  const Image &main_fb_for_test() const { return fb_; }
  Renderer3D::OverlayRecord collider_lines_for_test() {
    Renderer3D::OverlayRecord out;
    scene_r3d_.record_overlays(&out);
    draw_colliders();
    scene_r3d_.record_overlays(nullptr);
    return out;
  }
  const Mesh *collider_wire_for_test(const GameObject &g) {  // (round 515: the collider wire's cache, for tests)
    const ColliderComponent *c = g.get<ColliderComponent>();
    return c ? collider_wire(g, *c) : nullptr;
  }
  void set_monitors_for_test(const std::vector<platform::Monitor> &m) { test_monitors_ = m; }
  void restore_preferences_windows_for_test() { restore_windows(windows_pref_); }
  std::string windows_layout_for_test() { return windows_layout(); }
  void restore_windows_for_test(const std::string &s) { restore_windows(s); }
  Recti render_picture_rect_for_test() const { return render_picture_rect_; }
  std::string statusbar_text_for_test() const;
  const std::string &last_palette_command_for_test() const { return last_palette_command_; }
  std::vector<std::string> palette_names_for_test(const std::string &q) {
    std::vector<std::string> out;
    for (const PaletteEntry *e : palette_matches(q)) out.push_back(e->name);
    return out;
  }
  std::vector<std::string> favorites_for_test() { return favorites(); }
  void set_tool_for_test(Tool t) { tool_ = t; }
  void set_scene_hovered_for_test(bool on) { scene_hovered_ = on; }
  const std::vector<std::string> &add_component_recent_for_test() const { return add_component_recent_; }
  void set_essentials_for_test(bool on) { inspector_essentials_ = on; }
  void set_guides_for_test(bool on) { guides_enabled_ = on; }
  const std::vector<std::string> &recent_scenes_for_test() const { return recent_scenes_; }
  bool guide_seen_for_test(const std::string &ws) const { return guides_seen_.count(ws) > 0; }
  std::string gizmo_typed_for_test() const { return gizmo_typed_; }
  int gizmo_hot_for_test() const { return gizmo_hot_; }
  bool sketch_world_input_for_test() const { return sketch_.active && sketch_in_world(); }
  size_t stroke_capacity_for_test() const { return stroke_pixels_.capacity(); }
  bool sketch_active_for_test() const { return sketch_.active; }
  const Sketch &sketch_for_test() const { return scene_->sketch; }
  const Sketch &paper_for_test() const { return paper_; }  // (round 324: the open paper)
  Recti sketch_view_rect_for_test() const { return sketch_view_.view; }  // (the picture the tool draws in, as last bound)
  const std::string &paper_name_for_test() const { return paper_name_; }
  int paper_undo_depth_for_test() const { return (int)paper_undo_.size(); }
  bool paper_dirty_for_test() const { return paper_dirty_; }
  uint32_t sketch_color_for_test() const { return sketch_.color; }  // (task 0286: the Draw menu's pen)
  float sketch_tether_for_test() const { return sketch_.tether; }
  /* Round 319: the Draw tab's pad - zoom, turn (degrees, clockwise on screen), pan and flip (editor/sketch_pad.cpp). */
  struct PadView {
    float zoom = 1.0f, angle = 0.0f, pan_x = 0.0f, pan_y = 0.0f;
    bool flip = false;
  };
  const PadView &pad_view_for_test() const { return pad_; }
  int pad_pic_renders_for_test() const { return pad_pic_renders_; }
  int pad_wheel_mode_for_test() const { return pad_wheel_mode_; }
  int sketch_brush_for_test() const { return sketch_brush_; }  // (round 320)
  std::string brush_prefs_text_for_test() { return sketch_brush_prefs_text(); }
  bool brush_pref_for_test(const std::string &k, const std::string &v) { return sketch_brush_pref(k, v); }
  int sketch_brush_count_for_test() const { return (int)sketch_brushes_.size(); }
  void add_sketch_stroke_for_test(const SketchStroke &st) {
    sketch_doc().strokes.push_back(st);  // (round 324: on Paper, the paper's)
    ui_.redraw = true;
  }
  Recti draw_palette_rect_for_test() const { return draw_palette_rect_; }
  float sketch_width_for_test() const { return sketch_.width; }
  float sketch_brush_opacity_for_test() const { return sketch_brush_ >= 0 && sketch_brush_ < (int)sketch_brushes_.size() ? sketch_brushes_[(size_t)sketch_brush_].opacity : 1.0f; }
  bool draw_palette_shown_for_test() const { return draw_palette_shown_; }
  uint32_t draw_paper_for_test() const { return draw_paper_; }
  int pad_bar_folded_for_test() const { return pad_bar_folded_; }  // (round 319: the toolbar's groups folded into More)
  const Board &board_for_test() const { return board_; }  // (task 0299)
  const std::vector<uint64_t> &board_sel_for_test() const { return board_sel_; }
  const std::string &board_file_for_test() const { return board_file_; }
  Recti board_rect_for_test() const { return board_rect_; }
  Vec2 board_to_screen_for_test(Vec2 p) const { return board_to_screen(p); }
  void board_paste_bytes_for_test(const std::string &b) { board_paste_for_test_ = b; }
  void board_wait_for_test();
  void board_export_wait_for_test();  // (round 326: an export's threads done)
  size_t board_pictures_for_test() const { return board_pics_.size(); }
  int board_undo_depth_for_test() const { return (int)board_undo_.size(); }
  size_t undo_depth_for_test() const { return undo_.size(); }  // (round 395: a scene opened has nothing to undo)
  bool board_dirty_for_test() const { return board_dirty_; }
  std::shared_ptr<BoardPicture> paper_thumb_for_test(const std::string &path) { return board_paper_picture(path); }
  std::string paper_rel_for_test(const std::string &name) const { return paper_rel(name); }
  void start_asset_drag_for_test(const std::string &path) { asset_drag_ = {true, false, path, nullptr, ui_.in.mx, ui_.in.my}; }  // (a Project window file pressed)
  bool pad_ui_hidden_for_test() const { return pad_ui_hidden_; }
  int draw_source_for_test() const { return draw_source_; }
  void sketch_select_tool_for_test(int k) { sketch_select_tool_ = k; }  // (round 388: the Draw tab's Select, 1 Rectangle, 2 Lasso)
  void sketch_vec_tool_for_test(int k) { sketch_vec_pick(k); }  // (round 390: 1-4 the shapes, 5 the Pen)
  size_t sketch_pen_anchors_for_test() const { return sketch_pen_.size() / 3; }
  const std::vector<Vec2> &sketch_selection_for_test() const { return sketch_sel_; }
  bool sketch_transforming_for_test() const { return sketch_xf_.on; }
  std::string sketch_brush_prefs_text_for_test() { return sketch_brush_prefs_text(); }
  float sketch_tilted_for_test(float pressure, float tilt_x, float tilt_y) {  // (the pad's brush, the pen tilted so)
    const int kind = sketch_view_.kind;
    const float tx = ui_.in.tilt_x, ty = ui_.in.tilt_y;
    sketch_view_.kind = 2, ui_.in.tilt_x = tilt_x, ui_.in.tilt_y = tilt_y;
    const float p = sketch_tilted(pressure);
    sketch_view_.kind = kind, ui_.in.tilt_x = tx, ui_.in.tilt_y = ty;
    return p;
  }
  int anim_bar_rows_for_test() const { return anim_bar_rows_; }  // (round 324)
  bool spring_row_for_test(const std::string &first, int &label, bool &ignored);  // (round 324: a found chain's kind)
  std::string mode_name_for_test() const { return mode_name(); }
  Recti pad_rect_for_test() const { return pad_rect_; }
  Vec2 pad_from_screen_for_test(Vec2 s) const { return pad_from_screen().map(s); }
  Vec2 pad_to_screen_for_test(Vec2 q) const { return pad_to_screen().map(q); }
  double pad_render_ms_for_test() const { return pad_render_ms_; }
  double pad_blit_ms_for_test() const { return pad_blit_ms_; }
  int sketch_french_for_test() const { return sketch_.french; }
  int sketch_radial_for_test() const { return sketch_.radial; }
  int sketch_symmetry_for_test() const { return sketch_.symmetry; }
  float part_tau_for_test() const { return part_tau_; }  // (task 0287: the UV editor's Parts options)
  bool part_multi_tile_for_test() const { return part_multi_tile_; }
  bool uv_hide_others_for_test() const { return uv_hide_others_; }
  void set_render_range_for_test(int first, int last, float fps) { ranim_first_ = first, ranim_last_ = last, ranim_fps_ = fps; }  // (task 0288)
  bool start_render_animation_from_fields_for_test() { return start_render_animation_from_fields(); }
  const std::string &ffmpeg_path_for_test() const { return ffmpeg_path_; }
  bool ai_head_on_for_test() const { return ai_.head_on; }
  void sketch_set_ruler_for_test(Vec2 a, Vec2 b) { sketch_.placed = true, sketch_.ruler[0] = a, sketch_.ruler[1] = b; }
  void sketch_set_ellipse_for_test(Vec2 c, float rx, float ry, float angle) { sketch_.placed = true, sketch_.ell_c = c, sketch_.ell_rx = rx, sketch_.ell_ry = ry, sketch_.ell_angle = angle; }
  void sketch_set_symmetry_center_for_test(Vec2 c) { sketch_.placed = true, sketch_.sym_c = c; }
  void set_tablet_posture_for_test(int folded) { test_posture_ = folded; }  // (1 folded, 0 open, -1 the system's)
  bool tablet_for_test() const { return tablet_; }
  std::string statusbar_hint_for_test() const { return statusbar_hint(); }
  std::vector<std::string> hint_row_names_for_test() const;  // (task 0254)
  std::string statusbar_hint_row_for_test() const;
  std::string shortcut_text_for_test(const std::string &id) const { return shortcut_text(id); }
  std::string op_keys_for_test(const char *op) const {
    const EditOpInfo *i = find_edit_op(op);
    return i ? op_keys(*i) : std::string("(no such op)");
  }
  std::string menu_shortcut_for_test(const std::string &label) const {  // (what the menu drew beside the label: task 0254 F4)
    auto it = ui_.menu_shortcuts.find(label);
    return it == ui_.menu_shortcuts.end() ? std::string("(not drawn)") : it->second;
  }
  int sculpt_subdiv_levels_for_test() const { return sculpt_subdiv_levels(); }  // (task 0239)
  bool sculpt_dynamesh_for_test(int resolution, int smooth) { return sculpt_dynamesh(resolution, smooth); }  // (task 0240)
  bool sculpt_remesh_busy_for_test() const { return sculpt_remesh_ != nullptr; }  // (task 0241)
  bool paint_for_test() const { return paint_; }                                   // (task 0245)
  ProceduralTexturePtr surface_of_for_test(GameObject *g, std::string *why) const { return surface_of(g, why); }
  bool surface_load_maps_for_test(GameObject *g, ProceduralTexture &pt, std::string *why) { return surface_load_maps(g, pt, why); }  // (round 392)
  PaintBrush &paint_brush_for_test() { return paint_brush_; }
  PaintImagesPtr paint_images_for_test() { return paint_images_; }
  int paint_last_fill_for_test() const { return paint_last_fill_; }
  size_t paint_last_step_bytes_for_test() const { return paint_last_step_bytes_; }
  bool paint_dab_uv_for_test(float u, float v) { return paint_dab_uv(u, v, 1.0f); }
  /* A toast (task 0252, ADR 0085 F1; editor/toasts.cpp). */
  struct Toast {
    std::string text, fix_cmd, fix_label;
    LogLevel level = LogLevel::Warning;
    double born = 0.0;  // the clock when it appeared (pushed forward while hovered, so it waits)
    int count = 1;
    uint64_t notice = 0;
  };
  const std::vector<Toast> &toasts_for_test() const { return toasts_; }  // (task 0252)
  void clear_toasts_for_test() { toasts_.clear(); }
  /* Round 564: where the last draw put the toasts (a test compares a view's picture outside them). */
  std::vector<Recti> toast_frames_for_test() const {
    std::vector<Recti> out;
    for (const ToastRects &t : toast_rects_) out.push_back(t.frame);
    return out;
  }
  Vec3 scene_view_pivot_for_test() const { return cam_.pivot; }  // (round 374)
  struct JobView {  // (task 0253: one running job as the tray shows it)
    std::string label;
    float progress = -1.0f;  // (-1: none to show)
    double started = 0.0;
    bool cancellable = false, cancelled = false;  // (cancelled: the job's own flag is set - by the tray, Esc or a console verb)
    std::function<void()> cancel;
    std::function<void()> now;  // (review 354: a waiting export's Export Now)
    std::string key;            // (round 564: what the tray follows the job by when its label changes with its phase - a bake; empty: the label)
  };
  std::vector<JobView> jobs_for_test() { return jobs_running(); }
  static constexpr const char *kBakeJobKey = "Generate Lighting";  // (round 564: the bake's name in the tray, through its phases)
  /* Round 564: the running job of this key as if it had started `secs` earlier (a test's job that "ran a second or more" without waiting one). */
  void jobs_age_for_test(const std::string &key, double secs) {
    for (JobSeen &s : jobs_seen_)
      if (s.key == key) s.started -= secs, s.label_started -= secs;
  }
  /* How long the tray has followed the job of this key, in seconds; -1 when it follows none. */
  double jobs_ran_for_test(const std::string &key) const {
    for (const JobSeen &s : jobs_seen_)
      if (s.key == key) return clock_now() - s.started;
    return -1.0;
  }
  /* Round 411 (ADR 0105): the last frame's time with its deferred work, the last 240 frames, and `perf mark`'s
   * bookkeeping - what the responsiveness rows and tools/bench_world.py read. */
  float last_frame_ms() const { return frame_ms_; }
  const std::vector<float> &frame_history() const { return frame_history_; }
  void set_frame_history_for_test(float ms) { frame_history_.assign(60, ms); }  // (round 573: the last 60 frames' cost as Preferences reads it; each frame after adds its own)
  std::string perf_status_text() const;
  /* Round 468 (task 0444): the posing frame's parts (ms) and counts as the one text every printer shares - `perf status`,
   * `perf drag`, the windowed check - over a span of `frames` frames, a mean a frame. Items are "<name> <number>" after
   * the colon, comma-separated; tools/bench_world.py and the stress section parse them. */
  using PosingList = std::vector<std::pair<const char *, double>>;
  static PosingList posing_parts(const FrameProfile &p, const PoseCounts &pc, const MeshCounts &mc);  // (ms, summed over the span)
  static PosingList posing_counts(const FrameProfile &p, const PoseCounts &pc, const MeshCounts &mc);
  static std::string posing_parts_text(const FrameProfile &p, const PoseCounts &pc, const MeshCounts &mc, double frames);
  static std::string posing_counts_text(const FrameProfile &p, const PoseCounts &pc, const MeshCounts &mc, double frames);
  PoseCounts pose_counts_last_for_test() const { return pose_last_; }
  const PerfDragResult &perf_drag_result_for_test() const { return perf_result_; }  // (the last `perf drag`'s numbers)
  bool perf_script_active_for_test() const { return perf_.active; }
  PoseCounts pose_counts_total_for_test() const { return pose_counts(); }  // (process-wide, running: subtract two readings)
  std::string perf_mark(const std::string &name);
  std::string worst_frame_parts() const;
  /* Round 437: F12's image files decoded on a worker first when some aren't in the texture cache - the snapshot (which
   * freezes the materials, reading their textures) then starts in the frame it lands, fast. A cold F12 on SideRail had
   * decoded 820 ms of textures in one frame. */
  struct RenderPrefetch {
    std::thread thread;
    std::atomic<bool> done{false};
    bool preview = false, open_window = false;
    const Scene *scene = nullptr;
    uint64_t serial = 0;
    size_t files = 0;
    ~RenderPrefetch() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<RenderPrefetch> render_prefetch_;
  /* Round 447: the views' missing image files (TextureStreamScope) loaded on a worker, batch by batch; the textures
   * go to the card under a per-frame byte budget (gpu_texture). Only where jobs run on workers (a window, or a headless
   * editor that asked), as round 437's prefetch. */
  struct TextureStream {
    std::thread thread;
    std::atomic<bool> done{false};
    std::atomic<bool> cancel{false};  // (checked per file: a shutdown or a scene switch doesn't wait for the batch)
    uint64_t scene = 0;               // (Scene::serial of the scene it was for: another one drops it - round 552: not its address, which an open can hand back)
    std::vector<std::pair<std::string, bool>> files;
    std::vector<int64_t> mtimes;  // (each file's mtime before its load: a failure holds while the file is as it was)
    std::vector<char> loaded;     // (per file: it decoded; the rest are published as failed)
    ~TextureStream() {
      cancel.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<TextureStream> tex_stream_;
  bool stream_textures_ = true;
  uint64_t streamed_files_ = 0, stream_batches_ = 0;
  size_t upload_bytes_frame_ = 0;
  bool upload_waiting_ = false;
  static constexpr size_t kStreamUploadBudget = 48u << 20;  // (bytes a frame to the card while streaming: ~10 ms at PCIe speeds)
  bool streaming_views() const { return stream_textures_ && jobs_async(); }
  void texture_stream_poll();
  void texture_stream_land();
  bool texture_stream_busy() const { return tex_stream_ || upload_waiting_ || mesh_waiting_ || texture_stream_pending(); }  // (a headless script's `perf wait`, a windowed check's settle; round 458: the meshes' queue too)
  /* Round 458: the same for meshes - a view frame sends at most mesh_budget_ bytes of new meshes to the card; the rest
   * (never the selected or the edited one) wait and their items are left out of that frame, which asks for another. */
  size_t mesh_budget_ = 16u << 20;
  double mesh_budget_ms_ = 4.0, mesh_ms_frame_ = 0;  // (the same budget in time: add_mesh and the baked corners / lightmap pages of this frame's first uses - SideRail's 108 meshes were 56 + 240 ms under 16 MB)
  size_t mesh_bytes_frame_ = 0, mesh_bytes_frame_max_ = 0;
  size_t mesh_queue_ = 0;     // (meshes left waiting by the last view frame that left any)
  bool mesh_waiting_ = false;
  bool mesh_deferred_now_ = false;  // (gpu_mesh's answer -1 was a deferral, not a refusal)
  std::unordered_set<uint64_t> mesh_owner_shown_;  // (round 469: objects a mesh of which went up - never left waiting again)
  double mesh_drain_ms_ = 0;        // (the last queue's life: first mesh left waiting to the frame none was)
  double mesh_drain_t0_ = -1;
  static void texture_stream_run(TextureStream &st);
  void texture_stream_start(std::vector<std::pair<std::string, bool>> files);
  bool render_prefetch_start(bool preview, bool open_window);
  void render_prefetch_poll();
  uint64_t render_prefetches_ = 0;  // (since start: renders that loaded their textures first)
  bool render_prefetched_ = false;  // (review 437: the render after a load starts without another - a file that won't decode, or a cache over its budget, would load forever)
  /* The CPU badge's reason (round 411): this window's Scene view refused by the card (its own slot's reason - another
   * view's refusal, the Game view's bloom over glass say, is the Profiler's to list), else the card absent. Empty: no badge. */
  const std::string &scene_view_slot_reason() const {
    static const std::string none;
    for (int k = 0; k < gpu::Raster::kSlots; k++)
      if (gpu_slot_rt_[k] == &scene_rt_ && gpu_slot_win_[k] == active_window_) return gpu_slot_reason_[k];
    return none;
  }
  bool cpu_badge_view_refused() const { return gpu_view_wanted() && !scene_view_slot_reason().empty(); }
  std::string cpu_badge_reason() const {
    if (!gpu_view_wanted()) return "";
    if (cpu_badge_view_refused()) return scene_view_slot_reason();
    if (!gpu_view_ && gpu_view_tried_ && !gpu_view_opening_.valid()) return gpu_view_error_.empty() ? std::string("the GPU couldn't be opened") : gpu_view_error_;
    return "";
  }
  void refuse_scene_view_for_test(const std::string &why) {  // (round 411: the Scene view's slot refused, as gpu_view_refuse leaves it)
    gpu_slot_rt_[0] = &scene_rt_, gpu_slot_win_[0] = active_window_, gpu_slot_reason_[0] = why;
  }
  /* Task 0254: the History window's rows (the steps taken; the steps undone, the next one first), the unsaved-changes prompt. */
  struct HistoryRows {
    std::vector<std::string> past, future;
  };
  HistoryRows history_rows_for_test() const;
  void new_scene_asked();
  void open_scene_asked(const std::string &path);
  void open_scene_dialog_asked();
  bool unsaved_dialog_open_for_test() const { return dialog_ == Dialog::UnsavedChanges; }
  bool export_textures_dialog_for_test() const { return dialog_ == Dialog::ExportTextures; }  // (task 0257)
  Vec2 render_pan_for_test() const { return render_pan_; }
  VersionControlState &version_control_for_test() { return version_control_state(); }
  bool scene_dirty_for_test() const { return scene_dirty_; }
  void project_recovery_tick_for_test(double now) { project_recovery_tick(now); }
  void save_project_for_test() { save_project(); }
  void clear_scene_dirty_for_test() { scene_dirty_ = false; }  // (round 479: a saved scene)
  bool playing_for_test() const { return playing_; }
  void request_close_for_test() { request_close(); }
  std::string button_disabled_why_for_test(const std::string &label) const {
    auto it = ui_.disabled_reasons.find(label);
    return it == ui_.disabled_reasons.end() ? std::string() : it->second;
  }
  bool strokeobj_for_test() const { return strokeobj_; }
  GameObject *strokeobj_object_for_test() { return strokeobj_object(false); }
  /* The Scatter brush's settings (task 0248; the tool lives in editor/scatter.cpp). */
  struct ScatterBrush {
    std::string source;      // the object copied (its mesh and materials shared)
    float density = 4.0f;    // instances a square metre of the dab's disc
    float radius = 1.0f;     // the dab's radius in metres on the surface
    float scale_min = 0.8f, scale_max = 1.2f;
    float rotate = 180.0f;   // the random yaw's range in degrees
    int align = 0;           // 0 the surface normal, 1 world up
    bool tint = false;
    Vec3 tint_color{1.0f, 1.0f, 1.0f};
    uint32_t seed = 1;
    int mask_layer = -1;     // a Paint layer of the surface's stack whose coverage keeps instances off (-1: none)
  };
  GameObject *scatter_parent_for_test() { return scatter_parent(false); }
  ScatterBrush &scatter_brush_for_test() { return scatter_brush_; }
  size_t paint_palette_size_for_test() const { return paint_palette_.size(); }  // (task 0272)
  int paint_bucket_for_test() const { return paint_bucket_; }
  void paint_command_for_test(const std::vector<std::string> &t) {  // ("bucketmode n": the Bucket Fill's dropdown, set as its row does)
    if (t.size() > 2 && t[1] == "bucketmode") paint_bucket_ = std::atoi(t[2].c_str());
  }
  bool bake_dialog_open_for_test() const { return dialog_ == Dialog::Bake; }  // (task 0273)
  bool smat_dialog_open_for_test() const { return dialog_ == Dialog::SaveSmat; }
  const std::string &dialog_text_for_test() const { return dialog_text_; }
  const std::vector<uint64_t> &autopose_locks_for_test() const { return autopose_.locks; }  // (task 0281)
  const body::Body &autopose_body_for_test() const { return autopose_.body; }  // (round 468: the body model kept between Puppet drags)
  size_t autopose_body_builds_for_test() const { return autopose_.body_builds; }
  /* (round 473: a drag a frame at a time - the gizmo's path - and how often the pose buffer was built) */
  bool autopose_frame_for_test(uint64_t bone, Vec3 target) { return autopose_gizmo(bone, target); }
  void autopose_release_for_test() { autopose_end(); }
  size_t autopose_buffer_builds_for_test() const { return autopose_.buffer_builds; }
  const gait::Rig &autopose_rig_for_test() const { return autopose_.rig; }  // (the prior's rig for this drag)
  void autopose_set_prior_for_test(std::unique_ptr<ai::PriorModel> m) {  // (a stand-in prior, as if its load had finished)
    autopose_.prior = std::make_shared<AutoPoseView::PriorLoad>();
    autopose_.prior->model = std::move(m);
    autopose_.prior->done = true;
  }
  const body::Body &body_view_body_for_test() const { return body_.body; }     // (round 468: the Centre of Mass's)
  size_t autopose_pin_walks_for_test() const { return autopose_.pin_cache.walks; }  // (round 474: scene walks autopose_pins made)
  std::vector<uint64_t> autopose_pin_ids_for_test(uint64_t arm, uint64_t dragged) {  // (round 474)
    std::vector<uint64_t> out;
    GameObject *a = scene_->find(arm), *d = scene_->find(dragged);
    if (a && d)
      for (GameObject *g : autopose_pins(*a, *d)) out.push_back(g->id);
    return out;
  }
  size_t trail_kept_tracks_for_test() const { return trails_.tracks.size(); }  // (round 474: the clip copy the trails keep)
  size_t trail_samples_for_test() const { return trails_.samples; }  // (round 474: frames posed on the live scene for the trails)
  size_t trail_frames_for_test() const { return trails_.frames.size(); }  // (task 0282)
  int zoe_step_for_test() const { return zoe_.step; }  // (task 0283)
  size_t motion_issues_for_test() const { return motion_issues_.size(); }  // (task 0284)
  float anim_frame_for_test() const { return anim_.frame; }
  bool anim_preview_for_test() const { return anim_.preview; }  // (round 468)
  bool anim_record_for_test() const { return anim_.record; }
  uint64_t record_objects_read_for_test() const { return record_reads_last_; }  // (round 472: objects Record read the numbers of in its last pass)
  uint64_t record_reads_total_for_test() const { return prof_.record_reads; }
  uint64_t clip_serialisations_for_test() const { return prof_.clip_serialisations; }
  uint64_t anim_row_builds_for_test() const { return anim_row_builds_; }  // (round 472: the Animation window's row layout built)
  uint64_t modal_applies_for_test() const { return modal_applies_; }      // (round 472: G / R / S applies of the held transform)
  uint64_t solves_after_tools_for_test() const { return solves_after_tools_; }  // (round 472: second solves, after a view's tools, that turned a bone)
  bool trail_at_for_test(uint64_t bone, int f, Vec3 &head) const { return trail_at(bone, f, head); }
  bool bake_keep_uvs_for_test(int mode) const { return mode == 1 ? bake_keep_uvs_textures_ : bake_keep_uvs_; }
  int meshmaps_settings_size_for_test() const { return meshmaps_settings_.size; }
  bool scatter_for_test() const { return scatter_; }                          // (task 0261)
  const std::vector<std::string> &report_lines_for_test() const { return report_lines_; }
  bool report_open_for_test() const { return dialog_ == Dialog::Report; }
  const std::string &report_copied_for_test() const { return report_copied_; }  // (task 0271)
  bool brush_ring_erasing_for_test() const { return brush_ring_erasing_; }    // (task 0269)
  void force_cpu_views_for_test(const std::string &why) { gpu_view_.reset(), gpu_view_tried_ = true, gpu_view_error_ = why, scene_cache_.key = game_cache_.key = 0; }  // (as a device change: the cached pictures were the card's)
  std::string cpu_badge_state_for_test() const { return strprintf("wanted %d, view %d, tried %d, opening %d, device %d", (int)gpu_view_wanted(), (int)(gpu_view_ != nullptr), (int)gpu_view_tried_, (int)gpu_view_opening_.valid(), viewport_device_); }
  Vec2 uv_pan_for_test() const { return uv_pan_; }                            // (task 0265)
  GameObject *edit_object_for_test() { return edit_object(); }                // (task 0266)
  float anim_frame_at_for_test(int x) const { return anim_frame_at(anim_.sheet, x, anim_.sheet_end); }  // (task 0267)
  bool uv_hand_for_test() const { return uv_hand_; }
  Recti uv_rect_for_test() const { return uv_rect_; }
  std::vector<std::string> scatter_source_choices_for_test() const { return scatter_source_choices(); }  // (task 0264)
  std::vector<std::string> scatter_mask_choices_for_test() { return scatter_mask_choices(); }
  const std::string &strokeobj_alpha_for_test() const { return strokeobj_alpha_; }
  const std::string &assets_dir_for_test() const { return assets_dir_; }
  const std::string &screenshots_dir_for_test() const { return screenshots_dir_; }  // (round 418)
  std::vector<std::string> material_asset_paths_for_test() { return material_asset_paths(); }  // (round 418)
  std::vector<MaterialPtr> scene_materials_for_test() { return scene_materials(); }  // (round 418)
  MaterialPtr material_by_name_for_test(const std::string &n) { return material_by_name(n); }  // (review 418)
  size_t strokeobj_cards_for_test();  // (task 0264; in strokes_tool.cpp, where Strokes is complete)
  SculptBrush &sculpt_brush_mut_for_test() { return sculpt_brush_; }          // (task 0261)
  bool scatter_masked_for_test(GameObject &g, Vec3 p, std::string &why) {
    const bool m = scatter_masked(g, p);
    why = scatter_mask_why_;
    return m;
  }
  const std::vector<Vec3> &paint_palette_for_test() const { return paint_palette_; }
  float paint_stamp_for_test(Vec2 local, Vec2 dir, uint32_t seed) {
    paint_dab_dir_ = dir, paint_stroke_seed_ = seed, paint_dir_known_ = true;
    paint_bristles_.clear();
    return paint_stamp(local);
  }
  bool bakelight_busy_for_test() const { return bakelight_ != nullptr; }
  std::string paint_canvas_state_for_test() const {
    return strprintf("paint %d 2d %d stroking %d/%d shown-is-surface %d active %d why '%s'", (int)paint_, (int)paint_2d_, (int)paint_stroking_, (int)paint_2d_stroking_, (int)(texture_selected_ && texture_selected_ == paint_surface_), (int)ui_.any_active(), paint_canvas_why_.c_str());
  }
  bool meshmaps_busy_for_test() const { return meshmaps_job_ != nullptr; }        // (task 0243)
  bool surface_busy_for_test() const { return surface_job_ != nullptr; }          // (task 0244)
  std::string resolve_asset_path_for_test(const std::string &rel) const { return resolve_asset_path(rel); }
  bool source_import_files_for_test(const SourceEntry &entry, ImportResult &result, bool publish, std::string &error);
  bool mesh_maps_stale_for_test(const GameObject *g) const { return mesh_maps_stale(g); }
  bool sculpt_dyntopo_for_test() const { return sculpt_dyntopo_; }  // (task 0242)
  bool sculpt_mode_for_test() const { return sculpt_; }
  const SculptBrush &sculpt_brush_for_test() const { return sculpt_brush_; }
  std::string prefs_text_for_test() const { return prefs_text_0190(); }
  bool quick_menu_open_for_test() const { return qm_.open; }
  int quick_menu_hot_for_test() const { return qm_.hot; }
  /* A slice of the Wheel (task 0230): a label, a palette entry's name or a console line ("" is Add to Selection), or a
   * ring of slices of its own. */
  struct WheelSlice {
    std::string label, entry;
    bool is_ring = false;  // (opens `ring` in place; a ring is never empty)
    std::vector<WheelSlice> ring;
  };
  std::string wheel_mode_for_test() const { return qm_.mode; }
  int wheel_window_for_test() const { return qm_.window; }
  int tool_for_test() const { return (int)tool_; }
  int focused_window_for_test() const { return (int)focused_; }  // (task 0255)
  /* A menu row right-clicked by its label (what ui::Context::favorite_request carries); the small menu's entry; its
   * items run (0 the favorites, 1 the wheel). */
  void right_click_row_for_test(const std::string &label) { ui_.favorite_request = label; }
  std::string command_ctx_for_test() const { return ui_.any_popup_open() ? command_ctx_ : std::string(); }
  void command_ctx_pick_for_test(int item, const std::string &panel = "") { command_ctx_run(item, panel); }
  std::string ui_file_text_for_test() { return ui_file_text(); }
  std::string panels_prefs_text_for_test() const { return panels_prefs_text(); }
  size_t user_actions_count_for_test() const { return user_actions_.size(); }
  bool capturing_for_test() const { return !capturing_binding_.empty(); }
  std::vector<std::string> wheel_set_labels_for_test(const char *set);  // (task 0260: a built-in set's slices, its rings unfolded)
  int wheel_set_max_ring_for_test(const char *set);
  static constexpr int kWheelMaxSlicesForTest = 8;
  std::vector<std::string> wheel_labels_for_test() {
    std::vector<std::string> out;
    for (const auto &s : quick_menu_slices()) out.push_back(s.first);
    return out;
  }
  std::string wheel_prefs_text_for_test() { return wheel_prefs_text(); }
  int sketch_view_kind_for_test() const { return sketch_view_.kind; }
  int sketch_guide_view_for_test() const { return sketch_guide_view_; }
  SceneCamera sketch_view_cam_for_test() const { return sketch_view_.cam; }
  bool sketch_flat_for_test() const { return sketch_.flat; }
  bool sketch_stroke_px_for_test(const SketchStroke &st, const SketchPoint &p, Vec2 &px) {
    sketch_bind_scene(scene_rect_, true);
    return sketch_stroke_px(scene_rect_, st, p, px);
  }
  bool sketch_stroke_px_for_pad_test(const SketchStroke &st, const SketchPoint &p, Vec2 &px) {  // (the Draw tab's pad, at Fit: its pixels are the screen's)
    sketch_view_ = sketch_views_[2];
    return sketch_stroke_px(sketch_view_.view, st, p, px);
  }
  bool sketch_place3d_for_test() const { return sketch_.place3d; }
  int sketch_solo_for_test() const { return sketch_solo_; }  // (task 0234)
  float sketch_view_cam_yaw_for_test() const { return sketch_view_.cam.yaw; }
  Recti nav_button_rect_for_test(int which) const { return nav_buttons_shown() ? nav_button_rect(scene_rect_, which) : Recti{}; }
  Recti view_gizmo_rect_for_test() const { return view_gizmo_rect(scene_rect_); }
  void overlays_off_gpu_for_test(bool on) { overlays_off_gpu_for_test_ = on; }  // (task 0192)
  void clear_selection_for_test() { clear_selection(); }
  int windowed_check(int frames, const std::string &out, const std::vector<std::string> &commands = {});  // (task 0193: Blendity --windowed-check)
  int startup_check();  // (task 0202: Blendity --startup-check - the first frame drawn, then quit)
  void card_present_for_test(bool on) { card_present_for_test_ = on; }  // (task 0193: headless frames as if the card presented them)
  bool card_frame_for_test(std::vector<uint32_t> &out);                // the frame the card would show (compose_read)
  size_t card_views_for_test() const { return card_views_.size(); }
  void card_slots_redrawn_for_test() {  // (every slot drawn by something else since: a cached card picture is gone)
    for (uint64_t &g : gpu_slot_gen_) g++;
  }
  const std::string &card_reason_for_test() const { return card_reason_; }
  void overlays_extra_for_test(std::function<void(Renderer3D &)> fn) { overlays_extra_for_test_ = std::move(fn); }
  uint64_t overlays_kept_for_test() const { return overlays_kept_; }  // (round 449)
  uint64_t overlay_key_for_test() const { return static_overlays_key(); }
  uint64_t instances_kept_for_test() const { return instances_kept_; }  // (round 458: GPU views whose instance array was kept)
  uint64_t instances_built_for_test() const { return instances_built_; }  // (round 458: ... and those that gathered it)
  /* Round 471: the items of a GPU view's gather whose instances were copied from the last frame's / made again, the
   * see-through lists copied, and the frames whose sorted see-through corners were the last frame's. */
  uint64_t instance_rows_kept_for_test() const { return instance_rows_kept_; }
  uint64_t instance_rows_built_for_test() const { return instance_rows_built_; }
  uint64_t see_lists_kept_for_test() const { return see_lists_kept_; }
  uint64_t see_frames_kept_for_test() const { return see_frames_kept_; }
  void instance_rows_off_for_test(bool off) { instance_rows_off_for_test_ = off; }  // (every gather whole: what a by-rows frame is compared with)
  size_t mesh_queue_for_test() const { return mesh_queue_; }            // (round 458: meshes waiting for the card, as of the last view frame)
  uint64_t mesh_uploaded_frame_bytes_for_test() const { return mesh_bytes_frame_max_; }  // (the most any frame sent)
  double mesh_drain_ms_for_test() const { return mesh_drain_ms_; }      // (the time from the first mesh left waiting until none was)
  void mesh_budget_for_test(size_t bytes, double ms = 4.0) { mesh_budget_ = bytes, mesh_budget_ms_ = ms; }
  bool texture_stream_busy_for_test() const { return texture_stream_busy(); }
  void gpu_evict_textures_for_test() {  // (round 458: the card's copies of the materials' textures gone, as if let go)
    if (!gpu_view_) return;
    card_ids_gen_++;  // (round 471: the rows' copies hold their ids)
    for (auto it = gpu_textures_.begin(); it != gpu_textures_.end();) {
      if (it->first == gpu_world_tex_) {  // (the sky's map stays: it isn't a material's)
        ++it;
        continue;
      }
      if (it->second.id >= 0) gpu_view_->remove_texture(it->second.id);
      it = gpu_textures_.erase(it);
    }
  }
  bool mesh_on_card_for_test(const RenderMesh &rm) const {
    const auto it = gpu_meshes_.find(&rm);
    return it != gpu_meshes_.end() && it->second.id >= 0;
  }
  uint64_t scene_render_hash_for_test() { return scene_render_hash(); }
  bool gizmo_dragging_for_test() const { return drag_ == Drag::Gizmo; }
  bool typed_axis_move_for_test(Vec3 axis, Vec3 &delta) { return typed_axis_move(axis, delta); }
  bool open_scene_for_test(const std::string &p) { return open_scene(p); }
  std::string draw_hint_label_for_test() const { return draw_hint_label_; }
  std::string redo_label_for_test() const { return redo_.empty() ? std::string() : redo_.back().label; }
  std::vector<std::string> palette_guide_steps_for_test(const std::string &layout);
  float edit_brush_radius_for_test() const { return edit_brush_radius(); }
  void set_render_image_for_test(const Image &img) {
    render_img_ = img;
    render_has_result_ = true;
  }
  bool in_main_dock_for_test(WindowKind k) { return dock_find(k) != nullptr; }
  bool in_window_dock_for_test(int id, WindowKind k) {  // (task 0232)
    EditorWindow *w = editor_window(id);
    if (!w || !w->dock) return false;
    std::vector<WindowKind> tabs;
    collect_dock_tabs(w->dock.get(), tabs);
    return std::find(tabs.begin(), tabs.end(), k) != tabs.end();
  }
  const SceneCamera *window_camera_for_test(int id) {
    EditorWindow *w = editor_window(id);
    return w && w->view ? &w->view->cam : nullptr;
  }
  uint64_t inspector_lock_for_test() const { return inspector_lock_; }
  size_t window_caches_for_test() const { return window_caches_.size(); }
  void queue_window_move_for_test(const WindowMove &m) { window_moves_.push_back(m); }
  int interaction_window_for_test() const { return interaction_window_; }
  Recti tab_rect_for_test(WindowKind k) const {  // (task 0235: the tab as last drawn; empty when hidden or in the overflow)
    auto it = tab_rects_.find(k);
    return it == tab_rects_.end() ? Recti{} : it->second;
  }
  std::string tab_label_for_test(WindowKind k) const {
    auto it = tab_label_of_.find(k);
    return it == tab_label_of_.end() ? std::string() : it->second;
  }
  std::vector<WindowKind> tab_overflow_for_test() const { return tab_overflow_; }
  std::vector<WindowKind> tab_hidden_for_test() const { return tab_hidden_; }
  void forget_opened_tabs_for_test() { opened_tabs_.clear(); }
  void set_focus_for_test(uint32_t focus) { focus_ = focus; }  // (task 0235: a raw dock string with a stage)
  std::string breadcrumb_for_test() const { return breadcrumb_text(); }
  int guide_uses_for_test(const std::string &name) const {
    auto it = guide_uses_.find(name);
    return it == guide_uses_.end() ? 0 : it->second;
  }
  bool layout_guide_hidden_for_test() const { return layout_guide_hidden(); }
  void set_guide_uses_for_test(const std::string &name, int sessions) { guide_uses_[name] = sessions; }
  std::string full_prefs_text_for_test() const { return hci_prefs_text(); }
  static bool component_fold_key(const std::string &key);  // (task 0235: a component section's key, not the Project tree's or a material's)
  int folded_components_for_test() const {
    int n = 0;
    for (const auto &kv : foldouts_) n += kv.second || kv.first.rfind("proj_", 0) == 0 ? 0 : 1;
    return n;
  }
  Recti dock_leaf_rect_for_test(WindowKind k) {
    DockNode *n = dock_find(k);
    return n ? n->rect : Recti{0, 0, 0, 0};
  }
  /* Live Link (task 0172): start on a port (0: any free one), stop; the link for tests. */
  bool capture_mansion(const std::string &directory);  // headless app only (1366)
  bool livelink_start(int port);
  void livelink_stop();
  livelink::Link *livelink_for_test() { return livelink_.get(); }
  /* Round 383: VR View on a given runtime (a test's stub), and the session. */
  bool vr_start_for_test(std::unique_ptr<xr::Runtime> rt, std::string &why);
  xr::Session *vr_for_test() { return vr_.get(); }
  Mat4 vr_stage_for_test() const { return vr_stage_.matrix(); }
  Mat4 vr_last_view_for_test() const { return vr_last_view_; }
  bool vr_sketch_for_test() const { return vr_sketch_; }
  GameObject *vr_sketch_object_for_test() { return vr_sk_obj_ ? scene_->find(vr_sk_obj_) : nullptr; }
  void vr_sketch_chunk_for_test(size_t verts) { vr_sk_chunk_ = verts; }
  bool vr_paint_for_test() const { return vr_paint_; }
  float vr_paint_radius_for_test() const { return vr_paint_radius_; }
  bool vr_paint_aimed_for_test() const { return vr_pt_aimed_; }
  std::string undo_label_for_test(size_t back) const { return back < undo_.size() ? undo_[undo_.size() - 1 - back].label : ""; }
  void paint_world_stroke_for_test(Vec3 hit, Vec3 axis, Vec3 right, Vec3 down, float radius) {  // (one stroke of one world dab, as VR's brush makes)
    if (!paint_begin_stroke_images()) return;
    paint_erase_ = paint_brush_.erase;
    paint_world_dab(hit, axis, right, down, radius, 1.0f);
    paint_end_stroke();
  }
  bool raycast_scene_for_test(const Ray &ray, Vec3 &hit) { return raycast_scene(ray, hit); }
  bool raycast_surface_for_test(const Ray &ray, Vec3 &hit, Vec3 &normal) { return raycast_surface(ray, hit, normal, {}); }  // (round 520)
  void collect_bake_scene_for_test(std::vector<BakeObject> &objects, std::vector<BakeLight> &lights) { collect_bake_scene(objects, lights); }
  void attach_lightmap_for_test(const GameObject &g, const Mesh &m, DrawItem &it) { attach_lightmap(g, m, it); }
  bool vr_tube_for_test() const { return vr_tube_; }
  int vr_colour_for_test() const { return vr_colour_; }
  float vr_brush_for_test() const { return vr_brush_; }
  size_t vr_stroke_points_for_test() const { return vr_sk_pts_.size(); }
  const xr::Stage &vr_stage_value_for_test() const { return vr_stage_; }
  bool vr_tape_for_test() const { return vr_tape_; }
  float vr_tape_length_for_test() const { return vr_tape_m_; }
  const xr::Arc &vr_arc_for_test() const { return vr_arc_; }
  bool vr_wants_frames_for_test() const { return wants_continuous_redraw(); }
  std::string livelink_discovery_path() const;  // (task 0274: ~/.blendity/livelink.json, beside the prefs)
  void livelink_autostart();
  const std::string &history_engine_for_test() const { return history_engine_path_; }
  bool livelink_autostart_pref_for_test() const { return livelink_autostart_; }
  bool bridge_job_running_for_test() const { return bridge_job_ != nullptr; }
  void bridge_job_for_test(const std::string &engine, ll125::BridgeAction action) {
    bridge_job_ = std::make_shared<BridgeJob>(engine, action);
    jobs_poll();
    bridge_job_.reset();
  }
  std::string bridges_dir_for_test() const { return bridges_dir(); }
  std::string find_blender_for_test(std::string &version) const { return find_blender(version); }
  void bridge_job_poll_for_test() { bridge_job_poll(); }
  const std::string &livelink_note_for_test() const { return livelink_note_; }
  const std::vector<int> &uv_slots_for_test() const { return uv_slots_; }
  /* How the UV Editor draws face `f` of `m`: 0 editable, 1 dimmed (another material), 2 not at all. */
  int uv_face_style_for_test(const Mesh &m, size_t f) const { return uv_slot_active(m, f) ? 0 : uv_hide_others_ ? 2 : 1; }
  /* Task 0180: PartField stood in for by `m` (the tests'). */
  void set_partfield_for_test(std::unique_ptr<partfield::Model> m) { partfield_ = std::move(m); }
  void step_frame_headless(std::vector<platform::Event> events = {});
  const Image &framebuffer() const { return fb_; }
  Scene &scene() { return *scene_; }
  const std::vector<uint64_t> &volume_selection() const { return selection_; }
  bool volume_editable() const { return !playing_ && !edit_mode_ && notice_context(nullptr).writable; }
  bool volume_auditioning() const;
  void toggle_volume_audition();
  uint64_t volume_revision() const { return notice_revision_; }
  void volume_commit(const std::string &label) {
    mark_changed(label);
    commit_undo();
  }
  /* Runs a console command (also used by --headless-screenshot and tests). */
  void command(const std::string &c) { run_console_command(c); }
  Recti scene_view_rect() const { return scene_rect_; }  // tests drive the Scene view with mouse events
  /* The headless Scene view's cached picture, before the UI draws toasts and other controls over it. */
  const Image *scene_layer_image_for_test() const {
    return scene_cache_.key != 0 && scene_cache_.card_slot < 0 ? &scene_cache_.img : nullptr;
  }
  Recti game_rect_for_test() const { return game_rect_; }
  Recti cam_preview_rect_for_test() const { return cam_preview_rect_; }
  /* Tests: select an object, and record a change they made to the scene directly as one undo step. */
  void select_object(uint64_t id) { select(id); }
  void select_object_add(uint64_t id) { select(id, SEL_ADD); }  // Ctrl+click: the last one added is active
  bool origin_editing() const { return origin_edit_; }
  bool pivot_is_center() const { return pivot_center_; }
  /* Tests: where a world point is in the window (after a frame has drawn the Scene view). */
  bool project_to_window(Vec3 w, int &x, int &y) {
    Vec2 s;
    float z;
    if (!scene_r3d_.project(w, s, z)) return false;
    x = scene_rect_.x + (int)std::lround(s.x);
    y = scene_rect_.y + (int)std::lround(s.y);
    return true;
  }
  float scene_fov() const { return cam_.fov; }
  Vec3 scene_eye() const { return cam_.position(); }
  /* Tests: the last F12 render's pixels (the Render window's image). */
  const Image &render_image_for_test() const { return render_img_; }
  const std::vector<float> &render_linear_for_test() const { return render_linear_; }  // (the finished render's light, 3 floats a pixel)
  bool rendering_for_test() const { return rendering_; }
  /* Task 0181: the Editing window's document and the picture it shows (0xAARRGGBB, the result; the split's
   * before is the source's). */
  edit::Doc &edit_doc_for_test() { return edit_doc_; }
  bool set_layer_field_for_test(TextureLayer &l, const std::string &f, const std::string &v) { return set_layer_field(l, f, v); }
  const std::vector<uint32_t> &edit_display_for_test() const { return edit_after_px_; }
  const std::vector<uint32_t> &edit_before_for_test() const { return edit_before_px_; }
  const std::vector<float> &edit_mask_weights_for_test() const { return edit_mask_weights_; }  // (task 0182: what Show drew)
  float edit_split_for_test() const { return edit_split_; }
  bool write_render_file_for_test(const std::string &base, std::string *written) { return write_render_file(base, written); }
  std::string export_model_for_test(const ExportOptions &o, const std::string &path) { return export_model(o, path); }
  void mark_changed_for_test(const std::string &label) { mark_changed(label); }  // a test's direct edit as an undo step
  void composite_render_card_for_test(Image &img, float frame) { composite_render_card(img, frame); }  // (round 364)
  bool seq_audio_for_test(double &pos, bool &active);  // (round 365: false before any sound played)
  void seq_audio_pull_for_test(float *out, size_t frames);
  void seq_audio_tick_for_test() { seq_audio_tick(); }
  void offer_video_libraries_for_test(const std::string &dir) {  // (round 366)
    ranim_.dir = dir;
    offer_video_libraries();
  }
  bool full_build_installed_for_test() const { return full_build_installed(); }
  const std::vector<int> &points_selected_for_test() const { return pt_sel_; }
  GameObject *active_object_for_test() const { return active_object(); }
  std::vector<uint8_t> &vert_sel_for_test() { return vert_sel_; }
  std::vector<uint8_t> &face_sel_for_test() { return face_sel_; }
  EditElement elem_for_test() const { return elem_; }
  bool weight_paint_for_test() const { return weight_paint_; }
  void console_history_push_for_test(const std::string &c) { console_history_.push_back(c); }  // (task 0260)
  void console_recall_for_test(int dir) { console_recall(dir); }
  const std::string &console_input_for_test() const { return console_input_; }
  std::vector<std::string> command_suggestions_for_test(const std::string &c) { return command_suggestions(c); }
  int wp_effective_mode_for_test(bool ctrl, bool eraser) const { return wp_effective_mode(ctrl, eraser); }  // (task 0259)
  void wp_brush_mode_for_test(int m) { wp_brush_.mode = m; }
  void skin_pick_root_for_test(uint64_t id) { skin_pick_root_ = id; }
  std::vector<std::string> skeleton_roots_for_test() {
    std::vector<std::string> names;
    for (GameObject *r : skeleton_roots()) names.push_back(r->name);
    return names;
  }
  bool sculpt_for_test() const { return sculpt_; }  // (task 0236)
  const std::vector<uint32_t> &sculpt_last_ids_for_test() const { return sculpt_last_ids_; }
  Vec3 sculpt_last_hit_for_test() const { return sculpt_last_hit_; }
  float sculpt_last_radius_for_test() const { return sculpt_last_radius_; }
  bool sculpt_hit_for_test(float x, float y, Vec3 &world, float &dist) { return sculpt_hit(scene_rect_, x, y, world, dist); }
  /* Round 562 (task 0544): the pixel's ray against the sculpted mesh - through the face grid, or every face (`brute`) -
   * as an object-space distance, -1 off the mesh; the grid used from `faces` faces up (a test's small mesh through it);
   * the Scene view's depth plane scaled by up to `rel` either way, pixel by pixel (what a rasterizer's rounding does). */
  float sculpt_ray_for_test(float x, float y, bool brute);
  void sculpt_ray_grid_from_for_test(size_t faces) { sculpt_ray_grid_from_ = faces, sculpt_ray_.uid = 0; }
  size_t sculpt_ray_builds_for_test() const { return sculpt_ray_.builds; }
  size_t sculpt_ray_entries_for_test() const { return sculpt_ray_.entries; }
  void noise_scene_depth_for_test(float rel, uint32_t seed);
  size_t sculpt_last_gathered_for_test() const { return sculpt_last_gathered_; }
  size_t sculpt_dabs_for_test() const { return sculpt_dab_px_.size(); }  // (task 0237)
  const std::vector<Vec3> *sculpt_colors_for_test(const Mesh &m) { return sculpt_colors(m, m.render_mesh(), Vec3(0.8f)); }  // (task 0238)
  
  size_t sculpt_undo_snapshots_for_test() const {  // (the steps that hold a scene, not a delta)
    size_t n = 0;
    for (const UndoState &s : undo_) n += s.scene ? 1 : 0;
    return n;
  }
  int sculpt_brush_kind_for_test() const { return sculpt_brush_.kind; }
  /* Round 540: the per-brush banks (brush_slots.cpp). */
  BrushBank &sculpt_bank_for_test() { return sculpt_bank_; }
  BrushBank &weight_bank_for_test() { return wp_bank_; }
  BrushBank &paint_bank_for_test() { return paint_bank_; }
  void brush_banks_sync_for_test() { brush_banks_sync(); }
  std::string brushes_path_for_test() const { return brushes_path(); }
  std::string brushes_text_for_test() { return brushes_text(); }
  void brushes_load_text_for_test(const std::string &s) { brushes_load_text(s); }
  float paint_last_dab_hardness_for_test() const { return paint_last_dab_hardness_; }
  float paint_spacing_for_test(float pressure) { return paint_spacing_now(pressure); }
  const std::vector<Vec2> &sculpt_dab_px_for_test() const { return sculpt_dab_px_; }
  Shading shading_for_test() const { return shading_; }
  WeightBrush &wp_brush_for_test() { return wp_brush_; }
  VertexBrush &vp_brush_for_test() { return vp_brush_; }  // (task 0525)
  bool vertex_paint_for_test() const { return vertex_paint_; }
  /* Task 0537: the Scene view's last card frame as it was handed over (instances, the colour buffer, the see-through
   * corners), copied only while on - so tests pin the packings (toon5.y's sign, SeeCorner's halves). */
  struct GpuFrameSnapshot {
    std::vector<gpu::RasterInstance> instances;
    std::vector<float> vertex_colors;
    std::vector<gpu::SeeCorner> see_through;
  };
  void set_gpu_frame_snapshot_for_test(bool on) { gpu_frame_snapshot_on_ = on; }
  const GpuFrameSnapshot &gpu_frame_snapshot_for_test() const { return gpu_frame_snapshot_; }
  bool bake_object_textures_for_test(int size) { return bake_object_textures(size); }
  void set_background_gpu_open_for_test(bool on) {
    cam_preview_pt_.set_background_gpu_open(on);
    final_pt_.set_background_gpu_open(on);
  }
  std::string cam_preview_device_for_test() const { return cam_preview_pt_.device_summary(); }
  double next_wakeup_for_test() const { return ui_.next_wakeup; }
  bool cam_preview_done_for_test() const { return cam_preview_done_; }
  /* Baked lighting (task 0012). */
  bool baking_for_test() const { return baking_; }
  bool linked_lighting_transfer(uint64_t owner) const;
  const LightingData &lighting_data_for_test() const { return lighting_data_; }
  LightingData &lighting_data_mut_for_test() { lighting_gen_++; return lighting_data_; }  // (round 454: a test drops a mask page)
  bool lighting_out_of_date_for_test() { return lighting_out_of_date(); }
  bool live_gi_needed_for_test(std::string *why = nullptr) { return live_gi_needed(why); }
  uint64_t vgi_updates_for_test() const { return vgi_updates_; }
  const RealtimeLightmaps &realtime_lightmaps_for_test(bool game) const { return vgi_[game ? 1 : 0].rtlm; }
  const RasterStats &game_stats_for_test() const { return game_stats_; }
  bool realtime_lightmaps_busy_for_test() const { return rtlm_busy_; }
  const std::string &gi_gpu_name_for_test() const { return gi_gpu_name_; }
  const Lightmapper &baker_for_test() const { return baker_; }
  bool lighting_update_pending_for_test() const { return lighting_update_requested_; }
  const LightingData &preview_data_for_test() const { return preview_data_; }
  int preview_samples_for_test() const { return preview_samples_; }
  bool preview_running_for_test() const { return preview_running_; }
  const Lightmapper &preview_baker_for_test() const { return preview_baker_; }
  bool frozen_out_of_date_for_test() { return frozen_out_of_date(); }
  void preview_like_window_for_test(bool on) { preview_like_window_ = on; }
  /* Probe samples shared by 2 x 2 pixels (on) or taken at every pixel (off, the reference); the views
   * render again. */
  void set_probe_quad_reuse_for_test(bool on) {
    probe_quad_reuse_ = on;
    scene_cache_.key = game_cache_.key = 0;
  }
  std::string lighting_dir_for_test() const { return lighting_dir(); }
  /* Voxel GI (task 0013). */
  const VoxelGrid &voxel_grid_for_test() const { return vgi_[vgi_last_].grid; }
  const Rsm &rsm_for_test() const { return vgi_[vgi_last_].rsm; }
  uint64_t voxelized_for_test() const { return vgi_[0].voxelized + vgi_[1].voxelized; }
  uint64_t rsm_renders_for_test() const { return vgi_[0].rsm_renders + vgi_[1].rsm_renders; }
  /* Probe volumes (task 0014). */
  uint64_t linked_reflection_generation() const { return reflection_probe_gen_; }
  const auto &linked_volumes() const { return linked_volumes_; }
  const auto &linked_reflections() const { return linked_reflections_; }
  const auto &linked_groups() const { return linked_groups_; }
  uint64_t linked_probe_key(bool reflection) { return lightmap_scene_key(reflection); }
  const ProbeVolumeData &probes_for_test() const { return probes_; }
  const std::array<float, 3> &probe_window_for_test() const { return probe_window_; }
  std::vector<Vec3> probe_group_points_for_test() { return probe_group_points(); }  // (round 455)
  std::map<uint64_t, LightVolumeSH> &light_volume_bakes_for_test() { return light_volume_bakes_; }  // (round 398)
  const LightVolumeFrame *light_volume_frame_for_test() { return light_volume_frame(); }  // (round 443)
  struct PlanarStats {
    int captures = 0, max_edge = 0;
    size_t pixels = 0, peak_target_bytes = 0;
    double ms = 0;
  };
  const PlanarStats &planar_stats_for_test(bool game) const { return planar_stats_[game ? 1 : 0]; }
  void planar_view_for_test(RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, bool game) {
    Renderer3D r;
    render_deferred(r, rt, v, p, eye, game, true, nullptr);
  }
  void refresh_probe_for_test(uint64_t id) { bake_start(id); }
  std::map<uint64_t, ReflectionProbeBake> &reflection_probe_bakes_for_test() { return reflection_probe_bakes_; }  // (round 401)
  LightingEnv make_lighting_for_test(bool render = false) { return make_lighting(cam_.position(), true, true, render); }
  bool unity_lights_gamma() const { return scene_->unity.gamma_lights(); }  // (re-check 401: one rule for the views and the bakes)
  void reflection_probe_bakes_changed() { linked_reflections_.clear(); reflection_probe_gen_++, reflection_probe_bakes_dirty_ = true, reflection_probe_maps_.clear(), build_reflection_probe_maps(); }
  /* Round 428: a bake's probes landed with the maps its worker made; only the others' are built here. */
  void land_reflection_probe_maps(std::map<uint64_t, TexturePtr> &maps) {
    reflection_probe_gen_++, reflection_probe_bakes_dirty_ = true;  // (only the landed probes' maps replaced: the others keep theirs - review 428)
    for (auto &[id, map] : maps) {
      const auto b = reflection_probe_bakes_.find(id);
      if (b != reflection_probe_bakes_.end() && map) reflection_probe_maps_[id] = {&b->second, std::move(map)};
    }
    build_reflection_probe_maps();
  }
  void build_reflection_probe_maps();  // (review 401: the renderers' maps made when the bakes arrive, not on the next frame)
  const Environment &env_for_test() const { return env_; }
  void light_volume_bakes_changed_for_test() { lv_bake_gen_++; }
  bool wants_continuous_redraw_for_test() const { return wants_continuous_redraw(); }
  bool frame_asked_for_another_for_test() const { return ui_.redraw || wants_continuous_redraw(); }  // (round 468: the frame that just ran wants one more)
  bool probe_volume_box_for_test(AABB &out) { return probe_volume_box(out); }
  bool probe_live_ready_for_test() const { return probe_live_ready_; }
  size_t probe_live_left_for_test() const { return probe_live_left_; }
  /* The last frame's profile, and every frame's added up (subtract two to measure a stretch). */
  const FrameProfile &frame_profile() const { return prof_last_; }
  const FrameProfile &frame_profile_totals() const { return prof_total_; }
  /* Verify mode (also BLENDITY_RENDER_CACHE_VERIFY=1): a view whose cached picture would be reused is
   * rendered anyway and compared; a difference counts in cache_mismatches and is logged. */
  void set_render_cache_verify(bool on) { cache_verify_ = on; }
  /* Stale pictures verify mode found, in every editor of this process (the test runner checks it). */
  static uint64_t render_cache_mismatches_all();
  static void note_render_cache_mismatch();
  /* Tests: the Scene view's depth at a window pixel (1 = nothing), as the tools read it. */
  float scene_depth_for_test(int wx, int wy) const { return scene_rt_.depth_at(wx - scene_rect_.x, wy - scene_rect_.y); }
  uint32_t scene_id_for_test(int vx, int vy) const { return scene_rt_.id_at(vx, vy); }  // (view pixels; task 0236)
  /* Tests: the piloted camera's frame in the Scene view (empty when not piloting). */
  /* Tests: where the Game view's camera frame (the guides' frame) was last drawn. */
  Recti game_guides_frame_for_test() const { return game_guides_frame_; }
  bool window_docked_for_test(WindowKind k) { return dock_find(k) != nullptr; }
  int lesson_for_test() const { return lesson_; }
  /* Tests: the Guides button ("button") and its menu's rows by label, as last drawn. */
  Recti game_guides_rect_for_test(const std::string &key) const {
    auto it = game_guides_rects_.find(key);
    return it == game_guides_rects_.end() ? Recti{0, 0, 0, 0} : it->second;
  }
  /* Tests: the Scene view's Overlays button ("button") and its menu's rows by label (task 0146). */
  Recti overlay_rect_for_test(const std::string &key) const {
    auto it = overlay_rects_.find(key);
    return it == overlay_rects_.end() ? Recti{0, 0, 0, 0} : it->second;
  }
  bool overlay_shown_for_test(const std::string &key);
  /* Tests: an Inspector foldout's state by its key ("grp_Toon" for a group, task 0145); false when never drawn. */
  bool foldout_open_for_test(const std::string &key) const {
    auto it = foldouts_.find(key);
    return it != foldouts_.end() && it->second;
  }
  Recti pilot_frame() const {
    GameObject *g = pilot_cam_ ? scene_->find(pilot_cam_) : nullptr;
    const Camera *c = g ? g->get<Camera>() : nullptr;
    return c ? pilot_frame_rect(scene_rect_, *c) : Recti{0, 0, 0, 0};
  }
  GameObject *selected_object() const { return active_object(); }
  void commit_change(const std::string &what) { mark_changed(what); }
  size_t pickable_materials_for_test(GameObject *g) { return pickable_materials(g).size(); }
  uint64_t render_hash_for_test() { return scene_render_hash(); }
  uint64_t puppet_selected_for_test() const { return puppet_.selected; }  // (round 346)
  bool puppet_control_selected_for_test() const { return puppet_control_selected(); }
  size_t selection_size_for_test() const { return selection_.size(); }
  void frame_selected_for_test() {  // (Frame Selected, its camera move finished: the console's focus is a camera's depth of field)
    frame_selected();
    cam_.update(clock_now() + 10.0);
  }
  Camera *main_camera_for_test(GameObject **owner = nullptr) { return main_camera(*scene_, owner); }  // (round 343)
  void render_animation_pose_for_test(int first, int frame) { render_animation_pose(first, frame); }  // (round 340)
  void set_key_for_test() { anim_key_all(); }
  Vec3 camera_flatten_pivot_for_test(const GameObject &owner) {
    flatten_pivots_.clear();
    const CameraFlatten *cf = owner.get<CameraFlatten>();
    return cf ? camera_flatten_pivot(owner, *cf) : owner.world_position();
  }
  uint64_t render_hash_uncached_for_test() { return scene_render_hash(false); }  // from scratch, no memo (ADR 0015)
  void set_scene_hash_check_every_for_test(int n) { scene_hash_check_every_ = std::max(1, n); }
  uint64_t scene_hash_misses_for_test() const { return scene_hash_misses_; }
  uint64_t walks_skipped_for_test() const { return walks_skipped_; }
  uint64_t render_prefetches_for_test() const { return render_prefetches_; }
  std::string perf_mark_for_test(const std::string &name) { return perf_mark(name); }
  uint64_t scene_hash_reuses_for_test() const { return prof_.scene_hash_reuses; }
  void next_hash_frame_for_test() { hash_frame_++; }
  bool scene_hash_volatile_for_test() const { return scene_hash_volatile(); }
  const RasterStats &scene_stats_for_test() const { return scene_stats_; }
  /* The Textures window last frame: "new", "size", "assign", "output", "add_layer", "layer<i>", "thumb:<name>". */
  Recti confirm_rect_for_test(const std::string &id) const {
    auto it = confirm_rects_.find(id);
    return it == confirm_rects_.end() ? Recti{0, 0, 0, 0} : it->second;
  }
  Recti texture_ui_rect_for_test(const std::string &key) const {
    auto it = texture_ui_rects_.find(key);
    return it == texture_ui_rects_.end() ? Recti{0, 0, 0, 0} : it->second;
  }
  ProceduralTexturePtr texture_selected_for_test() const { return texture_selected_; }
  void set_material_search_for_test(const std::string &s) { material_search_ = s; }
  void set_material_ref_for_test(Material *m, const std::string &field, const MaterialPtr &picked) { set_material_ref(m, field, picked); }
  const std::string &render_gpu_error_for_test() const { return final_pt_.gpu_error(); }
  std::string render_device_for_test() const { return final_pt_.device_summary(); }
  const std::string &material_search_for_test() const { return material_search_; }
  ProceduralTexturePtr new_texture_asset_for_test(const std::string &preset) { return new_texture_asset(preset); }
  std::string dock_serialize_for_test() { return dock_serialize(dock_.get()); }
  std::string dock_parse_roundtrip_for_test(const std::string &s) {
    size_t pos = 0;
    auto n = dock_parse(s, pos);
    return n ? dock_serialize(n.get()) : std::string();
  }
  void select_texture_for_test(const ProceduralTexturePtr &t) { texture_selected_ = t; }
  int texture_preview_size_for_test() const { return texture_preview_size_; }
  bool scene_drawn_for_test() const { return scene_drawn_; }
  /* Moves a window into the largest area, split (zone 1 left, 2 right, 3 top, 4 bottom; 0 a tab). */
  void dock_split_for_test(WindowKind k, int zone) { dock_move(k, dock_largest_leaf(), zone); }
  void assign_texture_asset_for_test(const std::string &asset) { assign_texture_asset_to_selection(asset); }
  std::string export_for_test(const ExportOptions &o, const std::string &path) { return export_model(o, path); }
  GameObject *main_camera_owner_for_test() {
    GameObject *o = nullptr;
    main_camera(*scene_, &o);
    return o;
  }
  void select_project_file_for_test(const std::string &p) { project_selected_ = p; }
  void select_project_files_for_test(const std::vector<std::string> &paths) {  // several, as Ctrl-clicks leave them (no object selected)
    project_multi_.items = paths;
    project_selected_ = paths.empty() ? std::string() : paths.back();
    clear_selection();
  }
  bool uv_gizmo_for_test(Vec2 &centre, float &arm) const {
    if (!uv_gizmo_valid_) return false;
    centre = uv_gizmo_centre_;
    arm = uv_gizmo_arm_;
    return true;
  }
  Recti combo_rect_for_test(const char *name) const { return ui_.combo_rect(ui_.id(name)); }
  size_t popup_count_for_test() const { return ui_.popup_count(); }
  bool run_action_for_test(const std::string &id) { return run_action(id); }  // (a keymap action, as its shortcut runs it)
  void set_seq_hovered_for_test(bool on) { seq_hovered_ = on; }  // (round 391: the Sequencer under the pointer)
  void seq_select_for_test(const std::string &name) { seqr_.selected_name = name; }
  /* Round 369 (unity_package_ui.cpp): Import Unity Package, unpacked on a worker (at once in headless runs). */
  struct PackageJob {
    std::string path, project_root, into_rel, why;
    std::atomic<float> progress{0.0f};
    std::atomic<bool> cancel{false}, done{false};
    int counts[5] = {};  // models, textures, scripts and shaders, prefabs / scenes / materials, other
    int folders = 0;
    int gloss_measured = 0;  // (round 485: the textures measured for `.unity-stats`, and what that took on the worker)
    double gloss_ms = 0.0;
    std::vector<std::string> skipped;
    void run();
    void unpack();
    bool write_asset(const UnityAsset &a, const std::string &rel);
    std::string gloss_stats(const std::set<std::string> &gloss, const std::map<std::string, std::string> &rel_of);
    void finish(const std::string &failure);
  };
  bool import_unity_package(const std::string &path);
  bool import_unity_scene(const std::string &path, bool as_scene = false, std::vector<UnityDoc> *read = nullptr);  // (round 370: a .prefab or .unity file's objects; 395: as the scene)
  /* Round 395 (unity_model_ids_ui.cpp): a .unity opened as a new scene, and a model's part numbers asked of Unity. */
  void open_unity_scene_asked(const std::string &path);
  std::string unity_scene_path(const std::string &path) const;
  bool open_unity_scene(const std::string &path);
  struct UnityIdsJob {
    struct IdsFile {
      std::string from, meta, to;  // (the model, its .meta's text, its place in the scratch project)
    };
    std::atomic<int> code{-1000000};  // (running till then)
    std::string project, why;
    std::vector<IdsFile> files;
    int models = 0;
    void run(const std::string &unity);
  };
  std::shared_ptr<UnityIdsJob> unity_ids_job_;
  std::set<std::string> unity_ids_waiting_;  // (the models whose parts the last import's overrides named without numbers)
  bool unity_ids_auto_reopen_ = false;       // (e2e 407: the import started the numbering itself - open the scene again when it's done)
  uint64_t unity_ids_reopen_serial_ = 0;     // (the undo serial when it started: the scene must be as it was, else only the toast)
  std::string unity_ids_last_import_;
  /* Round 507: the last Unity import's parts in ms (read + parse, guid index, model reads, each pass of the build, the walks after) - the stress table's. */
  std::vector<std::pair<std::string, double>> unity_import_parts_;
  bool unity_import_index_reused_ = false;  // (round 507: the last import found the GUID index as it was and didn't walk Assets again)
  bool unity_ids_last_opened_ = false;  // (review 395: an opened scene is opened again, not imported on top of itself)
  std::string unity_editor_program() const;
  std::string unity_model_ids_path() const;
  void read_unity_model_ids(bool all, bool wait = false);
  void poll_unity_model_ids();
  /* Round 400 (unity_lighting_ui.cpp): Unity's baked lighting for the Unity scene this one came from. */
  struct UnityLightingJob {
    struct File {
      std::string from, meta, unity;  // (the package's file, its .meta's text, its path in Unity's project)
    };
    std::atomic<int> code{-1000000};  // (running till then)
    std::string project, why, scene, unity_scene, out;
    std::string quality;  // (round 454: the user's QualitySettings.asset, when known - copied into the scratch project)
    std::vector<File> files;
    void run(const std::string &unity);
  };
  std::shared_ptr<UnityLightingJob> unity_lighting_job_;
  std::string unity_lighting_scene_;  // (the .unity this scene was opened or imported from: Blendity's copy, absolute)
  uint64_t unity_lighting_under_ = 0;  // (its objects' root when imported; 0 when opened - its objects at the top)
  bool wants_directions() const;  // round 426
  bool lighting_from_unity_ = false;   // (the baked lighting shown is Unity's: Generate Lighting replaces it)
  void read_unity_lighting_cmd(bool wait);
  /* Round 451 (task 0427): `lighting save <dir>` - the shown lightmaps (Blendity's bake or Unity's) written as a bake's
   * folder is (LightingData.bin, Lightmap-N.hdr) plus objects.json: each entry's object id, hierarchy path and triangle
   * count, so tools/unity_compare.py can pair Blendity's pages with Unity's object by object. */
  void lighting_noise_command(const std::string &folder_a, const std::string &folder_b);  // (round 463: `lighting noise`)
  void save_shown_lighting(const std::string &dir, bool overwrite = false);  // (review 451: a relative folder is the project's; a bake there needs `overwrite`)
  /* Round 484 (task 0460, unity_material_report.cpp): two measuring verbs for tools/unity_materials.py. `unity materials
   * [all] [to "<file>"]`: what Blendity made of every material the scene's renderers wear (all: every .mat under Assets
   * too), as text. `unity mapstats [decoders] "<image>"... [to "<file>"]`: an image's size and channels as Blendity
   * decodes it as data, with `decoders` also through its own decoder alone (a script's: it decodes on the main thread).
   * Neither edits the scene (no undo step, no changed mark). Round 485: `unity materials all` loads the project's
   * .mat files, and one loaded for the first time may ask for its gloss map's mean - a headless run measures it and
   * reads that material again before the list is made, a window starts the job and lists what is there. */
  void unity_materials_command(const std::vector<std::string> &words);
  void unity_mapstats_command(const std::vector<std::string> &words);
  std::string unity_materials_text(bool all, size_t *count = nullptr, size_t *from_unity = nullptr);
  /* Round 485 (task 0461, ADR 0131; unity_gloss_ui.cpp): a Unity material's smoothness kept in a map comes in as the
   * map's mean alpha, which a package folder's `.unity-stats` holds. The unpack writes the table; for a package
   * unpacked before, the textures materials asked for (unity_gloss_wanted) are measured by this job - decoded on a
   * worker, landed on the main thread: the lines written, and the materials that asked - no others - read again.
   * `unity rematerials` (Assets > Reimport Unity Materials) loads every .mat, reads the Unity ones again and starts
   * the job for what is missing; it returns how many materials changed at once. */
  struct GlossJob {
    struct Item {
      std::string guid, path, table;  // (the texture's GUID, its file, its package's folder - "" when it has none)
      std::map<std::string, float> materials;  // requesting .mat path and its original provisional roughness; main thread only
      float mean[4] = {0.0f, 0.0f, 0.0f, 0.0f};
      int width = 0, height = 0;
      uint64_t bytes = 0;
      bool ok = false;
    };
    std::vector<Item> items;
    std::atomic<float> progress{0.0f};
    std::atomic<bool> cancel{false}, done{false};
    double ms = 0.0;  // (what the decoding took, said when the job lands; written before `done`)
    void run();
  };
  void poll_unity_gloss();
  void land_unity_gloss();
  size_t unity_rematerials();
  /* The Unity materials the library holds under `under` ("" - all) read
   * again from their files, in place; the copies the undo and redo states, the last committed state and the scene Stop
   * brings back keep of them take the new reading too - reading a file again is not an edit, and neither an Undo back
   * past this moment nor a Stop may bring the old reading back. How many changed. */
  size_t reread_unity_materials(const std::string &under = std::string());
  size_t apply_measured_unity_gloss(const std::map<std::string, std::map<std::string, float>> &requests);
  void visit_material_states(const std::function<void(Material &)> &visit, bool include_local = false);
  bool unity_gloss_running_for_test() const { return gloss_job_ != nullptr; }
  /* A job as a worker left it - cancelled part way, say - landed on this thread: a headless editor runs its own jobs
   * to their end before anything can cancel them. */
  void land_unity_gloss_for_test(std::shared_ptr<GlossJob> job) {
    gloss_job_ = std::move(job);
    land_unity_gloss();
  }
  bool unity_gloss_failed_for_test(const std::string &guid) const { return gloss_failed_.count(guid) != 0; }  // (a texture that could not be measured: not asked for again)
  void poll_unity_lighting();
  bool apply_unity_lighting(const std::string &file);
  void unity_subtractive_modes(LightingData &ld) const;  // (round 444)
  void unity_shadowmasks(const UnityLighting &u, const GameObject *under, const std::vector<bool> &page_ok, LightingData &ld);  // (round 454)
  void apply_unity_post_processing(const std::vector<UnityDoc> &docs, UnityImport &ctx);  // (round 401)
  int apply_unity_reflection_probes(const UnityLighting &u, const GameObject *under);  // (round 401)
  void lighting_reset_for(const char *why);
  bool export_unity_package(const std::string &folder, const std::string &out = "");  // (round 372: the way back)
  std::map<std::string, std::vector<UnityEdit>> unity_edits(const std::string &folder_rel, int &nested, int &copies);
  void export_package_of_selection();
  bool import_godot_scene(const std::string &path);  // (round 373: a .tscn's nodes)
  /* Round 374 (snapshot_ui.cpp): Send to Blendity's snapshots, .blend files through Blender, the inbox. */
  bool import_snapshot(const std::string &folder_or_json);
  bool import_blend(const std::string &path);
  void blend_job_poll();
  void poll_snapshot_inbox(bool now);
  std::string snapshot_inbox() const;
  void blender_path_command(const std::string &exe);
  struct BlendJob {
    std::string blend, out;  // (set before the thread starts)
    std::atomic<bool> done{false}, ok{false};
    std::string message;  // (written before `done`)
  };
  std::shared_ptr<BlendJob> blend_job_;
  static void run_blend_job(BlendJob &job, const std::string &blender, const std::string &script);
  std::string blender_path_;  // (prefs blender_path=: "" finds it)
  double inbox_checked_ = -100.0;
  std::set<std::string> inbox_tried_;
  bool export_godot_scene(const std::string &out = "");  // (round 373: the selection's .tscn with its edits)
  std::vector<GodotEdit> godot_edits(const std::string &file, bool format4, int &copies);
  /* Round 372 (unity_export_ui.cpp): the export on a worker, a file at a time. */
  struct UnityExportItem {
    std::string abs, guid, pathname, meta;
    bool folder = false;
    std::vector<UnityEdit> edits;
  };
  struct ExportJob {
    std::vector<UnityExportItem> items;
    std::string out, folder, why, empty_message;
    std::function<void()> walk_folder;  // (round 507: the folder walk, run first on the worker; owns copies of what it reads)
    double call_ms = 0.0;  // (round 507: what the call that made the job blocked for, before the worker started)
    std::atomic<float> progress{0.0f};
    std::atomic<bool> cancel{false}, done{false};
    int written = 0, fresh = 0, lines = 0, nested = 0, copies = 0, converted = 0, dropped_tracks = 0, zeroed_axes = 0;  // (converted, dropped_tracks, zeroed_axes: round 407's clips)
    std::vector<std::string> skipped;
    void run();
    void finish(const std::string &failure);
  };
  const ExportJob *last_export_for_test() const { return export_last_.get(); }
  const std::vector<std::pair<std::string, double>> &unity_import_parts_for_test() const { return unity_import_parts_; }  // (round 507)
  bool unity_import_index_reused_for_test() const { return unity_import_index_reused_; }
  void import_package_dialog();
  const PackageJob *last_package_for_test() const { return pkg_last_.get(); }
  /* Round 485: a package "still unpacking" for a test, which has no worker to wait on (a headless import runs to its
   * end at once): the job stands in for one until the test sets its `done`, and the next frame lands it. */
  void set_package_job_for_test(std::shared_ptr<PackageJob> job) { pkg_job_ = std::move(job); }
  std::vector<GameObject *> selected_objects_for_test() const { return selected_objects(false); }
  bool scene_planes_deferred_for_test() const { return scene_planes_slot_ >= 0; }
  Recti top_popup_rect_for_test() const { return ui_.top_popup_rect(); }
  bool dialog_open_for_test() const { return dialog_ != Dialog::None; }
  bool transform_active_for_test() const { return xf_.active; }  // a G / R / S is running
  size_t overlap_vert_pairs_for_test() { overlap_refresh(); return overlap_.verts.size(); }
  size_t overlap_edge_pairs_for_test() { overlap_refresh(); return overlap_.edges.size(); }
  bool modal_active_for_test() const { return modal_.active; }
  int last_op_segments_for_test() const { return last_op_.segments; }
  float last_op_profile_for_test() const { return last_op_.profile; }
  float last_op_amount_for_test() const { return last_op_.amount; }
  std::string last_op_name_for_test() const { return last_op_.op; }
  Vec3 last_op_size_for_test() const { return last_op_.size; }
  void set_last_op_size_for_test(Vec3 s) { last_op_.size = s; run_last_op(false); }  // (F9's fields, task 0225)
  float sketch_layer_fade_for_test(int layer) const { return sketch_layer_fade(scene_->sketch.layer_at(layer)); }
  int sketch_guide_kind_for_test() const { return sketch_.guide; }
  Vec2 sketch_ruler_for_test(int i) const { return sketch_.ruler[i]; }
  float sketch_ellipse_rx_for_test() const { return sketch_.ell_rx; }
  bool last_op_valid_for_test() { return last_op_valid(); }
  Recti last_op_rect_for_test() const { return last_op_rect_; }    // (round 560: the F9 panels where they drew)
  Recti obj_last_rect_for_test() const { return obj_last_rect_; }
  void planes_always_for_test(bool on) { planes_always_ = on; }
  /* Task 0096: Viewport Device (0 Auto, 1 CPU, 2 GPU) and why the last view the GPU was wanted for drew on the CPU. */
  void viewport_device_for_test(int d) { set_viewport_device(d); }
  void scene_cache_reset_for_test() { scene_cache_.key = game_cache_.key = 0; }  // (round 411: the views drawn again next frame, as --windowed-check does)
  void defer_for_test(std::function<void()> fn) { defer(std::move(fn)); }
  const FrameProfile &frame_profile_last_for_test() const { return prof_last_; }
  void overlap_background_from_for_test(size_t n) { overlap_background_from_ = n; }
  void overlap_worker_delay_for_test(int ms) { overlap_worker_delay_ms_ = ms; }  // (the worker sleeps first: seen pending)
  void overlap_worker_gate_for_test(std::shared_future<void> gate) { overlap_worker_gate_ = std::move(gate); }
  void overlap_budget_for_test(double ms) { overlap_budget_ms_ = ms; }  // (a huge one: every check below the size on the main thread)
  void overlap_cpu_budget_for_test(int cpus) { overlap_cpu_budget_override_ = cpus; }
  void overlap_learn_rate_for_test(size_t verts, double ms) { overlap_learn_rate(verts, ms); }
  void overlap_forget_for_test() {  // (no answer known: the next check is a full one, as for a mesh never checked)
    overlap_known_.clear();
    overlap_ = {};
    overlap_index_ = {};
    overlap_deferred_ = {};
    overlap_marker_cache_ = {};
  }
  bool overlap_pending_for_test() const { return overlap_pending(); }
  bool overlap_panel_drawn_for_test() const { return overlap_panel_drawn_; }
  const std::vector<std::pair<uint32_t, uint32_t>> &overlap_verts_for_test() const { return overlap_.verts; }
  const std::vector<std::pair<uint64_t, uint64_t>> &overlap_edges_for_test() const { return overlap_.edges; }
  void draw_overlap_overlay_for_test(Canvas &canvas, const Recti &view, bool force_fresh = false);
  size_t overlap_marker_hits_for_test() const { return (size_t)(prof_total_.overlap_marker_hits + prof_.overlap_marker_hits); }
  size_t overlap_marker_fallbacks_for_test() const { return (size_t)(prof_total_.overlap_marker_fallbacks + prof_.overlap_marker_fallbacks); }
  size_t overlap_marker_cache_bytes_for_test() const { return overlap_marker_cache_bytes(); }
  void gpu_view_drop_for_test() { gpu_view_drop(); }  // as a GPU error does: the card set aside, everything sent again
  RasterOptions &raster_options_for_test() { return raster_opt_; }
  /* The card's copy of a render mesh the views drew, read back (empty when it isn't there). */
  bool gpu_mesh_for_test(const RenderMesh &rm, std::vector<gpu::RasterVertex> &v, std::vector<uint32_t> &indices) {
    const auto it = gpu_meshes_.find(&rm);
    std::string err;
    return gpu_view_ && it != gpu_meshes_.end() && it->second.id >= 0 && gpu_view_->read_mesh(it->second.id, v, indices, &err);
  }
  gpu::Raster *gpu_raster_for_test() { return gpu_view_.get(); }  // (round 519: the card's skin counters, a skin's posed buffer)
  /* Round 519: the card's mesh id of the skin a skinned object was last drawn from - its most lately gathered stand-in (-1: that
   * one isn't on the card, or a moved rest has it posed on the CPU for now). */
  int skin_card_mesh_for_test(const GameObject *g) const {
    const auto s = skin_stands_.find((uint32_t)g->id);
    if (s == skin_stands_.end()) return -1;
    const SkinStand *last = nullptr;
    for (const auto &st : s->second.slots)
      if (!last || st->seen > last->seen) last = st.get();
    if (!last || last->moving > 0 || !last->mesh) return -1;
    const auto e = gpu_meshes_.find(last->mesh.get());
    return e != gpu_meshes_.end() ? e->second.id : -1;
  }
  /* Round 519: a skinned object's stand-ins, one a line (kind, last gather, gathers left on the CPU, the rest's serial). */
  std::string skin_stands_text_for_test(const GameObject *g) const {
    std::string out;
    const auto s = skin_stands_.find((uint32_t)g->id);
    if (s == skin_stands_.end()) return "no stand-ins";
    for (const auto &st : s->second.slots) {
      const auto e = st->mesh ? gpu_meshes_.find(st->mesh.get()) : gpu_meshes_.end();
      out += strprintf("[kind %d seen %llu moving %d moved %zu loose %d rest %llu card %d] ", st->kind, (unsigned long long)st->seen, st->moving, st->moved.size(), st->boxes_loose, (unsigned long long)st->rest_serial,
                       e != gpu_meshes_.end() ? e->second.id : -1);
    }
    return out + strprintf("(gather %llu)", (unsigned long long)skin_builds_);
  }
  /* Round 521: what the stand-in of `kind` (0 the Scene view's body, 2 its outline shell) holds for the card since it was last sent a rest:
   * the moved ranges, their vertices and the stand-in's render vertices. False without that stand-in. */
  bool skin_moved_for_test(const GameObject *g, int kind, size_t &ranges, size_t &vertices, size_t &total) const {
    const auto s = skin_stands_.find((uint32_t)g->id);
    if (s == skin_stands_.end()) return false;
    for (const auto &st : s->second.slots) {
      if (st->kind != kind || !st->mesh) continue;
      ranges = st->moved.size(), vertices = 0, total = st->mesh->positions.size();
      for (const auto &rg : st->moved) vertices += rg.second;
      return true;
    }
    return false;
  }
  /* Round 521 (review): the stand-in of `kind`'s weights (what the card's skin was made with), and the card mesh id it is drawn from (-1: none). */
  const gpu::SkinWeights *skin_weights_for_test(const GameObject *g, int kind) const {
    const auto s = skin_stands_.find((uint32_t)g->id);
    if (s == skin_stands_.end()) return nullptr;
    for (const auto &st : s->second.slots)
      if (st->kind == kind && st->mesh) return &st->weights;
    return nullptr;
  }
  int skin_card_id_for_test(const GameObject *g, int kind) const {
    const auto s = skin_stands_.find((uint32_t)g->id);
    if (s == skin_stands_.end()) return -1;
    for (const auto &st : s->second.slots) {
      if (st->kind != kind || !st->mesh) continue;
      const auto e = gpu_meshes_.find(st->mesh.get());
      return e != gpu_meshes_.end() ? e->second.id : -1;
    }
    return -1;
  }
  int viewport_device() const { return viewport_device_; }
  const std::string &gpu_view_reason() const { return gpu_view_reason_; }
  std::string gpu_view_status() const;
  std::string gpu_view_approximations() const;  // round 414 (ADR 0108): what the card drew differently from the CPU in the views it drew ("" none)
  void set_light_cull_for_test(bool on) { light_cull_off_for_test_ = !on; }  // round 415: the view's light cull off, to compare pictures
  void set_filters_on_card_for_test(bool on) { filters_off_card_for_test_ = !on; }  // round 416: the filters kept on the CPU, to compare pictures
  std::string window_device_status(bool card_present, int card_win, const std::string &card_reason) const;  // (task 0199)
  bool notice_cpu_fallback();  // (true: said now)
  bool notice_in_tests_ = false;
  bool windowed_check_ = false;  // (a measuring run: it leaves the preferences as they were)
  bool notice_cpu_fallback_for_test() {  // (headless runs say it too while testing it)
    notice_in_tests_ = true;
    const bool said = notice_cpu_fallback();
    notice_in_tests_ = false;
    return said;
  }
  std::string window_device_status_for_test(bool card_present, int card_win, const std::string &reason) const {
    return window_device_status(card_present, card_win, reason);
  }
  double gpu_view_open_ms() const { return gpu_view_open_ms_; }  // opening the GPU view took (device, pipelines, shaders)
  uint64_t gpu_submits_for_test() const { return gpu_view_ ? gpu_view_->submits() : 0; }  // task 0160: the card's submissions so far
  void gpu_split_readback_for_test(bool split) { gpu_split_readback_for_test_ = split; }  // the old render-then-read path
  MaterialPtr material_selected_for_test() const { return material_selected_; }
  void ask_delete_material_for_test(const MaterialPtr &m) { material_selected_ = material_delete_ = m; }
  bool material_delete_pending() const { return material_delete_ != nullptr || !material_delete_many_.empty(); }
  size_t materials_selected_for_test() const { return material_multi_.items.size(); }
  /* The fields whose values differ between `source` and any of `targets` that shows them (task 0147: the Inspector
   * draws those as a dash). Public for the tests. */
  std::set<std::string> mixed_material_fields(const Material *source, const std::vector<MaterialPtr> &targets);
  struct MixedCache {  // (the comparison reflects every target: once per change, not per frame)
    uint64_t key = 0;
    std::set<std::string> fields;
  } mixed_cache_;
  bool material_is_selected_for_test(const std::string &name) const {
    for (const MaterialPtr &m : material_multi_.items)
      if (m && m->name == name) return true;
    return false;
  }
  size_t textures_selected_for_test() const { return texture_multi_.items.size(); }
  void set_texture_search_for_test(const std::string &s) { texture_search_ = s; }
  size_t texture_count_shown_for_test();  // texture_window.cpp
  size_t project_selected_count_for_test() const { return project_multi_.items.size(); }
  void select_faces_for_test(const std::vector<size_t> &fs) {
    if (!edit_mesh_ptr()) return;
    face_sel_.assign((*edit_mesh_ptr())->face_count(), 0);
    for (size_t f : fs)
      if (f < face_sel_.size()) face_sel_[f] = 1;
    sync_vert_face_selection(true);
  }
  size_t guide_count_for_test() const { return scene_->guides.size(); }
  bool selection_frame_for_test(Quat &q) { return edit_selection_frame(q); }
  const GuideLine *last_guide_for_test() const { return scene_->guides.empty() ? nullptr : &scene_->guides.back(); }
  size_t draw_point_count() const { return draw_.active ? draw_.pts.size() : SIZE_MAX; }
  const std::vector<Vec3> &draw_points_for_test() const { return draw_.pts; }
  Recti window_rect_for_test(WindowKind k) const { return window_rects_.count(k) ? window_rects_.at(k) : Recti{0, 0, 0, 0}; }
  /* The Inspector's menu button for a section: a component's key is its type name + its index on
   * the object ("Rotator2"); a modifier's is "mod" + its index; a filter effect's "filter" + its
   * index, Add Filter's "add_filter"; an int field's "field:" + its recorded name ("field:E0 Width").
   * Empty if not drawn last frame. */
  Recti inspector_menu_rect_for_test(const std::string &key) const {
    auto it = inspector_menu_rects_.find(key);
    return it == inspector_menu_rects_.end() ? Recti{0, 0, 0, 0} : it->second;
  }
  const ui::Context &ui_for_test() const { return ui_; }
  std::string volume_mesh_note_for_test(const MaterialPtr &m) { return volume_mesh_note(m); }  // (round 331)
  int anim_property_state_for_test(GameObject *g, const std::string &property) { return anim_property_state(g, property); }  // (round 335: the diamond)
  void anim_key_property_for_test(GameObject *g, const std::string &property, int axes) { anim_key_property(g, property, axes); }
  void anim_unkey_property_for_test(GameObject *g, const std::string &property, int axes) { anim_unkey_property(g, property, axes); }
  /* Round 334: the items the Game view would draw from this camera (flattened where a Camera Flatten says), or the
   * Scene view's (game false: never flattened). */
  std::vector<DrawItem> collect_items_for_test(bool game, const Mat4 &view, const Mat4 &proj, Vec3 eye, int role = 0) {
    if (game) set_flatten_view(view, proj, eye, role);
    if (game) lod_view_ = {true, eye, 0.5f * proj.m[5], proj.m[15] == 1.0f};
    std::vector<DrawItem> items = collect_items(game, false);
    flatten_view_.on = false;
    lod_view_.on = false;
    return items;
  }
  /* Round 519 (ADR 0146): the gather a card view makes - a skinned mesh the card poses is its rest render mesh in `mesh`, the posed
   * Mesh in `skin` - made without a card; the same items with the posed render meshes (the CPU's); the kept stand-ins; the last
   * reason a skinned mesh was left on the CPU; and `on`: render_deferred makes such items without a card (it turns them back). */
  std::vector<DrawItem> collect_items_card_for_test(bool game = false, bool tangents = true, const Vec3 *outline_eye = nullptr) {
    uint64_t gen = 0;
    items_card_skin_ = true;
    if (outline_eye) outline_view_ = {true, *outline_eye, 500.0f, false};  // (as a view's frame sets it: the outlines' width by distance)
    std::vector<DrawItem> items = collect_items_ref(game, tangents, &gen);
    items_card_skin_ = false;
    outline_view_.on = false;
    return items;
  }
  struct DrawListStats { uint64_t generation; size_t size, capacity; };
  DrawListStats draw_list_stats_for_test(int variant, bool tangents) const {
    const auto &items = items_cache_[variant][tangents].items;
    return {keeps_.items_gen[variant][tangents], items.size(), items.capacity()};
  }
  /* Round 522: the Game view's gather as a card view makes it - the flatten view on (render_deferred turns it on for every Game
   * view frame), from `eye` looking at `target` - without a card. The LOD and outline-distance views stay off. */
  std::vector<DrawItem> collect_game_items_card_for_test(Vec3 eye, Vec3 target) {
    uint64_t gen = 0;
    items_card_skin_ = true;
    set_flatten_view(Mat4::look_at(eye, target, {0, 1, 0}), Mat4::perspective(50.0f * kDeg2Rad, 1.6f, 0.1f, 100.0f), eye, 0, nullptr);
    std::vector<DrawItem> items = collect_items_ref(true, true, &gen);
    flatten_view_.on = false;
    items_card_skin_ = false;
    return items;
  }
  /* Round 520: Solid shading's items as a card view gathers them (a posed skin its rest render mesh), without a card. */
  std::vector<DrawItem> solid_items_card_for_test(bool game = false) {
    items_card_skin_ = true;
    std::vector<DrawItem> items = solid_items(*scene_, game);
    items_card_skin_ = false;
    return items;
  }
  static std::vector<DrawItem> skin_items_to_cpu_for_test(const std::vector<DrawItem> &items) { return skin_items_to_cpu(items); }
  /* Round 520: every stand-in not gathered since is let go, as 600 gathers without them would (the kept lists go with them). */
  void skin_age_stands_for_test() { skin_builds_ += 700; skin_prune_stands(); }
  size_t skin_stands_for_test() const { return skin_stands_.size(); }
  /* Round 563: `n` gathers of a card view that found none of the stand-ins (another view's, of another rest): each counts and prunes. */
  void skin_gathers_elsewhere_for_test(int n) {
    for (int i = 0; i < n; i++) skin_prune_stands();
  }
  size_t solid_kept_stands_for_test(bool game = false) const { return solid_cache_[game].valid ? solid_cache_[game].stands.size() : 0; }
  const std::string &skin_reason_for_test() const { return skin_reason_; }
  void skin_items_for_test(bool on) { skin_items_for_test_ = on; }
  void skin_cards_off_for_test(bool off) { skin_cards_off_for_test_ = off; }
  void skin_ranges_off_for_test(bool off) { skin_ranges_off_for_test_ = off; }
  /* Round 332: the Textures window's preview showing the stack only up to a layer (Alt+click its name): the texture's
   * asset path and the layer, or -1. */
  std::pair<std::string, int> texture_upto_for_test() const { return texture_upto_; }
  bool first_run_dialog_for_test() const { return dialog_ == Dialog::FirstRunTier; }
  bool prefs_open_for_test() const { return dialog_ == Dialog::Preferences; }
  bool hair_dialog_for_test() const { return dialog_ == Dialog::HairRig; }  // (task 0291)
  /* Task 0293's sweep: every dialog by its kind, the UI scale, the layouts. */
  int dialog_count_for_test() const { return (int)Dialog::HairRig + 1; }
  void open_dialog_for_test(int k) { dialog_ = (Dialog)k; }
  int dialog_kind_for_test() const { return (int)dialog_; }
  void set_ui_scale_for_test(float s) { ui_scale_pref_ = s, apply_ui_scale(); }
  float ui_scale_pref_for_test() const { return ui_scale_pref_; }  // (round 367)
  /* Round 368: a console dab as the pen would make it - its tilt (degrees) and its eraser end. */
  void sculpt_pen_for_test(Vec2 tilt, bool eraser) { sculpt_dab_tilt_ = tilt, sculpt_dab_eraser_ = eraser, sculpt_dab_pen_ = true; }
  std::vector<Vec2> &pen_curve_for_test() { return pen_curve_; }
  float pen_pressure_for_test(float p) const { return pen_pressure(p); }
  /* The area normal `n` (object space, the object unmoved) leaned by a pen tilted `tilt` degrees, as a dab would. */
  Vec3 sculpt_lean_for_test(Vec3 n, Vec2 tilt) {
    sculpt_tilt_now_ = tilt;
    sculpt_set_lean(Mat4::identity(), SculptSym{});
    return sculpt_leaned(n);
  }
  std::vector<std::string> workspace_names_for_test() const { return workspace_names(); }
  int fb_width_for_test() const { return fb_.width; }
  int fb_height_for_test() const { return fb_.height; }
  int text_width_for_test(const std::string &s) { return ui_.font.text_width(s); }
  bool guides_enabled_for_test() const { return guides_enabled_; }
  std::vector<WheelSlice> wheel_set_for_test(const std::string &mode) { return wheel_set(mode); }
  std::vector<std::string> anchor_layer_names_for_test(const ProceduralTexture &t) const { return anchor_layer_names(t); }
  /* The import preview's (task 0152). */
  bool import_preview_open_for_test() const { return ipv_.open; }
  bool begin_import_preview_for_test(const std::string &path) { return begin_import_preview(path, true) && ipv_.open; }
  void import_preview_force_for_test(bool on) { ipv_force_ = on; }  // (headless runs never open the dialog unless asked)
  bool import_preview_pref_for_test() const { return import_preview_pref_; }
  int import_shading_pref_for_test() const { return import_shading_pref_; }
  size_t import_preview_queue_for_test() const { return ipv_queue_.size(); }
  void close_dialog_for_test() { dialog_ = Dialog::None; }  // (as a click outside the popup)
  Scene *import_preview_scene_for_test() { return ipv_.scene.get(); }
  const ImportResult &import_preview_result_for_test() const { return ipv_.result; }
  const Image &import_preview_image_for_test() const { return ipv_img_; }
  void import_preview_pref_for_test(bool on, int shading) { import_preview_pref_ = on, import_shading_pref_ = shading; }
  void import_preview_outline_for_test(bool on, float width) { import_preview_outline(on, width); }
  /* The rows of a frame to present: runs of 16-row bands whose pixels differ from `bands` (the hashes of the last
   * frame presented, updated here); every row when `all` or the size changed (task 0084). */
  static std::vector<std::pair<int, int>> changed_rows(const uint32_t *px, int width, int height, std::vector<uint64_t> &bands, bool all);
  /* Task 0198: the changed parts as rects (16-row bands, the columns of their changed 256-pixel tiles), against `tiles`. */
  static std::vector<gpu::Raster::PresentRect> changed_rects(const uint32_t *px, int width, int height, std::vector<uint64_t> &tiles, bool all);
  void show_update_for_test(const std::string &json, const std::string &tag) {
    upd_.list = releases::parse(json);
    upd_.selected = tag;
    dialog_ = Dialog::Update;
  }
  const std::string &update_skip_for_test() const { return update_skip_; }
  bool show_libraries_for_test(const std::string &json, const std::string &extras = "") {
    upd_.list = releases::parse(json);
    upd_.extras = extras.empty() ? std::vector<releases::Release>() : releases::parse("[" + extras + "]");
    return offer_libraries();
  }
  void record_buttons_for_test(bool on) { ui_.record_buttons = on; if (!on) ui_.button_rects.clear(), ui_.controls.clear(); }
  /* Preferences in a headless test: written to and read from `path` (never the user's). */
  void prefs_for_test(const std::string &path) {
    prefs_path_ = path;
    prefs_for_test_ = true;
  }
  void remember_project_for_test(const std::string &root) { remember_project(root); }
  const std::string &hub_message_for_test() const { return hub_message_; }
  void project_home_for_test() { project_home(); }
  size_t bookmark_count_for_test() const { return bookmarks_.size(); }
  std::string first_pin_for_test() const {
    return bookmarks_.empty() || !bookmarks_.front().pinned ? "" : bookmarks_.front().path;
  }
  bool history_open_for_test() const { return dialog_ == Dialog::History; }
  void save_prefs_for_test() { save_prefs(); }
  const std::string &prefs_path_for_test() const { return prefs_path_; }  // (round 556: where this editor reads its preferences)
  void dock_reset_for_test(const std::string &preset) { dock_reset(preset); }
  void load_prefs_for_test() { load_prefs(); }
  void select_for_test(uint64_t id, bool add) { select(id, add ? SEL_ADD : SEL_REPLACE); }
  void blockout_sync_leaves_for_test() { blockout_sync_leaves(); }  // (round 547: what the part sync costs a walk)
  void boolean_for_test(int op, bool apply, uint64_t kept) { boolean_selected(op, apply, kept); }  // (task 0255)
  void project_open_folder_for_test(const std::string &dir, const std::string &search = "") { project_dir_ = dir; project_search_ = search; project_listed_ = -100; }
  std::vector<std::string> button_labels_for_test() const {
    std::vector<std::string> out;
    for (const auto &kv : ui_.button_rects) out.push_back(kv.first);
    return out;
  }
  bool weight_paint_active_for_test() const { return weight_paint_; }
  bool scene_on_gpu_for_test() const { return scene_on_gpu_; }  // (task 0195: the Scene view's last frame drew on the card)
  void set_skin_async_min_verts_for_test(size_t n) { skin_async_min_verts_ = n; }
  void hold_skin_job_for_test(bool hold) { skin_job_held_ = hold; }  // (round 354: a bind that stays running until released)
  bool skin_job_running_for_test() const { return skin_job_ != nullptr; }
  const AutoRigSession &autorig_for_test() const { return autorig_; }
  const AnimEditorState &anim_for_test() const { return anim_; }
  /* Round 541 (task 0521): Wrap Playhead on / off, what Copy Pose and Copy World-Space Animation hold. */
  bool anim_wrap_for_test() const { return anim_wrap_; }
  size_t pose_clip_size_for_test() const { return pose_clip_.size(); }
  const WorldCopy &world_clip_for_test() const { return world_clip_; }
  /* Round 406: the Animation window's rows as drawn - a single row's value field by its label, and typing into it. */
  const std::map<std::string, float> &anim_row_values_for_test() const { return anim_row_values_for_test_; }
  bool anim_set_row_value_for_test(const std::string &label, float v) {
    AnimationClipPtr clip = anim_clip();
    if (!clip) return false;
    for (const AnimRow &row : anim_rows(*clip))
      if (row.label == label) return anim_set_row_value(row, v), true;
    return false;
  }
  NavStyle nav_style_for_test() const { return nav_style_; }
  const SceneCamera &scene_camera_for_test() const { return cam_; }
  void set_scene_camera_for_test(const SceneCamera &c) { cam_ = c; }
  meshops::ProjectMode draw_project_mode() const { return draw_project_; }  // (task 0437's tests)
  struct SketchSeg {  // (task 0225: a line stroke on a scene canvas as a world segment)
    Vec3 a, b;
    size_t stroke;
  };
  struct SketchCircle {  // (a closed stroke on a scene canvas read as a circle in its plane)
    Vec3 c, n;
    float r;
    size_t stroke;
  };
  Ray screen_ray_for_test(Vec2 px) const { return scene_r3d_.screen_ray(px.x, px.y); }  // (view pixels)
  const research::LiftResult &last_lift_for_test() const { return last_lift_; }
  bool project_for_test(Vec3 w, Vec2 &px) const {  // (the Scene view's pixels, from its top left)
    float z;
    return scene_r3d_.project(w, px, z);
  }
  Recti scene_rect_for_test() const { return scene_rect_; }
  std::string shortcut_for_test(const std::string &id) const { return shortcut_text(id); }
  uint32_t cage_edge_for_test(uint32_t a, uint32_t b) {
    const Mesh &m = **edit_mesh_ptr();
    if (ngon_mode_) ngon_cache(m);
    return cage_edge_color(m, a, b);
  }
  void edit_box_for_test(Recti box) { edit_box_select(scene_rect_, box, SEL_REPLACE); }
  size_t edge_sel_count_for_test() const { return edge_sel_.size(); }
  bool screen_of_for_test(Vec3 world, int &x, int &y) {  // where the Scene view last drew a world point
    Vec2 s;
    float z;
    if (!scene_r3d_.project(world, s, z)) return false;
    x = scene_rect_.x + (int)std::lround(s.x), y = scene_rect_.y + (int)std::lround(s.y);
    return true;
  }
  AnimationClipPtr anim_clip_for_test() { return anim_clip(); }
  /* Round 407 (task 0384): Unity .anim files in and out (the console's import and export anim; tests). */
  bool import_unity_anim(const std::string &path);
  bool export_unity_anim(const std::string &out, const std::string &clip_path);
  void repoint_moved_clips();  // (the Animation components that name a Unity clip whose edits moved to its Blendity copy)
  /* Round 408 (task 0385): the open clip retargeted onto another humanoid rig - a clip of the target's own, saved beside
   * the source's as "<clip> (<target>).anim", set on the target's Animation and opened there. */
  bool retarget_open_clip(GameObject &target_root);
  std::vector<GameObject *> retarget_targets();  // (the scene's other objects with a humanoid rig under them)
  std::vector<GameObject *> retarget_targets_;   // (as listed when the Retarget menu opened)
  const SeqEditorState &seq_for_test() const { return seqr_; }
  SequencePtr seq_for_test_sequence() { return seq_sequence(); }
  bool seq_drop_clip_for_test(const std::string &abs_path, int mx, int my) { return seq_drop_clip(abs_path, mx, my); }
  /* Where the Curves view drew key `frame` of `track`, or its handle (side 0 before, 1 after). */
  bool anim_curve_point_for_test(int track, float frame, int side, int &x, int &y) {
    AnimationClipPtr c = anim_clip();
    if (!c || track < 0 || (size_t)track >= c->tracks.size()) return false;
    const int k = c->tracks[(size_t)track].key_at(frame);
    if (k < 0) return false;
    if (side < 0) {
      x = anim_x_of(anim_.sheet, frame, anim_.sheet_end), y = (int)anim_y_of(anim_.sheet, c->tracks[(size_t)track].keys[(size_t)k].value);
      return true;
    }
    const Vec2 h = anim_handle_at(c->tracks[(size_t)track], (size_t)k, side, anim_.sheet, anim_.sheet_end);
    x = (int)std::lround(h.x), y = (int)std::lround(h.y);
    return true;
  }
  std::string autorig_next_for_test() const { return autorig_next(); }
  void autorig_remove_last_for_test() { autorig_remove_last(); }
  std::string wp_group_name_for_test() {
    const Mesh *m = wp_mesh();
    const int gi = m ? wp_group(*m) : -1;
    return gi >= 0 ? m->vertex_groups[(size_t)gi].name : std::string();
  }
  bool button_rect_for_test(const std::string &label, Recti &r) const {
    auto it = ui_.button_rects.find(label);
    if (it == ui_.button_rects.end()) return false;
    r = it->second;
    return true;
  }
  ui::Context &ui_mut_for_test() { return ui_; }  // (tests that draw with the toolkit)
  Vec3 gizmo_pivot_for_test() const { return gizmo_pivot_; }
  bool project_delete_pending() const { return !project_delete_.empty(); }
  /* The object being dragged from the Hierarchy (null when none): object fields take it when it's released over them. */
  GameObject *hierarchy_drag_object() const {
    return (hier_dragging_ && hier_drag_ && (ui_.in.down[0] || ui_.in.released[0])) ? scene_->find(hier_drag_) : nullptr;
  }
  void object_field_took_drop() { hier_field_took_drop_ = true; }
  /* Unity's object field (task 0064, panels.cpp): "Robot (Armature)" / "None (Armature)", a typed name, a Hierarchy
   * drop of the right kind, the picker. `type` a component name, nullptr for any object. */
  bool object_field(const char *name, const Recti &f, std::string &v, const char *type = nullptr, const GameObject *near = nullptr);
  bool asset_field(const char *name, const Recti &f, std::string &path, const char *ext, const char *kind);
  bool object_field_box(ui::Id id, const Recti &box, std::string &v, const std::string &shown, const std::string &none, bool bad, ui::Icon icon);
  bool object_field_picked(ui::Id id, std::string &v);  // a picker's choice from last frame, for this field
  bool picker_button(const Recti &r);                   // Unity's object picker (a ring and a dot)
  /* Reordering a stack by dragging its headers (task 0071, stack_drag.cpp). */
  struct StackDrag {
    std::string list;  // which list: "mods:<id>", "filters:<id>", "layers:<path>", "tracks"
    int from = -1, x0 = 0, y0 = 0;
    bool pending = false, active = false;
    bool *folded = nullptr;                    // the dragged item's fold flag (a press on its name flipped it)
    std::vector<std::pair<int, Recti>> rows;   // the list's items drawn this frame
    uint64_t frame = 0;                        // the last frame the list was drawn
  } stack_drag_;
  void stack_drag_forget_stale();
  void stack_drag_cancel();
  void stack_drag_item(const std::string &list, int index, const Recti &grab, const Recti &whole, bool *folded = nullptr);
  bool stack_drag_end(const std::string &list, int &from, int &to);
  void draw_stack_drag(int line_y);
  struct FieldPick {
    ui::Id field = 0;
    std::string value;
    int age = 0;  // frames since it was picked: a field not drawn the next frame lets it go
  } field_pick_;  // the picker's choice, taken by its field when it draws next
  std::vector<std::string> asset_pick_files_;  // an asset picker's list, read as it opens
  std::unordered_map<std::string, std::pair<bool, double>> asset_exists_cache_;
  bool asset_file_exists(const std::string &path);
  std::string project_selected_for_test() const { return project_selected_; }
  /* Task 0065: a character's root, as Unity lays out an imported humanoid: "<mesh> Rig" holding the mesh and its
   * Armature. rig_root_of finds the one `g` is in (an object with an Armature child), wrap_in_rig_root makes one. */
  GameObject *rig_root_of(GameObject *g) const;
  std::string theme_name_ = "Dark";
  void set_theme(const std::string &name, bool save = true);
  void touch_navigate(float k_pan);  // task 0075
  float glide_yaw_for_test() const { return glide_yaw_; }
  void set_clock_for_test(double t) { test_clock_ = t; }
  double clock_for_test() const { return clock_now(); }
  ui::Id hier_scroll_id_ = 0;  // (the Hierarchy's scrolled area, for tests)
  Recti hier_body_;
  Recti hierarchy_body_for_test() const { return hier_body_; }
  int hierarchy_scroll_for_test() { return ui_.scroll_offset(hier_scroll_id_); }
  const std::string &theme_name_for_test() const { return theme_name_; }
  int retile_texture_users(const std::string &asset_path, float from, float to);  // task 0072
  std::vector<std::pair<MaterialPtr, bool>> texture_followers(const std::string &asset_path, float from);
  std::unordered_map<std::string, std::vector<std::pair<MaterialPtr, bool>>> retile_followers_;  // this undo step's
  /* Task 0068: the auto-rig's markers coloured by body part, and its views. */
  uint32_t autorig_marker_color(const std::string &marker, int state) const;  // state 0 unplaced, 1 placed, 2 mirrored twin
  bool autorig_set_view(const std::string &view);
  /* Task 0067 (rig_controls.cpp): rig controls drawn and picked, IK and FK added and removed. */
  void rig_control_segments(const GameObject &g, const RigControl &rc, std::vector<std::pair<Vec3, Vec3>> &out) const;
  /* Task 0158 (rig_controls.cpp): a Wind's arrow, streamlines or rings as segments; the Scene view draws them in the
   * selection's orange. */
  static void wind_gizmo_segments(const GameObject &g, const Wind &w, std::vector<std::pair<Vec3, Vec3>> &out);
  void draw_wind_gizmo(const GameObject &g, const Wind &w);
  static ui::Icon scene_icon_of(const GameObject &g);  // the Scene view's icon for an object (lights, cameras, effectors), None for none (task 0158)
  uint32_t rig_control_color(const GameObject &g, const RigControl &rc) const;
  void draw_rig_control(const GameObject &g, const RigControl &rc);
  const GameObject *pole_joint(const GameObject &pole) const;
  float rig_control_distance(const Recti &view, const GameObject &g, const RigControl &rc, int mx, int my) const;
  std::unordered_set<uint64_t> ik_driven_bones() const;
  std::unordered_set<uint64_t> ik_bones_frame_;  // this frame's IK-driven bones (drawn tinted)
  bool remove_ik(GameObject *bone);
  bool ik_names_object(const std::string &name) const;
  int add_fk_controls(const std::vector<GameObject *> &bones);
  int fit_control_sizes(GameObject *root);  // every control under root sized from its bone, in metres (task 0156)
  float fitted_control_size(const GameObject &g, const RigControl &rc) const;
  GameObject *ik_owner_of_control(const GameObject &control, bool pole) const;
  static Mat4 unscaled_frame(const Mat4 &m);  // the matrix's axes unit and orthogonal, its mirroring and position kept
  GameObject *fk_control_of(const GameObject &bone) const;
  int remove_fk_controls(const std::vector<GameObject *> &bones);
  void fk_controls_follow_bones(GameObject *root);  // the FK controls of bones below `root` turned to their bones
  std::vector<GameObject *> selected_bones();
  bool rig_control_command(const std::vector<std::string> &t);
  void rig_control_segments_for_test(const GameObject &g, std::vector<std::pair<Vec3, Vec3>> &out) const { rig_control_segments(g, *g.get<RigControl>(), out); }
  /* Task 0066 (bone_edit.cpp): the selected bone's head and tail handles, Extrude, the console's bone head|tail|extrude. */
  struct BoneDrag {
    uint64_t bone = 0;
    int end = 1;         // 0 the head, 1 the tail
    bool modal = false;  // an extruded bone's tail: follows the mouse until a click
    Vec3 head0, tail0;   // where the ends were when it started
    Quat rot0;           // the bone's turn when it started (the drag turns from it)
    Vec3 offset;         // from the mouse's point to the grabbed end
  } bone_drag_;
  int bone_handle_hot(const Recti &view, const GameObject &g);
  void draw_bone_handles(const Recti &view);
  Vec3 bone_head(const GameObject &g) const;
  Vec3 bone_tail(const GameObject &g) const;
  GameObject *bone_edit_target();
  void set_bone_ends(GameObject &g, Vec3 head, Vec3 tail, const Quat *base = nullptr);
  bool bone_drag_point(const Recti &view, Vec3 p, Vec3 &out);
  bool bone_handles_update(const Recti &view);
  bool bone_drag_update(const Recti &view);
  bool bone_extrude(GameObject *g);
  void delete_bone_extruded(GameObject *g);
  bool bone_edit_command(const std::vector<std::string> &t);
  const BoneDrag &bone_drag_for_test() const { return bone_drag_; }
  Vec3 bone_tail_for_test(const GameObject &g) const { return bone_tail(g); }
  GameObject *wrap_in_rig_root(GameObject *mesh);
  void nest_armature(GameObject *armature, GameObject *mesh);  // into the mesh's rig root, unless another mesh uses it
  void nest_armature_for_test(GameObject *armature, GameObject *mesh) { nest_armature(armature, mesh); }
  std::vector<std::string> asset_paths_with_ext(const std::string &ext);
  void set_hierarchy_expanded_for_test(uint64_t id, bool on) { on ? (void)expanded_.insert(id) : (void)expanded_.erase(id); }  // (round 506)
  void set_hierarchy_search_for_test(const std::string &s) { hierarchy_search_ = s; }
  void clear_hierarchy_rows_for_test() { hierarchy_rows_.clear(); }  // (headless runs keep every row ever drawn, by name: a test asking who is gone starts it empty)
  bool hierarchy_row_for_test(const std::string &name, int &x, int &y) const {
    auto it = hierarchy_rows_.find(name);
    if (it == hierarchy_rows_.end()) return false;
    x = it->second.x + it->second.w / 3;
    y = it->second.y + it->second.h / 2;
    return true;
  }
  bool in_edit_mode() const { return edit_mode_; }
  bool edit_face_selected(size_t f) const { return f < face_sel_.size() && face_sel_[f]; }
  bool edit_vert_selected(size_t v) const { return v < vert_sel_.size() && vert_sel_[v]; }
  bool vert_selected_for_test(size_t v) const { return v < vert_sel_.size() && vert_sel_[v]; }
  static uint64_t overlap_shorter(const Mesh &m, const std::pair<uint64_t, uint64_t> &p);  // of two overlapping edges, the one to mark

 private:
  friend struct InspectorReflector;
  /* ---- frame ---- */
  void frame(std::vector<platform::Event> &events);
  void process_events(std::vector<platform::Event> &events);
  void draw_menubar(const Recti &r);
  bool draw_toolbar(const Recti &r);
  void draw_statusbar(const Recti &r, bool branch_fallback);
  void handle_shortcuts();
  void handle_drop();
  bool wants_continuous_redraw() const;

  /* ---- dock ---- */
  void dock_reset(const std::string &preset);
  void dock_layout(DockNode *n, const Recti &r);
  void dock_draw(DockNode *n);
  void dock_draw_window(WindowKind k, const Recti &r);
  DockNode *dock_find(WindowKind k, DockNode *n = nullptr);
  /* Task 0235: tabs that fit and fold; a stage's tabs. */
  bool show_all_tabs_ = false, fold_tabs_ = true;
  std::set<WindowKind> opened_tabs_;  // (asked for, dropped or added by the user: shown whatever the stage; kept in the preferences)
  std::vector<WindowKind> tab_hidden_;  // (the main dock's tabs the stage hides, this frame)
  std::map<WindowKind, Recti> tab_rects_;
  std::map<WindowKind, std::string> tab_label_of_;
  std::vector<WindowKind> tab_overflow_;
  uint64_t tab_frame_ = 0;
  bool tab_shown(WindowKind k) const;
  std::vector<int> leaf_shown_tabs(const DockNode *n) const;
  bool draw_tab_strip(DockNode *n, const Recti &bar);
  int draw_member_strip(DockNode *n, const Recti &r);
  void tab_press(DockNode *n, int index);
  void draw_tab_popup(DockNode *n, WindowKind k);
  void draw_tab_more(DockNode *n, const Recti &mr, bool overflow, const std::vector<WindowKind> &hidden);
  /* Task 0235: where you are - the breadcrumb (layout > mode > tool), the Inspector's fold toggle, the guide after two
   * sessions. */
  int draw_breadcrumb(int x, int y, int h, int limit);
  std::string breadcrumb_text() const;
  std::string mode_name() const;
  void inspector_fold_all(GameObject *g, bool open);
  bool inspector_any_open(GameObject *g) const;
  std::map<std::string, int> guide_uses_;  // (sessions a layout was picked in: the guide hides after two)
  std::set<std::string> guide_counted_;    // (this session)
  void note_layout_use(const std::string &name);
  bool layout_guide_hidden() const;
  std::string hci_prefs_text() const;
  DockNode *dock_leaf_at(int x, int y, DockNode *n = nullptr);
  /* Task 0232 (ADR 0070): the drop zone of a point over a leaf (0 a tab, 1-4 a split left / right / top / bottom; the
   * highlight it means), a tab put into a leaf at a zone (the second half of dock_move), the kinds a window may hold
   * a second instance of, a tab dropped over another editor window, the drop highlight the target window draws. */
  int dock_drop_zone(const DockNode *leaf, int x, int y, Recti *highlight) const;
  void dock_insert(WindowKind k, DockNode *target, int zone);
  static bool can_duplicate(WindowKind k) { return module_of(k).duplicates; }  // (task 0235: the registry's row)
  void dock_duplicate(WindowKind k);
  EditorWindow *window_at_desktop(int dx, int dy, int &lx, int &ly);
  bool main_at_desktop(int dx, int dy, int &lx, int &ly);
  void desktop_point(int mx, int my, int &dx, int &dy);
  void draw_drop_hint();
  int drop_hint_window_ = -1;  // the window a tab drag hovers (its frame draws the highlight); -1 none
  Recti drop_hint_rect_;
  WindowKind drop_hint_tab_ = WindowKind::Count;
  void move_to_window(WindowKind k, int id, int x, int y, int source);
  void swap_view_state(EditorWindow &w);
  std::unique_ptr<EditorViewState> capture_view_state() const;
  bool windows_moving() const;
  std::string window_view_text(const EditorWindow &w);
  void load_window_view(EditorWindow &w, const std::string &text);
  uint64_t inspector_lock_ = 0;  // the Inspector's pin (per window: EditorViewState)
  GameObject *inspector_object();
  DockNode *dock_largest_leaf(DockNode *n = nullptr);
  void dock_remove(WindowKind k);
  void dock_open(WindowKind k, bool focus = true);
  void dock_move(WindowKind k, DockNode *target, int zone);  // zone: 0 tab, 1 left, 2 right, 3 top, 4 bottom
  std::string dock_serialize(DockNode *n);
  std::unique_ptr<DockNode> dock_parse(const std::string &s, size_t &pos);
  void dock_fix_parents(DockNode *n, DockNode *parent);

  /* ---- windows ---- */
  void draw_scene_view(const Recti &r);
  void draw_game_view(const Recti &r);
  void draw_hierarchy(const Recti &r);
  void draw_inspector(const Recti &r);
  void draw_project(const Recti &r);
  void draw_console(const Recti &r);
  void draw_learn(const Recti &r);
  void open_references();  // Learn > References (the papers behind features; the Research window is retired)
  void draw_profiler(const Recti &r);
  void draw_profiler_gpu(const FrameProfile &fp, const std::function<void(const std::string &, const std::string &)> &stat);  // task 0159
  void draw_profiler_posing(const std::function<void(const std::string &, const std::string &)> &stat);  // round 468
  void draw_profiler_gpu_views(const FrameProfile &fp, const std::function<void(const std::string &, const std::string &)> &stat);
  void draw_profiler_gpu_tracer(const char *what, const PTStats &s, double wall_ms, const char *of_what, const std::function<void(const std::string &, const std::string &)> &stat);
  void draw_render_window(const Recti &r);
  void draw_uv_editor(const Recti &r);
  void draw_dialogs();

  /* ---- scene view internals ---- */
  void scene_navigation(const Recti &r);
  void render_scene_view(const Recti &r);
  void render_solid(RenderTarget &rt, const Mat4 &v, const Mat4 &p);
  void render_overlays(const Recti &r);
  /* Round 449: render_overlays in two halves - what moves by itself (trails, the puppet's handles, footprints, the AI
   * overlay, the centre of mass, a test's own) recorded every frame, and what only edits change (colliders, Light
   * Volumes, reflection probes, wireframes, the probes' dots, the selection outline) kept while the change counter,
   * the selection and the view's switches hold still (a WalkMark: checked every 8th frame, every frame in verify mode). */
  void render_dynamic_overlays();
  void render_static_overlays();
  void render_static_overlays_kept();
  uint64_t static_overlays_key() const;
  bool overlays_recording_ = false;  // (record_scene_overlays is recording: the kept half can be appended)
  uint64_t overlays_kept_ = 0;       // (since start: frames whose static overlays were kept)
  /* Task 0192 (ADR 0061): the Scene view's overlays recorded before its picture, for the card to draw with it. */
  void record_scene_overlays(const Recti &view, bool on);
  void draw_scene_overlays(const Recti &view);
  void overlays_to_frame(gpu::RasterFrame &fr) const;
  void render_edit_cage();
  bool overlays_card_expected() const;
  std::function<void(Renderer3D &)> overlays_extra_for_test_;  // (a test's own overlays, drawn first)
  float edit_face_dots(const Mesh &m, const Mat4 &w, std::vector<Vec3> &pos, std::vector<uint32_t> &col);
  Renderer3D::OverlayRecord scene_overlays_;
  bool scene_overlays_recorded_ = false, overlays_on_gpu_ = false;
  bool overlays_off_gpu_for_test_ = false;  // (a test: the card can't take them, so they're replayed here)
  void submit_scene(Renderer3D &r3d, const Scene &scene, bool game, LightingEnv &env, Vec3 eye);
  std::vector<DrawItem> solid_items(const Scene &s, bool game);
  /* render_view.cpp: shared rendering helpers */
  std::vector<DrawItem> collect_items(bool game, bool want_tangents);  // (a copy of collect_items_ref's; always the posed render meshes: round 519's card-skin items are for render_deferred's card path alone)
  /* Round 519 (ADR 0146, task 0502; gpu_skin.cpp): a skinned mesh the card poses. The card view's gather (collect_items_ref
   * under items_card_skin_) keeps such a mesh as its rest render mesh - a stand-in kept per object - and says which posed Mesh
   * it follows (DrawItem::skin); the card holds it once (add_skin) and is sent its palette a frame. Nothing there runs the CPU
   * kernel (Mesh::render_mesh of a posed mesh). Every other reader, and a card view that can't take it, gets the posed render
   * mesh (skin_item_cpu). */
  struct SkinStand {
    std::shared_ptr<RenderMesh> mesh;                // what the items point at: a copy of the rest's render mesh (its own bounds, the rest's)
    std::shared_ptr<const SkinBinding> binding;      // the weights below are made from it
    uint64_t rest_serial = 0, seen = 0;              // the rest render mesh's serial; the gather it was last used in
    bool tangents = false;
    gpu::SkinWeights weights;                        // per render vertex, for add_skin
    SkinBoneBoxes boxes;                             // the bounds' pieces
    std::vector<float> palette;                      // this gather's
    std::vector<float> sent;                         // the palette the card holds for this skin
    int sent_mesh = -1;                              // ... and the card mesh it is the palette of
    const void *refused_card = nullptr;              // the card that couldn't hold it (for rest_serial's skin): not asked again until the rest changes
    uint64_t refused_serial = 0;
    std::weak_ptr<const Mesh> rest;                  // the mesh before the skin this stands for (SkinPose::rest)
    int moving = 0;                                  // gathers left before a rest that moved (shape keys) goes back to the card
    int kind = 0;                                    // the view kind that made it (0 the Scene view, 1 the Game view and renders)
    uint64_t rest_hash = 0;                          // what the last rest seen held (a copy of the same rest is not a move)
    /* Round 521: a rest whose vertices moved with the topology held (a blink): the render vertices that changed since the card last
     * got the skin (ranges, first and count, sorted and joined), sent by gpu_skin_mesh as update_skin_rest; the bone boxes grown to
     * hold them until the rest has held still (boxes_loose gathers) and they are made whole again. */
    std::vector<std::pair<uint32_t, uint32_t>> moved;
    bool tris_changed = false;                       // ... and its triangles (a diagonal flipped, same count): the card's indices are written in ranges too
    std::vector<uint32_t> card_idx;                  // the indices the card holds for it (as card_indices made them), to find those ranges
    int boxes_loose = 0;
    const void *ranges_refused = nullptr;            // the card that said no to update_skin_rest: the CPU poses a rest that moves there
  };
  /* By object id, a stand-in a rest it is drawn from (review 519: the Scene and Game views each pose their own rest when a
   * modifier runs before the Skin; views that share a rest share its stand-in and its skin on the card). */
  struct SkinStands {
    std::vector<std::unique_ptr<SkinStand>> slots;
  };
  static constexpr size_t kSkinStandsAnObject = 6;  // (round 521: the outline shells have their own: the Scene and Game views' body and shell, each rest)
  static constexpr int kSkinRestStill = 3;            // gathers a moved rest must hold still for before it goes back to the card
  std::unordered_map<uint32_t, SkinStands> skin_stands_;
  SkinStand &skin_stand_for(const GameObject &g, const std::shared_ptr<const Mesh> &rest, int kind);
  int skin_kind_ = 0;                                 // the view kind collect_items_build is gathering (skin_stand_for)
  bool skin_settling_ = false;                        // this gather left a moved rest on the CPU: the list isn't kept (it counts gathers)
  SkinStand *skin_stand_of(const DrawItem &it);
  void skin_drop_card(SkinStand &st, bool age_only = false);
  void skin_rest_moved(SkinStand &st, const RenderMesh &r, const SkinPose &sp);
  bool items_card_skin_ = false;                      // collect_items_build makes card-skin items (set by render_deferred's gather alone)
  bool skin_ranges_off_for_test_ = false;             // a test: a rest that moves is posed on the CPU, as for a card that refuses update_skin_rest (round 519's behaviour)
  bool skin_cards_off_for_test_ = false;              // a test: skinning stays on the CPU
  bool skin_items_for_test_ = false;                  // a test: card-skin items are made without a card (to read them)
  uint64_t skin_builds_ = 0;
  std::string skin_reason_;                           // why the last skinned mesh left the card (the Profiler lists it)
  bool skin_on_card_wanted() const;
  bool skin_card_item(const GameObject &g, const Mesh &m, bool want_tangents, DrawItem &it);
  void skin_prune_stands();
  int gpu_skin_mesh(const DrawItem &it, std::string &err);
  bool skin_item_card_ok(const DrawItem &it) const;
  static DrawItem skin_item_cpu(const DrawItem &it);
  static bool skin_items_any(const std::vector<DrawItem> &items);
  static std::vector<DrawItem> skin_items_to_cpu(const std::vector<DrawItem> &items);
  /* Round 506 (keep 4): the list itself - a reference into items_cache_, valid until the next gather of the same variant (no nested
   * collect_items(game, tangents) may run while it is held) - and its generation (0: not a kept list: a Camera Flatten or an LOD level). */
  const std::vector<DrawItem> &collect_items_ref(bool game, bool want_tangents, uint64_t *gen);
  /* Round 506: Solid shading's items kept on the scene hash (a reference into solid_cache_, its generation 0 when it is not kept: Edit Mode,
   * Weight Paint, Sculpt). */
  const std::vector<DrawItem> &solid_items_ref(const Scene &s, bool game, uint64_t *gen);
  /* Round 436: the gather itself; `view_dep` set when an item depends on this view's eye (an outline's width, an LOD
   * Group's level, a camera-shaped mesh), so the kept list is keyed by the eye too. */
  void collect_items_build(bool game, bool want_tangents, bool &view_dep, bool &lod, std::vector<DrawItem> &items);
  uint64_t items_key(bool game, bool want_tangents);
  uint64_t items_view_key() const;
  /* Round 436 (ADR 0115): a per-frame walk that only reacts to edits (procedural shapes, colliders' Fit to Mesh, a
   * camera's focus tracking) skips while the change counter and the scene hold still - walked anyway while the scene
   * changes behind the counter and every `scene_hash_check_every_`th frame, as the scene hash is checked. */
  struct WalkMark {
    const Scene *scene = nullptr;
    uint64_t serial = 0, epoch = 0, frame = 0;
  };
  bool walk_due(const WalkMark &m) const;
  void walk_done(WalkMark &m, uint64_t epoch_before) const;
  /* (Taken as a walk starts: the counter read before it - a bump during the walk, its own or a worker's, walks once
   * more next frame - and recorded whichever way the walk returns.) */
  struct WalkScope {
    const Editor &e;
    WalkMark &m;
    uint64_t epoch = edit_epoch::now();
    ~WalkScope() { e.walk_done(m, epoch); }
  };
  WalkMark shapes_walk_, collider_walk_, focus_walk_, icon_walk_, blockout_walk_;
  /* (Round 449: render_static_overlays_kept's record and what it was made from.) */
  struct OverlayKeep {
    WalkMark mark;
    uint64_t key = 0;
    bool valid = false;
    Renderer3D::OverlayRecord rec;
  };
  OverlayKeep overlay_keep_;
  void apply_camera_focus();  // (the walk itself: the `focus` command applies it at once)
  std::vector<GameObject *> icon_objects_;  // (round 436: what the Scene view's icon pass draws for)
  const std::vector<GameObject *> &scene_icon_objects();
  uint64_t walks_skipped_ = 0;  // (since start: walks the counter let go)
  void draw_window_kind(WindowKind k, const Recti &r);  // (round 436: dock_draw_window's switch, timed around it)
  void print_window_times(const FrameProfile &p0, const FrameProfile &p1, double frames);  // (round 436: the windowed check's slowest windows)
  /* Round 436 (ADR 0115): each view kind's draw items, kept while the scene's hash and what the gather reads beside
   * it hold still - [game][tangents]. */
  struct ItemsCache {
    uint64_t base = 0, view = 0;
    bool view_dep = false, valid = false;
    bool flattening = false;  // (a Camera Flatten or View Angle Shapes was in the scene: the gather filled side tables - never kept)
    bool lod = false;         // (an LOD Group's level was drawn: its mesh lives in a small cache that drops old levels - never kept)
    std::vector<DrawItem> items;
    std::vector<SkinStand *> stands;  // (round 563: the card stand-ins a kept list's items point at - read only while `valid`, which every stand-in let go clears)
  } items_cache_[3][2];  // (round 506: [0 Scene view, 1 Game view (its LOD levels), 2 any other game gather - the Camera Preview, VR, renders][tangents]: the Game view and the preview each keep theirs)
  void skin_forget_kept_lists();
  void skin_list_stands(ItemsCache &c);         // (round 563, render_view.cpp)
  void skin_stamp_kept(const ItemsCache &c);
  ItemsCache solid_cache_[2];  // (round 506: Solid shading's [game])
  mutable view_keeps::PerEditor keeps_;  // (round 506: what the Scene view's keeps hold between frames)
  void prebuild_render_meshes(const Scene &s, bool game);  // (round 418: the cold ones on every core before a gather)
  /* The view collect_items builds for (task 0149: an Outline's distance fade and pixel limits): the eye and the pixels
   * per metre at one metre; off between views (exports, bakes: the plain thickness). */
  struct OutlineView {
    bool on = false;
    Vec3 eye;
    float px_per_m = 0.0f;
    bool ortho = false;  // an orthographic view: the width on screen doesn't depend on the distance
  } outline_view_;
  /* Round 363: the Game view's eye and focal term, for the LOD Groups (off: every view and render draws LOD0). */
  struct LodView {
    bool on = false;
    Vec3 eye;
    float half_focal = 1.0f;  // a 1 m object at 1 m stands this much of the view's height
    bool ortho = false;
  } lod_view_;
  bool game_view_drawing_ = false;
  /* Round 334: the camera the Game view or a render flattens toward (Camera Flatten); off for the Scene view, bakes,
   * exports and MoonRay, which keep the true shape. */
  struct FlattenView {
    bool on = false;
    Vec3 eye{0.0f}, forward{0.0f, 0.0f, 1.0f};
    bool ortho = false;
    int role = 0;
    Vec3 up{0.0f, 1.0f, 0.0f};  // (round 342: the camera's up - a lattice facing it takes the screen's right from it)
    float focal = 0.0f;  // (round 343: the camera's lens in mm - its Focal Length when physical, else its vertical field of view on a 36 x 24 frame; 0 orthographic)
  } flatten_view_;
  std::unordered_map<uint64_t, uint64_t> view_refs_;  // (round 339: each View Angle Shapes' reference's id, found once a collect - ids, never pointers: a deleted object isn't found)
  std::unordered_map<uint64_t, Vec3> flatten_pivots_;  // (each Camera Flatten's pivot, once a collect)
  bool flatten_any_ = false;                            // (a Camera Flatten in the scene, this collect)
  void apply_camera_flatten(const GameObject &g, DrawItem &it);
  Vec3 camera_flatten_pivot(const GameObject &owner, const CameraFlatten &cf);
  const GameObject *camera_flatten_pivot_object(const GameObject &owner, const CameraFlatten &cf);
  /* Round 339: an object a component names (a pivot, a reference) - a bone of the name below `owner` first, then any
   * object below it, then the scene's; null when none is. */
  const GameObject *named_from(const GameObject &owner, const std::string &name);
  /* Round 339 (View Angle Shapes): the reference a component measures from (its object when unnamed or missing), and
   * the weights reaching g at this camera view put on mr.view_weights - false when none apply. */
  const GameObject *view_shapes_reference(const GameObject &owner, const ViewAngleShapes &vs);
  bool set_view_shapes(const GameObject &g, const MeshRenderer &mr, const Mesh &mesh);
  /* Round 342: the camera-aligned lattices told where this collect's camera is (or that there's none); and whether g's
   * mesh goes through one (its camera views' own slots, then). */
  void set_view_lattices(bool on);
  bool view_lattice_on(const GameObject &g, bool game) const;
  bool view_lattices_any_ = false;
  bool view_shapes_any_ = false;  // (a View Angle Shapes in the scene, this collect)
  void viewshape_command(const std::vector<std::string> &t);
  void draw_view_shapes_extras(GameObject &g, ViewAngleShapes &vs, ui::Layout &lay);
  /* `role` (round 339): which camera view collects - 0 the Game view and the raster previews, 1 F12, 2 the traced Camera
   * Preview; each has its own view-shaped meshes and outline shells, so none rewrites what another traces. */
  void set_flatten_view(const Mat4 &view, const Mat4 &proj, Vec3 eye, int role = 0, const Camera *cam = nullptr);  // (round 343: the camera's own lens; null - the main camera's)
  void flatten_command(const std::vector<std::string> &t);
  void draw_anim_holds(const Recti &ruler, const Recti &sheet, float end, const GameObject &root);  // (round 340)
  /* Round 340: the clip onto the root as the root's Animation holds it (on 2s, 3s; its camera smooth unless held). */
  void anim_apply_held(const AnimationClip &clip, GameObject &root, float frame);
  /* The frame a key goes on: on 2s or 3s, the drawn frame the playhead shows (a key between them would bend the curve
   * where no pose is drawn) - the playhead itself for a camera and its rig unless Hold the Camera. */
  float anim_key_frame(const GameObject *g);
  /* A render range's frame posed (Render Animation): the raw frame, held from the range's first. */
  void render_animation_pose(int first, int frame);
  /* `rasterized`: for the rasterizer, which leaves Baked lights out (task 0021: the bake represents them);
   * the path tracer, which computes true GI, takes every light. */
  LightingEnv make_lighting(Vec3 eye, bool use_scene_lights, bool rasterized = true, bool render = false);
  /* Round 506: `sun_in` is the sun the lights' keep holds (no walk for it), `sun_out` where a walk leaves the one it found. */
  struct WorldTextureSnapshot {
    std::unique_ptr<ProceduralTexture> texture;
    int output = 0;
    void finish(Environment &env);
  };
  ProceduralTexturePtr world_texture(int &output);
  void load_surface_record(ProceduralTexture &texture);
  WorldTextureSnapshot snapshot_world_texture();
  void update_environment(const Vec3 *sun_in = nullptr, Vec3 *sun_out = nullptr);
  /* The sun's shadow map for these items, from the cache when its casters and the light are unchanged
   * (null without a sun or casters). */
  /* frame_only (task 0096): only the fitted frame, for the GPU views that render the map themselves. */
  const ShadowMap *update_shadow_map(const std::vector<DrawItem> &items, const LightingEnv &env, bool frame_only = false);
  void render_deferred(Renderer3D &r3d, RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, bool game,
                       bool scene_lights, const Camera *cam, const FilterStack *filters = nullptr);
  /* A camera's image through its filter components (ADR 0007): the raster stage, the internal
   * resolution scaled up nearest-neighbour, depth of field and the image passes. Without filters
   * it is render_deferred + camera_dof. rt keeps full-size depth and ids, and r3d is left bound to
   * rt for overlays. */
  void render_camera(Renderer3D &r3d, RenderTarget &rt, FilterTarget &ft, const Mat4 &v, const Mat4 &p, Vec3 eye, Vec3 forward, const GameObject *owner,
                     const Camera *cam, float aspect, bool game = true, bool scene_lights = true, bool animate = false);
  /* Round 538 (src/editor/panoramic_view.cpp): a panoramic camera's picture, from the cube faces it needs. */
  void render_panoramic(Renderer3D &r3d, RenderTarget &rt, const Mat4 &v, Vec3 eye, const GameObject *owner, const Camera *cam, bool game, bool scene_lights);
  std::map<const void *, PanoramicState> pano_;  // (one face target a view - its Renderer3D names it: the Game view and the Camera Preview no longer share and reallocate one)
  /* The enabled filter components on a camera's GameObject, in order. */
  const FilterStack &camera_filters(const GameObject *owner);
  struct FilterCacheEntry {
    uint64_t hash = 0;
    bool valid = false;
    FilterStack stack;
  };
  std::unordered_map<uint64_t, FilterCacheEntry> filter_cache_;  // by camera object id
  /* Edits an object's Camera Filters stack (ADR 0008): op "add" (name; creates the component),
   * "remove" i, "move" i to j, "reset" i. One undo step each. The Inspector's menus and the
   * `filter` console command both use it. */
  bool filter_stack_op(uint64_t object_id, const std::string &op, int i = 0, int j = 0, const std::string &name = "");
  /* preview: the Preview Resolution % and Preview Samples settings (a quick look
   * before the real render). open_window: bring the Render window forward. */
  void start_final_render(bool preview = false, bool open_window = true);
  uint64_t live_preview_hash();
  uint64_t trace_settings_hash();
  uint64_t camera_render_hash(const GameObject *owner, Camera *cam);
  uint64_t camera_render_hash(const GameObject *owner, Camera *cam, uint64_t scene_hash);
  void draw_camera_preview(const Recti &view);  // Unity's Camera Preview inset
  void step_final_render();
  void save_render(const std::string &to = "", std::string *reference_digest = nullptr);
  uint64_t scene_render_hash(bool memo = true);
  uint64_t scene_render_hash_walk(bool memo);  // (round 435: every object, every time - what the kept hash is checked against)
  uint64_t scene_hash_tail();                  // (the environment and the editor's generations: cheap, read every call)
  bool scene_hash_volatile() const;            // (Play, a clip playing, a stroke, Live Link clients: the scene changes behind the counter)
  /* Round 435 (ADR 0115): the scene hash kept while the change counter, the tail and the scene hold still; walked again
   * on the first call of every `scene_hash_check_every_`th frame to check the counter missed nothing. */
  struct SceneHashMemo {
    const Scene *scene = nullptr;
    uint64_t serial = 0, epoch = 0, tail = 0, hash = 0, frame = 0, checked = 0;
    bool valid = false;
  } scene_hash_memo_;
  uint64_t hash_frame_ = 1;          // (counts frames for the memo)
  int scene_hash_check_every_ = 8;   // (1 in the tests and the soak: every frame)
  uint64_t scene_hash_misses_ = 0;   // (since start: a writer the counter missed)
  uint64_t object_render_hash(GameObject &g, bool memo);
  bool camera_for_render(Mat4 &view, Mat4 &proj, float aspect);
  void draw_grid(Renderer3D &r3d);
  void draw_scene_icons(const Recti &r);
  void draw_view_gizmo(const Recti &r);
  Recti view_gizmo_rect(const Recti &view) const;
  void draw_scene_overlay_bar(const Recti &r);
  bool gizmo_update(const Recti &r, bool before_play_solve = false);  // returns true if the gizmo owns the mouse
  bool is_pose_gizmo(const std::vector<GameObject *> &objects) const;
  void capture_play_gizmo_release(const platform::Event &e);
  void prepare_play_gizmo(double now);
  void apply_play_gizmo();
  void end_play_gizmo();
  Recti below_view_header(const Recti &r) const;
  void begin_scene_projection(const Recti &view);
  bool gizmo_scale_handle_hot() const;  // (round 496: the Scale tool's handle was under the mouse last frame - it wins a press over a Blockout piece's own handle)
  void draw_gizmo(const Recti &r);
  void pick(const Recti &r, int mx, int my, int mode);
  void box_select(const Recti &r, Recti box, int mode);
  uint64_t pick_wire_object(const Recti &r, int mx, int my, int radius);  // Display As Wire / Bounds objects
  /* Curve objects (task 0042): their lines and, for the active one, its control points; a click on a point selects it
   * (Shift toggles) and the gizmo then moves the selected points. */
  void draw_curve(const GameObject &g, const Curve &c);
  void draw_lattice(const GameObject &g, const Lattice &l);
  void draw_bone(const GameObject &g, const Bone &b);  // Blender's octahedral bone (task 0047)
  /* Rigging (task 0047): bone add <parent> [length], armature reset|apply [root], skin bind [object]. */
  void rig_command(const std::vector<std::string> &t);
  void overlay_command(const std::vector<std::string> &t);  // the Scene view's overlay layers (task 0146)
  bool armature_pose(GameObject *root, bool apply_as_rest);  // Reset Pose (false) / Apply as Rest (true)
  enum class SkinBind { Inpaint, Envelope };
  bool skin_bind(GameObject *g, SkinBind how = SkinBind::Inpaint);
  bool skin_transfer(GameObject *source, GameObject *target);  // the body's weights onto clothing (task 0057)
  void skin_command(const std::vector<std::string> &t);       // skin bind | transfer | cancel
  bool run_skin_job(GameObject *g, const char *label, std::vector<std::string> names, SkinWeightJob::Solve solve, uint64_t source = 0);
  void poll_skin_job();    // each frame: a finished background solve lands
  bool finish_skin_job();  // applies the result as one undo step
  void give_skin_modifier(GameObject *target, uint64_t source);
  void draw_skin_job_progress(ui::Layout &lay);
  std::vector<GameObject *> skeleton_roots() const;  // (task 0259: every object carrying an Armature - what a Skin modifier names)
  uint64_t skin_pick_root_ = 0, skin_pick_for_ = 0;  // (the Skin section's Skeleton dropdown, and the mesh it was made for)
  void draw_skin_bind_buttons(GameObject *g, ui::Layout &lay);
  /* The Animation window (task 0059, animation_window.cpp). */
  AnimEditorState anim_;
  /* ---- Physics for animation (tasks 0115-0122, body_ui.cpp) ---- */
  struct BodyView {
    bool show_com = false;  // the center of mass's path over the clip, drawn in the Scene view
    uint64_t key = 0;       // what the body and the path were made for (body_refresh)
    body::Body body;
    std::vector<Vec3> path;  // the center of mass at each frame from first to last
    float first = 0.0f, last = 0.0f;
    /* Ballistic flight (task 0117): the corrected clip shown as a ghost and as frame colours until applied. */
    bool ghost = false;
    body::FlightResult flight;
    uint64_t flight_clip_version = 0;  // the clip it was worked out for (edited since: shown no more) ...
    uint64_t flight_root = 0;          // ... and whose: another character's clip is never shown or written with it
    std::weak_ptr<AnimationClip> flight_clip;  // (weak: a clip gone with its scene never matches one made where it was)
    size_t builds = 0;                 // bodies built (tests: the overlay doesn't build one a frame)
    std::vector<std::vector<std::pair<Vec3, Vec3>>> ghost_bones;  // per frame: each bone, head to tip, corrected
    std::string kind = "Flight";       // what the ghost shows: a flight's correction or AutoPhysics' (task 0119)
    /* AutoPhysics' solve on a worker (a few hundred milliseconds): sampled here, solved there, keyed here when done. */
    struct Solve {
      std::string kind;  // "AutoPhysics", "Ragdoll"
      std::thread thread;
      std::atomic<bool> done{false}, cancel{false};
      bool ok = false;  // (the result, made on the thread from its own copies)
      body::FlightResult result;
      std::string error;
      double ms = 0.0;
      std::weak_ptr<AnimationClip> clip;
      uint64_t clip_version = 0, root = 0;
      ~Solve() {
        cancel = true;
        if (thread.joinable()) thread.join();
      }
    };
    std::unique_ptr<Solve> solve;
  } body_;
  bool body_refresh();
  bool flight_current(const AnimationClip *clip);  // the flight shown is this clip's, as it is now
  void draw_body_overlay();
  void draw_body_strip(const Recti &ruler, float end);
  void body_command(const std::vector<std::string> &t);
  void body_contacts_command(const std::vector<std::string> &t);
  void body_flight_command(const std::vector<std::string> &t);
  void body_physics_command(const std::vector<std::string> &t);
  void body_ragdoll_command(const std::vector<std::string> &t);
  void body_start(const char *kind, const AnimationClipPtr &clip, GameObject &root,
                  const std::function<bool(BodyView::Solve &, body::FlightResult &, std::string &)> &work);
  void body_show_result(GameObject &root, const AnimationClipPtr &clip, const char *kind);
  void body_poll();
  /* ---- Spring bones (task 0120, spring_ui.cpp) ---- */
  struct SpringView {
    struct Row {
      uint64_t id = 0;  // the chain's first bone (by id: Play, undo and loading replace the objects)
      size_t bones = 0;
      int label = 0;
      bool named = false, ignored = false, added = false, tick = false;
    };
    std::vector<Row> found;  // the last Find, for the skeleton `root`
    uint64_t root = 0;
    bool with_ignored = false;
  } spring_;
  GameObject *spring_root();
  GameObject *spring_bone_named(const std::string &name);
  GameObject *spring_first_of(GameObject &bone);
  void spring_find(bool with_ignored);
  SpringView::Row *spring_row(const GameObject &first);
  void spring_unignore(GameObject &first);
  void spring_pick_label(GameObject &first, SpringView::Row &r, int kind);
  void finish_anim_toolbar(int rows);
  int anim_bar_rows_ = 1;  // (round 324: the Animation toolbar's rows, wrapped when narrow)
  void spring_set_label(GameObject &first, int label);
  void spring_apply();
  void spring_add(GameObject &bone, int label);
  void spring_remove(GameObject &bone);
  void spring_bake();
  void spring_command(const std::vector<std::string> &t);
  void draw_spring_section(ui::Layout &lay, GameObject *root, GameObject *bone);
  /* ---- Animation assistants (task 0124, ADR 0045, assist_prefs.cpp): each switched on in Preferences ---- */
 public:
  enum class Assist { Physics, Walk, Footsteps, Locomotion, Ai, Count };
  bool assist_on(Assist a) const;
  void assist_set(Assist a, bool on);
  void assist_command(const std::vector<std::string> &t);

 private:
  /* Round 368 (sculpt.cpp): the pen's pressure through one curve for Sculpt and Paint (Preferences keep it); a console
   * dab's pen (sculpt_pen_for_test); the dab's plane lean from the pen's tilt, in the object's space. */
  std::vector<Vec2> pen_curve_ = {{0.0f, 0.0f}, {1.0f, 1.0f}};
  float pen_pressure(float p) const;
  Vec2 sculpt_dab_tilt_{0.0f, 0.0f};
  bool sculpt_dab_eraser_ = false, sculpt_dab_pen_ = false;
  Vec2 sculpt_tilt_now_{0.0f, 0.0f};  // (this dab's tilt, 0 with Use Tilt off)
  Vec3 sculpt_lean_dir_{0.0f, 0.0f, 0.0f};  // (this instance's lean, mirrored with it - review 368)
  float sculpt_lean_angle_ = 0.0f;
  bool pen_curve_dirty_ = false;  // (saved once the drag ends - review 368)
  std::shared_ptr<PackageJob> pkg_job_, pkg_last_;  // (round 369: the unpacking under way, the last one finished)
  std::shared_ptr<GlossJob> gloss_job_;  // (round 485: the textures being measured for Unity materials' gloss)
  std::set<std::string> gloss_failed_;   // (...and the ones that could not be read, or were left when the job was cancelled: not sent again on their own - `unity rematerials` asks again)
  void stop_unity_gloss();
  std::shared_ptr<ExportJob> export_job_, export_last_;  // (round 372)
  void poll_unity_export();
  void stop_unity_export();
  void poll_unity_package();
  void stop_unity_package();
  Vec3 sculpt_leaned(Vec3 n) const;
  void sculpt_console_dab(float x, float y, float p);
  void draw_pen_curve(Reflector &br);
  bool assist_[(int)Assist::Count] = {true, true, false, false, false};  // (physics tools and Walk Cycle on - round 367, finding 12; the rest off)
  bool assist_require(Assist a);
  bool assist_pref(const std::string &key, const std::string &value);
  std::string assist_prefs_text() const;
  void draw_assist_settings();
  /* ---- Walk Cycle (task 0125, walk_ui.cpp) ---- */
  struct WalkView {
    gait::WalkSettings settings;
  } walk_;
  gait::Rig walk_rig();
  void walk_preset(const std::string &name);
  void walk_generate();
  void draw_walk_section(ui::Layout &lay);
  void walk_command(const std::vector<std::string> &t);
  /* ---- Footsteps along a path (task 0126, footsteps_ui.cpp) ---- */
  std::string steps_path_;  // the Rigging window's Path field
  GroundGrid play_ground_;  // Locomotion's ground in Play: the scene's static meshes, gathered at Play start (task 0127)
  /* ---- AI inbetweening (tasks 0129-0130, ai_ui.cpp) ---- */
  struct AiJob {
    std::atomic<bool> done{false};
    ai::Request req;
    std::vector<float> result;
    std::string error;
    uint64_t clip_version = 0;
    std::weak_ptr<AnimationClip> clip;  // the clip and character it was made for (another one's never gets it)
    uint64_t root = 0;
    double ms = 0.0;
    std::shared_ptr<ai::Runtime> rt;
    ai::Head head;  // (a fine-tuned correction, when on)
  };
  /* A slow AI chore (a check, an install from a file) on a worker; logged when done. */
  struct AiChore {
    std::atomic<bool> done{false};
    bool ok = false;
    std::string what, message;
  };
  /* Fine-tuning on the character's clips (task 0131): on a worker, with progress and Stop. */
  struct AiTune {
    uint64_t notice_id = 0;
    std::atomic<bool> done{false}, cancel{false};
    std::atomic<int> progress{0}, total{0};
    std::shared_ptr<ai::Runtime> rt;
    std::vector<std::pair<std::vector<float>, int>> clips;  // each clip's frames on the model's skeleton, and how many
    int style = 0;
    ai::Head head;
    std::string error, path, character;
  };
  struct AiState {
    std::shared_ptr<ai::Runtime> rt;  // ONNX Runtime and the model, loaded on first use (on the job's thread)
    std::shared_ptr<AiJob> job;
    int style = 0;
    uint32_t seed = 0;                // 0: as the keys say; others: Variation's
    bool ghost = false;
    ai::Span span;
    AnimationClip result;             // the clip with the span made (Apply writes its tracks)
    uint64_t clip_version = 0;        // the clip's when made (changed since: stale)
    std::weak_ptr<AnimationClip> clip; // which clip, and whose (another selected: no ghost, no Apply)
    uint64_t root = 0;
    ai::ModelInfo info;               // the install's inbetween.json, read once (cleared on install / remove)
    bool info_read = false;
    std::shared_ptr<AiChore> chore;   // ai check / ai install <file>: on a worker
    std::vector<std::vector<std::pair<Vec3, Vec3>>> poses;  // each made frame's bones, for the ghost
    bool never_ask = false, asked = false;
    std::shared_ptr<AiTune> tune;
    ai::Head head;                    // the fine-tuned correction for `head_for` (task 0131)
    std::string head_for;             // the character it belongs to
    bool head_on = true;              // off: the shipped model alone
  } ai_;
  void ai_finetune(const std::string &sub);
  static void ai_fit(AiTune &t);
  void poll_ai_tune();
  std::string ai_head_path(const GameObject &root) const;
  bool ai_head_ready(const GameObject &root);
  bool ai_current(GameObject *root, const AnimationClipPtr &clip) const;
  void ai_chore(const std::string &what, const std::function<bool(std::string &)> &fn);
  void ai_shutdown();
  bool ai_info(ai::ModelInfo &info);
  void ai_generate(int from, int to);
  void poll_ai();
  void draw_ai_overlay();
  void draw_ai_toolbar(int &x, int y, int bh);
  void ai_apply();
  void ai_command(const std::vector<std::string> &t);
  void ai_install(const std::string &archive);
  bool offer_ai();
  void draw_ai_dialog(const std::function<void()> &close);
  void draw_ai_settings(const Recti &row);  // (on the AI Inbetweening switch's row)
  void ai_switched_on();
  bool ai_pref(const std::string &key, const std::string &value);
  std::string ai_prefs_text() const;
  void steps_focus();
  GameObject *steps_group();
  std::vector<steps::Plan::Print> steps_prints(GameObject &group, std::vector<steps::Plan::Print> *planned = nullptr);
  GameObject *steps_root();
  std::function<bool(Vec3, Vec3 &, Vec3 &)> steps_ground(const GameObject *root, const GameObject *path);
  bool steps_apply(const steps::Plan &plan, const std::vector<steps::Plan::Print> &planned, const std::string &path_name, const char *label);
  void steps_walk_path(const std::string &curve_name, bool keep_moved);
  void steps_update();
  void steps_command(const std::vector<std::string> &t);
  void draw_steps_section(ui::Layout &lay);
  void draw_footprint_soles();
  void draw_footprint_frames(const Recti &view);
  /* ---- AutoPosing (task 0122, autopose_ui.cpp) ---- */
  struct AutoPoseView {
    bool on = false;
    uint64_t bone = 0, armature = 0;                        // the drag under way (0: none)
    std::vector<std::pair<uint64_t, Transform>> start;      // everything under the armature as the drag started
    body::Body body;
    uint64_t body_key = 0;                                  // what `body` was weighed for (body::body_key)
    size_t body_builds = 0;                                 // (round 468: how often it was weighed - a test tells a rebind from a rebuild)
    autopose::Rig buffer;                                   // (round 473) the pose the solver works on; its `start` is the drag's start pose
    uint64_t buffer_scene = 0;                              // the Scene::serial it was built for (an undo swaps the scene for a copy)
    size_t buffer_builds = 0;                               // (how often it was built: a test tells a rebuild from a kept one)
    std::vector<uint64_t> pins;                             // this drag's pinned bones
    struct Ik {
      uint64_t bone, target, pole;
    };
    std::vector<Ik> iks;                                    // this drag's IK chains (their targets and poles follow the pose)
    std::vector<uint64_t> locks;                            // bones the user keeps where they are (cleared with the scene)
    autopose::Result last;
    /* Puppet Posing's prior (task 0280): loaded on a thread of its own when AutoPosing turns on (a session takes a
     * moment to make), used by the drag once there; the rig as the prior reads it, for this drag. */
    struct PriorLoad {
      std::atomic<bool> done{false};
      std::unique_ptr<ai::PriorModel> model;
      std::string error;
    };
    std::shared_ptr<PriorLoad> prior;
    bool use_prior = true;                                  // (the Puppet menu's Use the Pose Prior; autopose prior on|off)
    gait::Rig rig;                                          // this drag's rig (the prior's mapping)
    std::vector<std::pair<uint64_t, uint64_t>> fk;          // this drag's bones with FK controls: (bone, control)
    bool used_prior = false;
    double prior_ms = 0.0;
    int reach = 0;  // (task 0281: frames each side an edit fades into; 0 the playhead's key only)
    /* Round 474: autopose_pins' answer and what it was worked out from (the handles ask for it every frame). */
    struct PinCache {
      bool valid = false;
      uint64_t arm = 0, dragged = 0, scene = 0, structure = 0, contacts = 0, active = 0;  // (active: the contacts that hold at the playhead)
      const AnimationClip *clip = nullptr;
      std::vector<uint64_t> locks, pins;
      size_t walks = 0;  // (how often the scene was walked for it: a test says 0 while nothing changes)
    } pin_cache;
  } autopose_;
  ai::PriorModel *autopose_prior();  // the loaded prior, or null (and its load started)
  void autopose_begin(GameObject &bone);
  void autopose_begin_puppet(GameObject &arm);
  void autopose_buffer(GameObject &arm);  // the pose buffer, built again when the scene or its structure changed under the drag
  /* Puppet Posing's handles (task 0281, puppet_ui.cpp). */
  struct PuppetView {
    uint64_t arm = 0, key = 0;     // the rig mapped, and as what (body::body_key)
    std::vector<uint64_t> handles; // the hands, the feet, the head, the hips
    uint64_t part[6] = {}, found[6] = {};  // (each handle's bone, and the one the analysis found: round 324)
    uint64_t dragging = 0, hover = 0, selected = 0;  // (round 346: a control clicked - selected; double-clicked - pinned)
    std::vector<uint64_t> extra;  // (round 347: the Armature's Extra Controls' bones)
    Vec3 start, normal, bone_start;
    Vec2 press;
    bool moved = false, double_press = false;
  } puppet_;
  struct PuppetControl {
    Vec3 at;
    float r = 0.1f;
    int kind = 0;  // 0 a ring, 1 a box
    uint32_t color = 0;
  };
  PuppetControl puppet_control(int k, const GameObject &bone, float size) const;
  float puppet_control_size(const GameObject &arm);
  GameObject *puppet_rig_of(GameObject *g);
  std::vector<std::pair<int, uint64_t>> puppet_control_list() const;
  /* Round 348: an IK between IK and FK (its Weight 1 or 0) without the pose jumping: to FK the bones keep the solved
   * pose; to IK (and Match) the target and the pole go where the pose has the tip and the bend. Keyed with Record on.
   * Mode: 0 FK, 1 IK, 2 Match (the handles only). */
  bool ik_switch(GameObject &owner, int mode);
  bool ik_switch_keys(GameObject &owner, IKConstraint &c, int mode, float was, const char *label);
  void warn_ik_reshaped(GameObject &owner, const IKConstraint &c, const std::vector<Quat> &before);
  /* The same on a limb of the selected character's rig: 0 left arm, 1 right arm, 2 left leg, 3 right leg. */
  bool limb_ik(int limb, int mode);
  GameObject *limb_ik_owner(int limb);
  void draw_puppet_fkik_items();
  void draw_puppet_controls_extras(GameObject &arm, ui::Layout &lay);
  std::vector<std::string> puppet_problems_;  // (round 347: the analysis' problems shown, and what they were found for)
  uint64_t puppet_problems_key_ = 0;
  /* A bone selected by its control while AutoPosing (round 346): posed by the control, no gizmo drawn over it. */
  bool puppet_control_selected() const { return autopose_.on && puppet_.selected && puppet_.selected == active_ && selection_.size() == 1; }
  const std::vector<uint64_t> &puppet_handles();
  const std::vector<uint64_t> &rig_ends();
  void puppet_set_handle(int k, const std::string &bone);
  int puppet_handle_index(const std::string &w);
  void draw_puppet_handle_items();
  bool puppet_pinned(GameObject &arm, uint64_t id);
  void draw_puppet_handles();
  bool puppet_handles_update(const Recti &view);
  bool puppet_drag(const Recti &view, float x, float y);
  bool puppet_press_point(const std::string &word, int &x, int &y, std::string &why);  // round 468: where `perf drag puppet` presses
  /* Motion trails and onion skin (task 0282, motion_trail.cpp). */
  struct TrailCache {
    bool show = false;
    int onion = 0, onion_step = 2;  // ghosts each side, every this many frames
    const AnimationClip *clip = nullptr;
    uint64_t hash = 0, arm = 0;
    std::map<int, std::vector<std::pair<uint64_t, std::pair<Vec3, Vec3>>>> frames;  // frame -> each bone's head and tip
    std::vector<int> todo;
    /* Round 474: the clip as the cache last saw it, so a key edit finds the frames it moves and samples those again (the
     * rest stand) instead of starting over; and how many frames were posed on the live scene for it (a test counts). */
    std::vector<AnimTrack> tracks;
    float length = 0.0f, frame_rate = 0.0f;
    bool loop = false;
    size_t samples = 0;
    uint64_t drag_bone = 0;
    int drag_key = 0;
    bool retime = false;
    Vec2 press;
  } trails_;
  void trail_refresh();
  bool trail_follow_edit(const AnimationClip &clip);  // (round 474: drops only the frames a key edit moved; false: the tracks differ, start over)
  std::vector<uint64_t> trail_bones();
  bool trail_at(uint64_t bone, int f, Vec3 &head) const;
  std::vector<int> trail_keys(uint64_t bone);
  void draw_trails();
  void draw_onion();
  bool trail_update(const Recti &view);
  bool trail_drag(float x, float y);
  void trail_retime(uint64_t bone, int from, int to);
  bool trail_command(const std::vector<std::string> &t);
  uint64_t puppet_overlay_key() const;
  /* The Zoetrope (task 0283, zoetrope.cpp). */
  struct ZoeView {
    bool on = false;
    int step = 2;
    Vec2 center;
    float span = 1.0f;
    uint64_t drag_bone = 0;
    int drag_cell = -1, frame = 0;
    Vec2 press;
    float scale = 1.0f;
    Vec3 start;
    std::unique_ptr<body::PoseGuard> guard;  // (the scene as the drag found it)
  } zoe_;
  int zoe_frame(int cell) const;
  bool zoe_project(int f, const Recti &cell, std::vector<std::pair<uint64_t, std::pair<Vec2, Vec2>>> &out);
  void zoe_frame_fit();
  void draw_zoetrope(const Recti &strip);
  void zoetrope_input(const Recti &strip, int w, int gap);
  void zoe_drag();
  bool zoetrope_command(const std::vector<std::string> &t);
  /* Motion Check, the smooth brush, Lock in Place (task 0284, motion_check_ui.cpp). */
  std::vector<motion::Issue> motion_issues_;
  std::vector<std::string> anim_brush_paths();
  void motion_check_run();
  void motion_check_fix(size_t i);
  bool anim_smooth_brush(const Recti &sheet, float end);
  void anim_lock_selected();
  void motioncheck_command(const std::vector<std::string> &t);
  bool anim_motion_command(const std::vector<std::string> &t);
  void draw_puppet_menu();
  std::vector<GameObject *> autopose_pins(GameObject &arm, GameObject &dragged);
  std::vector<GameObject *> autopose_pins_walk(GameObject &arm, GameObject &dragged, const AnimationClipPtr &clip);
  void autopose_to(GameObject &bone, Vec3 target);
  void autopose_end();
  bool autopose_gizmo(uint64_t id, Vec3 target);
  void autopose_command(const std::vector<std::string> &t);
  /* The Sequencer window (task 0062, sequencer_window.cpp). */
  SeqEditorState seqr_;
  std::vector<std::string> seq_paths_;
  double seq_paths_listed_ = -100;
  std::vector<std::pair<Recti, int>> drop_seq_tracks_;  // the Sequencer's tracks a dragged .anim lands on
  GameObject *seq_root();
  SequencePtr seq_sequence();
  SequencePtr seq_new(GameObject *root, const std::string &name);
  void note_sequence_edit(Sequence &s);
  bool seq_edit(const char *label, const std::function<void(Sequence &)> &edit);
  bool seq_move_track(int from, int to);
  void seq_apply();
  void seq_set_frame(float f);
  void seq_set_preview(bool on);
  void seq_save_pose(GameObject *root);
  void seq_remember_new_targets(const Sequence &s);
  void seq_tick();
  void seq_reset();
  void seq_drag_cancel();
  bool seq_add_clip(const std::string &clip, int track, float start, const std::string &target = "");
  SeqInstance *seq_selected(Sequence &s, int *track = nullptr, int *index = nullptr);
  bool seq_move(const std::string &name, int track, float start);
  bool seq_trim(const std::string &name, float trim_in, float trim_out, float start);
  bool seq_set_volume(const std::string &name, float volume);  // (round 365)
  bool seq_rename(const std::string &from, const std::string &to);
  void seq_delete_selected();
  float seq_frame_at(const Recti &lanes, int x, float end) const;
  int seq_x_of(const Recti &lanes, float frame, float end) const;
  bool seq_bar_under(const Sequence &s, const Recti &lanes, int lane_h, float end, int mx, int my, std::string &name, int &part);
  void draw_seq_toolbar(const Recti &bar, GameObject *root);
  void seq_pick(GameObject *root, const std::string &path);
  const std::vector<std::string> &seq_paths();
  void draw_seq_lanes(const Sequence &s, const Recti &list, const Recti &lanes, int lane_h, float end);
  bool seq_drag_result(const Sequence &s, const Recti &lanes, int lane_h, float end, int mx, int my, SeqInstance &out, int &track) const;
  void seq_lanes_input(const Sequence &s, const Recti &ruler, const Recti &lanes, int lane_h, float end);
  void seq_end_drag(const Sequence &s, const Recti &lanes, int lane_h, float end);
  void draw_seq_details(Sequence &s, const Recti &r);
  void draw_seq_triggers(Sequence &s, const Recti &r);
  void draw_sequencer_window(const Recti &r);
  /* ---- Live Link (task 0172, ADR 0055: livelink.cpp, livelink_window.cpp) ---- */
  void draw_livelink_window(const Recti &r);
  /* ---- Editing (task 0181, ADR 0058: editing_window.cpp) ---- */
  bool edit_open_file(const std::string &path);  // an image or an .edit
  bool edit_open_poll();                          // round 508: the finished background read opens, once a frame the window draws (and the console's commands ask)
  void edit_opened(const std::string &path, bool is_edit);
  bool edit_open_render();
  void edit_open_dialog();
  std::string edit_default_export_path() const;
  bool edit_export(const std::string &path);  // "" -> Renders/<name>_edit.png
  void edit_export_dialog();
  bool edit_save(const std::string &path);  // "" -> beside the source
  void edit_list();
  void edit_command(const std::vector<std::string> &t, const std::string &line);
  void edit_curve_command(const std::vector<std::string> &t);
  void edit_update_display();
  int edit_preview_side() const;
  int edit_shown_side_ = 0, edit_before_w_ = 0, edit_before_h_ = 0;
  float edit_shown_scale_ = 1.0f;  // (the shown picture's size over the full result's: a preview's)
  double edit_shown_ms_ = 0;
  void draw_editing_window(const Recti &r);
  void draw_editing_canvas(const Recti &r);
  void draw_edit_panel(const Recti &r);
  void draw_edit_targets(ui::Layout &lay);
  void draw_edit_step(ui::Layout &lay, int step);
  void draw_edit_field(ui::Layout &lay, int step, const edit::FieldInfo &f, float value);
  void draw_edit_curve(ui::Layout &lay, int step);
  void draw_curve_box(const Recti &box, const std::vector<Vec2> &pts, int ch);
  Vec2 curve_to_px(const Recti &box, Vec2 p) const;
  int curve_point_near(const Recti &box, const std::vector<Vec2> &pts) const;
  void edit_curve_input(const Recti &box, int step, int ch);
  void edit_curve_drag_to(const Recti &box, int step, int ch);
  bool edit_window_has_mouse();
  void draw_edit_step_fields(ui::Layout &lay, int step);
  /* Textures and the camera look (task 0183: editing_textures.cpp) */
  bool edit_open_texture(const std::string &name);
  bool edit_apply_to_texture();
  TextureLayer *add_edit_layer(ProceduralTexture &pt, const std::string &image);
  bool set_layer_field(TextureLayer &layer, const std::string &field, const std::string &value);
  bool edit_use_as_camera_look();
  struct CameraLook {
    ColorGradingEffect cg;
    VignetteEffect vg;
    SharpenEffect sh;
    bool graded = false, vignette = false, sharpen = false;
    std::string skipped;
  };
  bool camera_look_step(const edit::Adjustment &a, CameraLook &look);
  bool camera_look_effect(const edit::Adjustment &a, CameraLook &look);
  template<class T> T *camera_effect(CameraFilters &cf);
  std::string edit_texture_asset_;  // the texture asset the Editing tab has open ("" for an image or a render)
  /* Masks (task 0182: editing_masks.cpp) */
  void edit_mask_command(const std::vector<std::string> &t);
  bool edit_mask_edit_parts(const std::vector<std::string> &t, int step, std::vector<edit::MaskPart> &parts);
  void edit_mask_select(int step, int part);
  void edit_mask_part_removed(int step, int j);
  void edit_mask_paint(int step, int part, float u, float v, float radius, float flow, bool erase, bool record);
  void draw_edit_mask(ui::Layout &lay, int step);
  void draw_edit_mask_part(ui::Layout &lay, int step, int part);
  void draw_edit_mask_params(ui::Layout &lay, int step, int part, std::vector<edit::MaskPart> &parts);
  void draw_edit_brush_row(ui::Layout &lay, int step, int part, std::vector<edit::MaskPart> &parts);
  bool edit_mask_on_picture() const;
  void draw_edit_mask_overlay(const Recti &dst, const Recti &clip);
  void edit_mask_input(const Recti &dst, const Recti &clip);
  std::vector<Vec2> draw_mask_handles(const Recti &dst, const edit::MaskPart &m);
  void edit_mask_brush(const Recti &dst, Vec2 mouse, bool inside);
  float edit_brush_pressure() const;
  float edit_brush_radius() const;
  bool edit_mask_show_ = false, edit_brush_erase_ = false, edit_brush_stroke_ = false, edit_handle_moved_ = false;
  int edit_mask_step_ = -1, edit_mask_part_ = -1, edit_handle_drag_ = -1;
  Vec2 edit_brush_last_{0, 0};
  float edit_brush_size_ = 0.05f, edit_brush_hardness_ = 0.5f;
  std::string edit_mask_key_;
  std::vector<float> edit_mask_weights_;
  int edit_mask_w_ = 0, edit_mask_h_ = 0;
  std::string edit_default_save_path() const;
  edit::Doc edit_doc_;
  int edit_opened_ = 0;  // (counts documents opened: the display's key)
  std::vector<uint32_t> edit_after_px_, edit_before_px_;
  int edit_after_w_ = 0, edit_after_h_ = 0;
  std::string edit_shown_key_, edit_before_key_;
  float edit_zoom_ = 0;  // 0: fit
  Vec2 edit_pan_{0, 0};
  float edit_split_ = -1.0f;  // the before / after line across the picture (0-1), -1 off
  bool edit_split_drag_ = false;
  ui::Id edit_drag_id_ = 0;  // the slider being dragged (one undo step a drag)
  int edit_curve_channel_ = 0, edit_hsl_band_ = 0, edit_panel_h_ = 0;
  int edit_curve_drag_ = -1, edit_curve_step_ = -1, edit_curve_ch_ = 0;  // the curve point dragged, and whose
  Recti edit_canvas_rect_{0, 0, 0, 0}, edit_window_rect_{0, 0, 0, 0};
  void uv_report_log();     // task 0179: `uv report`
  void uv_parts_command(const std::vector<std::string> &t);
  bool uv_parts_settings(const std::vector<std::string> &t);  // (task 0287: without the unwrap)
  float part_tau_ = 1.25f;  // Part Unwrap's distortion bound (`uv parts <bound>`)
  bool part_multi_tile_ = false;
  /* Task 0180: PartField's learned part tree (off by default: its weights are NVIDIA's, non-commercial, and the user
   * installs a conversion of their own), loaded when first needed. */
  bool part_semantic_ = false;
  std::unique_ptr<partfield::Model> partfield_;
  bool partfield_features(const Mesh &m, std::vector<float> &features, int &dims);
  void livelink_command(const std::vector<std::string> &t);
  void livelink_status();
  artist126::mesh::Event link_history_ = artist126::mesh::Event::Edit;
  bool link_drag_ = false;
  void livelink_tick();  // once a frame, after the scene's changes
  /* Round 383: VR View (render/xr.h) - a headset sees the scene at 1:1, its stage at y = 0 below where the Scene view
   * looks, facing as it faces; each eye drawn as the Game view draws (render_deferred, at vr_resolution_). */
  std::unique_ptr<xr::Session> vr_;
  float vr_resolution_ = 0.5f;
  xr::Stage vr_stage_;  // (where the headset's floor stands in the scene: the Scene view's pivot at start, moved by the hands)
  /* Round 384: the hands' gestures - a grab (one hand moves the world, two also turn and scale it), the teleport arc
   * while the right trigger is held, the right stick's snap turn, the tape measure the right primary button toggles. */
  xr::Grab vr_grab_;
  int vr_grab_hands_ = 0;
  xr::Arc vr_arc_;
  bool vr_aiming_ = false, vr_tape_ = false, vr_primary_was_ = false, vr_turned_ = false;
  float vr_tape_m_ = 0.0f;
  double vr_last_tick_ = 0.0;
  void vr_hands(double dt);
  bool vr_segment_hit(Vec3 a, Vec3 b, Vec3 &hit, Vec3 &normal);
  /* The arc's hit test: a segment BVH per mesh, made on a worker on its first aim and again when the mesh changes
   * (review 384: every triangle of the scene had been tested 60 times a frame; a 180,000-triangle mesh's BVH takes
   * 80 ms to make). Until it lands the arc passes through that mesh, or uses its last one. */
  struct VrBvh {
    uint64_t version = 0, deform = 0, seen = 0;  // (the mesh's version and deform_version it was made for; the arc that last asked)
    size_t tris = 0;
    std::shared_ptr<const xr::SegmentBvh> bvh;
    std::future<std::shared_ptr<const xr::SegmentBvh>> job;
  };
  std::unordered_map<uint64_t, VrBvh> vr_bvh_;  // (by Mesh::uid: a freed mesh's address reused never finds its BVH - re-check 384)
  /* An arc's meshes, gathered once per arc (re-check 384: every segment had walked the scene). */
  struct VrTarget {
    Mat4 inv;
    const xr::SegmentBvh *bvh;
  };
  std::vector<VrTarget> vr_targets_;
  uint64_t vr_arc_stamp_ = 0;
  void vr_gather_targets();
  xr::Grab vr_grab_begin(int held, const xr::Hand &l, const xr::Hand &r) const;
  Mat4 vr_last_view_;  // (the view the last eye was drawn with: the tests' check that the hands move it on their own frame)
  /* Round 385 (task 0362): sketching in VR - the right trigger draws ribbons or tubes into the Stroke object
   * (vr_sketch.cpp). */
  bool vr_sketch_ = false, vr_tube_ = false, vr_sk_drawing_ = false;
  int vr_colour_ = 0;
  float vr_brush_ = 0.01f;  // metres, at life size
  std::vector<Vec3> vr_sk_pts_, vr_sk_ups_;  // the stroke under way (world)
  std::vector<float> vr_sk_w_;
  bool vr_sk_flick_colour_ = true, vr_sk_flick_size_ = true, vr_sk_x_was_ = false;
  uint64_t vr_sk_obj_ = 0;  // (VR's Stroke object)
  size_t vr_sk_chunk_ = 100000;
  int vr_sk_parts_ = 1;  // (vertices: past this VR's Stroke object is full and the next stroke starts another)
  GameObject *vr_sketch_object();
  Vec3 vr_sketch_tip(const xr::Hand &h) const;
  void vr_sketch_hands(const xr::Hand &l, const xr::Hand &r, int held);
  void vr_sketch_sample(const xr::Hand &r);
  int vr_sketch_slot(GameObject &g, int colour);
  void vr_sketch_commit();
  void vr_sketch_undo();
  void vr_sketch_overlay(const std::function<void(Vec3, Vec3, uint32_t, float)> &line);
  void vr_sketch_command(const std::vector<std::string> &t);
  /* Round 386 (task 0363): painting in VR - the right controller's ray paints the object in Paint mode (vr_paint.cpp). */
  bool vr_paint_ = false, vr_pt_stroking_ = false, vr_pt_aimed_ = false, vr_pt_erase_ = false;
  float vr_paint_radius_ = 0.03f;  // metres, at life size
  Vec3 vr_pt_hit_, vr_pt_last_, vr_pt_from_, vr_pt_axis_, vr_pt_right_, vr_pt_down_;  // (the last hit and the last ray's frame: the dabs between frames follow the ray, re-hit)
  bool vr_pt_flick_size_ = true, vr_pt_flick_opacity_ = true;
  void vr_paint_frame(const xr::Hand &r, Vec3 &from, Vec3 &axis, Vec3 &right, Vec3 &down) const;
  bool vr_paint_ray(Vec3 from, Vec3 axis, Vec3 &hit);
  const xr::SegmentBvh *vr_paint_bvh(bool fresh_only);
  void vr_paint_hands(const xr::Hand &l, const xr::Hand &r);
  void vr_paint_to(const xr::Hand &r);
  void vr_paint_begin(const xr::Hand &r);
  void vr_paint_dab(Vec3 hit, Vec3 axis, Vec3 right, Vec3 down, float trigger);
  void vr_paint_end();
  void vr_paint_undo();
  void vr_paint_overlay(const std::function<void(Vec3, Vec3, uint32_t, float)> &line);
  void vr_paint_command(const std::vector<std::string> &t);
  int vr_bvh_harvest();
  float vr_render_aspect();
  const xr::SegmentBvh *vr_bvh_of(const Mesh &m, int &building);
  void vr_overlay(const Mat4 &view, const Mat4 &proj, int width, int height);
  Image vr_img_;
  RenderTarget vr_rt_;
  Renderer3D vr_r3d_;
  std::string vr_why_;  // (why VR isn't running, for the status line and the button's tooltip)
  void vr_command(const std::vector<std::string> &t);
  bool vr_start(std::unique_ptr<xr::Runtime> rt, std::string &why);
  void vr_stop();
  void vr_tick();  // once a frame, after Live Link's
  bool vr_running() const { return vr_ && vr_->state() != xr::Session::State::Off && vr_->state() != xr::Session::State::Lost; }
  void vr_draw_eye(const Mat4 &view, const Mat4 &proj, Vec3 eye, int width, int height, uint32_t *pixels);
  void livelink_write_discovery();
  void livelink_remove_discovery();
  bool livelink_pref(const std::string &k, const std::string &v);
  std::string livelink_prefs_text() const;
  void draw_livelink_settings();
  /* Install a Bridge (task 0278, livelink_install.cpp). */
  std::string bridges_dir() const;
  std::string find_blender(std::string &version) const;
  bool install_bridge_blender();
  bool install_bridge_unity(const std::string &project);
  bool install_bridge_godot(const std::string &project);
  bool install_bridge_unreal(const std::string &project);
  void livelink_install_command(const std::vector<std::string> &t);
  void draw_bridge_install(ui::Layout &lay);
  void bridge_job_poll();
  struct BridgeJob {
    BridgeJob(const std::string &engine, ll125::BridgeAction action);
    const std::string label;  // Fixed before the worker starts, including while its result is pending.
    std::atomic<bool> done{false}, ok{false};
    std::string message;  // (written before `done`)
  };
  std::shared_ptr<BridgeJob> bridge_job_;
  static void run_blender_install(BridgeJob &job, const std::string &blender, std::string version, const std::string &from);
  bool seq_drop_clip(const std::string &abs_path, int mx, int my);
  void seq_command(const std::vector<std::string> &t);
  void seq_jump_command(const std::string &name, float blend);
  std::vector<std::pair<std::string, std::string>> clip_before_;  // clips' texts before their first edit since the last undo step
  std::vector<std::string> anim_clip_paths_;
  double anim_clip_paths_listed_ = -100;
  GameObject *anim_root();
  AnimationClipPtr anim_clip();
  AnimationClipPtr anim_new_clip(GameObject *root, const std::string &name);
  void anim_snapshot_shown();
  void anim_apply();
  void anim_set_frame(float f);
  void anim_set_preview(bool on);
  void note_clip_edit(AnimationClip &c);
  void restore_clip_texts(const std::vector<std::pair<std::string, std::string>> &texts, std::vector<std::pair<std::string, std::string>> *current);
  void anim_record_changes();
  bool anim_changed(uint64_t id, const std::string &property, int axis, float v) const;
  bool anim_record_vector(AnimationClip &clip, const std::string &path, int prop, const float *shown, const float *now, float frame);
  bool anim_record_object(AnimationClip &clip, GameObject &root, GameObject &g, const float *shown, const float *now);  // (round 472)
  bool anim_record_quat(AnimationClip &clip, const std::string &path, const GameObject &g, const float *shown, const float *now, float frame);  // (round 541: a "RotationQ" path)
  void anim_snapshot_others(GameObject &root, const AnimationClip *clip, const std::vector<GameObject *> &walk);  // (round 472)
  const std::vector<uint32_t> &anim_other_tracks(const AnimationClip &clip);  // (round 472)
  uint64_t record_reads_last_ = 0;  // (round 472: the objects Record read the numbers of in its last pass)
  void anim_reset();
  void retarget_clip_references(const std::string &from, const std::string &to);
  void anim_tick();
  void anim_edit_keys(const char *label, const std::function<void(AnimationClip &)> &edit);
  void anim_add_key(size_t track, float frame);
  void anim_delete_selected();
  void anim_move_selected(float delta);
  void anim_set_interp(int interp);
  void anim_copy();
  void anim_paste();
  void anim_add_property(GameObject *g, const std::string &property, int axes);
  /* Round 335: any field of an object keyed from the Inspector (right-click its name > Insert Keyframe, or I over it):
   * whether g can be keyed now (a clip on a root above it), a key of the property's axes at the playhead, and the
   * property's state for its marker (0 none, 1 animated, 2 a key on this frame). */
  bool anim_keyable(const GameObject *g);
  void anim_key_property(GameObject *g, const std::string &property, int axes);
  void anim_unkey_property(GameObject *g, const std::string &property, int axes);
  int anim_property_state(GameObject *g, const std::string &property);
  /* The root, clip and each animated property's state once a clip version and frame (the Inspector asks for every
   * field it draws, every frame). */
  struct AnimFieldCache {
    GameObject *root = nullptr;
    const AnimationClip *clip = nullptr;
    uint64_t version = 0, ui_frame = ~0ull;
    float frame = -1.0f;
    std::unordered_map<std::string, int> state;  // "path|property" -> 1 animated, 2 a key on this frame
  } anim_field_cache_;
  void anim_field_cache_refresh();
  /* Record (round 335): the Inspector's edits of g's fields ("Light." + "Intensity") keyed at the playhead, one undo step
   * - any field, not only those already animated. */
  void anim_record_fields(GameObject *g, const std::string &prefix, const std::vector<FieldEdit> &edits);
  std::string anim_prop_search_;  // (the Add Property menu's search)
  std::vector<float> anim_key_frames();
  void anim_step_key(int dir);
  void anim_key_all();  // (task 0258: a key at the playhead on every track)
  void anim_toggle_play();
  void anim_toggle_record();
  /* ---- Round 541 (task 0521, ADR 0148): Blender 5.3's animation tools (pose_clipboard.cpp, animation_window.cpp) ---- */
  bool anim_wrap_ = false;  // Wrap Playhead: frame steps and key jumps wrap inside the clip (a session setting; off by default)
  void anim_step_frame(int delta);  // a frame step: clamps at 0, or wraps in 0..end when Wrap Playhead is on
  void anim_scrub_begin();          // the ruler pressed: playback that runs is paused (and remembered)
  void anim_scrub_end();            // released (or Esc): it runs again from the scrubbed frame
  /* Convert Rotation: the selected objects' paths. `mode` 0: each path the other way round (Euler to quaternion, quaternion to
   * Euler), 1 to quaternion, 2 to Euler. One undo step; refuses with a message when nothing converts. */
  void anim_rotation_convert(int mode, bool bake);
  /* Copy / Paste World-Space Animation; Paste at the playhead (Offset Start) or the original frames (None). */
  WorldCopy world_clip_;
  void anim_world_copy(bool custom, float start, float end);
  void anim_world_paste(bool from_playhead);
  /* Pose clipboard: the selected bones' local transforms by name (Copy Pose), Paste Pose with an influence, flipped or not. */
  struct PoseClipBone {
    std::string name;
    Transform local;
  };
  std::vector<PoseClipBone> pose_clip_;
  bool pose_context() const;  // the Scene view with only bones selected (and not in Edit Mode)
  void pose_copy();
  bool pose_paste(const std::vector<PoseClipBone> &clip, float influence, bool flipped, bool selected_only, std::vector<std::pair<uint64_t, Transform>> *before = nullptr);
  void pose_paste_step(float influence, bool flipped, bool selected_only);  // (pose_paste with its undo step and F9's panel)
  void pose_align(int orientation = -1);  // (0 Global, 1 Local, else the current transform orientation, left as it is)
  void pose_command(const std::vector<std::string> &t);
  void draw_anim_key_menu();
  bool anim_shortcuts_stand_down() const;  // (a window with arrow keys of its own has the keyboard, or the view is flown)
  bool action_asked_for_ = false;  // (task 0260: the palette or the Wheel named the action - no stand-down)
  const std::vector<std::string> &anim_clip_paths();
  void draw_anim_toolbar(const Recti &bar, GameObject *root);
  void anim_pick_clip(GameObject *root, const std::string &path);
  void draw_anim_add_property(GameObject *root);
  float anim_frame_at(const Recti &sheet, int x, float end) const;
  int anim_x_of(const Recti &sheet, float frame, float end) const;
  void anim_view_input(const Recti &ruler, const Recti &sheet, float end);  // (task 0267: Ctrl+wheel, a pinch, Shift+wheel, the middle button)
  void anim_view_zoom(const Recti &sheet, float end, float factor, int about_x);
  void anim_view_fit() { anim_.view_start = 0.0f, anim_.view_span = 0.0f; }
  bool anim_key_under(const AnimationClip &clip, const Recti &sheet, int row_h, float end, int mx, int my, std::vector<std::pair<int, float>> &keys);
  bool anim_selected(int track, float frame) const;
  void anim_sheet_input(const AnimationClip &clip, const Recti &ruler, const Recti &sheet, int row_h, float end);
  void anim_end_drag(const AnimationClip &clip, const Recti &sheet, int row_h, float end);
  struct MotionBrowser;
  std::shared_ptr<MotionBrowser> motion_browser_;
  void open_motion_library();
  void draw_motion_library(const Recti &r);
  void draw_animation_window(const Recti &r);
  void draw_anim_ruler(const Recti &ruler, const Recti &sheet, float end, bool sequence = false);
  void anim_pick_curve(int track, bool add);
  /* Task 0069: the dopesheet's rows (a vector property's axes grouped) and selecting keys by row or box. */
  struct AnimRow {
    std::vector<int> tracks;
    std::string label;
    bool group = false;
    int depth = 0;  // 1: an axis under its group
    std::string key;  // a group's "path|property"; round 406: "summary", or an object row's "object|path"
    bool open = false;
    bool summary() const { return key == "summary"; }
    bool object() const { return key.rfind("object|", 0) == 0; }
  };
  /* Round 406 (task 0383): the rows as Unity's Animation window lays them out - a summary row of every key, an object
   * row per animated path (folded by a click, open by default), the property rows under it. */
  void anim_toggle_row(const AnimRow &row);
  float anim_row_value(const AnimationClip &clip, const AnimRow &row, GameObject *root) const;
  void anim_set_row_value(const AnimRow &row, float v);
  void anim_key_row(const AnimRow &row);
  std::map<std::string, float> anim_row_values_for_test_;  // (the value each single row showed, by label; with record_buttons)
  void anim_record_shape_weights(AnimationClip &clip, GameObject &root, const std::vector<GameObject *> &walk, bool &keyed);
  std::vector<AnimRow> anim_rows(const AnimationClip &clip) const;
  std::vector<std::pair<int, float>> anim_row_keys(const AnimationClip &clip, const AnimRow &row, float frame) const;
  std::vector<float> anim_row_frames(const AnimationClip &clip, const AnimRow &row) const;
  /* Round 472: the rows and what each row's keys are, kept while only the playhead moves - until the clip's version, the
   * mode (Dopesheet / Curves), the rows folded or unfolded, or the clip itself change. Each row's frames and the keys
   * on them are worked out the first time the row is drawn or hit. The x positions follow the window's rect, scroll and
   * zoom every draw (arithmetic on the kept frames), and the playhead is drawn over it all. */
  struct AnimRowKeys {
    bool built = false;
    std::vector<float> frames;
    std::vector<std::vector<std::pair<int, float>>> at;  // the keys on each frame (anim_row_keys)
  };
  struct AnimRowLayout {
    const AnimationClip *clip = nullptr;
    uint64_t version = 0;
    size_t tracks = 0;
    std::string asset_path;
    bool curves = false;
    std::set<std::string> expanded, folded;
    std::vector<AnimRow> rows;
    std::vector<AnimRowKeys> keys;  // by row
  };
  std::shared_ptr<AnimRowLayout> anim_row_layout(const AnimationClip &clip) const;
  AnimRowKeys &anim_row_keys_kept(const AnimationClip &clip, AnimRowLayout &layout, size_t row) const;
  mutable std::shared_ptr<AnimRowLayout> anim_layout_;
  mutable uint64_t anim_row_builds_ = 0;  // (the layouts built)
  uint64_t modal_applies_ = 0;            // (round 472: transform_update's applies of the held G / R / S)
  bool anim_all_selected(const std::vector<std::pair<int, float>> &keys) const;
  std::vector<std::pair<int, float>> anim_box_keys(const AnimationClip &clip, const Recti &sheet, int row_h, float end, const Recti &box) const;
  void anim_select_key(int track, float frame, bool on);
  void anim_add_row_key(const AnimationClip &clip, const Recti &sheet, int row_h, float end, int mx, int my);
  void draw_anim_row_name(const AnimationClip &clip, GameObject *root, const AnimRow &row, const Recti &lr, const Recti &body, const Recti &sheet, int index);
  void anim_drag_cancel();   // a drag dropped (its clip went, the window can't draw, an undo)
  void anim_clip_changed();  // another clip (or the same one restored): drags, picked curves, the snapshot reset
  void anim_tangent_command(const std::vector<std::string> &t, AnimationClip &clip, const std::string &path, const std::string &prop, int axis, float frame);
  void draw_anim_rows(const AnimationClip &clip, GameObject *root, const Recti &list, const Recti &body, const Recti &sheet, int row_h, float end);
  /* The Curves view (task 0061, curve_editor.cpp). */
  float anim_y_of(const Recti &a, float v) const;
  float anim_value_at(const Recti &a, int y) const;
  std::vector<size_t> anim_curve_tracks(const AnimationClip &c) const;
  void anim_frame_values(const AnimationClip &c);
  Vec2 anim_handle_at(const AnimTrack &t, size_t i, int side, const Recti &a, float end) const;
  void draw_anim_curves(const AnimationClip &clip, const Recti &a, float end);
  void draw_anim_curve(const AnimationClip &c, size_t t, const Recti &a, float end);
  void anim_preview_move(const AnimationClip &clip, float dframes, float dvalue);
  void anim_preview_handle(const AnimationClip &clip, const Recti &a, float end, int mx, int my);
  void anim_set_tangent(int mode);
  bool anim_handle_shown(const AnimTrack &t, size_t i, int side) const;
  void anim_show_drag();
  bool anim_handle_under(const AnimationClip &c, const Recti &a, float end, int mx, int my);
  bool anim_curve_key_under(const AnimationClip &c, const Recti &a, float end, int mx, int my, int &track, float &frame);
  int anim_curve_near(const AnimationClip &c, const Recti &a, float end, int mx, int my);
  void anim_curve_input(const AnimationClip &clip, const Recti &ruler, const Recti &a, float end);
  void anim_curve_drag(const AnimationClip &clip, const Recti &a, float end);
  void anim_curve_end_drag(const AnimationClip &clip, const Recti &a, float end);
  void anim_curve_box_select(const AnimationClip &clip, const Recti &a, float end);
  void anim_curve_add_key(const AnimationClip &clip, const Recti &a, float end, int mx, int my);
  void anim_command(const std::vector<std::string> &t);
  void open_manual();  // Help > Open Manual, `manual`
  /* The marker auto-rig (task 0058, auto_rig_tool.cpp). */
  AutoRigSession autorig_;
  AutoRigSession autorig_last_;  // the last built session's markers: starting again on that mesh brings them back
  bool autorig_start(GameObject *mesh, RigKind kind);
  std::string autorig_next() const;  // the marker to place next ("" when all are)
  void autorig_place(const std::string &name, Vec3 at);
  void autorig_remove_last();
  void autorig_cancel();
  bool autorig_build();
  bool autorig_update(const Recti &view);  // Scene view clicks while placing
  std::string autorig_marker_at(int mx, int my);
  void draw_autorig_markers(const Recti &view);
  void draw_autorig_section(ui::Layout &lay, GameObject *mesh_obj);
  void draw_autorig_diagram(ui::Layout &lay);
  void autorig_command(const std::vector<std::string> &t);
  bool body_midpoint(GameObject *g, const Ray &ray, Vec3 &out);
  void cancel_skin_job() {
    if (skin_job_) skin_job_->cancel = true;  // (it ends at its next check; finish_skin_job drops it)
  }
  void draw_skin_transfer(GameObject *target, ui::Layout &lay);  // the Rigging window's Transfer Weights
  std::unique_ptr<SkinWeightJob> skin_job_;
  size_t skin_async_min_verts_ = 5000;  // smaller meshes solve at once
  bool skin_job_held_ = false;  // (tests: a finished bind waits to land until released)
  std::string skin_transfer_source_;    // the Rigging window's Transfer From field
  void draw_control_points(const Recti &view, const GameObject &g, const Component &pc);
  void draw_probe_group(const GameObject &g, const LightProbeGroupComponent &pg);  // (round 455)
  bool point_pick(const Recti &view, int mx, int my, int mode);
  bool probe_group_pick(const Recti &view, int mx, int my, int mode);  // (round 455: a click on another group's probe selects that group and the probe)
  /* Round 455 (ADR 0119): Light Probe Groups' probes, edited as control points (point_edit.cpp). */
  bool probe_group_add(GameObject *g, const Vec3 *at = nullptr);
  bool probe_group_delete(GameObject *g, std::vector<int> idx);
  void probe_group_select_all(GameObject *g);
  void draw_probe_group_extras(GameObject &g, LightProbeGroupComponent &pg, ui::Layout &lay);
  GameObject *point_target(std::vector<int> &points);
  void points_command(const std::vector<std::string> &t);  // the console's `points` (and `curve`)
  /* Bind (or unbind) a Mesh Deform modifier as one undo step; a refusal is logged and shown in the Inspector. */
  bool mesh_deform_bind(GameObject *g, MeshDeformModifier *md, bool bind);
  /* Vertex groups (task 0045): add | remove | rename | assign | unassign | select | deselect | active, on the edited
   * mesh in Edit Mode, else the active object's. Each change is an undo step. */
  bool vgroup_op(const std::string &verb, const std::string &name, const std::string &arg2, float weight);
  void draw_vertex_groups(GameObject *g, MeshFilter *mf, ui::Layout &lay);
  /* After an edit (at the undo commit): meshes whose vertex count changed get their groups back from the snapshot
   * before the edit, by position (ADR 0024). */
  void carry_vertex_groups(const Scene &before);
  void carry_shape_keys(MeshPtr &mesh, const Mesh *before, bool shape_open = false);
  void carry_edit_basis(MeshPtr &mesh, const Mesh &before);  // (round 406: when the object's renderer has a shape open)
  void carry_custom_normals(MeshPtr &mesh, const Mesh *before);  // (task 0149: as shape keys, by position)
  /* Weight Paint mode (task 0046, weight_paint.cpp). */
  bool set_weight_paint(bool on);
  bool wp_update(const Recti &view);  // the brush owns the mouse
  void wp_draw(const Recti &view);
  bool wp_begin_stroke();
  void wp_end_stroke();
  void wp_dab(float x, float y);
  void wp_stroke_to(float x, float y, bool first);
  Mesh *wp_mesh();
  int wp_effective_mode(bool ctrl, bool eraser) const;  // (task 0259)
  int wp_stroke_mode_ = 0;  // (decided once when the stroke begins: Ctrl or the eraser then makes an Add stroke a Subtract one)
  int wp_group(const Mesh &m) const;  // the group being painted (pinned while painting)
  void wp_abort_stroke();
  const std::vector<Vec3> *wp_colors(const Mesh &m, const RenderMesh &rm);
  void weight_paint_command(const std::vector<std::string> &t);
  /* Task 0525: what Weight Paint and Vertex Paint share (paint_automask.cpp). */
  bool paint_pick_start(const PaintMeshHelpers &h, const Mesh &m, const Mat4 &W, const Mat4 &N, float x, float y, float R, uint64_t obj, size_t &start,
                        Vec3 &area);
  bool paint_dab_amounts(const PaintDab &d, PaintMeshHelpers &h, PaintAutomask &am, std::vector<float> &amount, std::vector<float> &mask);
  /* Vertex Paint (task 0525, ADR 0152; vertex_paint.cpp). */
  bool set_vertex_paint(bool on);
  Mesh *vp_mesh();
  bool vp_update(const Recti &view);  // the brush owns the mouse
  void vp_draw(const Recti &view);
  bool vp_begin_stroke();
  void vp_end_stroke();
  void vp_abort_stroke();
  void vp_dab(float x, float y);
  void vp_stroke_to(float x, float y, bool first);
  bool vp_draw_dab(const Mesh &m, ColorAttribute &layer, const std::vector<float> &amount);
  void vp_smear_targets(const Mesh &m, const Mat4 &W, const std::vector<Vec4> &vc, const std::vector<float> &amount, ToolTargets &t);
  const std::vector<Vec3> *vp_colors(const Mesh &m, const RenderMesh &rm);
  void vertex_paint_command(const std::vector<std::string> &t);
  void color_attribute_command(const std::vector<std::string> &t);
  /* After an edit (the undo step's carry, beside the vertex groups'): Point colour layers the operator left the wrong
   * size come back by position from the mesh before; layers that no longer match go and are reported (ADR 0152). */
  void carry_colors(MeshPtr &mesh, const Mesh *before, uint64_t obj);
  void frame_selected();
  Camera *main_camera(const Scene &s, GameObject **owner = nullptr);
  /* Makes g the scene's Active Camera (ADR 0016): one undo step; nullptr goes back to the name rule. */
  void set_active_camera(GameObject *g);
  /* A .ptex asset dropped on the selection: a material whose maps are its four outputs (task 0027). */
  void assign_texture_asset_to_selection(const std::string &asset_path);
  /* Procedural texture outputs referenced by the items' materials written as PNGs beside `path`; the
   * items get material copies that point at those files, so every exporter sees ordinary images. */
  bool bake_texture_assets_for_export(std::vector<ExportItem> &items, const std::string &path, ExportOptions &o);
  /* Export > Bake Textures (task 0036): each item baked on a copy (kept alive in `keep`), the images written beside
   * `path`, the copies' materials naming them. */
  bool bake_textures_for_export(std::vector<ExportItem> &items, const std::string &path, ExportOptions &o,
                                std::vector<std::shared_ptr<Mesh>> &keep, std::vector<std::string> *forget_later = nullptr);  // (round 413: on a worker, the cache forgotten when it lands)
  /* Object > Bake Textures (task 0036): the active object's look baked into Assets/Textures/Baked, its mesh on the
   * baked UVs and a "<Object> Baked" material on every slot; one undo step. False when nothing was baked. */
  bool bake_object_textures(int size, bool keep_uvs = false);
  bool start_texture_bake(GameObject *g, int size, bool keep_uvs);
  /* The Textures window (task 0028, texture_window.cpp). */
  void draw_textures_window(const Recti &r);
  /* The Rigging window (task 0052, rigging_window.cpp). */
  void draw_rigging_window(const Recti &r);
  GameObject *rig_root() const;  // the selection's skeleton (a bone's, an armature, a skinned mesh's)
  GameObject *rig_mesh() const;  // the mesh the window works on: the painted one, else a selected mesh
  /* Curve and lattice points with Edit Mode's keys (task 0054, point_edit.cpp). */
  bool curve_extrude(GameObject *g, const std::vector<int> &pts);
  bool curve_cut(GameObject *g, int segment, const Vec3 *at_local = nullptr);
  bool curve_merge(GameObject *g, const std::vector<int> &pts);
  bool lattice_resize(GameObject *g, int axis, int delta);
  int lattice_selected_row_axis(const Lattice &l, const std::vector<int> &pts) const;
  bool point_loop_cut_at(const Recti &view, int mx, int my);
  bool point_shortcut(const std::string &id);
  GameObject *add_bone(GameObject *parent, float length);
  IKConstraint *add_ik(GameObject *bone);
  void draw_weight_paint_controls(GameObject *g, MeshFilter *mf, ui::Layout &lay);
  void draw_vertex_paint_controls(GameObject *g, MeshFilter *mf, ui::Layout &lay, Recti toggle);  // (task 0525: the toggle in the Rigging row)
  bool draw_reflected(const std::function<void(Reflector &)> &fields, ui::Layout &lay);
  uint64_t wp_last_active_ = 0;  // Weight Paint: the selection last seen (a bone selected picks its group)
  const std::vector<std::string> &texture_asset_paths();
  ProceduralTexturePtr new_texture_asset(const std::string &preset);
  bool draw_texture_fields(ui::Layout &lay, const ProceduralTexturePtr &t);  // panels.cpp; true when a field changed
  /* A texture's layer stack edited (the window's menus and `texlayer`): add <name>, remove / reset <i>, move <i> <j>;
   * one undo step each. */
  /* `outer` >= 0 (task 0244): the operation works the sub-list of layer `outer` - its mask stack ("Mask", an added
   * effect gets a mask effect's targets) or its group's children ("Children"). */
  bool texture_stack_op(const std::string &asset, const std::string &op, int i, int j = 0, const std::string &name = "", int outer = -1, const std::string &which = "");
  void assign_texture_asset(GameObject *g, const std::string &asset_path);
  bool drop_texture_asset(const std::string &abs_path, int mx, int my);
  bool scene_drawn_ = false;  // the Scene view drew this frame (another tab can hide it)
  bool any_scene_drawn_ = false;  // (round 479) some window's Scene view drew this frame; never swapped with a window's view state
  bool texture_touch_pending_ = false;  // a texture field was dragged: materials re-resolve on release
  ProceduralTexturePtr texture_selected_;
  MultiSelect<ProceduralTexturePtr> texture_multi_;   // task 0053
  std::vector<ProceduralTexturePtr> texture_delete_many_;
  void delete_texture_asset(const ProceduralTexturePtr &t);
  ProceduralTexturePtr texture_by_name(const std::string &name);  // a texture asset by its name (null: none)
  /* Shows a delete question this frame (call it every frame while it's pending). */
  void ask_delete(const DeleteQuestion &q);
  std::unordered_map<std::string, Recti> confirm_rects_;  // each question's confirm button, as last drawn (tests)
  /* A context menu's Delete: `one` ("Delete Material...") for one, "Delete 3 Materials..." (`plural`) for a
   * multi-selection. */
  bool delete_menu_item(size_t selected, const char *one, const char *plural, bool enabled = true);
  /* Ctrl+A / Delete (or Backspace) with the mouse over `over`, nothing typed into and `blocked` false: consumed. */
  bool select_all_key(const Recti &over, bool blocked);
  bool delete_key(const Recti &over, bool blocked);
  /* Material slots in the scene that `match` says yes to. */
  size_t slots_using(const std::function<bool(const MaterialPtr &)> &match);
  void select_objects_using(const MaterialPtr &m);  // the Materials window's "Select Objects Using It"
  size_t materials_using_texture(const ProceduralTexturePtr &t);  // scene and asset materials whose maps name it
  std::unordered_set<std::string> used_texture_assets();          // (round 332: the texture assets some material's maps name)
  void draw_texture_upto(ProceduralTexture &t, int upto, int which, const Recti &pane);  // (round 332: the preview up to a layer)
  void request_material_delete(const MaterialPtr &one);  // one, or the multi-selection when it holds more
  void request_texture_delete();
  void request_project_delete(const std::string &one);
  void project_keys(const Recti &r);  // F2 / Delete over the Project window
  void edit_material_asset(const std::string &path);  // open a .mat in the Materials window
  void delete_assets_command(const std::string &cmd, const std::string &line);  // matdelete / texdelete
  void project_row_pressed(const std::string &full, const std::vector<std::string> &shown, size_t index);
  std::string project_select_on_release_;  // a file row pressed: selected on release unless it was dragged
  std::string texture_search_;
  int texture_preview_output_ = 0;
  bool texture_preview_tiled_ = false, texture_dragging_ = false;
  int texture_preview_size_ = 0, texture_edit_h_ = 0;
  std::vector<std::string> texture_paths_;
  double texture_paths_listed_ = -100;
  ProceduralTexturePtr texture_delete_;  // waiting for the user to confirm (Textures window, as the Materials window)
  std::map<std::string, Recti> texture_ui_rects_;  // the window's buttons and menus last frame (tests click them)
  /* Texture assets live outside the scene: an edit records the asset's text before it, and the undo step
   * carries those texts (UndoState::textures), so undo and redo restore them. */
  void note_texture_edit(ProceduralTexture &t);
  void restore_texture_texts(const std::vector<std::pair<std::string, std::string>> &texts, std::vector<std::pair<std::string, std::string>> *current);
  struct PendingTextureEdit {
    std::string path, text;
    bool wrote_emission;
  };
  std::vector<PendingTextureEdit> texture_before_;  // first state since the last undo step
  /* Render Camera Sequence: every camera marked In Sequence, one after another, each saved. */
  uint64_t render_camera_override_ = 0;  // the camera renders use instead of the Main Camera
  struct RenderSequence {
    bool active = false, started = false;
    std::vector<uint64_t> cams;
    size_t index = 0;
    std::string dir;
    std::vector<std::string> written;
  } seq_;
  std::vector<GameObject *> sequence_cameras();
  void step_render_sequence();
  /* Render > Render Animation (task 0074, render_animation.cpp): frames as PNGs, then FFmpeg's MP4. */
  static constexpr int kVideoRunning = -1000000;
  /* An MP4 made off the main thread: the exit code (kVideoRunning till it's done) and, from the libraries, why not. */
  struct VideoJob {
    std::atomic<int> code{kVideoRunning};
    std::atomic<bool> cancel{false};  // (the editor closing)
    std::string error;
  };
  struct RenderAnimation {
    bool active = false, started = false;
    int source = 0;  // 1 the scene's sequence, 2 the selected object's clip
    int first = 0, last = 0, frame = 0;
    float fps = 30.0f;
    int preset = 0;     // (round 391: video::Preset, taken when it starts)
    uint64_t root = 0;  // a clip's object
    std::string dir, video;
    std::vector<std::string> written;
    std::shared_ptr<VideoJob> encode;          // the MP4 being made in the background
    std::string encode_video;                  // the MP4 it makes
  } ranim_;
  /* Round 412: the frames' PNGs written on workers, at most two behind the renders (a failed write stops the animation). */
  struct RenderWrite {
    std::future<bool> ok;
    std::string path;
  };
  std::deque<RenderWrite> ranim_writes_;
  bool render_animation_writes_poll(int mode);  // 0 poll, 1 wait for the oldest, 2 wait for all; false when one failed (said)
  std::string ffmpeg_path_;  // Preferences: FFmpeg's program (empty: the PATH's)
  std::string ffmpeg_found_;
  bool ffmpeg_looked_ = false;
  const char *render_animation_broken();
  bool render_animation_source(int &source, int &last, float &fps);
  void step_render_animation();
  void finish_render_animation();
  void encode_render_video(std::vector<float> sound = {});
  void offer_video_libraries();  // (round 366)
  bool full_build_installed() const;
  void cancel_render_video();
  void poll_render_video();
  void set_ffmpeg_path(const std::string &path);
  void draw_render_animation_button(ui::Layout &lay);
  bool write_render_file(const std::string &path_without_ext, std::string *written = nullptr);

 public:
  bool start_render_sequence(const std::string &dir = "");
  bool start_render_animation(int first = -1, int last = -1, float fps = 0.0f);
  void stop_render_animation();
  std::string ffmpeg_program();
  void render_animation_command(const std::vector<std::string> &t);
  const RenderAnimation &render_animation_for_test() const { return ranim_; }
  void stop_render_sequence();
  bool sequence_running() const { return seq_.active; }
  std::string render_camera_name() {
    GameObject *o = nullptr;
    main_camera(*scene_, &o);
    return o ? o->name : std::string();
  }
  const std::vector<std::string> &sequence_files() const { return seq_.written; }

 private:

  /* ---- edit mode (Blender's Edit Mode inside a Unity-style editor) ---- */
  void enter_edit_mode();
  void exit_edit_mode();
  GameObject *edit_object();
  MeshPtr *edit_mesh_ptr();
  void edit_pick(const Recti &r, int mx, int my, int mode);
  void edit_box_select(const Recti &r, Recti box, int mode);
  void edit_select_all(bool select);
  void sync_vert_face_selection(bool from_faces);
  /* Edit Mode's Local orientation (Blender's Normal, UModeler's selection axes): Y along the
   * selected faces' normal, X along their longest edge. False when nothing gives a direction. */
  bool edit_selection_frame(Quat &out);
  /* After the selection moved: a folded ring round a drawn shape is zipped again (meshops::repair_rings). */
  bool repair_moved_rings(Mesh &m);  // true when a ring was rebuilt (the faces changed)
  bool edge_is_selected(uint32_t a, uint32_t b) const;  // explicit in edge mode, else both ends
  void edges_from_verts();  // edge_sel_ = edges with both ends selected
  void verts_from_edges();  // vert_sel_ / face_sel_ from edge_sel_
  void edit_op(const std::string &op);
  void gpu_list();  // `gpu list`: the cards Vulkan sees and OptiX's state (task 0169)
  void edit_op_rest(const std::string &op, GameObject &g, MeshPtr &mp);  // the operators that aren't redoable (task 0165)
  void select_op(const std::string &op, GameObject &g, const Mesh &m);   // the selection-only operators, on the shared mesh (task 0166)
  void select_similar_op(const std::string &op, const Mesh &m);
  void select_sharp_op(const Mesh &m);
  void select_overlapping_op(GameObject &g, const Mesh &m);
  void select_coplanar_op(const Mesh &m);
  void select_grow_op(const std::string &op, const Mesh &m);
  void select_loop_op(const Mesh &m);
  bool selected_edge(const Mesh &m, uint32_t &a, uint32_t &b) const;
  void edit_tool(const std::string &op);  // edit_op, if the current selection mode offers it
  bool edit_op_available(const std::string &op) const;
  /* Nearest visible edge to the mouse (edge mode / loop select / loop cut). */
  bool edit_pick_edge(const Recti &view, int mx, int my, uint32_t &a, uint32_t &b);
  void edit_select_loop(const Recti &view, int mx, int my, bool add);
  void edit_loop_cut_at(const Recti &view, int mx, int my);
  void set_edit_element(EditElement e);
  /* Proportional editing weights for the vertices being transformed. */
  void compute_proportional_weights(const Mat4 &world);
  /* Blender's "Adjust Last Operation" panel (F9): the last edit operator
   * re-runs from a copy of the mesh taken before it, with new parameters
   * and an optional move (X/Y/Z or along the normal). Amends one undo step. */
  struct LastOp {
    std::string op;  // empty = none
    uint64_t obj = 0;
    /* The mesh as it was: shared with the undo step and never written (task 0165) - run_last_op copies it once. */
    MeshPtr before;
    size_t shallow_before = (size_t)-1;  // Auto Smooth's shallow-edge count of `before`, (size_t)-1 when it can't apply
    float shallow_angle = 0;              // ... and the settings it was taken under (a re-run checks them: shallow_before_of)
    bool shallow_on = false;
    const Mesh *result = nullptr;  // the mesh it produced (panel hides once anything else edits it)
    uint64_t result_version = 0;
    std::vector<uint8_t> vsel, fsel;
    std::unordered_set<uint64_t> esel;  // edge select mode
    EditElement elem = EditElement::Face;
    float amount = 0.5f;  // extrude distance, inset amount, bevel width, smooth factor, loop slide
    int segments = 1;     // bevel / bridge / push-through segments, subdivide and loop cuts
    int twist = 0;
    float smooth = 1.0f;
    int path = 0;         // bridge: 0 auto, 1 outside, 2 inside
    Vec3 move{0, 0, 0};
    float along_normal = 0.0f;
    int orientation = 0;  // 0 global, 1 local
    bool fuse = true;     // extrude / move onto another face fuses them
    bool clamp = true;    // bevel: Clamp Overlap
    float profile = 0.5f; // bevel: Profile (0.5 round, toward 1 convex, toward 0 concave)
    bool individual = true;  // inset: each face on its own, or the selection as one region
    int count = 1;          // array: copies in all; grid: rows
    int axis = 0;           // array: 0 X, 1 Y, 2 Z (the selection's own axes)
    float amount2 = 0.0f;   // taper: end scale; recess: border
    Vec3 size{1, 1, 1};     // sketch_box: the lengths; sketch_cylinder: base radius, height, top radius (task 0225)
    unsigned dims_keep = 7;  // dimensions: the axes (bit k) the user did not type: they follow the selection's size in the frame
    int dims_frame = 0;      // dimensions: the orientation `size` was measured in (a switch re-measures the untouched axes)
    int lock = 0;           // LoopTools: the locked local axes, bit 0 X, 1 Y, 2 Z (round 537)
    std::string message;
  };
  bool edit_op_redoable(const std::string &op) const;
  /* Round 536 (task 0516): Edit Mode's Dimensions. The selected vertices' size, global (world axes, world units) and local
   * (the object's axes, object units), cached by the mesh's pointer and version, the object's matrix and the selection. */
  struct EditDims {
    const Mesh *mesh = nullptr;
    uint64_t version = 0;
    float world[16] = {};
    uint64_t sel_hash = 0;
    size_t sel_size = 0;
    size_t count = 0;  // selected vertices
    Vec3 global_size{0.0f}, local_size{0.0f};
    bool filled = false;
  };
  EditDims edit_dims_;
  uint64_t edit_dims_computes_ = 0;  // (the tests: how often the bounds were walked)
  bool dims_local_ = false;          // the Inspector's Global / Local switch
  bool dims_drag_ = false;           // a field is being dragged: its changes amend one operator instead of starting new ones
  const EditDims &edit_dimensions(const GameObject &g, const Mesh &m);
  void edit_dimensions_command(const std::vector<std::string> &t);  // (editor_commands.cpp's editop)
  Vec3 dims_current_size(const LastOp &L) const;  // L.before's selection's size in L.orientation's frame
  void dims_follow_orientation(LastOp &L) const;  // an Orientation switch: the untouched axes take the new frame's sizes
  /* Runs `dimensions` with the wanted size (an axis whose bit is set in keep_mask keeps the size it has). */
  void edit_dimensions_op(Vec3 wanted, unsigned keep_mask, int orientation);
  /* `quiet`: refused only because nothing would change (said as info, not a warning). */
  bool run_dimensions(Mesh &m, const LastOp &L, const Mat4 &world, std::string &err, bool &quiet);  // (scene_view.cpp)
  void apply_dimensions_edit(Vec3 size, int axis, float v);                             // (panels.cpp)
  bool dims_refused_ = false;  // this press of a field was refused: stay quiet until it is released
  void draw_edit_dimensions(ui::Layout &lay);                                        // (panels.cpp)
  Vec3 dims_request_{0.0f};
  unsigned dims_request_keep_ = 7;
  int dims_request_orientation_ = 0;
 public:
  /* The tests: the cache's numbers, and the bounds walked so far. */
  bool edit_dims_for_test(Vec3 &global, Vec3 &local, size_t &count) {
    GameObject *g = edit_object();
    if (!g || !edit_mesh_ptr()) return false;
    const EditDims &d = edit_dimensions(*g, **edit_mesh_ptr());
    global = d.global_size, local = d.local_size, count = d.count;
    return true;
  }
  uint64_t edit_dims_computes_for_test() const { return edit_dims_computes_; }
 private:
  int run_looptools(Mesh &m, const LastOp &L);  // LoopTools (round 537): the vertices it moved
  Vec3 looptools_view_dir(const LastOp &L);       // Flatten's View plane in the edited object's space
  /* A redoable operator's start (task 0165): the selection flushed, LastOp filled from the mesh as it is, run_last_op. */
  void begin_redoable_op(const std::string &op, GameObject &g, MeshPtr &mp);
  /* The faces an operator reads, from the vertices or the edges in those modes; how many are selected. */
  size_t edit_selection_faces(const Mesh &m);
  /* Whether Auto Smooth may shade a mesh after an operator: on, and the mesh shaded flat as a whole. */
  bool auto_smooth_applies(const Mesh &m) const;
  /* Auto Smooth's shallow-edge count of a mesh an operator is about to change, (size_t)-1 when it can't apply. */
  size_t shallow_before(const Mesh &m) const;
  void fill_last_op_settings(LastOp &L, const std::string &op) const;  // the tool settings an operator starts from
  void note_shallow_before(LastOp &L) const;        // the count of L.before with the settings it was taken under
  size_t shallow_before_of(const LastOp &L) const;  // that count, or a fresh one when the settings changed since
  bool last_op_valid();
  void settle_meshes();
  /* Round 470: the posed (evaluated) meshes made exact once the scene rests - nothing changed for two frames, no
   * step pending - two meshes a frame, so no frame pays for a whole avatar (settle_evaluated_step, each frame). */
  void settle_evaluated_step();
  uint64_t settle_epoch_ = 0;
  int settle_rest_ = 0;
  bool settle_watch_ = false;
  uint64_t settled_evaluated_ = 0;  // (meshes settled, for the tests and the posing counts)
 public:
  uint64_t settled_evaluated_for_test() const { return settled_evaluated_; }
 private:
  /* An interaction is changing things frame by frame - a mouse button held (a gizmo, a slider, an F9 field), G / R / S,
   * Push/Pull, a modal adjustment. Whole-scene checks wait for it to end (task 0087). */
  bool interacting() const { return ui_.in.down[0] || ui_.in.down[1] || ui_.in.down[2] || xf_.active || pp_.active || modal_.active || sculpt_stroking_; }
  /* Task 0103 (Blender's sculpt: flush_update_step / flush_update_done): during a drag the Game view and the Camera
   * Preview keep their last picture and draw once on release, unless Preferences > Other Views Follow Drags is on.
   * Play is never held back. */
  /* A drag or navigation in the Scene view itself (a gizmo, an orbit, G / R / S, Push/Pull, a modal tool): not any
   * mouse button down anywhere - a click in the Hierarchy or a slider held in the Inspector neither holds the other
   * views nor makes the Scene view cheaper. */
  bool scene_moving() const {
    const bool nav = drag_ != Drag::None && drag_ != Drag::Box && drag_ != Drag::AltClick;
    return nav || xf_.active || pp_.active || modal_.active || sculpt_stroking_ || windows_moving();  // (task 0236: a sculpt stroke)
  }
  bool was_moving_ = false;  // last frame's: the frame after a move ends always draws (held and cheap pictures go)
  bool other_views_follow_ = false;
  /* Round 543 (task 0523): Preferences > Ray-Traced Shadows - the card's views trace their shadows (ray queries) in place of
   * the sun's map, every light casting; off by default, and only where the card can (Raster::can_trace_shadows). */
  bool rt_shadows_ = false;
  bool rt_shadows_available() const;
  void set_rt_shadows(bool on);  // saved; the views drawn again
  void print_rt_shadow_stats() const;  // (the windowed check's line)
 public:
  bool rt_shadows_for_test() const { return rt_shadows_; }
 private:
  bool cpu_fallback_noticed_ = false;  // task 0199: Auto's fall back to the CPU said once (kept in the preferences)
  void views_command(const std::string &what, const std::string &value);
  bool hold_other_views() const { return !other_views_follow_ && scene_moving() && !(playing_ && !paused_); }
  /* Task 0104 (ADR 0039; Blender's is_navigating / is_transforming): while you interact, the CPU views' shadow map is
   * rendered at half size with the 2 x 2 filter; the frame after is exact (the views' keys carry this). */
  bool simpler_while_moving_ = true;
  bool moving_cheap() const { return simpler_while_moving_ && scene_moving() && !final_render_; }
  /* The overlapping-vertices check (zfight.cpp): refreshed when not interacting; during an interaction its result is
   * still shown while the mesh hasn't changed (orbiting, a click), and not once it has (a drag). */
  bool overlap_current();
  bool last_op_hidden_ = false;  // put away (x, Esc, a selection click) until the next operator or F9
  void run_last_op(bool first);
  void run_solve_mesh(Mesh &m, LastOp &L);  // Solve Mesh (task 0438) on the selection's vertices or the whole mesh
  void remember_last_op_settings();
  void draw_last_op_panel(const Recti &view);
  bool try_auto_fuse(Mesh &m);
  /* SketchUp's Push/Pull as a modal face operator (P): mouse or typed distance, click to confirm. */
  struct PushPullDrag {
    bool active = false;
    bool offset = false;  // keep wall planes fixed, never cut through or join
    uint64_t obj = 0;
    MeshPtr before;
    std::vector<uint8_t> fsel;
    Vec3 origin, axis;     // world: where the face was grabbed, the direction it moves
    float units = 1.0f;    // world length of one local unit along the axis
    float start = 0.0f;    // mouse position along the axis when it started
    std::string typed;     // numeric input (Blender: type a value while transforming)
    std::string refused;   // why the current distance can't be applied (shown by the cursor)
    float distance = 0.0f; // local units
    bool keep = false;     // Ctrl: always add walls (keep the original face, SketchUp)
    meshops::PushPullLimits lim;
    meshops::PushPullResult result = meshops::PushPullResult::Moved;
  };
  /* Blender's modal Inset (I) and Bevel (Ctrl+B): the mouse adjusts the amount until a click. */
  struct ModalAdjust {
    bool active = false;
    std::string op;
    Vec2 center;              // the selection's centre on screen
    float start_len = 1.0f;   // mouse distance from it when the drag started
    float px_size = 0.01f;    // mesh units per pixel there
    float start_amount = 0.0f, amount = 0.0f;
    bool precise = false;     // Shift held
    float precise_from = 0.0f, precise_len = 0.0f;
    std::string typed;
  };
  ModalAdjust modal_;
  /* Blender's modal G / R / S (modal_transform.cpp). */
  struct ModalTransform {
    bool active = false;
    int mode = 0;               // 0 move, 1 rotate, 2 scale
    bool edit = false;          // Edit Mode: the selected vertices; otherwise the selected objects
    uint64_t obj = 0;
    MeshPtr mesh_before;
    std::vector<uint8_t> fsel_before;  // the face selection at the start (rings rebuilt on the way renumber faces)
    std::vector<std::pair<uint64_t, Mat4>> objects;  // id, world matrix at the start
    BlockoutScaleSet blockout;  // (round 496: of `objects`, those a Scale takes through a Blockout's numbers, with what is below them)
    bool blockout_written = false;  // (the set was written by a Scale: leaving Scale for G or R puts it back once)
    Vec3 pivot;
    Vec2 pivot_screen;
    Quat local_rot;             // the active object's axes (X / Y / Z pressed twice)
    int start_mx = 0, start_my = 0;
    int axis = -1;              // locked axis (3: normal_axis)
    Vec3 normal_axis{0, 1, 0};  // world direction for Extrude's move along the normal
    bool plane = false, local = false;
    std::string typed;
    Vec3 current;               // move so far
    float value = 0.0f;         // degrees or scale factor so far
    bool from_extrude = false;  // started by Extrude (E): one undo step with it
    std::weak_ptr<Mesh> copy;  // the mesh it made last frame, still its own while no ring was rebuilt (task 0087)
    /* Round 472: everything the last apply was made from (the mouse, the modifiers, the lock, the typed number, the view
     * and its camera, the snaps) and the scene's transform / structure counts just after it. A frame that finds all of
     * it the same applies nothing and asks for no redraw: a held G with a still mouse costs nothing. */
    struct Applied {
      bool valid = false;
      int mx = 0, my = 0, mode = 0, axis = -1, start_mx = 0, start_my = 0;
      bool shift = false, ctrl = false, plane = false, local = false, ortho = false;
      Recti view{0, 0, 0, 0};
      std::string typed;
      float cam[7] = {};   // pivot x y z, yaw, pitch, distance, fov
      float snaps[3] = {};
      int move_snap = 0;
      uint64_t transforms = 0, structure = 0;
      bool operator==(const Applied &o) const {
        if (move_snap != o.move_snap) return false;
        if (valid != o.valid || mx != o.mx || my != o.my || mode != o.mode || axis != o.axis || start_mx != o.start_mx || start_my != o.start_my) return false;
        if (shift != o.shift || ctrl != o.ctrl || plane != o.plane || local != o.local || ortho != o.ortho || typed != o.typed) return false;
        if (view.x != o.view.x || view.y != o.view.y || view.w != o.view.w || view.h != o.view.h) return false;
        for (int k = 0; k < 7; k++)
          if (cam[k] != o.cam[k]) return false;
        for (int k = 0; k < 3; k++)
          if (snaps[k] != o.snaps[k]) return false;
        return transforms == o.transforms && structure == o.structure;
      }
    } applied;
  };
  ModalTransform::Applied transform_inputs(const Recti &view) const;  // (round 472)
  ModalTransform xf_;
  bool blender_keys_ = false;  // preference: R / S start rotate / scale (the Scale tool moves to T)
  /* ---- Keymap (keymap.cpp; Preferences > Keymap) ---- */
  std::string keymap_preset_ = "Unity";
  Keymap keymap_overrides_;  // the user's own bindings on top of the preset
  Keymap keymap_;            // what is in force
  std::string capturing_binding_;  // Preferences: the action waiting for a key press
  int capturing_slot_ = 0;
  std::string keymap_search_;
  void rebuild_keymap();
  void draw_keymap_settings();

  /* round 509: keyboard focus (ADR 0145) */
  void focus_window_step(int dir);  // (F6 / Shift+F6: the window under the pointer, then the next / previous in docking order)
  void focus_menu_bar();            // (F10, or Alt pressed and let go alone)
  void alt_alone_poll();            // (once a frame: Alt went down and up with no mouse button and no other key between)
  void dock_leaves_in_order(const DockNode *n, std::vector<const DockNode *> &out) const;
  bool alt_clean_ = false, alt_was_down_ = false;

 public:
  bool run_action(const std::string &id);
  std::string shortcut_text(const std::string &id) const;
  void set_binding(const std::string &id, const std::vector<KeyChord> &chords);
  bool action_pressed(const std::string &id) const;  // (this frame's key press is one of the action's chords: task 0255)
  void set_keymap_preset(const std::string &name);
  const Keymap &keymap() const { return keymap_; }
  const std::string &keymap_preset_name() const { return keymap_preset_; }
  std::string keymap_table() const;  // (task 0261: every action's chords under every preset, a Markdown table)
  bool brush_step(int dir);          // (task 0261: the active brush's size by a quarter step; false with no brush mode on)
  bool brush_erase_toggle();         // (task 0261: Paint's eraser)
  void apply_origin(const std::string &origin);  // (task 0261: the first-run picker's choice - a feel, or Adobe's keys on Unity's feel)
  std::string keymap_overrides_text() const;
  void parse_keymap_overrides(const std::string &text);

 private:
  bool transform_begin(int mode);
  void extrude_and_move();  // Blender's E: extrude, then follow the mouse along the normal
  Mat4 transform_delta(const Recti &view);
  void transform_apply(const Mat4 &d);
  void transform_finish(bool keep);
  bool transform_update(const Recti &view);
  void draw_transform(const Recti &view);
  void modal_begin(const std::string &op);
  bool modal_update(const Recti &view);
  void modal_finish(bool keep);
  void draw_modal(const Recti &view);
  void pushpull_begin(bool offset = false);
  void pushpull_cancel();
  bool pushpull_update(const Recti &view);  // true while the tool owns the mouse
  void pushpull_apply(float distance);
  void pushpull_finish();
  void draw_pushpull(const Recti &view);

  /* ---- selection ---- */
  enum SelectMode { SEL_REPLACE = 0, SEL_ADD = 1, SEL_TOGGLE = 2 };
  bool is_selected(uint64_t id) const;
  void select(uint64_t id, int mode = SEL_REPLACE);
  void clear_selection();
  GameObject *active_object() const;
  std::vector<GameObject *> selected_objects(bool top_level_only) const;
  void prune_selection();

  /* ---- commands ---- */
  void mark_changed(const std::string &label);
  void refresh_stable_scene();
  void commit_undo();
  void undo();
  void redo();
  void restore_state(UndoState s, std::vector<UndoState> &into, const char *verb);  // (what undo and redo share)
  void new_scene();
  bool open_scene(const std::string &path);
  void prepare_scene_save();
  void save_scene_cmd(bool save_as);
  void save_scene_target(bool save_as, std::string target, std::string name);
  void save_scene_to(const std::string &path);  // (round 367: the console's save / open / rotate / scale / help)
  void open_scene_cmd(const std::string &path);
  std::string scene_file_path(const std::string &path) const;
  void transform_command(const std::string &what, const std::vector<std::string> &v);
  void log_all_commands();
  bool round367_command(const std::string &c, const std::vector<std::string> &t, const std::string &line);
  void camera_panoramic_command(const std::vector<std::string> &t);  // (round 538: `camera panoramic <type|off>`, panoramic_view.cpp)
  void import_obj_file(const std::string &path);
  /* Export (Blender: File > Export). Writes `path`, or Assets/Exports/<name><ext> when empty; returns the file. */
  std::string export_model(const ExportOptions &o, const std::string &path = "");
  /* Round 354: an export asked for while a job (a Quad Remesh, a skin bind, mesh maps, a surface) still works on one of
   * the objects it would write waits for the job, shown in the tray; Cancel there exports at once. */
  struct ExportWait {
    ExportOptions options;
    std::string path, job, label;  // (path resolved when asked for; label: the tray's row, unique per file)
    std::vector<uint64_t> objects;  // (the objects asked for: written whatever is selected when it goes - review 354)
    std::vector<std::string> surfaces;  // (the surfaces they paint, found once)
    bool now = false;  // (Export Now pressed: written at the next poll, unfinished jobs and all)
  };
  std::vector<ExportWait> export_waits_;  // (review 354: each export asked for keeps its own place, none replaced)
  std::string pending_job_on(GameObject &g, const std::vector<std::string> *surfaces = nullptr);
  std::vector<GameObject *> export_candidates(const ExportOptions &o);
  std::string export_path_for(const ExportOptions &o, const std::string &path_in);
  std::string export_objects(const std::vector<GameObject *> &objects, const ExportOptions &o, const std::string &path);
  /* Round 355: the performance budget - the target (VRChat PC, Quest), what it counts (the selection and what's under
   * it, else the scene), the Profiler's Budget section, the console's `budget`, the export's line, Decimate to fit. */
  int budget_target_ = -1;  // (-1: none - no ranking, exports quiet; review 355)
  /* Round 356: VRChat's visemes from three sculpted keys, the shape keys' problems in the Inspector, the avatar's
   * checklist in the Rigging window (each item's Fix runs its console line). */
  bool visemes_command(const std::vector<std::string> &t);
  void avatar_command(const std::vector<std::string> &t);
  void draw_avatar_window(const Recti &r);  // (round 356: the module's home, CATS' tab top to bottom)
  void draw_avatar_section(ui::Layout &lay, GameObject *root);
  void draw_shape_key_problems(ui::Layout &lay, const Mesh &m);
  void run_fix(const std::string &lines);
  void avatar_origin(GameObject &root);
  /* Round 357: Fix Model (CATS'), its options kept for the window. */
  void avatar_fix_model(GameObject &root);
  void draw_fix_model_section(ui::Layout &lay, GameObject *root);
  /* Round 358: CATS' Model Options and Pose and Shape tools (avatar_tools_ui.cpp). */
  bool avatar_tool_command(const std::string &verb, const std::vector<std::string> &t, GameObject &root);
  void draw_model_options_section(ui::Layout &lay, GameObject *root);
  void draw_pose_shape_section(ui::Layout &lay, GameObject *root);
  /* Round 359: CATS' Decimation, Bone Root and Bone Merging (avatar_optimize_ui.cpp). */
  bool avatar_optimize_command(const std::string &verb, const std::vector<std::string> &t, GameObject &root);
  void draw_optimize_section(ui::Layout &lay, GameObject *root);
  int avatar_decimate_mode_ = 0, avatar_decimate_tris_ = 70000, avatar_merge_percent_ = 50;
  std::string avatar_decimate_exclude_;
  std::string avatar_key_field_ = "Pose";
  void note_avatar_clips(GameObject &root);
  /* `avatar <verb> <words...>`: the words after the verb as one name (names with spaces; rounds 358, 361). */
  static std::string avatar_name_arg(const std::vector<std::string> &t);
  bool avatar_merge_weights(GameObject &root);
  bool avatar_zero_weight(GameObject &root);
  bool avatar_join(GameObject &root);
  bool avatar_remove_doubles(GameObject &root);
  bool avatar_normals(GameObject &root, bool flip);
  bool avatar_connect(GameObject &root);
  bool avatar_pose_key(GameObject &root, const std::string &name);
  bool avatar_apply_rest(GameObject &root);
  bool avatar_basis(GameObject &root, const std::string &name);
  bool avatar_sort_keys(GameObject &root);
  bool avatar_arms(GameObject &root, bool t_pose);
  FixModelOptions fix_model_options_;
  public:
  FixModelOptions &fix_model_options_for_test() { return fix_model_options_; }
  private:
  int action_mods_ = -1;  // (round 548: the modifiers as the shortcut's key went down while handle_shortcuts runs an action; -1 from a menu)
  const std::vector<AvatarCheck> &avatar_checklist(GameObject &root);
  void run_avatar_fix(const AvatarCheck &c);  // (its object selected by id first)
  /* The checklist kept half a second for the window (review 356: humanoid::map, gait::analyse and the budget every frame). */
  struct AvatarCache {
    uint64_t root = 0;
    double at = -1.0;
    std::vector<AvatarCheck> list;
  } avatar_cache_;
  struct BudgetCache {
    BudgetCounts counts;
    double at = -1.0;
  } budget_cache_;
  /* Round 507 (budget_ui.cpp): a window's count runs on a job over a snapshot; headless counts in the call. */
  struct BudgetJob {
    std::future<BudgetCounts> counts;
    std::string what;  // (the report's words; empty: only the Profiler's counts are kept)
    size_t objects = 0;
    uint64_t scene_ident = 0;  // (the scene counted: a New Scene or Open meanwhile drops the result)
  };
  std::unique_ptr<BudgetJob> budget_job_;
  bool budget_windowed_for_test_ = false;
  bool budget_windowed() const { return !headless_ || budget_windowed_for_test_; }
  void budget_start_count(const std::string &what);
  void poll_budget_job();
  void budget_print(const BudgetCounts &c, const char *what);
 public:
  void set_budget_windowed_for_test(bool on) { budget_windowed_for_test_ = on; }
  bool budget_counting_for_test() const { return budget_job_ != nullptr; }
  bool budget_cache_kept_for_test() const { return budget_cache_.at >= 0.0; }
 private:
  std::vector<GameObject *> budget_objects();
  void draw_budget(ui::Layout &lay);
  void budget_command(const std::vector<std::string> &t);
  bool budget_fix_triangles(int rank);
  bool budget_fix_triangles(int rank, const std::vector<GameObject *> &objs, int target);  // (review 356: the avatar's own objects)
  bool decimate_to(const std::vector<GameObject *> &cut_from, const std::vector<GameObject *> &fixed, double limit, const std::string &what, bool drop_keys = false);
  void avatar_decimate(GameObject &root, const std::vector<std::string> &t);
  /* Round 360: CATS' Eye Tracking and the Texture Atlas (avatar_eyes_ui.cpp). */
  bool avatar_eyes_command(const std::string &verb, const std::vector<std::string> &t, GameObject &root);
  bool avatar_eyes(GameObject &root);
  void avatar_eye_test(GameObject &root, const std::vector<std::string> &t);
  bool avatar_atlas(GameObject &root, int size);
  void draw_eyes_section(ui::Layout &lay, GameObject *root);
  EyeOptions eye_options_;
  uint64_t eye_test_root_ = 0;  // (the avatar whose eyes the test has turned: undone before anything is kept)
  void eye_test_off();
  /* Round 364: the Sequencer's cards and camera cuts (seq_cards.cpp). */
  const Image *card_picture(const SeqInstance &i, uint64_t *stamp = nullptr);
  /* Round 391 (seq_footage.cpp): footage, keyed cards, Premiere's Add Edit and Ripple Delete. */
  const Image *card_picture_at(const SeqInstance &i, float frame, float rate, uint64_t *stamp = nullptr);
  const Image *card_video_picture(const SeqInstance &i, float frame, float rate, uint64_t *stamp);
  bool seq_add_video(const std::string &file, int track, float start, float frames);
  float seq_bar_frames(const SeqInstance &i);
  bool seq_blade(float frame, int track);
  bool seq_ripple(const std::string &name);
  bool seq_hovered_ = false;  // (review 391: the Sequencer under the pointer - its Add Edit and Ripple Delete keys)
  bool seq_key(const std::string &name, const std::string &channel, float frame, float value, bool remove);
  std::string seq_paper_by_name(const std::string &media);
  void card_trim_pictures(const Sequence &s);
  /* Round 365 (seq_audio.cpp): the Sequencer's sound, in step with the playhead. */
  struct SeqAudio;
  std::shared_ptr<SeqAudio> seq_audio_;
  Sequencer *playing_sequencer();
  float seq_audio_frame(SequencePtr &seq, double &step);
  void seq_audio_tick();
  bool render_animation_sound(std::vector<float> &out);
  bool seq_card_there(const SeqInstance &i);
  float sequence_frame_now(SequencePtr &seq);
  void draw_sequence_card(const Recti &img);
  void draw_keyed_card(const Recti &img, const Image &pic, const SeqCardLook &look);
  void composite_render_card(Image &frame_img, float frame);
  void seq_camera_cut();
  bool seq_add_card(int kind, const std::string &media, int track, float start, float frames);
  bool seq_drop_card(const std::string &abs_path, int mx, int my);
  struct CardPicture {
    Image img;
    std::shared_ptr<BoardPicture> paper;  // (a paper's: rebuilt when the Board's picture of it changes)
    int64_t mtime = -1;                   // (an image's file time when read, looked at once a second)
    double checked = -1e9;
    uint64_t made = 0;  // (a stamp: the Game view's fitted copy redone when it changes)
    std::shared_ptr<video::Reader> video;  // (round 391: footage's reader, opened once; the frame decoded as the playhead moves)
    bool video_failed = false;
    double video_at = -1.0;  // (the seconds `img` was decoded at)
  };
  std::unordered_map<std::string, CardPicture> card_pictures_;  // (by kind and path; review 364: never kept stale)
  uint64_t card_stamp_ = 0;
  Image card_view_;                                       // (the Game view's card, fitted to it)
  std::string card_view_key_;
  /* Round 362: the world kit (world_kit.cpp). */
  void update_collider_fits();
  /* Round 520 (ADR 0146 1(c)): Sculpt and Weight Paint work on a skinned mesh's posed vertices on the CPU, so the object they
   * hold gets no skin_pose (GameObject::skin_pose_off); every other object keeps its pose. Called every frame and by both modes. */
  void sync_skin_pose_off();
  const Scene *skin_off_scene_ = nullptr;
  uint64_t skin_off_ids_[2] = {0, 0};
  void draw_colliders();
  void draw_compound_tools(GameObject &g, ui::Layout &lay);
  ColliderFit compound_preview_;
  uint64_t compound_owner_ = 0, compound_revision_ = 0;
  std::string compound_status_;
  int compound_limit_ = std::numeric_limits<int>::max(), compound_index_ = 1;
  float compound_padding_ = 0;
  bool compound_remove_ = false;
  bool compound_preview_visible_ = true;
  bool show_applied_colliders_ = true;
  uint64_t setup_scene_ = 0;
  std::vector<uint64_t> setup_selection_;
  Vec3 compound_angles_;

  void draw_light_volumes();  // (round 397)
  void budget_light_volume_rows(ui::Context &u, ui::Layout &lay, const BudgetCounts &c);
  void budget_list();  // (round 399)
  void draw_light_volume_grid(const GameObject &g, const LightVolumeComponent &v);
  const Mesh *lod_for_view(const GameObject &g, const Mesh &m);
  void add_lod_items(GameObject &g, const Mesh &m, std::vector<ExportItem> &items, size_t index, const ExportOptions &o, GameObject *arm, const SkinModifier *skm);
  bool exports_lods(const GameObject &g, const ExportOptions &o);
  struct ColliderWire {
    uint64_t key = 0;
    std::shared_ptr<Mesh> mesh;
  };
  std::unordered_map<uint64_t, ColliderWire> collider_wires_;  // (by object id)
  const Mesh *collider_wire(const GameObject &g, const ColliderComponent &c);
  void mark_static_meshes();
  void bake_refuse_empty();
  uint64_t bake_refused_key_ = 0;
  void add_collider_item(GameObject &g, const Mesh &m, const ExportItem &it, const ExportOptions &o, std::vector<ExportItem> &items, std::vector<std::shared_ptr<Mesh>> &keep);
  /* Round 361: CATS' Merge Armatures, Attach Mesh, Translate and Export (avatar_merge_ui.cpp). */
  bool avatar_merge_command(const std::string &verb, const std::vector<std::string> &t, GameObject &root);
  bool avatar_merge_armature(GameObject &root, const std::string &other);
  bool avatar_attach(GameObject &root, const std::string &bone);
  bool avatar_translate(GameObject &root);
  void avatar_export(GameObject &root, const std::string &path);
  void draw_merge_section(ui::Layout &lay, GameObject *root);
  std::string avatar_merge_field_;
  void budget_report(const BudgetCounts &counts, const char *what);
  void export_wait_poll();
  void export_waits_drop(const char *why);
  std::shared_ptr<ExportSkin> export_skin_of(GameObject &armature, const Mesh &m, const GameObject &owner, const SkinModifier &skin);  // (task 0268)
  std::string export_model(const std::string &format, bool selection_only);  // "obj" "fbx" "glb" "gltf" "stl" "ply" "usda"
  void open_export_dialog(int format);  // the options, then the Save As dialog
  void import_dialog();      // File > Import Model: the OS Open dialog (or the Assets list)
  void open_scene_dialog();  // Ctrl+O
  void export_with_dialog();
  void screenshot(const std::string &path = "");  // now, to path (or Screenshots/)
  void screenshot_dialog();                       // after this frame, asking where to save it
  /* Native file dialogs (platform::save_file_dialog). Unavailable when headless
   * or when the OS has none (Linux without zenity / kdialog): callers then
   * fall back to their default folder. */
  enum class PathPick { Chosen, Cancelled, Unavailable };
  PathPick pick_save_path(const std::string &title, const std::string &suggested, const std::vector<platform::FileFilter> &filters,
                          std::string &out, int *filter = nullptr);
  PathPick pick_open_path(const std::string &title, const std::string &dir, const std::vector<platform::FileFilter> &filters, std::string &out);
  PathPick pick_folder(const std::string &title, const std::string &dir, std::string &out);  // (task 0271)
  /* Task 0271 (editor/ui_pickers.cpp): rows that choose instead of asking for a typed command or path. */
  enum class PickKind { Open, Save, Folder };
  bool image_picker_row(ui::Layout &lay, const char *label, const char *key, const std::string &current, const std::function<void(const std::string &)> &apply);
  bool path_picker_row(ui::Layout &lay, const char *label, const char *key, const std::string &current, PickKind kind,
                       const std::vector<platform::FileFilter> &filters, const std::function<void(const std::string &)> &apply);
  bool path_picker_field(const Recti &r, ui::Id fid, const std::string &key, std::string &text, PickKind kind,
                         const std::vector<platform::FileFilter> &filters, const std::function<void(const std::string &)> &picked);
  void picker_unavailable(const std::string &what);
  std::unordered_map<std::string, std::string> picker_text_;
  /* The Report dialog: what an operation printed, shown instead of left in the Console. */
  void show_report(const std::string &title, const std::vector<std::string> &lines);
  void report_command(const std::string &line);
  void draw_report_dialog(const std::function<void()> &close);
  std::string report_title_, report_copied_;
  std::vector<std::string> report_lines_;
  std::vector<std::pair<std::string, std::string>> report_actions_;  // (task 0284: per line, a command to go there and its Fix)
  bool toasts_on_dock_ = false;  // (task 0271: the Scene view did not draw: the toasts are over the dock area)
  bool ipv_all_notes_ = false;  // (the import preview lists every note)
  /* Work that must run outside the UI frame (native dialogs, screenshots of a
   * frame without the menu that asked for them): after `frames` presents. */
  void defer(std::function<void()> fn, int frames = 1);
  struct Deferred {
    int frames;
    std::function<void()> fn;
  };
  std::vector<Deferred> deferred_;
  ExportOptions export_opts_;
  std::string export_review_path_, save_replace_path_;
  uint64_t file_choice_scene_ = 0;
  std::string export_dir_;  // the folder the last export went to
  std::string import_dir_;  // the folder the last import came from
  void draw_export_options();  // panels.cpp
  void draw_edit_tools(ui::Layout &lay);
  /* A material's fields; with `others` (several selected, task 0147) an edit reaches every one of them that shows the
   * field, and fields whose values differ draw a dash. */
  void draw_material_fields(ui::Layout &lay, const MaterialPtr &m, const std::vector<MaterialPtr> *others = nullptr);
  /* Round 331: "" or why a Volume material on the inspected object's mesh can't hold fog (an open mesh: the rays
   * that leave by a hole never meet its far side). The count is kept per mesh and its topology. */
  std::string volume_mesh_note(const MaterialPtr &m);
  ui::Id field_reset_ = 0;                    // (round 332: a field's Reset to Default, landing when it draws next)
  uint64_t field_reset_frame_ = 0;            // (dropped two frames on if that field isn't drawn again)
  void expire_field_reset() {
    if (field_reset_ && ui_.frame_number() > field_reset_frame_ + 2) field_reset_ = 0;
  }
  std::string material_preset_menu();         // (round 332: the presets by group as menu items; the one picked, or "")
  void draw_material_of_type(const Recti &b);
  std::string add_layer_search_;              // (round 332: the Add Layer menu's search)
  std::pair<std::string, int> texture_upto_{"", -1};  // (round 332: Alt+click a layer - the preview up to it)
  const Mesh *volume_note_mesh_ = nullptr;
  uint64_t volume_note_version_ = 0;  // (the faces' and corners' counts: its topology)
  size_t volume_note_open_ = 0;
  size_t apply_material_edits(const std::vector<FieldEdit> &edits, const Material *source, const std::vector<MaterialPtr> &targets);
  void matset_command(const std::vector<std::string> &t, const std::string &line);  // matset <Field> <value>: the selected materials
  void toonstyle_command(const std::string &name);  // toonstyle <style>: the selected materials' toon preset (task 0148)
  /* Anime face normals (task 0149): a sphere proxy fitted to the head (the Head vertex group, else the top of the
   * mesh) and a Normal Transfer modifier reading it, so the face shades like a ball. Console: facenormals. */
  GameObject *add_face_normals(GameObject *mesh_obj, bool ellipsoid = false);  // (round 341: an ellipsoid fitted to the head's three sizes)
  void customnormals_command(const std::string &verb);  // customnormals clear|show: the selected meshes' own normals (task 0149)
  /* Rig Hair from Mesh (task 0153): the mesh's loose parts (hair cards) - or one shell split into `locks` sectors - each
   * a chain of `bones` bones from the scalp to the tip under a new hair armature (under the character's head bone when
   * the mesh is skinned to one), the mesh skinned to it, Spring Bones on every chain; one undo step. The chains made.
   * Console: hair rig [locks] [bones]. */
  int rig_hair_from_mesh(GameObject *mesh_obj, int locks, int bones);  // locks 0: every card its own (up to 64), a shell in eight
  /* animemat <Anime Leaves|Grass|Wall|Windows|Roof|Sky|Clouds|Rock|Water> (task 0150): the preset's texture asset and a
   * Toon material reading it (a Cutout for the cards) on the selected objects. */
  MaterialPtr animemat_command(const std::string &preset);
  int export_panel_h_ = 0;
  GameObject *create_object(const std::string &kind, bool as_child = false);
  static std::string known_create_kind(const std::string &kind);  // (round 367)
  std::string unique_object_name(const std::string &base) const;
  void duplicate_selected();
  std::string linked_scope_;
  std::vector<uint64_t> linked_deletes_;
  void delete_selected();
  void add_component_to_selection(const std::string &name);
  void request_components(const std::string &name, uint64_t pin, uint64_t source = 0, size_t index = 0);
  void finish_components();
  artist126::components::Review component_review_;
  size_t component_page_ = 0;
  uint64_t component_pin_ = 0;
  void mesh_op(const std::string &op);
  /* object_ops.cpp: Join (Ctrl+J), Boolean (0 Difference, 1 Union, 2 Intersect; apply = Bool Tool's
   * Auto, else a live modifier), Separate ("selection" in Edit Mode, "loose"). */
  /* ---- Material assets and drag & drop (material_assets.cpp) ---- */
  MaterialPtr new_material_asset(const MaterialPtr &src, bool replace_in_scene, const std::string &dir = "");  // <dir or Assets/Materials>/<name>.mat
  void assign_material(GameObject *g, int slot, const MaterialPtr &m);
  void assign_material_to_face(GameObject *g, uint32_t face, const MaterialPtr &m);  // the face's slot (added if needed)
  void remove_material_slot(GameObject *g, int slot);  // faces on it move to the slot before
  size_t remove_unused_material_slots(GameObject *g);
  /* Something dragged from the Project window: a .mat or an image. Drop targets
   * register their rectangles while they draw; the drop is resolved after. */
  struct AssetDrag {
    bool pending = false, dragging = false;
    std::string path;
    MaterialPtr mat;  // a material dragged from the Materials window (no file needed)
    int x = 0, y = 0;
  } asset_drag_;
  struct SlotTarget {
    Recti r;
    uint64_t object;
    int slot;
  };
  struct TextureTarget {
    Recti r;
    TextureRef *tex;
    Material *owner;
  };
  std::vector<SlotTarget> drop_slots_;
  std::vector<TextureTarget> drop_textures_;
  std::vector<std::pair<Recti, uint64_t>> drop_rows_;  // Hierarchy rows
  void update_asset_drag();
  bool drop_asset(const std::string &path, int mx, int my, MaterialPtr mat = nullptr);
  /* Materials window (material_window.cpp): every material as a thing of its own (Unity). */
  void draw_materials_window(const Recti &r);
  std::vector<MaterialPtr> pickable_materials(GameObject *g);
  void material_picker_popup(ui::Id pid, GameObject *g, std::function<void(const MaterialPtr &)> pick);
  /* An axis material's part picked in the Inspector ("Axis Top" / "Axis Side" / "Axis Bottom"): one undo step. */
  void set_material_ref(Material *mat, const std::string &field, const MaterialPtr &picked);
  std::string material_pick_search_;

 public:
  bool assign_material_to_selected_faces(const MaterialPtr &m);
  MaterialPtr new_slot_material(const MaterialPtr &cur, const std::string &preset);  // Inspector > New Material: saved as an asset  // Edit Mode: the material itself, not a slot number

 private:
  void draw_modeling_toolbar(ui::Layout &lay);
  void draw_tools_window(const Recti &r);  // Modeling Tools window (UModeler's tool panel)
  MaterialPtr material_selected_;
  MaterialPtr material_delete_;  // waiting for Delete Material's confirmation
  MaterialPtr material_by_name(const std::string &name);  // an asset first, then a scene material (null: none)
  MultiSelect<MaterialPtr> material_multi_;  // task 0053
  std::vector<MaterialPtr> material_delete_many_;
  /* Delete a material (the Materials window): every slot using it is emptied (its faces
   * fall back to the default material, Blender's empty slot) and an asset's .mat goes to
   * the Recycle Bin. Returns the slots emptied. */
  size_t delete_material(const MaterialPtr &m);
  std::string material_search_;
  struct OnlineMaterials;
  std::shared_ptr<OnlineMaterials> online_materials_;
  bool online_materials_open_ = false;
  bool downloading_material() const;
  void draw_online_materials(const Recti &r);
  /* ---- Object snapping and camera piloting (object_snap.cpp) ---- */
  bool surface_align_ = false;  // surface snap also turns the object's up to the normal
  uint64_t pilot_cam_ = 0;      // the camera the Scene view is flying
  /* Composition guides (task 0033) over a camera's frame in a view (lines from camera_guide_lines). */
  void draw_camera_guides(const Camera &c, const Recti &frame);
  Recti game_guides_frame_;
  std::map<std::string, Recti> game_guides_rects_;
  SceneCamera pilot_saved_cam_;
  uint64_t pilot_last_hash_ = 0;
  Vec3 pilot_cam_pos_;          // the camera as piloting last left it
  Quat pilot_cam_rot_;
  float pilot_cam_lens_ = 0.0f;
  Recti pilot_frame_rect(const Recti &view, const Camera &c) const;
  void pilot_view_from_camera(GameObject *g, Camera *c);
  bool gizmo_vsnap_ = false;    // V held when the move started: vertex snapping
  Vec3 gizmo_vsnap_anchor_;
  bool gizmo_snap_shown_ = false;  // a vertex / surface target to draw this frame
  Vec3 gizmo_snap_point_;
  bool raycast_surface(const Ray &ray, Vec3 &hit, Vec3 &normal, const std::vector<GameObject *> &exclude);
  Vec3 rest_on_surface(GameObject *g, Vec3 p, Vec3 n, const Quat &start_rot, bool align, Quat &rot);
  void drop_objects_on_surface(const std::vector<GameObject *> &objs, int mx, int my);
  bool nearest_vertex_on_screen(const Recti &view, int mx, int my, float radius, bool selected_only, bool skip_selected, Vec3 &out);
  /* Snap to Object Origins (round 535; origin_snap.cpp). Off by default; the console's `snap origins`, Tools > Snapping. */
  bool snap_origins_ = false;
  /* The active object whose origin projects nearest the mouse within `radius` px; skip_moving leaves out the selection and
   * what is under it, selected_only keeps only the selection (the V drag's anchor); `accept`, when given, turns an origin away
   * (the drawing tools': off the drawing plane, or hidden behind a face). */
  bool nearest_origin_on_screen(const Recti &view, int mx, int my, float radius, bool skip_moving, Vec3 &out, bool selected_only = false,
                                const std::function<bool(GameObject &, const Vec3 &)> &accept = {});
  /* With the setting on, an origin nearer the mouse than `target` (found) takes its place; `anchor` looks at the selection's origins. */
  void prefer_origin_target(const Recti &view, int mx, int my, float radius, bool anchor, bool skip_moving, bool &found, Vec3 &target);
  /* Modal G + Ctrl: the pivot onto an origin under the mouse (within 16 px), kept to the axis or plane lock; false when none. */
  bool modal_origin_snap(const Recti &view, const Vec3 &lock_axis, Vec3 &move);
  void snap_command(const std::vector<std::string> &t);  /* `snap origins [on|off]` */
  std::string draw_hint_label_;  // the drawing tools' last snap label drawn at the mouse (round 535's tests)
  bool origin_visible(GameObject &owner, Vec3 origin);  // nothing between the eye and the origin (its own solid only counts while edited)
  void toggle_pilot_camera();
  void update_pilot_camera();
  void align_camera_to_view();
  void draw_pilot_frame(const Recti &view);
  /* Depth of field on a rasterized view through `cam` (Game view, Camera Preview, a piloted Scene view). */
  void camera_dof(RenderTarget &rt, const Mat4 &view, const Mat4 &proj, Vec3 eye, Vec3 forward, const Camera *cam, float aspect, float vfov_deg);
  void update_camera_focus();  // cameras keeping a picked point in focus
  void update_procedural_shapes();  // parametric shapes: rebuild on change, let go once edited
  /* Round 477 (ADR 0129; editor/blockout_editor.cpp): Blockouts' meshes follow their pieces, built on a worker. */
  void update_blockouts(bool force = false);
  struct BlockoutJob {
    uint64_t obj = 0, hash = 0;
    std::string name;
    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    std::unique_ptr<blockout::Cache> cache;
    std::atomic<bool> cancel{false}, done{false};
    std::thread thread;
    /* What the thread made. */
    MeshPtr mesh;
    blockout::Faces faces;
    blockout::Report report;
    bool ok = false;
    BlockoutSurface surface;           // (round 482: what the worker gives the faces besides their shape, and the slots it made)
    std::vector<std::string> slots;
    /* A newer snapshot was asked for while this job ran (its hash, so a frame asks once): the pieces as they then are start
     * when this one has returned - the latest wins, nothing queues. */
    bool has_next = false;
    uint64_t next_hash = 0;
    ~BlockoutJob() {
      cancel.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::vector<std::unique_ptr<BlockoutJob>> blockout_jobs_;
  uint64_t blockout_main_builds_ = 0, blockout_started_ = 0, blockout_landed_ = 0, blockout_cancelled_ = 0;
  bool blockout_hold_ = false;  // (a test's: finished builds wait in their jobs, as a slow build's result does)
  /* ADR 0129 decision 6: the running build finishes and lands though a newer snapshot waits, then the newest starts - so a drag
   * that never pauses shows the mesh follow, one build behind. On (the measurement's other row, task 0453): a newer snapshot
   * cancels the running build and only the newest lands; a piece moved every frame then shows no new mesh until it rests. */
  bool blockout_cancel_stale_ = false;
  void blockout_request(GameObject &g, Blockout &b, std::vector<blockout::Piece> &&pieces, const blockout::Settings &settings, uint64_t hash, BlockoutSurface &&surface);
  void blockout_start(GameObject &g, Blockout &b, std::vector<blockout::Piece> &&pieces, const blockout::Settings &settings, uint64_t hash, BlockoutSurface &&surface);
  void blockout_land(GameObject &g, Blockout &b, uint64_t hash, size_t piece_count, MeshPtr mesh, blockout::Faces &&faces, const blockout::Report &report, bool ok,
                     std::vector<std::string> &&slots);
  void blockout_set_slots(MeshRenderer &mr, Blockout &b, const std::vector<std::string> &slots);  // (round 482: the build's slot list as the renderer's materials)
  /* Round 482 (task 0458): materials by class, Bake to Mesh and Unbake. */
  bool blockout_bake(GameObject &g);
  void blockout_pair_command(const std::vector<std::string> &t);
  void blockout_pair_action(GameObject &member, const std::string &action, bool source);
  void draw_blockout_pair(GameObject &g, ui::Layout &lay);
  bool blockout_unbake(GameObject &g, bool force);  // (false: refused, or asked first - the dialog's Unbake answers with force)
  bool blockout_baked_edited(const GameObject &g) const;  // (the baked mesh is no longer the one the bake left)
  bool blockout_material_path(const std::string &word, std::string &out);
  void blockout_surface_command(const std::vector<std::string> &t);  // (blockout set material <class> <material> | texscale <metres>)
  void draw_blockout_baked_extras(GameObject &g, BlockoutBaked &b, ui::Layout &lay);  // (the Inspector's Unbake)
  uint64_t unbake_ask_ = 0;  // the baked object whose Unbake is waiting for the dialog's answer
  void blockout_unwant(uint64_t obj);  // (the pieces are back at what the mesh is: the running build and the waiting one dropped)
  void blockout_finish(size_t index);  // (a returned job: its result adopted if still wanted, its cache given back, the next started)
  void blockout_jobs_poll();
  void blockout_jobs_wait(uint64_t obj = 0);  // (the running builds of `obj` - 0 all - joined and adopted: a caller that needs the mesh now)
  void blockout_command(const std::vector<std::string> &t);
  std::vector<std::pair<std::string, bool>> blockout_status_lines(const GameObject &g, const Blockout &b) const;  // (text, a warning)
  GameObject *create_blockout(const std::string &first_piece);
  GameObject *create_blockout_piece(const std::string &what);
  GameObject *create_opening(GameObject &bo, int opening, const std::vector<float> &numbers, const GameObject *sel, int style = 0);  // (round 478: a door (1) or window (2) put on a wall; round 498: a window's style)
  void blockout_window_command(const std::vector<std::string> &t);  // (round 498: blockout set style|frame|panes|glass|sillboard - the selected windows'; round 499: style and frame also for doors, leaf|open|hinge|slide|drum - the selected doors')
  void blockout_window_fit_lines(const Blockout &b, std::vector<std::pair<std::string, bool>> &lines) const;  // (round 498: windows the grid held coarse)
  int blockout_window_style_ = 0;  // (round 498: the Modeling Tools window's Style dropdown: the next window made from a button or a menu has it; per editor, not saved)
  int blockout_door_style_ = 0;    // (round 499: the same for the Door button's Door Style dropdown)
  int blockout_architecture_ = 0;  // (round 500: the Architecture dropdown's choice, 0 .. 8: Column to Arcade - kBlockoutPresetNames from 1; the Add button makes it)
  bool blockout_preset_command(const std::vector<std::string> &t);  // (round 500: blockout set <a preset's number word> <value>; false: no such word)
  bool blockout_stand_pilaster(GameObject &bo, GameObject &piece, const GameObject *sel);  // (round 500: a Pilaster against the wall under the mouse, else the selected room's first wall)
  /* Round 499: what a Door or Window button or menu entry creates: `kind` with the dropdown's style word (nothing added for Opening Only and for any other kind). The console's
   * `create Blockout Piece: Door` does not go through this: it makes Opening Only whatever the dropdown shows. */
  std::string blockout_ui_kind(const std::string &kind) const;
  void draw_blockout_style_rows(ui::Layout &lay);  // (round 499: the Door Style and Window Style dropdowns under the Blockout buttons in the Modeling Tools window)
  void draw_blockouts();  // (the pieces' wires)
  void blockout_menu_items(bool child);  // (the GameObject menu's, the Hierarchy's + and the Tools window's: New Blockout, Add / Subtract Box, Cylinder, Sphere)
  bool blockout_box_select(GameObject &g, const Recti &view, const Recti &box);  // (a box select over a Blockout: its pieces under the box; false: none to name)
  struct BlockoutOwners;  // (the pieces a Blockout's mesh was built from, for naming a face shared by several: blockout_editor.cpp)
  uint64_t blockout_pick_piece(GameObject &g, int view_x, int view_y, const BlockoutOwners *owners = nullptr, uint32_t *picked_side = nullptr);  // (the piece that made the face under a view pixel; 0: none)
  bool blockout_hit(GameObject &g, int view_x, int view_y, BlockoutHit &out, const BlockoutOwners *owners = nullptr);  // (round 478: the face under a view pixel, with its piece, side, point and normal)
  bool blockout_wall_under_mouse(GameObject &bo, BlockoutHit &out);  // (round 478: a room's wall under the mouse in the Scene view)
  bool blockout_first_wall(GameObject &bo, const GameObject &room, BlockoutHit &out);  // (round 478; round 499: the middle of a room's most upright wall - -X of an upright room's air; false when none is within 2 degrees of vertical)
  bool blockout_stand_opening(GameObject &bo, GameObject &opening, const BlockoutHit &wall, std::string *why = nullptr);  // (round 478; round 499: a door or window upright in a wall that is vertical within 2 degrees, its feet on the floor under it; `why` names a refusal)
  bool blockout_opening_feet(GameObject &bo, const BlockoutHit &wall, float width, float &feet_y);  // (round 513: the floor height an opening of that width stands on in the wall - blockout_stand_opening's feet, for Draw Piece's drawn doors and windows)
  static constexpr float kOpeningWallLean = 0.0348995f;  // (how far from vertical a wall may lean for a door or window: 2 degrees, sin 2 deg; round 513 shares it with Draw Piece)
  void blockout_set_command(const std::vector<std::string> &t);  // (round 478: blockout set wall|floor|ceiling|walls|opentop <value>)
  void draw_blockout_extras(GameObject &g, Blockout &b, ui::Layout &lay);  // (the Inspector's status lines)
  void draw_blockout_face(GameObject &g, BlockoutPiece &bp, ui::Layout &lay);
  uint64_t blockout_face_owner_ = 0;
  uint32_t blockout_face_side_ = 0;
  bool blockout_face_open_ = false;
  void draw_blockout_piece_extras(GameObject &g, BlockoutPiece &bp, ui::Layout &lay);  // (round 496: Apply Scale to Size)
  /* Round 515 (task 0497, ADR 0136): a door's leaves are objects (BlockoutLeaf) the editor makes and keeps in step with the door's numbers, on each walk of update_blockouts. */
  void blockout_sync_leaves();
  void blockout_sync_door(GameObject &door);
  void blockout_leaf_made(GameObject &leaf, const BlockoutLeafPlan &plan, const std::string &material, float texture_scale, uint64_t key);  // (mesh, collider, materials, key)
  void blockout_leaf_command(const std::vector<std::string> &t);  // (blockout leaf select)
  uint64_t pick_part_target(uint64_t hit, int mx, int my);  // (round 547: a click on a Frame or Glass selects its opening, a second click on the same spot the part)
  struct PickPartSpot {
    uint64_t part = 0;
    int x = 0, y = 0;
  } pick_part_spot_;
  void pick_part_spot_watch();  // (round 571: once a frame, from frame_body - the spot is forgotten when the selection is anything but its opening alone)
  void blockout_part_command(const std::vector<std::string> &t);  // (round 547: blockout part select [frame|glass|leaf] | opening)
  void blockout_parts_select(bool to_parts, int kind, const char *command);
  void draw_blockout_leaf_extras(GameObject &g, BlockoutLeaf &leaf, ui::Layout &lay);  // (the Inspector's "Made by Door ..." line)
  std::unordered_map<uint64_t, std::vector<uint64_t>> blockout_fixed_seen_;  // (round 547: the same for an opening's Frame and Glass - kept apart, since one gone is made again and turns nothing off)
  std::unordered_map<uint64_t, std::vector<uint64_t>> blockout_leaves_seen_;  // (door id -> its leaf objects' ids as the last walk left them: one gone with the door still there was deleted by hand)
  uint64_t blockout_leaves_scene_ = 0;  // (Scene::serial of the scene those ids are of: another scene - a load, an undo - starts them again. Not its address: a scene opened after `newscene` can land where the closed one was, and its door, of the same saved id, read the closed scene's leaf as deleted by hand - round 552)
  std::vector<uint64_t> blockout_sync_doors_, blockout_sync_strays_;  // (the walk's scratch: not allocated again for a scene whose doors did not change)
  bool blockout_preview_now_ = false, blockout_preview_was_ = false, blockout_preview_ended_ = false;  // (a preview or Play moves objects: leaves only follow; the walk after it ends settles them)
  void blockout_join_step(const char *label);  // (a change the leaf sync makes: the pending step's, or the last kept one amended - never a step of its own after a user's)
  bool blockout_apply_scale(const std::vector<GameObject *> &roots, const char *label);  // (round 496: the scale of the roots and of what is between them and their pieces moved into the pieces' numbers; one undo step; false: nothing to move)
  void blockout_apply_scale_command(const std::vector<std::string> &t);  // (round 496: blockout applyscale [size])
  bool blockout_refuses_edit_mode(const GameObject *g);
  /* Round 479 (task 0455; editor/blockout_handles.cpp, blockout_tool.cpp): handles on the active piece, the Room tool. */
  struct HandleChoice {
    uint64_t scene = 0, piece = 0;
    int window = 0;
    std::vector<std::string> hits;
    std::string selected;
  } handle_choice_;
  struct BlockoutDrag {
    std::vector<std::string> hits;  // A click can offer alternatives. A drag takes the nearest immediately.
    bool active = false;
    uint64_t piece = 0;
    BlockoutHandle handle;
    BlockoutPiece before;     // the component as it was when the handle was taken (every frame is made from it: no drift)
    Transform local0;         // the piece's local transform then (Esc puts it back byte for byte)
    Mat4 world0;            // its world matrix then
    Vec3 origin_w, dir_w;     // the handle's place and unit way out in the world then
    float scale_dir = 1.0f;   // how long the handle's own-space way out is in the world (a world metre is 1 / this own units)
    float to_blockout = 1.0f; // ... in the Blockout's space (a wall is measured there)
    float grab = 0.0f;        // where on the handle's line the mouse took it
    float t = 0.0f;           // world metres moved, after snapping
    bool snapped = false;     // held to a plane of another piece (kept until the mouse leaves it by twice the snap distance)
    float snap_t = 0.0f;
    bool moved = false;
    Vec2 press_px;            // where the mouse took it (window pixels): nothing changes until it has left this by a few pixels
    bool armed = false;
    bool was_dirty = false;   // the scene's unsaved mark at the press (Esc puts it back)
    std::string text;         // "+x  3.00 m": beside the handle and in the hint line
    /* An outline's point (round 480): the handle moves in the piece's XZ plane, not along a line. `base` is the piece the moves are made
     * from (`before` with the point added, for a "+" handle: Esc still puts `before` back), `index` the point, `grab_off` where the point
     * was from where the mouse took it (world, in the plane). */
    bool planar = false;
    int index = 0;
    BlockoutPiece base;
    Vec3 grab_off;
  } blockout_drag_;
  struct RoomTool {
    bool active = false;
    int stage = 0;            // 0 waiting for the first press, 1 the footprint is dragged, 2 the height, 3 (Polyline) the corners are clicked
    bool circle = false, solid = false, subtract = false;  // the options: a Circle footprint, a Solid piece (not a room), Subtract (a solid's operation)
    bool polyline = false;    // the Polyline option (round 480): click the corners of any outline instead of dragging a rectangle or circle
    std::vector<Vec3> points; // the corners clicked so far (in the surface), the first the origin; while stage 2 follows a polyline they are its closed outline
    float wall = 0.2f;        // a room's wall, floor and ceiling
    Vec3 origin, normal, u;   // the surface point of the first press, its normal and the axis lying in it (u, normal, cross(u, normal): right-handed)
    Vec3 corner;              // the footprint's other point
    float height = 0.0f;
    std::string typed;
    /* What is drawn and what a solid does (round 495, task 0479; moved here in round 496). They hold only while Solid is on: `forget`
     * is called where Solid goes off and where the tool is switched on with Solid off. Subtract itself is `subtract` above. */
    int piece = 0;            // 0 a box, cylinder or outline as the footprint says; 3 a wedge, 4 stairs, 5 an arch (blockout::Shape)
    int operation = -1;       // -1 by the direction unless `subtract` (pushed in subtracts, pulled out adds); 0 Add; 2 Intersect
    uint64_t surface = 0;     // the Blockout whose face the footprint in progress was started on (0: none) - the piece goes into it
    void forget() { piece = 0, operation = -1, subtract = false; }  // (the surface is the footprint's and stays; a room has no operation, a console-fixed one included)
    bool flip = false;        // Shift at the click that makes a solid: the other of Add / Subtract (round 496); only set while room_make runs
    int turns[3] = {0, 0, 0}; // quarter turns round the surface's normal of a wedge, stairs and an arch (R): kept for the next piece of that shape (round 496)
    std::string shown;        // the label drawn beside the mouse at the last frame (for the tests)
    DrawnPiece preview;       // the piece the preview showed at the last frame, and how many lines it drew (for the tests; lines 0: none shown)
    int preview_lines = 0;
  } room_;
  int room_turn(int kind) const { return kind >= 3 && kind <= 5 ? room_.turns[kind - 3] : 0; }
  bool blockout_turn_piece(GameObject &g, int quarters);  // (round 496: a wedge, stairs or arch turned about the middle of its footprint, no undo step of its own)
  void blockout_turn_command(const std::vector<std::string> &t);  // (`blockout turn [quarters]`)
  GameObject *blockout_handle_target();  // the active piece that shows handles (nullptr: none)
  void blockout_handle_view(const GameObject &g, std::vector<BlockoutHandle> &out, bool visible_only = true);  // its handles as the camera sees them now
  int blockout_handle_hot(const Recti &view, const GameObject &g, const std::vector<BlockoutHandle> &hs, std::vector<std::string> &hits);  // the handle under the mouse (-1 none)
  bool blockout_handle_begin(GameObject &g, const BlockoutHandle &h, BlockoutDrag &d);
  void blockout_handle_move(GameObject &g, const BlockoutDrag &d, float metres, bool both);
  float blockout_snap_t(const Recti &view, const GameObject &g, float raw);
  /* The transform gizmo's axis move of a piece: `d` (metres along `axis`) lands a corner or face of the piece in the plane of another
   * piece's face or corner within a few pixels. `start_pos`: where the piece was when the drag began. True when it snapped. */
  bool blockout_move_snap(const Recti &view, const GameObject &lead, Vec3 start_pos, Vec3 axis, float &d);
  bool blockout_handles_update(const Recti &view);
  bool blockout_drag_update(const Recti &view);
  void blockout_planar_move(GameObject &g, const Ray &ray);  // (round 480: an outline's point dragged in its plane)
  void blockout_drag_cancel(GameObject *g);
  void draw_blockout_handles(const Recti &view);
  void blockout_handle_command(const std::vector<std::string> &t);
  void blockout_outline_command(const std::vector<std::string> &t);  // (round 480: blockout outline <x z> ...)
  void set_room_tool(bool on);
  bool room_update(const Recti &view);
  void room_draw(const Recti &view);
  void room_draw_preview(const Recti &view, int op);  // (round 496: the piece the drags describe, as a wireframe; `op` the operation it will have)
  bool room_surface_hit(const Recti &view, int mx, int my, Vec3 &p, Vec3 &n);
  Vec3 room_snap_point(Vec3 p, Vec3 n);
  void room_extent(float &du, float &dz) const;  // the footprint's size so far: along u and the third axis (a circle: its radius, 0)
  std::vector<Vec3> room_outline(float height) const;  // the footprint's corners (a circle's 32 points) lifted `height` along the normal
  GameObject *room_make(Vec3 origin, Vec3 u, Vec3 normal, float du, float dz, float height, bool circle);
  GameObject *room_make_outline(const std::vector<Vec3> &corners, Vec3 u, Vec3 normal, float height);  // (round 480: the Polyline option's room)
  bool room_target(GameObject *&target, float &scale);  // (the Blockout a Room tool piece goes into and its even scale; false, warned: none can take one)
  bool room_polyline_closes(const Recti &view);         // (the mouse is on the first corner, with three or more clicked)
  GameObject *create_empty_blockout();
  void room_command(const std::vector<std::string> &t);
  void room_options_command(const std::vector<std::string> &t);
  void draw_room_tools(ui::Layout &lay);
  void record_blockout_last(GameObject *piece);
  bool f9_is_about_selection();
  void refresh_blockout_last();  // (round 503: after a `blockout set` of the piece F9 is about, F9's record takes the piece's numbers)
  void join_selected();
  GameObject *join_target();
  void boolean_selected(int op, bool apply, uint64_t kept = 0);  // (kept: the object cut and kept; 0 the active one)
  uint64_t boolean_kept_ = 0;  // (the Boolean dialog's choice: task 0255)
  int export_packing_ = 0;  // (the Export Textures dialog: task 0257)
  bool export_assign_ = false;
  int boolean_op_ = 0;
  void separate(const std::string &mode);
  GameObject *spawn_part(GameObject *g, Mesh mesh, std::unordered_set<std::string> *names = nullptr, int *next = nullptr);  // (round 413: many parts name themselves from one set)
  void set_origin(int mode, Vec3 world_point = Vec3(0.0f));  // kOriginModes; world_point for "Origin to Point"
  int origin_mode_ = 0;
  bool origin_hover_ = false;  // the Inspector's Origin row is in use: the Scene view previews the new origin
  bool origin_target(const GameObject &g, int mode, Vec3 world_point, Vec3 &c) const;
  void draw_origins(const Recti &view);
  /* A grid of buttons, `per` to a row, a disabled one drawn flat with its label dimmed (the Rigging and Tools windows). */
  struct GridButton {
    std::string label, tip;
    bool enabled;
    std::function<void()> fn;
    bool explain = false;
  };
  ActionAvailability apply_modifiers_availability(const GameObject *inspected = nullptr) const;
  void button_grid(ui::Layout &lay, const std::vector<GridButton> &bs, int per);
  bool project_to_view(const Recti &view, Vec3 p, Vec2 &s);  // a world point to the view's pixels; false behind the camera
  uint64_t focus_pick_cam_ = 0;  // a Camera waiting for its focus point, or a Light for its target (eyedroppers)
  void aim_light(GameObject &g, Vec3 target);
  bool focus_pick_update(const Recti &view);
  void decal_command(const std::vector<std::string> &args);
  void decal_inspector(GameObject &g, ui::Layout &lay);
  bool decal_pick(const Recti &view);
  void decal_browse();
  void decal_preview(const Recti &view);
  void decal_refresh(bool force=false);
  std::string decal_pending_;
  uint64_t decal_key_=0, decal_pick_id_=0;
  const Scene *decal_scene_=nullptr;
  double decal_due_=0;
  bool decal_dirty_=false;
  bool raycast_scene(const Ray &ray, Vec3 &hit);
  /* Blender's Alt+click (loop) and Ctrl+Alt+click (ring) in Edit Mode: a click
   * that didn't move the mouse, so Unity's Alt+drag orbit / pan stay. */
  bool alt_click_ = false, alt_click_ring_ = false;
  void alt_click_release(const Recti &view);
  void edit_select_ring(const Recti &view, int mx, int my, bool add);
  Vec3 origin_target_;
  /* Assets used by material / texture pickers (cached directory scan). */
  const std::vector<std::string> &image_assets();
  std::vector<MaterialPtr> scene_materials();
  void import_model_file(const std::string &path, bool copy_into_assets);
  /* The import preview (task 0152): the model read and instantiated into a scene of its own, shown in a dialog with
   * its shading switchable (the file's materials, PBR, a toon style) and an outline, before anything lands under
   * Assets; Import then finishes as a plain import does, with the chosen materials. */
  struct ImportPreview {
    bool open = false;
    std::string path;
    bool copy_into_assets = true;
    ImportResult result;                 // its materials are the preview scene's (and the import's)
    std::vector<std::string> originals;  // the file's materials as text, to start again from under another shading
    std::unique_ptr<Scene> scene;
    int shading = 0;  // 0 As Imported, 1 PBR, 2.. the toon styles (Classic, Guilty Gear, Soft Anime, Painterly, Manga)
    bool outline = false, outline_touched = false;  // (untouched: the file's own outlines come in as they are)
    float outline_width = 0.01f;
    float yaw = 30.0f;  // the turntable, degrees
    bool turning = true, dragging = false;
    int drag_x = 0;
    double last_time = 0.0;  // the turntable turns by the clock, not the frame rate
    uint64_t version = 0;    // bumped by every change of the materials or the outlines
    /* What the last picture was drawn for. */
    struct Key {
      int yaw_q = -1, w = 0, h = 0, shading = 0, width_q = 0;
      uint64_t version = 0;
      bool outline = false;
      bool operator==(const Key &o) const { return yaw_q == o.yaw_q && w == o.w && h == o.h && shading == o.shading && width_q == o.width_q && version == o.version && outline == o.outline; }
    } key;
  };
  /* The model read and shown; false when there is nothing to preview (no mesh: a motion-only file) and the caller
   * imports at once. A failed read is said and counts as handled (true). With a preview open, the file waits its turn. */
  bool begin_import_preview(const std::string &path, bool copy_into_assets);
  void apply_import_shading(std::vector<MaterialPtr> &mats, const std::vector<std::string> &originals, int shading);
  void import_preview_outline(bool on, float width);
  void render_import_preview(int w, int h);
  void finish_import_preview(bool do_import);  // Import, or Cancel (the preview scene goes either way; the next queued file opens)
  void draw_import_preview_dialog(const std::function<void()> &close);
  void draw_ipv_picture();
  void draw_ipv_shading_row();
  void draw_ipv_outline_row();
  void import_with_shading(const std::string &path, bool copy_into_assets, int shading);  // the console's import <file> <shading>
  /* Round 422: an import's file work - the model copied into Assets/Meshes, its folder under Materials / Textures
   * chosen, its outside textures copied - done ahead on the import's worker (the landing frame had compared and copied
   * them: 60-70 ms for an OBJ or USDA with its textures). */
  struct ImportFiles {
    bool ready = false;
    bool again = false;
    std::string model;
    std::unordered_map<std::string, std::string> tex_map;
    std::map<const Material *, std::string> source_material_paths;
  };
  void prepare_import_files(const std::string &path, bool copy_into_assets, const ImportResult &r, ImportFiles &out);
  void finish_import(const std::string &path, bool copy_into_assets, ImportResult &r, ScopedTimer &t, ImportOutline outline, float outline_width,
                     bool rewrite_materials, const std::function<void(GameObject *root)> &before_commit = {},  // (round 374: a snapshot's parts, in the same Undo step)
                     const ImportFiles *prepared = nullptr);
  /* The draw items a view and the import preview share (task 0152): a mesh's, and its toon outline's hull. */
  DrawItem mesh_draw_item(const GameObject &g, const Mesh &m, const MeshRenderer &mr, bool want_tangents, bool editing);
  bool outline_draw_item(const GameObject &g, const Mesh &m, const DrawItem &it, int slot, float thickness_scale, DrawItem &out);
  // rewrite: existing .mat files take the import's fields (task 0152).
  size_t import_material_assets(ImportResult &r, const std::string &model, bool rewrite,
                                const std::map<const Material *, std::string> *source_paths = nullptr);
  bool inside_assets(const std::string &path) const;
  void shape_command(const std::vector<std::string> &t);
  std::string copy_model_into_assets(const std::string &path);
  void import_motion_file(const std::string &path);
  /* A clip imported with a model or a motion saved as Assets/Animations/<folder>/<clip>.anim (a free name), and played
   * by `root`'s Animation component when `play`; the asset's path ("" when it couldn't be written). */
  std::string save_imported_clip(GameObject &root, const AnimationClip &clip, const std::string &folder, bool play);  // (the folder and the clip's name made file-safe)
  GameObject *motion_target();
  std::string import_folder(const std::vector<std::string> &sources, const std::string &stem);
  bool import_folder_matches(const std::string &dir, const std::vector<std::string> &sources) const;
  bool import_folder_reused(const std::vector<std::string> &sources, const std::string &stem) const;
  void copy_import_textures(const std::vector<std::string> &textures, const std::string &folder, bool again, std::unordered_map<std::string, std::string> &tex_map);
  void assign_texture_to_selection(const std::string &asset_path);
  void assign_material_to_faces(int slot);
  void spawn_stress_grid(int count, const std::string &kind);
  bool bench_scene(const std::string &name);  // (task 0202: the Blender parity scenes, built as tools/bench_blender.py builds them)
  void build_world_like(bool quick);  // (round 411: the Unity-world stand-in, benchscene worldlike)
  void build_avatar_like(bool quick, Vec3 at);  // (round 468: the avatar stand-in, benchscene avatarlike | avatarworld; bench_avatar.cpp)
  void build_blockout_bench(int pieces);  // (round 483: an interior of about `pieces` pieces in one Blockout, benchscene blockout [400]; bench_blockout.cpp)
  void run_console_command(const std::string &cmd);
  bool set_field_command(const std::string &path, const std::string &value);  // console: set Camera.FStop 1.4
  void enter_play();
  void exit_play();
  void request_close();

  /* ---- prefs ---- */
  void load_prefs();
  artist126::settings::Store artist_project_, artist_local_{true};
  std::string artist_raw_[2];
  uint64_t texture_settings_revision_ = 1;
  int texture_edit_platform_ = 0;
  uint64_t texture_target_revision_ = 0;
  std::string texture_target_;
  bool artist_ready_[2] = {};
  void load_artist_settings(bool local);
  bool edit_artist_setting(artist126::settings::Scope scope, const std::string &id, const std::string &key,
                           const std::string &value, bool reset = false);
  void save_prefs();
  void apply_ui_scale();
  void resolve_project_paths(const std::string &near = "");  // near: a file whose project to look for first

  public:
  static std::string find_project_root(const std::vector<std::string> &starts);
  static std::string scene_in_args(int argc, char **argv);
  struct ProjectStartup { bool show_hub, remember; };
  static ProjectStartup project_startup(int argc, char **argv, const std::string &scene);

  private:
  std::string scene_display_name() const;

  /* ---- platform / frame ---- */
  platform::Window *window_ = nullptr;
  bool headless_ = false;
  bool running_ = true;
  Image fb_;
  ui::Context ui_;
  float dpi_ = 1.0f;
  float ui_scale_pref_ = 0.0f;  // 0 = follow OS DPI
  struct Guidance {
    bool brief = false, hints = true, labels = true, roomy = false;
  } guidance_;
  void apply_guidance();
  void draw_guidance_settings();
  float rig_control_scale_ = 1.0f;  // Preferences > Rig Control Size: every control's wire and pick distance, times this (task 0156)
  double frame_start_ = 0;
  float frame_ms_ = 0, ui_ms_ = 0;
  double perf_mark_t0_ = 0.0;  // (round 411: `perf mark` - since the last mark: the frames and the longest)
  float perf_mark_worst_ = 0.0f;
  FrameProfile perf_mark_worst_prof_;  // (round 437: the longest frame's parts, printed by `perf mark`)
  int perf_mark_frames_ = 0;
  std::vector<float> frame_history_, raster_history_;
  /* Editor frame rate (Preferences > Performance). */
  int max_fps_ = 120;           // 0: unlimited
  bool always_redraw_ = false;  // keep drawing at the cap even when nothing changes
  float view_scale_ = 1.0f;     // Viewport Resolution Scale, 0.5..1 (task 0050)
  int cpu_threads_ = 0;         // CPU Threads: 0 = all the machine has (JobSystem::set_thread_limit)
  /* Quality tier (task 0050, ADR 0026): Low (a 4-core machine with a GTX 1050 Ti), Medium, High, or Custom once a
   * setting it covers is changed by hand; -1 until the first run picks one for the machine. The caps hold in the
   * editor's views only: F12 renders use the scene's settings. */
  int quality_tier_ = -1;
  int tier_shadow_cap_ = 0, tier_gi_rays_cap_ = 0, tier_rsm_cap_ = 0;  // 0 = no cap
  bool final_render_ = false;  // an F12 raster render is drawing (the tier's caps don't apply)
  std::vector<double> frame_stamps_;  // the last second's frame start times
  FramePacer pacer_;  // waits for each frame's turn under the cap (task 0084)
  /* Presenting only what changed (task 0084): a hash per band of rows as last presented; a whole present when the
   * window asked to be painted or changed size. */
  std::vector<uint64_t> present_bands_;
  bool present_all_ = true;
  int present_w_ = 0, present_h_ = 0;
  /* ---- windows beside the main one (task 0187, ADR 0059: editor_windows.cpp) ---- */
  std::vector<std::unique_ptr<EditorWindow>> windows_;
  int next_window_id_ = 1, active_window_ = 0;  // (0: the main window is drawing or nothing is)
  std::vector<WindowMove> window_moves_;
  std::vector<platform::Monitor> test_monitors_{platform::Monitor{0, 0, 1920, 1080, 1.0f, "Test display", true}};
  std::string windows_pref_;  // the windows of the last session, opened once the main window is
  int tab_drag_window_ = 0;   // the window a tab drag started in
  int pointer_window_ = 0;    // the window the last press was in (its drags: assets, the Hierarchy's)
  bool in_frame_ = false, save_prefs_pending_ = false;
  bool tablet_ = false;  // (the drawing window's Tablet mode: its UI 1.5 times as big, task 0188)
  /* Task 0214: in Tablet Mode a finger navigates the Scene view - one finger orbits (a tap selects, a double tap
   * frames the selection), and a flick glides on. The finger's press, how far it has gone, its speed (degrees a
   * second of yaw and pitch), and the glide after it. */
  bool finger_navigates() const { return tablet_ && ui_.in.touch; }
  /* The frame's clock (task 0214): the system's, or a test's fixed time - a double click's window, a finger's speed and
   * its glide are measured on it, so tests don't depend on how fast a build runs. */
  double test_clock_ = -1.0;
  double clock_now() const { return test_clock_ >= 0.0 ? test_clock_ : now_seconds(); }
  bool finger_orbit_ = false, finger_double_ = false;
  int finger_press_x_ = 0, finger_press_y_ = 0;
  float finger_travel_ = 0.0f, finger_vel_yaw_ = 0.0f, finger_vel_pitch_ = 0.0f;
  double finger_last_ = 0.0;
  float glide_yaw_ = 0.0f, glide_pitch_ = 0.0f;
  double glide_last_ = 0.0;
  void finger_orbit_start();
  bool finger_orbit_move(int dx, int dy, double now);
  void finger_orbit_end(const Recti &view, double now);
  void finger_glide(double now);
  void click_select(const Recti &view, int x, int y, int mode);
  /* Task 0216: navigating with the pen alone. The Scene Gizmo dragged orbits (a click still looks along an axis); a hand
   * under it pans and a magnifier zooms, dragged - shown in Tablet Mode, or always (Preferences, `navbuttons`). */
  bool nav_buttons_always_ = false;
  /* Task 0218: Tablet Mode follows the laptop - Auto (0) turns the main window's on when Windows says the keyboard is
   * folded away and off when it's back; On (1) / Off (2) set it at the start and when chosen. The tab menu's choice
   * holds until the posture changes again. */
  int tablet_pref_ = 0, posture_last_ = -1, test_posture_ = -1;
  bool tablet_user_set_ = false, tablet_pref_applied_ = false;
  void follow_tablet_posture();
  void set_tablet_pref(int pref);
  bool nav_buttons_shown() const { return tablet_ || nav_buttons_always_; }
  enum class GizmoNav { None, Pending, Orbit, Pan, Zoom } gizmo_nav_ = GizmoNav::None;
  int gizmo_nav_hot_ = -1, gizmo_nav_x_ = 0, gizmo_nav_y_ = 0;
  Recti nav_button_rect(const Recti &view, int which) const;  // 0 the hand, 1 the magnifier
  void view_gizmo_drag(const Recti &view);
  void view_gizmo_click(int axis);
  /* The Wheel (task 0230, ADR 0068; quick_menu.cpp - task 0217's pen quick menu grown): one radial menu over any
   * window, opened by the keymap's menu.wheel, the pen's side button clicked, or the pen or a finger held still 0.5 s;
   * its slices palette entries or console lines in a set per mode, a slice holding a ring of its own. `sticky_add_`:
   * 1 armed by its Add to Selection, 2 while the next press adds. */
  struct QuickMenu {
    bool open = false, held = false, just_opened = false;  // (just_opened: the frame a hold opened it, its release is not the lift)
    int x = 0, y = 0, hot = -1;
    int px = 0, py = 0;  // (where it opened: moved inside the window, the ring's middle may not be under it)
    int window = 0;      // the editor window it opened in (0 the main one): the others neither drive nor draw it
    std::string mode;    // the set shown (object, edit, sketch, weight paint, a window kind, other)
    std::vector<int> path;  // the ring slices gone down (empty: the set's top ring)
    std::string typed;      // letters typed to find a slice
  } qm_;
  int sticky_add_ = 0;
  double pen_press_at_ = 0.0;
  bool pen_holding_ = false;  // (a pen or a finger held still: frames keep coming for the 0.5 s)
  bool barrel_nav_ = false;  // (the navigation drag began with the pen's side button: the Scene view orbits with it)
  bool hold_candidate_ = false, wheel_took_ = false;  // (a press that may become a hold; the wheel took this frame's press or release)
  int hold_x_ = 0, hold_y_ = 0, hold_window_ = 0;
  bool barrel_click_ = false, wheel_running_ = false;  // (a side-button press that may become a click; a slice's command is running)
  int barrel_button_ = 0, barrel_window_ = 0, barrel_x_ = 0, barrel_y_ = 0;
  std::map<std::string, std::vector<WheelSlice>> wheel_sets_;  // the sets changed or loaded (the rest are the defaults)
  std::map<std::string, std::string> wheel_last_;              // per set: the slice picked last (a tap in the middle repeats it)
  int wheel_pref_mode_ = 0;                                    // Preferences > Wheel: the set shown
  std::string wheel_add_text_, wheel_add_ring_;
  static const std::vector<std::string> &wheel_modes();
  std::vector<WheelSlice> &wheel_set(const std::string &mode);
  bool wheel_has_own_set(const std::string &mode) const;
  bool wheel_set_is_default(const std::string &mode) const;
  WindowKind wheel_window_at(int x, int y);
  std::string wheel_mode_at(int x, int y);
  Recti wheel_bounds_at(int x, int y);
  std::vector<WheelSlice> &wheel_ring();
  std::vector<std::pair<std::string, std::string>> quick_menu_slices();
  void quick_menu_open(int x, int y, bool held);
  int quick_menu_hot(int mx, int my);
  void wheel_run(int index, bool keep);
  bool quick_menu_pick(const std::string &name);
  void wheel_back();
  void wheel_eat_keys();
  bool wheel_keys();
  int wheel_last_index();
  bool quick_menu_update();
  bool wheel_held_update();
  void wheel_frame();
  bool wheel_hold_busy();
  void wheel_hold_frame();
  void wheel_take_press();
  void wheel_barrel_frame();
  void quick_menu_draw();
  std::string wheel_set_text(const std::string &mode);
  void load_wheel_pref(const std::string &v);
  std::string wheel_prefs_text();
  std::vector<WheelSlice> *wheel_edit_ring(const std::string &mode, const std::string &ring_name);
  bool wheel_add(const std::string &mode, const std::string &entry, const std::string &label, const std::string &ring);
  bool wheel_remove(const std::string &mode, const std::string &label, const std::string &ring_name);
  bool wheel_move(const std::string &mode, const std::string &label, int by, const std::string &ring_name);
  bool wheel_make_ring(const std::string &mode, const std::string &name);
  void wheel_reset(const std::string &mode);
  std::string wheel_mode_arg(const std::vector<std::string> &t, const std::string &line, size_t from, std::string &mode);
  void wheel_list(const std::string &mode);
  void wheel_add_command(const std::vector<std::string> &t, const std::string &line);
  void wheel_move_command(const std::vector<std::string> &t, const std::string &line);
  void wheel_command(const std::vector<std::string> &t, const std::string &line);
  void draw_wheel_row(const std::string &mode, const WheelSlice &s, const std::string &ring_name);
  void draw_wheel_settings();
  /* A menu or palette row right-clicked (task 0230): its palette entry and the wheel set it would join; the small menu
   * offering the favorites and the wheel (command_palette.cpp). */
  std::string command_ctx_, command_ctx_mode_;
  void open_command_ctx(const std::string &name);
  void command_ctx_run(int item, const std::string &panel = "");  // 0 the favorites (added or removed), 1 the wheel, 2 My Tools (the panel), 3 a shortcut
  /* ---- My Tools, user actions, the UI file (task 0231, ADR 0069: custom_panels.cpp) ---- */
  struct CustomPanel {
    std::string name;
    std::vector<std::string> entries;  // palette names or console lines
  };
  struct UserAction {
    std::string id, label, command;  // user.<n>; the command's name; the console line
  };
  std::vector<CustomPanel> panels_;
  int panel_active_ = 0;
  std::string panel_btn_owner_;
  bool panel_naming_ = false, panel_renaming_ = false;
  std::string panel_ctx_name_, panel_new_name_, panel_rename_text_, panel_btn_ctx_;
  std::vector<UserAction> user_actions_;
  std::string capturing_label_, ui_file_path_;
  CustomPanel *panel_find(const std::string &name);
  std::string panel_free_name();
  std::vector<std::string> panel_names() const;
  bool panel_new(const std::string &name);
  bool panel_delete(const std::string &name);
  bool panel_rename(const std::string &name, const std::string &to);
  bool panel_add(const std::string &panel, const std::string &entry);
  bool panel_remove(const std::string &panel, const std::string &entry);
  void panel_run(const std::string &entry);
  std::string panels_prefs_text() const;
  void load_panel_pref(const std::string &v);
  void draw_my_tools_window(const Recti &r);
  void draw_panel_grid(const Recti &body, const CustomPanel &p);
  void panel_command(const std::vector<std::string> &t, const std::string &line);
  const UserAction *user_action(const std::string &id) const;
  std::string user_action_free_id() const;
  std::string action_for_command(const std::string &command);
  void forget_user_action(const std::string &id);
  void clear_keymap_overrides();  // (a preset or Reset Changes: the user actions keep their chords)
  bool run_user_action(const std::string &id);
  bool user_action_shortcuts(const KeyChord &pressed);
  std::string user_actions_prefs_text() const;
  void load_user_action_pref(const std::string &v);
  void load_user_layout_pref(const std::string &v);
  void capture_shortcut_for(std::string command);
  void keymap_capture_frame();
  void take_chord_from_others(const std::string &id, const KeyChord &c);
  void shortcut_command(const std::vector<std::string> &t, const std::string &line);
  void draw_user_shortcuts_settings();
  std::string ui_file_text();
  void ui_file_apply(const std::string &text);
  void ui_file_command(const std::vector<std::string> &t, const std::string &line);
  void draw_ui_file_settings();
  /* ---- the command palette, Quick Favorites, the status bar's hints (task 0189: command_palette.cpp) ---- */
  std::vector<PaletteEntry> palette_entries_;
  std::vector<std::string> add_component_recent_;
  /* ---- the interaction pass's second round (task 0190: interaction_extras.cpp) ---- */
  static constexpr int kEssentialFields = 7;
  bool inspector_essentials_ = true;      // (each component's first seven fields, the rest under Show more; headless: off)
  std::set<std::string> inspector_more_;  // components opened past their essentials
  std::vector<std::string> recent_scenes_;
  std::set<std::string> guides_seen_;     // layouts whose first-run guide was dismissed
  bool guides_enabled_ = true;            // (headless: off, as the tests' layouts expect)
  std::string gizmo_typed_;               // a number typed while dragging a gizmo axis (Blender's numeric input)
  int essentials_limit(const std::string &type) const;
  void draw_show_more(ui::Layout &lay, const std::string &type, int hidden, int seen);
  void note_recent_scene(const std::string &path);
  Recti draw_layout_guide(const Recti &area);
  std::string prefs_text_0190() const;
  bool typed_axis_move(Vec3 axis, Vec3 &delta, bool released = false);
  std::vector<std::string> palette_recent_;
  std::map<std::string, std::vector<std::string>> favorites_;  // per layout
  std::string palette_query_, last_palette_command_;
  int palette_sel_ = 0, palette_first_ = 0;
  ActionAvailability palette_availability(const PaletteEntry &entry);
  const std::vector<PaletteEntry> &palette_entries();
  const PaletteEntry *palette_find(const std::string &name);
  const PaletteEntry *palette_find_built(const std::string &name) const;
  std::vector<const PaletteEntry *> palette_matches(const std::string &query);
  void palette_run(const PaletteEntry &e);
  std::vector<std::string> &favorites();
  bool toggle_favorite(const std::string &name);
  void take_favorite_request();
  void open_palette();
  void open_favorites();
  void draw_command_palette();
  void draw_palette_body();
  void palette_command(const std::vector<std::string> &t, const std::string &line);
  std::string statusbar_hint() const;
  /* The hint table (task 0254, editor/hints.cpp): rows in priority order, the first whose condition holds is shown. */
  struct HintRow {
    const char *name;
    bool (*when)(const Editor &);
    std::string (*text)(const Editor &);
    const char *topic = nullptr;  // Scene help. Pointer-only and background rows have no override.
  };
  const std::vector<HintRow> &hint_rows() const;
  const HintRow &hint_row_now() const;
  std::string navigation_hint() const;
  std::string hint_key(const char *action, const char *fallback) const;
  std::string brush_keys() const { return hint_key("brush.smaller", "[") + " " + hint_key("brush.larger", "]"); }  // (task 0261)
  std::string key(const char *action) const;  // (the preset's chord for a label, or nothing: task 0254 F4)
  std::string with_key(const std::string &label, const char *action) const;  // ("Knife (K)", or "Knife" when the preset has no chord)
  std::string op_keys(const EditOpInfo &o) const;
  Recti uv_rect_;  // (the UV editor as last drawn: its hint row)
  void draw_statusbar_hint(const Recti &r);
  int hint_lesson();  // 0852: focused control, panel and tool context
  int handle_help_window_ = -1;  // reveal Learn when this window finishes the resize
  void open_hint_lesson();
  void draw_statusbar_log(const Recti &r);
  std::string favorites_prefs_text() const;
  void load_favorites_pref(const std::string &v);
  struct WindowMode {
    enum What { RenderOnly, FullScreen, Tablet };
    int id;  // (0: the main window)
    What what;
    bool on;
  };
  std::vector<WindowMode> window_modes_;
  void apply_window_modes();
  WindowKind render_only_kind(EditorWindow &w);
  Recti render_picture_rect_{0, 0, 0, 0};  // (where the Render window's picture was last drawn)
  void draw_render_image(const Recti &r, int margin = -1);  // (margin: around the fitted picture; -1 the window's 20 px)
  bool draw_render_only(EditorWindow &w, const Recti &area);
  void draw_render_only_strip(EditorWindow &w, const Recti &strip);
  void set_window_fullscreen(EditorWindow &w, bool on);
  void set_window_tablet(EditorWindow *w, bool on);
  bool window_mode_command(const std::vector<std::string> &t);
  void frame_body(std::vector<platform::Event> &events);
  void solve_frame_pose(float play_dt);
  bool any_button_down() const;
  bool key_down_any(int k) const;
  float os_units() const;
  bool place_on_display(int &x, int &y, int &w, int &h);
  void swap_window_state(EditorWindow &w);
  EditorWindow *editor_window(int id);
  DockNode *dock_find_elsewhere(WindowKind k, EditorWindow **owner);
  DockNode *dock_find_anywhere(WindowKind k);
  EditorWindow *open_window(WindowKind k, int x, int y, int w, int h, bool duplicate = false, int source = 0);
  void init_window_ui(EditorWindow &w);
  void take_tab(WindowKind k, int source = -1);  // (source: the window to take it from, 0 the main one; -1 wherever it is)
  void move_to_main(WindowKind k, int source = -1);
  void close_window(EditorWindow &w);
  void close_finished_windows();
  int monitor_at(int x, int y);
  void move_to_monitor(WindowKind k, int index);
  void apply_window_moves();
  void queue_new_window_at_mouse(WindowKind k);
  void draw_secondary_windows(double now);
  void draw_secondary_window(EditorWindow &w, double now);
  void begin_secondary_frame(EditorWindow &w, double now);
  void update_tab_drag();
  void draw_tab_menu_windows(WindowKind k);
  std::string windows_layout();
  void restore_windows(const std::string &s);
  void dock_command(const std::vector<std::string> &t, const std::string &line);
  void gather_window_events();
  void present_changed();
  /* The mesh caches' tallies at the last frame's end, and that frame's share (task 0083). Process-wide: work on other
   * threads (a skin bind) lands in the frame it finished in. */
  MeshCounts mesh_seen_ = mesh_counts(), mesh_last_;
  PoseCounts pose_seen_ = pose_counts(), pose_last_;  // (round 468: the same for the posing counters; pose_total_ the editor's running sum)
  double pose_work_at_ = -1e9;  // when a frame last did posing work (the Profiler's Posing block shows for a second after)
  /* Round 468 (task 0444, perf_script.cpp): `perf drag | clip | pick`. The script's events replace the system's while it
   * plays (frame() calls _before and _after). */
  PerfScript perf_;
  PerfDragResult perf_result_;
  GizmoProbe gizmo_probe_;
  void perf_script_command(const std::string &sub, const std::vector<std::string> &t);
  bool perf_drag_parse(const std::vector<std::string> &t, PerfScript &s, std::string &part);
  bool perf_drag_begin(PerfScript &s, const std::string &part);
  bool perf_drag_aim(PerfScript &s);  // the press point of a puppet / key / ruler script (a gizmo's comes from its probe frame)
  void perf_script_before(std::vector<platform::Event> &events);
  void perf_script_after(double ms);
  void perf_script_events(std::vector<platform::Event> &events);
  void perf_script_advance(double ms);
  void perf_script_refuse(const std::string &why);
  void perf_script_finish();
  void perf_script_stop(const std::string &why);
  bool perf_other_window() const;             // another editor window is open: a script plays in the main window alone
  bool perf_check_aimed(std::string &why);    // after the aim frame: is the handle under the mouse
  bool perf_check_pressed(std::string &why);  // after the press frame: did the drag start
  void perf_clip(const std::vector<std::string> &t);
  void perf_pick(const std::string &word);
  GameObject *perf_part_bone(const std::string &word, std::string &error);
  float measured_fps_ = 0;
  void draw_performance_settings(ui::Layout *lay);  // Preferences and the Profiler

 public:
  /* Seconds to wait before the next frame may start (the cap), given the last frame's start. */
  double frame_wait_seconds(double now, double last_frame) const;
  int max_fps() const { return max_fps_; }
  float view_scale() const { return view_scale_; }
  void set_view_scale(float s);
  enum QualityTier { TierLow = 0, TierMedium = 1, TierHigh = 2, TierCustom = 3 };
  int quality_tier() const { return quality_tier_; }
  void set_quality_tier(int tier);
  static int recommended_tier();  // Low on 8 threads or fewer or 8 GB or less, else High
  int shadow_resolution_for_view(bool cpu_view = false) const;  // cpu_view: halved while moving (task 0104)
  const ShadowMap *shadow_for_view(ShadowMap &m, bool cpu_view = false) const;
  void set_cpu_threads(int n);
  int cpu_threads() const { return cpu_threads_; }
  bool always_redraw() const { return always_redraw_; }

 private:
  int frames_ = 0;
  std::string last_title_;
  std::vector<platform::Event> pending_events_;

  /* ---- project ---- */
  std::string project_root_, assets_dir_, papers_dir_, prefs_path_, screenshots_dir_;
  double recovery_due_ = -1;
  std::future<std::string> recovery_job_;
  std::vector<std::string> recovery_files_;
  struct ProjectBookmark {
    std::string path, file;
    bool pinned;
    int64_t opened;
  };
  std::vector<ProjectBookmark> bookmarks_;
  size_t bookmark_page_ = 0;
  std::string hub_message_, unavailable_entry_, hub_save_hint_;
  void open_startup_scene(std::string scene_arg);
  void remember_project(const std::string &root);
  void load_bookmarks();
  void draw_bookmarks();
  bool project_home_pending_ = false;
  void project_recovery_tick(double now);
  void project_home();
  void draw_project_home();
  void choose_project(bool create);
  void project_github_setup();
  void save_project();

  /* ---- scene, selection, undo ---- */
  std::unique_ptr<Scene> scene_, stable_, play_backup_;
  std::unique_ptr<collab::EditorCollaboration> collaboration_;
  Scene *collab_bound_scene_ = nullptr;
  bool collab_follow_ = false, collab_dirty_ = false;
  std::shared_ptr<const collab::SceneBase> collab_base_;
  uint64_t collab_edit_serial_ = 0, collab_capture_serial_ = 0;
  uint64_t collab_initial_serial_ = 0;
  bool collab_initial_publication_ = false;
  bool collab_capture_failed_ = false;
  std::string collab_note_revision_, collab_note_scene_;
  std::string collab_project_name_, collab_invite_, collab_digest_, collab_ice_, collab_note_, collab_label_, collab_file_;
  std::string collab_lan_address_, collab_conflict_key_, collab_resolution_;
  std::string collab_session_link_, collab_seat_limit_ = "4", collab_join_passcode_;
  std::string collab_advertised_address_, collab_rendezvous_url_;
  std::string collab_session_passcode_;
  std::string collab_permission_folder_, collab_permission_member_;
  int network_content_height_ = 0;
  void draw_network(Recti r);
  void collaboration_panel();
  bool collaboration_view_only() const;
  void collaboration_tick();
  void draw_collaboration_annotations(const Recti &view);
  struct CollaborationAnnotation { uint64_t object; Vec3 point; std::string text; };
  std::vector<CollaborationAnnotation> collaboration_annotations_;
  bool collaboration_command(const std::vector<std::string> &args, const std::string &line);
  bool collaboration_undo();
  std::vector<uint64_t> selection_;
  uint64_t active_ = 0;
  bool scene_dirty_ = false;
  std::vector<UndoState> undo_, redo_;
  /* Undo's memory budget (task 0050): the oldest steps go first once the states' own data passes it (a mesh shared
   * with the scene or another step is counted once, where it was new). 0 = an eighth of the machine's memory, at most
   * 2 GB. */
  size_t undo_budget_ = 0;
  size_t undo_budget() const;

 public:
  void set_undo_budget_for_test(size_t bytes) { undo_budget_ = bytes; }
  /* Task 0050: the Scene view's reduced 3D picture (0 x 0 at full size), the cached shadows' still layer. */
  PTSettings pt_settings_for_test() const { return make_pt_settings(scene_->render); }  // task 0051
  int scaled_scene_width_for_test() const { return scene_vs_.img.width; }
  int scaled_scene_height_for_test() const { return scene_vs_.img.height; }
  uint64_t shadow_layer_renders_for_test() const { return shadow_layer_renders_; }
  const ShadowMap &shadow_map_for_test() const {
    const ShadowEntry &e = shadow_cache_[0].used >= shadow_cache_[1].used ? shadow_cache_[0] : shadow_cache_[1];
    return e.map;
  }
  int shadow_map_size_for_test() const { return shadow_map_for_test().size; }
  const ShadowMap *update_shadow_map_for_test(const std::vector<DrawItem> &items, const LightingEnv &env, bool frame_only) {
    return update_shadow_map(items, env, frame_only);
  }
  size_t undo_steps_for_test() const { return undo_.size(); }
  size_t undo_bytes() const;
  /* Task 0421: what each subsystem holds in memory, by name and bytes (the soak prints it): the scene, the undo history,
   * the texture cache, the renderers' scratch, the views' planes and pictures, the shadow maps, the path tracers. */
  struct MemoryAccount { const char *name; size_t bytes; };
  std::vector<MemoryAccount> memory_accounts() const;
  std::string memory_text() const;  // `perf memory`: the accounts and the process's working set, one line
  size_t scratch_bytes() const;                       // the renderers' scratch alone
  size_t surface_job_planes_bytes() const;            // a surface evaluating on its worker: the planes it holds
  size_t trim_scratch(size_t keep);                   // frees every renderer's scratch when it exceeds `keep`; the bytes freed
  void trim_idle_memory();                            // (every frame) an idle renderer's scratch, over the budget, is given back

 private:
  /* (Task 0421) Each renderer's draws (flushes and overlay batches) as last seen and when that changed: a renderer idle for kScratchHoldSeconds
   * gives its scratch back when the total is over the budget; one in use (an orbit in Edit Mode) keeps it. */
  struct ScratchWatch { uint64_t seen = ~(uint64_t)0; double since = 0.0; };
  ScratchWatch scratch_watch_[6];
  Renderer3D *scratch_renderer(int i);
  static constexpr size_t kScratchBudget = (size_t)96 << 20;
  static constexpr double kScratchHoldSeconds = 5.0;
  bool pending_change_ = false;
  // Reset XForm carries its own per-vertex data. One entry per affected object until commit.
  struct AppliedMeshRevision { uint64_t uid, version; };
  std::unordered_map<uint64_t, AppliedMeshRevision> applied_meshes_;
  void reset_scene_history();
  std::vector<uint64_t> selection_before_;
  uint64_t active_before_ = 0;
  void finish_object_change(const char *label, std::vector<uint64_t> next);
  EditSelection edit_sel_before_;  // Edit Mode's selection before the pending change (task 0167: the undo step's)
  EditSelection edit_selection() const;
  void note_edit_selection_before();          // before an Edit Mode operator changes the mesh
  void restore_edit_selection(const EditSelection &e);
  std::string pending_label_;

  /* ---- Live Link (task 0172) ---- */
  artist126::branch::Barrier branch_gate_;
  artist126::branch::Ticket branch_ticket_ = 0;
  struct BranchReview {
    std::string root, before, step_before, source, target, expected;
    bool restart = false, workspace = false, saving = false, scene_required = false;
    int port = 0;
    artist126::branch::AssetDelta saved;
  };
  BranchReview branch_review_;
  size_t branch_saved_page_ = 0;
  bool write_branch_review(const BranchReview &review, bool continuing);
  void restore_branch_review();
  bool clear_branch_review();
  std::unique_ptr<livelink::Link> livelink_;
  ll125::Workspace livelink_workspace_;
  struct Recovery {
    artist126::recoverywire::Manifest manifest;
    artist126::deletion::DestinationLedger choices;
    std::shared_ptr<const artist126::assets::Dispatch> dispatch;
    uint64_t generation;
    std::string policy, days;
    std::shared_ptr<std::atomic<bool>> verified = std::make_shared<std::atomic<bool>>(false);
  };
  std::optional<Recovery> recovery_;
  bool recovery_current();
  void draw_recovery(ui::Layout &lay);
  artist126::lighting::BakeQueue linked_bakes_;
  uint64_t linked_scene_ = 0, linked_key_ = 0, linked_revision_ = 0, linked_active_ = 0;
  uint64_t linked_approval_ = 0;
  double linked_settle_ = 0;
  uint64_t linked_empty_view_ = 0, linked_empty_key_ = 0;
  bool linked_initial_ = false;
  void poll_linked_bake();
  bool linked_scene_bake_allowed();
  bool livelink_scroll_peer_ = false;
  bool livelink_panel_drawn_ = false;
  uint64_t livelink_connections_ = 0;
  std::vector<std::string> livelink_names_;
  void clear_livelink_session_ui();
  net::Server::Stats refresh_livelink_clients();
  void draw_livelink_workspace(ui::Layout &lay, int scroll_origin);
#if __has_include("ll125/ll125_compare_ui.h")
  ll125::CompareWorkspace comparison_;
  uint64_t comparison_scene_ = 0;
  std::string comparison_project_;
  void refresh_comparison_scope();
#endif
#if __has_include("ll125/ll125_bake_ui.h")
  ll125::BakeUiState livelink_bake_ui_;
#endif
  int livelink_content_h_ = 0;
  int livelink_port_ = livelink::kDefaultPort;
  int livelink_requested_port_ = livelink::kDefaultPort;
  std::string livelink_error_;
  std::string livelink_note_;        // (a fallback port said in the window)
  std::map<std::string, std::string> history_engine_folders_;  // Local preference per source project.
  std::string history_engine_project_, history_engine_path_;
  void choose_history_engine();
  bool livelink_autostart_ = true;   // (task 0274: Live Link starts with Blendity unless turned off)
  bool livelink_discovery_ = false;  // the discovery file written by this process

  /* ---- play mode ---- */
  bool playing_ = false, paused_ = false, step_requested_ = false;
  float play_time_ = 0;
  double last_play_tick_ = 0;

  /* ---- tools ---- */
  Tool tool_ = Tool::Move;
  bool pivot_center_ = false;  // Pivot (the origin) by default, as Blender transforms one object about its origin
  bool space_local_ = false;
  bool snap_ = false;
  bool snap_vertices_ = false, snap_edges_ = false, snap_faces_ = false;
  float snap_move_ = 0.25f, snap_rot_ = 15.0f, snap_scale_ = 0.1f;

  /* ---- scene view ---- */
  SceneCamera cam_;
  RenderTarget scene_rt_;
  RenderTarget pilot_rt_;  // piloting: the camera's frame inside the Scene view (its game view)
  /* The camera being piloted, when there is one: the Scene view then is its game view. */
  GameObject *piloted_camera() const {
    GameObject *g = pilot_cam_ ? scene_->find(pilot_cam_) : nullptr;
    return g && g->get<Camera>() ? g : nullptr;
  }
  Renderer3D scene_r3d_;
  Recti scene_rect_;
  Shading shading_ = Shading::Shaded;
  bool scene_lighting_ = true, show_grid_ = true, show_gizmos_ = true, show_stats_ = true;
  /* The Scene view's overlay layers (task 0146): bones, rig controls, light and camera icons, curve and lattice
   * points, origins, footprints and the selection outline, each hidden on its own (Blender's Overlays popover), so
   * a rigged character can be seen as its mesh with the IK handles still in reach. The three above are layers too. */
  bool show_bones_ = true, show_rig_controls_ = true, show_icons_ = true, show_points_ = true, show_origins_ = true, show_footprints_ = true,
       show_outline_ = true;
  struct OverlayLayer {
    const char *key, *label, *help;
    bool *flag;
  };
  std::vector<OverlayLayer> overlay_layers();  // every layer in menu order (the grid, gizmos and statistics last)
  void draw_overlays_menu();
  std::map<std::string, Recti> overlay_rects_;  // the Overlays button ("button") and its rows by label (tests)
  RasterOptions raster_opt_;
  RasterStats scene_stats_, game_stats_;
  enum class Drag { None, Fly, Orbit, Pan, Zoom, Gizmo, Box, ViewTool, AltClick } drag_ = Drag::None;  // AltClick: Blender's Alt+click, the view still
  int drag_button_ = 0;  // the mouse button holding a navigation drag (it ends when that one is let go)
  NavStyle nav_style_ = NavStyle::Unity;  // the feel's mouse navigation (task 0063)
  std::pair<Drag, int> nav_drag_for_press() const;  // which navigation a press starts in this feel, and its button
  void set_editor_feel(const std::string &name);
  void view_along(float yaw, float pitch, bool ortho);  // Unreal's Alt+H / J / K views
  void drop_to_floor();
  int drag_x_ = 0, drag_y_ = 0;
  bool scene_hovered_ = false;
  double fly_last_ = 0;
  float fly_accel_ = 1.0f;
  /* gizmo */
  int gizmo_hot_ = -1, gizmo_axis_ = -1;
  int play_gizmo_window_ = -1;  // an acquired IK or FK handle whose movement belongs before the common solve
  struct PlayGizmoRelease {
    int x = 0, y = 0, mods = 0;
    bool vertex_snap = false, valid = false, backspace = false;
    std::string text;
  } play_gizmo_release_;
  Vec3 gizmo_pivot_, gizmo_start_hit_;
  Quat gizmo_orient_;
  float gizmo_size_ = 1.0f;
  float gizmo_start_angle_ = 0;
  int gizmo_press_x_ = 0, gizmo_press_y_ = 0;
  struct GizmoStart {
    uint64_t id;
    Mat4 world;
    Vec3 pos;
    Quat rot;
    Vec3 scale;
  };
  std::vector<GizmoStart> gizmo_starts_;
  BlockoutScaleSet gizmo_blockout_;  // (round 496: the selected Blockouts, folders and pieces a Scale handle's drag takes through their numbers; empty for any other drag)
  std::vector<Vec3> gizmo_vert_starts_;
  Vec3 gizmo_live_delta_;
  float gizmo_live_angle_ = 0;
  Vec3 gizmo_live_scale_{1, 1, 1};

  /* ---- edit mode ---- */
  bool edit_mode_ = false;
  uint64_t edit_obj_ = 0;
  EditElement elem_ = EditElement::Vertex;
  /* Proportional editing (Blender: O). Falloff: 0 smooth, 1 sphere, 2 root, 3 sharp, 4 linear, 5 constant. */
  bool proportional_ = false;
  float prop_radius_ = 1.0f;
  int prop_falloff_ = 0;
  std::vector<float> gizmo_vert_w_;
  /* Sculpt Mode (task 0236, ADR 0074; editor/sculpt.cpp). */
  SculptBrush sculpt_brush_;
  bool sculpt_ = false, sculpt_stroking_ = false, sculpt_dabbed_ = false;
  uint64_t sculpt_obj_ = 0;
  const Scene *sculpt_scene_ = nullptr;
  const Mesh *sculpt_stroke_mesh_ = nullptr, *sculpt_cache_mesh_ = nullptr;
  struct SculptGrid {
    float cell = 1.0f;
    size_t verts = 0;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
  } sculpt_grid_;
  std::vector<uint32_t> sculpt_touched_;  // (per vertex: its slot in the delta + 1, 0 untouched)
  std::shared_ptr<SculptDelta> sculpt_delta_;
  std::vector<uint32_t> sculpt_last_ids_;  // (the last dab's vertices: tests)
  Vec3 sculpt_last_hit_;
  float sculpt_last_radius_ = 0.0f;
  size_t sculpt_last_gathered_ = 0;
  struct SculptGrab {  // (the stroke's press and depth: Grab's and Snake Hook's pulls are measured from there)
    Vec2 px0;
    float dist = 1.0f;
  } sculpt_grab_;
  Vec2 sculpt_last_px_;
  bool set_sculpt(bool on);
  Mesh *sculpt_mesh();
  bool sculpt_hit(const Recti &view, float x, float y, Vec3 &world, float &dist, uint64_t obj = 0);  // (obj 0: the sculpted object; task 0519: Weight Paint's)
  /* Round 562 (task 0544): the sculpted mesh's faces by the cells their boxes overlap, for the pixel's ray (sculpt.cpp:
   * sculpt_ray_cast). Right for one mesh at one version and deform_version; a dab notes the faces it moved, and the
   * next ray files them again. */
  struct SculptRayGrid {
    uint64_t uid = 0, version = 0, deform_version = 0;  // (the mesh it is right for; uid 0: none)
    float cell = 1.0f;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
    std::vector<uint32_t> big;     // (faces over too many cells: every ray tests them)
    std::vector<uint8_t> is_big;   // (per face)
    std::vector<uint32_t> stamp;   // (per face: the cast that tested it last)
    uint32_t pass = 0;
    std::vector<int32_t> range;    // (per face, six: the cells it was filed in last - low x, y, z, high x, y, z)
    std::vector<uint32_t> moved;   // (faces a dab moved since the last cast: filed again before the next)
    std::vector<uint8_t> is_moved;
    Vec3 lo, hi;                   // (the box the cells cover: where all but stray faces lie)
    size_t entries = 0, built_entries = 0, built_big = 0, builds = 0;
  } sculpt_ray_;
  size_t sculpt_ray_grid_from_ = 4096;  // (fewer faces: every face tested, no grid)
  void sculpt_ray_build(const Mesh &m);
  void sculpt_ray_file(const Mesh &m, uint32_t f);
  void sculpt_ray_moved(const Mesh &m, const std::vector<uint32_t> &ids);
  void sculpt_ray_cell(const Mesh &m, const Ray &r, bool cull, uint64_t key, float &best);
  float sculpt_ray_cast(const Mesh &m, const Ray &r, bool cull, bool brute = false);
  bool sculpt_ray_fits(const GameObject &g, const Mesh &m) const;
  bool sculpt_ray_culls(const GameObject &g) const;
  bool sculpt_ray_hit(float x, float y, Vec3 &world, float &dist, bool any_stack);
  float sculpt_world_radius(float px, float dist) const;
  void sculpt_build_grid(const Mesh &m, float cell);
  void sculpt_gather(const Mesh &m, Vec3 centre, float radius, std::vector<uint32_t> &ids, std::vector<float> &d) const;
  Vec3 sculpt_vertex_normal(const Mesh &m, uint32_t v) const;
  bool sculpt_begin_stroke(const Recti &view, float x, float y);
  void sculpt_end_stroke();
  void sculpt_abort_stroke();
  void sculpt_dab(const Recti &view, float x, float y, float pressure);
  void sculpt_stroke_to(const Recti &view, float x, float y, bool first);
  void sculpt_draw_brush(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w, float r_local, bool carve);
  void sculpt_smooth(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w);
  /* Task 0237: the brush set, symmetry, alphas, stroke types. */
  struct SculptSym {  // (one instance of a dab: the mirror signs and the turn about Y)
    Vec3 sign{1, 1, 1};
    float angle = 0.0f;
    Vec3 apply(Vec3 p) const;
    Vec3 dir(Vec3 d) const;
    bool identity() const;
  };
  std::vector<SculptSym> sculpt_symmetries() const;
  void sculpt_set_lean(const Mat4 &inv, const SculptSym &sym);  // (round 368)
  void sculpt_apply_brush(Mesh &m, const Mat4 &inv, const SculptSym &sym, const std::vector<uint32_t> &ids, const std::vector<float> &w, float r_local, int kind, bool carve, Vec2 drag_px);
  size_t sculpt_weights(const Mesh &m, const Mat4 &inv, const SculptSym &sym, Vec3 hit_local, float r_local, float strength, Vec2 drag_px, bool use_mask, std::vector<uint32_t> &ids,
                        std::vector<float> &w) const;
  Vec3 sculpt_pointer_move_local(const Mat4 &inv, Vec2 d, float dist) const;
  void sculpt_grab_follow(Mesh &m, const Mat4 &inv, Vec2 px);
  void sculpt_restore_delta();
  float sculpt_alpha_at(Vec2 uv) const;
  void sculpt_area(const Mesh &m, const std::vector<uint32_t> &ids, Vec3 &centre, Vec3 &normal) const;
  Vec3 sculpt_snake_pos_;
  bool sculpt_snake_set_ = false;
  void sculpt_clay(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w, float r_local, bool carve);
  void sculpt_inflate(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w, float r_local, bool carve);
  void sculpt_flatten(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w, bool scrape);
  void sculpt_pinch(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w, float r_local, bool crease);
  void sculpt_snake(Mesh &m, const Mat4 &inv, const SculptSym &sym, const std::vector<uint32_t> &ids, const std::vector<float> &w, Vec2 drag_px);
  bool sculpt_load_alpha(const std::string &path);
  void sculpt_spray(const Recti &view, float x, float y, float pressure);
  void sculpt_stroke_end_shape(const Recti &view);
  Bitmap sculpt_alpha_;
  struct SculptGrabSet {
    SculptSym sym;
    std::vector<uint32_t> ids;
    std::vector<float> weights;
    std::vector<Vec3> start;
  };
  std::vector<SculptGrabSet> sculpt_grab_sets_;
  Vec2 sculpt_lazy_px_, sculpt_prev_px_, sculpt_press_px_;
  std::vector<Vec2> sculpt_dab_px_;  // (this stroke's dab positions: the tests' and the Drag Dot's)
  uint32_t sculpt_rng_ = 0x9E3779B9u;
  size_t sculpt_touched_index(uint32_t v) const;
  /* Task 0238: masks, polygroups, hiding. */
  bool sculpt_show_mask_ = true, sculpt_show_groups_ = false;
  SculptMaskMode sculpt_mask_mode_ = kMaskNone;  // (this stroke: a brush stroke, or the mask added to, taken from, blurred)
  bool sculpt_gesture_ = false;   // (Ctrl pressed off the model: a click inverts the mask, a drag masks a rectangle)
  Vec2 sculpt_gesture_from_;
  std::vector<uint8_t> sculpt_hidden_vert_;  // (per vertex at the stroke's start: every face hidden)
  uint64_t sculpt_mask_version_ = 1;         // (bumped by every mask or group change: the colours follow)
  std::vector<Vec3> sculpt_colors_;
  uint64_t sculpt_colors_serial_ = 0, sculpt_colors_version_ = 0;
  int sculpt_colors_flags_ = -1;
  Vec3 sculpt_colors_albedo_;
  const std::vector<Vec3> *sculpt_colors(const Mesh &m, const RenderMesh &rm, Vec3 albedo);
  bool sculpt_colors_wanted(const Mesh &m) const;
  void sculpt_build_hidden(const Mesh &m);
  void sculpt_mask_apply(Mesh &m, const std::vector<uint32_t> &ids, const std::vector<float> &w);
  size_t sculpt_keep_changed(const Mesh &m, SculptDelta &d) const;
  Mesh *sculpt_mesh_for_op(const char *label);
  bool sculpt_mask_op(const std::string &op, const std::vector<std::string> &t);
  void sculpt_mask_ring_op(Mesh &m, int which);
  bool sculpt_group_op(const std::string &op);
  void sculpt_groups_from_mask(Mesh &m);
  bool sculpt_hide_op(const std::string &what, const std::string &arg);
  bool sculpt_hide_wanted(const Mesh &m, size_t f, const std::string &what, int group) const;
  size_t hidden_face_count(const GameObject *g) const;
  /* Task 0239: Dynamic Subdivision - a Subdivision Surface on the sculpted object (ADR 0075). */
  int sculpt_subdiv_levels() const;
  void sculpt_set_subdiv(int levels);
  int sculpt_subdiv_pending_ = -1;   // (the panel's field while it is dragged: applied, one step, at the release)
  uint64_t sculpt_subdiv_pending_obj_ = 0;  // (the object the pending value is for)
  /* Task 0240: DynaMesh (ADR 0076) - the mesh retopologized evenly at a resolution, one ordinary step. */
  int sculpt_dyna_res_ = 64, sculpt_dyna_smooth_ = 1;
  bool sculpt_dynamesh(int resolution, int smooth);
  /* Task 0241: Quad Remesh (ADR 0077) on a worker - the mesh copied, QuadriFlow run, the result one ordinary step when it
   * arrives and the mesh is still the one it started from. */
  struct RemeshJob {
    uint64_t notice_id = 0;
    std::thread thread;
    std::atomic<bool> done{false}, cancel{false};
    bool ok = false;
    std::string why;
    uint64_t obj = 0;
    uint64_t mesh_uid = 0;  // (the mesh the job started from: its uid, unique per copy - not an address that could be reused)
    uint64_t version = 0, deform_version = 0, mask_version = 0;
    ~RemeshJob() {  // (the editor going away mid-job, or before the poll: the worker told to stop and waited for)
      cancel.store(true, std::memory_order_relaxed);
      if (thread.joinable()) thread.join();
    }
    std::shared_ptr<Mesh> input;
    Mesh out;
    meshops::QuadRemeshStats stats;
    meshops::QuadRemeshParams params;
  };
  std::unique_ptr<RemeshJob> sculpt_remesh_;
  /* Task 0243: mesh maps baked on a worker (ADR 0079), the Remesh job's shape. */
  struct MeshMapsJob {
    uint64_t notice_id = 0;
    std::thread thread;
    std::atomic<bool> done{false}, cancel{false};
    std::atomic<float> progress{0.0f};  // (rows done over the size: task 0253)
    bool ok = false;
    std::string why, rel, base;  // (rel: the record, project-relative; base: where the worker writes)
    bool landed = false;         // (set when the record is written; otherwise the destructor removes the files)
    uint64_t obj = 0, mesh_uid = 0, version = 0, deform_version = 0;
    std::shared_ptr<Mesh> input;
    Mat4 model;
    MeshMapsSettings settings;
    MeshMapsResult result;
    std::string load_into;  // (round 392: Bake All Maps - the surface it loads into when it lands; review: dies with the job)
    ~MeshMapsJob() {
      cancel.store(true, std::memory_order_relaxed);
      if (thread.joinable()) thread.join();
      if (landed || base.empty()) return;
      for (const char *suffix : {"_normal.png", "_position.png", "_curvature.png", "_ao.png", "_thickness.png", "_id.png"}) fs::remove_file(base + suffix);
    }
  };
  std::unique_ptr<MeshMapsJob> meshmaps_job_;
  bool surface_bake_all(int size);
  void meshmaps_load_landed(GameObject *g, const std::string &into);
  /* Task 0245 (ADR 0081): Paint Mode - the brush, the stroke's tiles, the layer written. */
  PaintBrush paint_brush_;
  bool paint_ = false, paint_stroking_ = false, paint_dabbed_ = false, paint_erase_ = false;
  uint64_t paint_obj_ = 0;
  Scene *paint_scene_ = nullptr;
  ProceduralTexturePtr paint_surface_;
  int paint_layer_ = -1;
  /* Task 0272: the Paint section's own state for what the console alone did. */
  std::vector<std::string> palettes_;  // (task 0272: the Palettes list, listed with the project)
  double palettes_listed_ = -1;
  std::vector<std::string> smat_saved_;  // (task 0273: the shelf's saved smart materials)
  bool smat_saved_listed_ = false;
  int paint_bucket_ = 0;               // 0 off, 1 group, 2 island, 3 material, 4 object: a click on the model fills that part
  bool paint_bucket_gradient_ = false;  // ...with the gradient from paint_gradient_from_ to _to_
  std::string paint_alpha_path_, paint_grain_path_, paint_stencil_path_;
  int sculpt_hide_group_ = 0;
  void draw_paint_extras(ui::Layout &lay);
  void draw_sketch_pen_menu();  // (task 0286)
  void draw_sketch_guides_items();  // (round 318: the Draw tab's Guides)
  void draw_sketch_build_items();  // (round 318: Build from Sketch, Sketch over the Model)
  void draw_light_aim_point(ui::Layout &lay, GameObject &g);  // (task 0287)
  void draw_guide_by_numbers(ui::Layout &lay);
  bool add_guide(Vec3 p, Vec3 d);
  void draw_uv_parts_options(const Recti &r);
  /* Task 0288: render, MoonRay and AI without the console. */
  int ranim_first_ = 0, ranim_last_ = 0;  // (0: the sequence's or the clip's own)
  float ranim_fps_ = 0.0f;
  int ranim_preset_ = 0;  // (round 391: video::Preset - H.264, ProRes 422, VRChat)
  std::string seq_folder_;                // (empty: Renders/<scene>_sequence_<time>)
  void draw_render_range(ui::Layout &lay);
  void set_render_preset(const std::string &name);
  bool start_render_animation_from_fields();
  void draw_ffmpeg_settings();
  void draw_moonray_own_row();
  void draw_ai_span_options(int &x, int y, int bh);
  /* Task 0289: animation, rigging and the Inspector without the console. */
  void draw_puppet_body_items();
  void draw_ragdoll_event_items(GameObject *b, const std::string &here);
  /* Task 0291: the last console-only items. */
  void anim_set_key_tangent(size_t track, float frame, int mode, float in, float out);
  void draw_key_slope_fields();
  void draw_hair_rig_dialog(const std::function<void()> &close);
  int hair_locks_ = 0, hair_bones_ = 3;
  int seq_key_capture_ = -1;  // (the trigger whose key the next key press sets; -1 none)
  void seq_capture_trigger_key(size_t k);
  std::string wheel_pick_search_;
  std::vector<std::string> wheel_ring_choices(const std::string &mode);
  std::vector<std::string> anchor_layer_names(const ProceduralTexture &t) const;
  void autopose_set_lock(GameObject &b, bool on);
  std::vector<std::string> gait_files_;
  double gait_files_time_ = -100;
  GameObject *selected_bone();
  void draw_walk_style_files(ui::Layout &lay);
  std::vector<std::string> gait_files();
  std::vector<std::string> group_choices(const std::string &current);
  void draw_shape_key_buttons(ui::Layout &lay, GameObject &g);
  /* Round 406 (task 0383): Unity's BlendShapes foldout - a row a shape (0-100), a filter from 8 on, the clip's tints,
   * Edit this shape; then the key tools. */
  void draw_blend_shapes(ui::Layout &lay, GameObject &g);
  void draw_blend_shape_row(ui::Layout &lay, GameObject &g, MeshRenderer &mr, const std::string &name);
  void draw_blend_shape_tools(ui::Layout &lay, GameObject &g);
  bool blend_shapes_open_ = true;
  std::string blend_shape_filter_, blend_shape_rename_, blend_shape_rename_text_;
  /* The shape being edited (MeshRenderer::edit_shape, the mesh's edit_basis): opened on one object, folded on every
   * object that has one open (undo can bring one back). */
  void set_edit_shape(GameObject &g, const std::string &name);
  void fold_edit_shape();
  void fold_edit_shape_of(GameObject &g);
  void show_edit_shape_full(GameObject &g);  // (entering Edit Mode or Sculpt with a shape open: shown in full)
  int ai_from_ = 0, ai_to_ = 0;  // (the Animation window's span; 0: the keys around the playhead)
  Vec3 light_aim_, guide_point_;
  int guide_axis_ = 0;
  float wp_clean_below_ = 0.01f;
  float strokeobj_grass_density_ = 40.0f, strokeobj_grass_height_ = 0.25f, strokeobj_grass_radius_ = 1.0f;
  void refuse_no_mesh_maps(const std::string &what);  // (task 0272)
  bool row_buttons(ui::Layout &lay, const char *prefix, const std::vector<const char *> &labels, int &hit);
  PaintImagesPtr paint_images_;
  std::shared_ptr<PaintDelta> paint_delta_;
  std::vector<uint32_t> paint_tile_slot_;
  std::vector<uint8_t> paint_stroke_alpha_, paint_stroke_dab_, paint_written_;  // per texel, for the stroke: the weight built so far, the dab that last wrote it, written at all
  uint8_t paint_dab_serial_ = 0;
  friend struct PaintTurnTests;
  std::map<std::string, PaintImagesPtr> paint_images_by_base_;  // a layer's images by their file base: kept across a texture's text restore
  size_t paint_last_step_bytes_ = 0;
  /* Task 0246: 2D painting on the Textures window's canvas, and a stencil over the Scene view. */
  bool paint_2d_ = false, paint_2d_stroking_ = false;  // (a canvas stroke: pressed on the pane, dabs by spacing while held, one step at release)
  Vec2 paint_2d_last_;                                  // the last canvas dab's UV
  std::string paint_canvas_why_;                        // (tests: why the last canvas frame began no stroke)
  /* The painterly brush's state (task 0247): the stroke's seed (from the step count and the layer's stamp: a stroke undone and painted again rolls the same), the
   * drag's direction, the colour this dab writes (jittered, mixed), the colour picked up so far, the grain image. */
  uint32_t paint_stroke_seed_ = 1;
  Vec2 paint_dab_dir_{1.0f, 0.0f}, paint_dab_centroid_, paint_dab_centroid_prev_;  // (the screen drag: the Flat tip's turn)
  Vec2 paint_smudge_dir_{1.0f, 0.0f};  // the drag in texel space (from the dabs' centroids): Smudge's pull
  bool paint_dir_known_ = false;       // (false until the stroke has moved: the first dab stamps Round and Smudge waits)
  bool paint_filling_ = false;         // (a fill or gradient: the brush's mode does not apply)
  std::vector<Vec2> paint_bristles_;   // the Bristle tip's stamp centres (x, y) and weights, from the stroke's seed
  std::vector<float> paint_bristle_w_;
  /* Smudge and Blend read what a dab's texels were before the dab: the tiles the dab touches are copied once (colour and
   * coverage) when first written in that dab. */
  std::vector<uint32_t> paint_snap_color_;
  std::vector<uint8_t> paint_snap_cover_, paint_snap_tile_dab_;
  uint32_t paint_snap_at(size_t i, bool &covered);
  void paint_snap_tile(int tx, int ty);
  /* Bake Lighting into the Paint on a worker (task 0247): the pixels and the PNG; the layer lands when it is done. */
  struct BakeLightJob {
    std::thread thread;
    std::atomic<bool> done{false}, cancel{false};
    std::atomic<float> progress{0.0f};  // (texels done: task 0253)
    bool ok = false, gradient = false;
    std::string asset, rel, abs, name, why;
    Vec3 key;
    ~BakeLightJob() {
      cancel.store(true, std::memory_order_relaxed);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<BakeLightJob> bakelight_;
  void bakelight_poll();
  Vec3 paint_dab_color_;
  Vec3 paint_pick_sum_;
  float paint_pick_n_ = 0.0f, paint_centroid_n_ = 0.0f;
  Vec3 paint_mix_color_;
  bool paint_mix_loaded_ = false;
  Bitmap paint_grain_;
  /* The Gradient fill (task 0247): the fill's colour runs from `from` to `to` along a world axis of the mesh maps' position. */
  bool paint_gradient_ = false;
  Vec3 paint_gradient_from_, paint_gradient_to_;
  int paint_gradient_axis_ = 1;
  std::vector<Vec3> paint_palette_;
  int paint_palette_pick_ = -1;
  bool paint_bake_light(const std::vector<std::string> &t, bool gradient);
  static Vec3 paint_rgb_to_hsv_for_ui(Vec3 c);
  static Vec3 paint_hsv_to_rgb_for_ui(Vec3 hsv);
  void paint_palette_command(const std::vector<std::string> &t);
  float paint_stamp(Vec2 local) const;
  float paint_grain_at(int x, int y) const;
  void paint_dab_begin(float pressure);
  void paint_dab_finish();
  float paint_dab_hardness_ = -1.0f;       // (round 540: this dab's hardness through the pressure curve; -1 outside a dab: the field's)
  float paint_last_dab_hardness_ = 1.0f;   // (the last dab's, for tests)
  float paint_spacing_now(float pressure);  // (the step between dabs in radii: spacing, through the curve when Spacing Pressure is on)
  /* Round 540: size, strength and colour per brush (brush_slots.cpp). */
  BrushBank sculpt_bank_, wp_bank_, paint_bank_;
  void brush_banks_sync();
  std::string brushes_text();
  void brushes_load_text(const std::string &text);
  std::string brushes_path() const;
  void brushes_save();
  void brushes_load();
  void brush_command(const std::vector<std::string> &t);
  Vec3 paint_dab_colour() const;
  Bitmap paint_stencil_;
  Vec2 paint_stencil_offset_;
  float paint_stencil_scale_ = 1.0f;
  int texture_smat_pick_ = 0;
  /* The Strokes tool (task 0248, ADR 0084; editor/strokes_tool.cpp): dabs on surfaces become cards or ribbons of one Stroke
   * object, its mesh rebuilt from the list. */
  bool strokeobj_ = false, strokeobj_stroking_ = false;
  uint64_t strokeobj_id_ = 0;  // the Stroke object edited (0: made on the first dab)
  int strokeobj_kind_ = 0;     // 0 card, 1 ribbon
  float strokeobj_size_ = 0.2f, strokeobj_width_ = 0.05f;
  std::vector<Vec3> strokeobj_points_;  // the ribbon being drawn (world)
  Vec3 strokeobj_facing_, strokeobj_surface_n_;
  Vec2 strokeobj_last_px_;
  std::string strokeobj_alpha_;
  float strokeobj_fill_radius_ = 1.0f;  // (task 0264: Fill Canopy's shell)
  int strokeobj_fill_count_ = 200;
  bool tool_combo_row(ui::Layout &lay, const char *label, const char *key, int &cur, const std::vector<std::string> &items);  // (task 0264)
  void draw_brush_ring(float x, float y, float r, bool erasing, uint32_t color);  // (task 0269: erasing dashed, with an E)
  bool brush_ring_erasing_ = false;
  std::vector<std::string> scatter_source_choices() const;  // (task 0264: the scene's meshes but the one painted on)
  std::vector<std::string> scatter_mask_choices();          // (task 0264: None, then the surface's layers by name)
  void set_strokeobj(bool on);
  GameObject *strokeobj_object(bool make, bool fresh = false);  // (fresh: a new one even when a Stroke object is selected)
  bool strokeobj_hit(const Recti &view, float x, float y, Vec3 &point, Vec3 &normal, Vec3 &facing);
  bool strokeobj_dab(const Recti &view, float x, float y);
  void strokeobj_ribbon_point(const Recti &view, float x, float y);
  void strokeobj_ribbon_end();
  void strokeobj_rebuild(GameObject &g, const char *label);
  int strokeobj_canopy_fill(Vec3 centre, float radius, int count);
  int strokeobj_grass(const Recti &view, float x, float y, float density, float height, float radius);
  bool strokeobj_update(const Recti &view);
  void strokeobj_draw(const Recti &view);
  void strokeobj_command(const std::vector<std::string> &t);
  void draw_strokes_tools(ui::Layout &lay);
  /* The Scatter brush (task 0248, ADR 0084; editor/scatter.cpp): dabs place instances of a source object on surfaces. */
  ScatterBrush scatter_brush_;
  bool scatter_ = false, scatter_stroking_ = false;
  uint64_t scatter_parent_ = 0;
  Vec2 scatter_last_px_;
  uint32_t scatter_dabs_ = 0;
  void set_scatter(bool on);
  GameObject *scatter_parent(bool make);
  bool scatter_dab(const Recti &view, float x, float y, bool erase);
  bool scatter_masked(GameObject &surface_obj, Vec3 world_point);
  std::string scatter_mask_why_;  // (tests)
  int scatter_merge();
  bool scatter_update(const Recti &view);
  void scatter_draw(const Recti &view);
  void scatter_command(const std::vector<std::string> &t);
  void draw_scatter_tools(ui::Layout &lay);
  bool paint_dab_uv(float u, float v, float pressure);
  void paint_canvas_update(const Recti &pane, int tiles);
  void paint_canvas_end();
  float paint_stencil_at(Vec2 screen) const;
  void paint_stencil_draw(const Recti &view);
  bool paint_load_brush_image(const std::string &path, Bitmap &out, const char *what);
  void smat_command(const std::vector<std::string> &t);
  bool smat_apply(const std::string &name_or_path, ProceduralTexturePtr onto = nullptr);
  void export_textures_command(const std::vector<std::string> &t);
  int paint_tiles_x_ = 0, paint_tiles_y_ = 0, paint_rows_y0_ = 0, paint_rows_y1_ = 0, paint_dab_rows_y0_ = 0, paint_dab_rows_y1_ = 0;
  bool paint_depth_grows_ = true;  // the view's depth grows with distance (set per dab from the planes)
  int paint_last_fill_ = -1;       // the last fill's triangles (-1: refused before painting; tests)
  Vec2 paint_last_px_, paint_lazy_px_;
  TexturePtr paint_view_tex_;
  Bitmap paint_alpha_;
  bool set_paint(bool on);
  PaintLayer *paint_layer(bool make);
  bool paint_hit(const Recti &view, float x, float y, Vec3 &world, float &dist);
  uint32_t paint_face_under(float x, float y);
  bool paint_begin_stroke(const Recti &view, float x, float y);
  /* Round 386 (task 0363): a dab in the world, for VR's brush - the disc square to the ray (paint.cpp). */
  struct PaintWorldDab {
    bool on = false;
    Vec3 centre, axis, right, down;
    float radius = 0.0f, facing = 1.0f;  // (facing -1: the object's transform mirrors, its winding turned)
  };
  /* The triangles near a point of the painted object (its space) within r; false: none known, try them all. */
  using NearFn = std::function<bool(Vec3 centre, float r, std::vector<uint32_t> &tris)>;
  PaintWorldDab paint_wdab_;
  Vec3 paint_last_world_;
  template <class Weigh>
  void paint_raster_uv(const Mesh &mesh, const uint32_t *cn, Vec3 p0, Vec3 p1, Vec3 p2, Weigh weigh);
  void paint_triangle_world(const Mesh &mesh, const uint32_t *cn, Vec3 p0, Vec3 p1, Vec3 p2, float k_max);
  void paint_world_dab(Vec3 hit, Vec3 axis, Vec3 right, Vec3 down, float radius, float pressure, const NearFn &near = nullptr);
  bool paint_begin_stroke_images();
  PaintImages &paint_layer_images(PaintLayer &l, int size);
  void paint_reattach_images(ProceduralTexture &pt);
  float paint_alpha_at(Vec2 uv) const;
  void paint_stroke_to(const Recti &view, float x, float y, bool first);
  void paint_dab(const Recti &view, float x, float y, float pressure);
  uint32_t paint_touch_tile(int tx, int ty);
  void paint_write_texel(size_t i, float k);
  void paint_triangle(const RenderMesh &rm, const Mesh &mesh, size_t tri, const Mat4 &W, float k_max, bool all);
  void paint_screen_triangles(const RenderMesh &rm, const Mesh &mesh, const Mat4 &W, Vec2 centre, float radius, float k_max);
  std::vector<Vec3> paint_mirrors(Vec3 hit_local) const;
  bool paint_preview_ready() const;
  void paint_flush_preview();
  void paint_adopt_preview();
  void paint_end_stroke();
  void paint_surface_changed(ProceduralTexture &pt);
  void paint_abort_stroke();
  static void paint_tile_write(PaintImages &im, const PaintDelta::Tile &t, bool before);
  void apply_paint_delta(UndoState s, std::vector<UndoState> &into, const char *verb, bool undo);
  bool paint_fill(const std::string &what, float x, float y);
  bool paint_update(const Recti &view);
  void paint_draw(const Recti &view);
  void paint_command(const std::vector<std::string> &t);
  size_t paint_flush_images();
  void draw_paint_tools(ui::Layout &lay);
  void gpu_texture_rows_changed(const TexturePtr &t, int y0, int y1);
  /* Task 0244: a surface evaluated off the main thread (ADR 0080). */
  struct SurfaceJob {
    std::thread thread;
    std::atomic<bool> done{false}, cancel{false}, building{false};  // (building: the images are being made from the planes - task 0421)
    // Captured before dispatch. The worker can load images and modify its layer state.
    size_t paint_bytes = 0, plane_bytes = 0, building_bytes = 0;
    std::string path;
    uint64_t hash = 0;
    ProceduralTexture copy;
    ProceduralTexturePtr source;  // registry identity at dispatch
    std::shared_ptr<TextureOutputsHandle> built;  // the images with their mips, built on the worker
    ~SurfaceJob() {
      cancel.store(true, std::memory_order_relaxed);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<SurfaceJob> surface_job_;
  std::set<std::string> surface_maps_failed_;  // records whose files were missing: not retried every frame
  int surface_active_layer_ = 0;  // the layer the rect evaluation starts from (surface layer <i>)
  ProceduralTexturePtr surface_of(GameObject *g, std::string *why) const;
  bool surface_load_maps(GameObject *g, ProceduralTexture &pt, std::string *why, bool step = true);
  static void surface_set_emission_link(Material &m, const std::string &asset_path, bool writes);
  void surface_sync_emission(const ProceduralTexture &pt);  // the materials using the surface gain or lose its emission map as its layers write emission
  bool surface_new(const std::string &name);
  /* Task 0273: a layer's operations from the Textures window's layer menu, on that texture (the console's work on the
   * active object's surface). */
  bool texture_layer_op(const std::string &asset, const std::string &op, int layer, const std::string &arg);
  bool smat_write(std::unique_ptr<TextureLayer> grp, const std::string &name);
  static std::string smat_file_name(const std::string &name);
  std::string smat_unique_name(const std::string &base);
  void draw_smat_dialog(const std::function<void()> &close);
  std::string smat_asset_;  // (the Save as Smart Material dialog: the texture and the layer it saves)
  int smat_layer_ = -1;
  bool bake_keep_uvs_textures_ = false;  // (Bake Textures' own: new UVs unless asked, as the menu did before task 0273)
  int bake_mode_ = 0, bake_size_ = 1024, bake_samples_ = 16;  // (the Bake dialog: 0 mesh maps, 1 textures)
  bool bake_keep_uvs_ = true;
  void draw_bake_dialog(const std::function<void()> &close);
  void surface_command(const std::vector<std::string> &t, const std::string &line);
  static size_t freeze_layer_paint(TextureLayerList &layers);
  void surface_poll();
  MeshMapsSettings meshmaps_settings_;
  bool bake_mesh_maps_start(const MeshMapsSettings &s);
  void meshmaps_poll();
  void meshmaps_cancel();
  bool mesh_maps_stale(const GameObject *g) const;
  void meshmaps_command(const std::vector<std::string> &t);
  /* Task 0242: Sculptris Pro - the mesh tessellated under the brush (ADR 0078). A Dyntopo stroke is a snapshot step. */
  bool sculpt_dyntopo_ = false;
  float sculpt_dyntopo_detail_ = 0.25f;  // (of the brush's world radius)
  std::unique_ptr<meshops::Dyntopo> sculpt_dyn_;
  size_t sculpt_dyn_split_ = 0, sculpt_dyn_collapsed_ = 0;
  MeshPtr sculpt_dyn_before_;  // (the mesh as it was: a stroke that changed nothing gives it back and leaves no step)
  uint32_t sculpt_dyn_seed_ = UINT32_MAX;  // (the face under the cursor at the dab)
  bool sculpt_dyn_begin(GameObject *g);
  void sculpt_dyn_refine(Mesh &m, const SculptSym &sym, Vec3 hit_local, float r_local);
  void sculpt_dyn_end(Mesh &m);
  uint32_t sculpt_face_under(float x, float y);
  uint32_t sculpt_face_nearest(const Mesh &m, Vec3 p) const;  // (the live face whose centre is nearest: the mirrored seed)
  meshops::QuadRemeshParams sculpt_remesh_params_;
  bool sculpt_quad_remesh(const meshops::QuadRemeshParams &p);
  void sculpt_remesh_poll();
  void sculpt_remesh_cancel();
  void sculpt_rect_mask(Vec2 a, Vec2 b);
  bool sculpt_isolate_at(const Recti &view, float x, float y);
  void sculpt_gesture_end(float x, float y);
  static MeshFilter *mf_of(GameObject *g);
  void sculpt_record(const Mesh &m, const std::vector<uint32_t> &ids);
  bool sculpt_update(const Recti &view);
  void sculpt_draw(const Recti &view);
  void draw_sculpt_tools(ui::Layout &lay);
  void sculpt_command(const std::vector<std::string> &t);
  void apply_sculpt_delta(UndoState s, std::vector<UndoState> &into, const char *verb, bool undo);
  void trim_undo();
  bool sculpt_own_mesh(GameObject *g, MeshFilter *mf);
  void sculpt_gather_cell(const Mesh &m, int64_t x, int64_t y, int64_t z, Vec3 centre, float r2, std::vector<uint32_t> &ids, std::vector<float> &d) const;
  float sculpt_stroke_move_ = 0.0f;  // (the farthest a vertex moved this stroke: the gather reaches that much past the radius, the grid being the stroke's start)
  /* Weight Paint (task 0046). */
  WeightBrush wp_brush_;
  bool weight_paint_ = false, wp_stroking_ = false, wp_dabbed_ = false;
  uint64_t wp_obj_ = 0, wp_version_ = 0;
  const Scene *wp_scene_ = nullptr;        // the scene the mode started in (ids restart in every scene)
  const Mesh *wp_stroke_mesh_ = nullptr;   // the mesh a stroke writes (anything else ends it)
  PaintMeshHelpers wp_mh_;                 // normals, neighbours, the X-mirror map (task 0525: shared with Vertex Paint's kind)
  int wp_group_ = 0;
  std::vector<float> wp_start_, wp_alpha_;  // a stroke's starting weights and strongest amount per vertex
  /* Task 0519: a stroke's automask. wp_stroke_flip_: Ctrl at the stroke's start with Set Weight paints 1 - Weight. */
  PaintAutomask wp_am_;
  bool wp_stroke_flip_ = false;
  Shading wp_saved_shading_ = Shading::Shaded;
  Vec2 wp_last_;
  std::vector<Vec3> wp_colors_;
  uint64_t wp_colors_serial_ = 0, wp_colors_version_ = ~0ull;
  int wp_colors_group_ = -1;
  int active_vgroup_ = 0;        // the Inspector's chosen vertex group
  /* Vertex Paint (task 0525, ADR 0152): the mode, its object and scene, a stroke's starting colours and strongest
   * amount per element (vertex or corner, as the layer's domain), the helpers and the automask. */
  VertexBrush vp_brush_;
  bool vertex_paint_ = false, vp_stroking_ = false, vp_dabbed_ = false;
  uint64_t vp_obj_ = 0, vp_version_ = 0;
  const Scene *vp_scene_ = nullptr;
  const Mesh *vp_stroke_mesh_ = nullptr;
  std::vector<Vec4> vp_start_;
  std::vector<float> vp_alpha_;
  bool vp_stroke_flip_ = false;  // (Ctrl at the stroke's start: Add subtracts, Subtract adds, Mix paints the inverse colour)
  Shading vp_saved_shading_ = Shading::Shaded;
  Vec2 vp_last_, vp_smear_dir_;
  PaintMeshHelpers vp_mh_;
  PaintAutomask vp_am_;
  std::vector<Vec3> vp_colors_;
  uint64_t vp_colors_serial_ = 0, vp_colors_version_ = ~0ull;
  std::string colors_dropped_note_;  // (ADR 0152) what the last edit dropped, shown in the Inspector until dismissed
  bool gpu_frame_snapshot_on_ = false;  // (task 0537: tests only)
  GpuFrameSnapshot gpu_frame_snapshot_;
  uint64_t colors_dropped_obj_ = 0;
  float vgroup_weight_ = 1.0f;   // what Assign gives
  std::string vgroup_name_edit_;
  uint64_t pt_obj_ = 0;     // the curve or lattice whose points are selected (only while it is the active object)
  std::vector<int> pt_sel_;  // its selected control points
  int loop_cuts_ = 1;
  float loop_slide_ = 0.5f;
  float bevel_width_ = 0.1f;
  int bevel_segments_ = 1;
  float bevel_profile_ = 0.5f;  // Bevel Profile: 0.5 round, 0.25 flat, toward 1 convex, toward 0 concave
  bool bevel_clamp_ = true;  // Blender's Clamp Overlap
  int bridge_segments_ = 1;
  int subdivide_cuts_ = 1;
  bool auto_fuse_ = true;  // a face moved or extruded onto another face merges into it
  LastOp last_op_;
  bool last_op_open_ = true;
  Recti last_op_rect_{};  // last frame's panel area (keeps clicks off the scene)
  Recti cam_preview_rect_{};  // last frame's Camera Preview inset (same)
  uint64_t redo_serial_ = 0;
  /* Edit Origin (Blender: Options > Affect Only > Origins): the gizmo moves and
   * turns only the origin; a click snaps it to a vertex, edge or face. */
  /* ---- N-gon mode and the Knife / Line tool (knife.cpp) ---- */
  static constexpr float kNgonAngle = 1.0f;  // degrees: faces this close count as one flat face
  bool ngon_mode_ = false;                   // SketchUp: a flat region is one face; its inner edges hide
  std::unordered_set<uint64_t> ngon_hidden_;
  std::vector<int> ngon_region_;
  std::vector<Vec3> ngon_region_center_;
  const Mesh *ngon_cache_mesh_ = nullptr;
  uint64_t ngon_cache_version_ = 0, ngon_cache_uid_ = 0, ngon_cache_deform_ = 0;
  bool ngon_inset_individual_ = false, ngon_extrude_individual_ = false, ngon_pp_individual_ = false;
  void set_ngon_mode(bool enabled);
  void expand_ngon_faces(const Mesh &m);
  size_t mark_selected_edges(Mesh &m, bool sharp, bool seam, bool mark);
  void ngon_cache(const Mesh &m);
  struct KnifePoint {
    bool ok = false;
    int kind = 0;  // 0 a vertex, 1 a point on an edge
    uint32_t v = 0, a = 0, b = 0;
    float t = 0;
    Vec3 world;
    const char *label = "";
  };
  struct KnifeState {
    bool active = false, has_first = false;
    KnifePoint first;
  } knife_;
  KnifePoint knife_hit(const Recti &view, int mx, int my);
  void knife_begin();
  bool knife_update(const Recti &view);
  void knife_draw(const Recti &view);
  float shell_thickness_ = 0.05f;  // Shell / Thicken
  /* Hard-surface tools (mesh_tools5.cpp). */
  int grid_cols_ = 4, grid_rows_ = 4;
  float pipe_radius_ = 0.05f;
  int pipe_sides_ = 12;
  int array_count_ = 3, array_axis_ = 0;  // 0 X, 1 Y, 2 Z (the selection's own axes, as Local shows them)
  float array_spacing_ = 0.5f;
  float taper_distance_ = 0.3f, taper_scale_ = 0.6f;
  float recess_border_ = 0.05f, recess_depth_ = 0.05f;
  std::vector<uint32_t> selected_edge_chain(const Mesh &m, Vec3 near) const;  // the selected edges as one ordered chain
  float draft_angle_ = 5.0f;       // Draft
  float draw_fillet_ = 0.0f;       // corner radius of drawn shapes (Plasticity curve fillet)
  float spin_angle_ = 360.0f;  // Spin / Lathe
  int spin_steps_ = 12, spin_axis_ = 1;
  int slice_axis_ = 1;   // X, Y, Z, View
  int slice_clear_ = 0;  // keep both, remove above, remove below
  float seam_angle_ = 30.0f;  // Seams from Sharp Edges / Select Sharp Edges (Blender: Sharpness 30)
  /* ---- Sketch tool (task 0223, sketch_tool.cpp): pen strokes over the Scene view with guides ---- */
  struct SketchTool {
    bool active = false, stroking = false, erasing = false, erased = false, freehand = false, placed = false, snap = true;
    std::vector<Vec2> pen;  // the stroke being drawn, in the view's pixels
    std::vector<float> pressure;
    Vec2 steady;            // the steady stroke's tether end
    float tether = 0.0f;    // pixels; 0 off
    int snap_vp = -1;       // the vanishing point this stroke follows
    uint32_t color = 0xFF202020;
    float width = 2.0f;
    int guide = 0;          // 0 none, 1 ruler, 2 ellipse, 3 French curve
    Vec2 ruler[2], ell_c, fr_c, sym_c;  // (the canvas's frame: view heights)
    float ell_rx = 0.25f, ell_ry = 0.15f, ell_angle = 0.0f, fr_scale = 0.4f, fr_angle = 0.0f;
    int french = 0;
    int symmetry = 0, radial = 8;  // 0 none, 1 X, 2 Y, 3 XY, 4 radial
    int drag_handle = -1;
    int pad_vp = -1;
    Vec2 pad_vp_before{};
    uint64_t pad_vp_scene = 0;
    bool flat = false;  // (task 0224: a failed camera solve left the dragged points; they stay until the camera moves)
    bool overlay = true;  // (task 0226: the selected meshes' edges drawn to draw against)
    bool place3d = false;  // (task 0233: a picture-plane stroke lands on a depth canvas in the scene)
    int view_kind = -1;    // (task 0233: the view a stroke, an erase or a handle drag began in: 0 Scene, 1 Game, 2 the Draw tab)
    bool erase_cut = false;  // (task 0297: this erase is the Eraser's - it cuts - not the Stroke Eraser's)
  } sketch_;
  /* The view the sketch tool works in this frame (task 0233, ADR 0071: sketch_view.cpp): bound by the Scene view, the
   * Game view or the Draw tab before the tool runs, so strokes are drawn and corrected in that view's perspective. */
  struct SketchView {
    int kind = 0;  // 0 the Scene view, 1 the Game view, 2 the Draw tab
    Recti view;
    SceneCamera cam;  // (the game camera as a SceneCamera: game_scene_camera)
    Mat4 v, p, vp, inv;
    Vec3 eye, fwd;
    bool hovered = false;
  } sketch_view_;
  void sketch_bind(int kind, const Recti &view, const SceneCamera &cam, const Mat4 &v, const Mat4 &p, bool hovered);
  void sketch_bind_scene(const Recti &view, bool hovered);
  void sketch_bind_game(const Recti &img, const Camera &cam, const GameObject &owner, const Mat4 &v, const Mat4 &p, bool hovered);
  SceneCamera game_scene_camera(const Camera &cam, const GameObject &owner, float aspect) const;
  bool sketch_vanishing_point_bound(Vec3 axis, Vec2 &out) const;
  bool sketch_keynav_view() const;
  void sketch_prune_depth_canvases();
  bool sketch_project(Vec3 w, Vec2 &s, float &z) const;
  Ray sketch_ray(float x, float y) const;
  uint64_t sketch_id_at(int mx, int my);
  bool sketch_keyboard_nav();
  bool sketch_keynav_ = false;
  int sketch_guide_view_ = 0;  // the view kind whose camera the perspective guide follows (the one last under the pointer)
  double sketch_keynav_last_ = 0.0;
  int sketch_depth_canvas(const Recti &view);
  /* The Draw tab (task 0233): its picture's source, targets and cache. */
  int draw_source_ = 0;  // 0 the Scene view's camera, 1 the Game camera, 2 Paper (round 319)
  uint32_t draw_paper_ = 0xFFFFFFFF;
  /* Round 319 (editor/sketch_pad.cpp): the pad as SketchBook's canvas - zoomed, panned, turned and flipped in 2D. The
   * tool works in the picture's pixels (the fit rect scaled by the zoom about its centre); pad_to_screen maps them to
   * the screen. */
  PadView pad_;
  Recti pad_rect_;          // the pad on screen (its last frame)
  Vec2 pad_center_;         // the fit rect's centre: what the zoom, turn and flip are about
  bool pad_hovered_ = false;
  bool pad_ui_hidden_ = false;  // Tab: only the drawing
  double pad_hint_until_ = 0.0;
  int pad_bar_folded_ = 0;  // the toolbar's groups folded into More (a narrow tab)
  int pad_nav_ = 0, pad_nav_button_ = 2;  // a navigation drag: 0 none, 1 pan, 2 turn; the button holding it
  Vec2 pad_nav_last_;
  float pad_nav_raw_ = 0.0f;  // (a turn's angle before Ctrl's 15 degree steps)
  int pad_space_ = 0, pad_space_x_ = 0, pad_space_y_ = 0;  // Space over the pad: 1 held, 2 held and dragged
  Image pad_pic_;  // the camera's picture drawn off screen while the pad isn't at Fit
  RenderTarget pad_rt_;
  uint64_t pad_pic_key_ = 0;
  /* Round 320 (editor/sketch_brushes.cpp, ADR 0088): SketchBook's brushes - the presets then the user's own - the one
   * drawing, the palette floating over the pad and its puck. */
  std::vector<SketchBrush> sketch_brushes_;
  int sketch_brush_ = 1, sketch_brush_last_draw_ = 1;  // (the Pen)
  bool draw_palette_shown_ = true;
  Recti draw_palette_rect_;
  bool draw_puck_drag_ = false, draw_puck_at_pen_ = false;
  Vec2 draw_puck_from_;
  float draw_puck_w0_ = 2.0f, draw_puck_o0_ = 1.0f;
  void sketch_brushes_init();
  const SketchBrush &sketch_brush_cur();
  void sketch_brush_store();
  void sketch_brush_pick(int i, bool store_first = true);
  int sketch_brush_find(const std::string &name);
  void sketch_brush_onto(SketchStroke &st);
  bool sketch_brush_here() const;
  bool sketch_in_world() const;
  void sketch_paint_stroke(const std::vector<Vec2> &pts, const std::vector<float> &w, uint32_t color, float width, const SketchStroke &look);
  SketchStroke sketch_brush_look(const SketchBrush &b) const;
  bool sketch_erase_cut(const Recti &view, Vec2 px, float r);
  bool sketch_cut_stroke(const Recti &view, const SketchStroke &st, Vec2 c, float r, std::vector<SketchStroke> &out);
  float sketch_eraser_radius(bool cut);
  Recti draw_palette_place(const Recti &view);
  bool draw_palette_over(const Recti &view);
  void draw_pad_palette(const Recti &view);
  void draw_brush_puck(const Recti &r);
  void draw_puck_begin(bool at_pen);
  void draw_puck_update();
  void draw_brush_tile(const Recti &t, int i);
  void draw_brush_properties();
  void draw_pad_cursor(bool hovered);
  void sketch_brush_command(const std::vector<std::string> &t);
  static std::string join_words(const std::vector<std::string> &t, size_t from);
  void sketch_brush_duplicate(const std::string &name);
  void sketch_brush_reset();
  void sketch_brush_delete();
  int own_brush_count() const;
  int draw_palette_cols() const;
  bool draw_palette_placed_ = false;  // (the palette has a place: its default, or the preferences')

  std::string sketch_brush_prefs_text();
  bool sketch_brush_pref(const std::string &k, const std::string &v);
  int pad_pic_renders_ = 0;  // (the off-screen picture's renders: a pan or a zoom within a step makes none)
  /* Task 0299 (editor/board_window.cpp, ADR 0089): the reference board - PureRef's endless canvas, its file, its own undo. */
  Board board_;
  std::string board_file_;  // (absolute; empty until first saved)
  bool board_dirty_ = false;
  double board_changed_at_ = 0.0;
  std::vector<std::vector<BoardItem>> board_undo_, board_redo_;
  std::vector<uint64_t> board_sel_;
  Recti board_rect_;
  uint64_t board_frame_ = 0;
  int board_window_ = 0;
  int board_drag_ = 0, board_drag_corner_ = 0;  // (a drag: 1 move, 2 scale, 3 turn, 4 marquee, 5 pan)
  bool board_drag_moved_ = false;
  Vec2 board_drag_from_, board_drag_last_, board_drag_pivot_;
  std::vector<BoardItem> board_drag_start_;
  std::string board_paste_for_test_;
  Vec2 board_to_screen(Vec2 p) const;
  Vec2 board_from_screen(Vec2 s) const;
  void board_zoom_at(float factor, Vec2 at);
  void board_frame(bool selection);
  bool board_has_point(int x, int y) const;
  bool board_has_mouse() const;
  void board_begin_change();
  void board_changed();
  void board_undo();
  void board_redo();
  void board_select_existing();
  std::string board_dir() const;
  void board_frame_tick();
  Vec2 board_middle() const;
  std::shared_ptr<BoardPicture> board_picture(const std::string &rel);
  void board_poll_pictures(bool wait);
  void board_picture_landed(const std::string &abs, const BoardPicture &pic);
  void board_drop_unreadable(const std::string &abs, const std::string &error, const std::vector<uint64_t> &ids);
  void board_layout_rows();
  void board_open_last();
  std::string keep_in_references(const std::string &abs, bool *copied = nullptr);
  bool board_paste_path(Vec2 at);
  float board_handle_radius() const;
  Vec2 board_turn_handle(Vec2 lo, Vec2 hi) const;
  void board_press_item(Vec2 m);
  void board_drag_item(BoardItem &it, Vec2 a, Vec2 b);
  void board_marquee_end();
  bool board_marquee_meets(const BoardItem &it, Vec2 lo, Vec2 hi) const;
  void board_select_command(const std::string &w);
  void board_start_loads();
  void board_fill_sizes(std::vector<BoardItem> &items);
  void board_trim_pictures();
  bool board_paste_file(Vec2 at);
  std::deque<std::string> board_queue_;  // (pictures waiting to load: at most three decode at a time)
  std::map<std::string, std::shared_ptr<BoardPicture>> board_pics_;   // (by absolute path)
  std::map<std::string, std::future<std::shared_ptr<BoardPicture>>> board_loading_;
  std::vector<std::pair<Vec2, std::vector<uint64_t>>> board_rows_;   // (images dropped together, laid out when sized)
  std::set<std::string> board_copied_;  // (files the board copied into References: deleted again if unreadable)
  std::string board_last_;              // (the board opened again in the next session: a preference)
  /* Papers (round 324, ADR 0090): the Draw tab's Paper source draws on a sketch of its own, in a file of its own. */
  Sketch paper_, paper_kept_;           // (the open paper; as it was after its last change - the undo step's start)
  std::vector<Sketch> paper_undo_, paper_redo_;
  std::string paper_name_, paper_last_; // (none open yet; the paper opened again in the next session: a preference)
  float paper_aspect_ = 1.41421356f;    // (A-series, landscape)
  bool paper_dirty_ = false;
  double paper_changed_at_ = 0.0;
  uint64_t paper_version_ = 0;          // (counts changes: a board's thumbnail of it is drawn again)
  bool sketch_on_paper() const;
  /* Papers on the reference board (task 0305): each paper's drawing as a picture, made again when it changes. */
  struct PaperThumb {
    uint64_t key = ~0ull;
    double made_at = -10.0;
    float aspect = 1.41421356f;
    std::shared_ptr<BoardPicture> pic;
  };
  std::map<std::string, PaperThumb> paper_thumbs_;  // (by the paper's absolute path)
  std::map<std::string, uint64_t> paper_saves_;     // (each paper file's saves this session: a thumbnail's key)
  Sketch *sketch_doc_override_ = nullptr;           // (a paper being drawn into its thumbnail)
  float sketch_thumb_scale_ = 1.0f;                 // (its strokes' widths, for the thumbnail's size)
  std::shared_ptr<BoardPicture> board_paper_picture(const std::string &path, float *aspect = nullptr);
  void board_render_paper(const Sketch &sk, float aspect, uint32_t color, PaperThumb &out, int height = 0);
  bool board_add_paper(const std::string &path, Vec2 at);
  void board_new_paper_here();
  void board_open_paper_item(const BoardItem &it);
  void draw_board_paper_menu();
  bool board_rename(const std::string &to);
  void board_copy();
  void board_trash();
  /* Export (task 0306): the board, the selection or the view as a PNG, a JPEG or a PDF. */
  struct BoardExport {
    int what = 0;        // 0 the whole board, 1 the selection, 2 the view as seen
    int format = 0;      // 0 PNG, 1 JPEG, 2 PDF
    int long_side = 4096;
    int background = 0;  // 0 the board's, 1 white, 2 none (a PNG's transparency)
    int quality = 92;
    float margin = 0.04f;  // (of the long side)
  };
  BoardExport board_export_;
  bool board_export_open_ = false;
  Recti board_export_rect_;
  struct BoardExportJob {  // (review 326: an export loads, draws and writes without stopping the editor)
    int phase = 0;  // 0 none, 1 its full-size pictures loading, 2 encoding and writing
    std::string path;
    BoardExport opt;
    Vec2 lo, hi;
    std::map<std::string, std::future<std::shared_ptr<BoardPicture>>> full;
    std::future<std::string> written;  // ("" written, else why not)
    int w = 0, h = 0;
    double t0 = 0.0;
  } board_job_;
  std::map<std::string, std::shared_ptr<BoardPicture>> board_export_pics_;  // (while an export draws: its own pictures)
  void board_export_poll(bool wait = false);
  void board_export_draw();
  bool board_render_area(Vec2 lo, Vec2 hi, int long_side, uint32_t background, Image &out);
  bool board_export_to(const std::string &path, const BoardExport &opt);
  void draw_board_export_dialog();
  void board_export_pick();
  void paper_relink_boards(const std::string &from_rel, const std::string &to_rel);
  std::string paper_rel(const std::string &name) const;
  Sketch &sketch_doc();
  const Sketch &sketch_doc() const;
  void sketch_changed(const std::string &label);
  bool sketch_refuse_on_paper(const char *what) const;
  void paper_changed(const std::string &label);
  void paper_step(bool undo);
  void paper_trim_undo();
  std::string paper_take_in(const std::string &path);
  std::string paper_dir() const;
  std::string paper_path(const std::string &name) const;
  void paper_frame_tick();
  bool paper_save();
  void paper_reset(const std::string &name);
  std::string paper_free_name(const std::string &base) const;
  void paper_new(const std::string &name);
  bool paper_open(const std::string &name);
  void paper_ensure_open();
  bool paper_rename(const std::string &to);
  void paper_duplicate();
  void paper_delete();
  std::vector<std::string> paper_names() const;
  bool paper_command(const std::vector<std::string> &t);
  void draw_paper_menu();
  void draw_texture_preset_items(const std::string &theme);
  bool board_opened_once_ = false;
  double board_nudge_at_ = -10.0;
  bool board_save();
  std::string board_clean_name(std::string name) const;
  void board_new(const std::string &name);
  bool board_open(const std::string &name);
  std::vector<std::string> board_names() const;
  std::string board_keep_image(const std::string &path);
  uint64_t board_add_image(const std::string &path, Vec2 at, bool undo_step);
  int board_add_images(const std::vector<std::string> &paths, Vec2 at);
  bool board_paste();
  bool board_selected(uint64_t id) const;
  bool board_sel_box(Vec2 &lo, Vec2 &hi) const;
  int board_handle_at(Vec2 m) const;
  void board_move(Vec2 d);
  void board_scale(float f, Vec2 pivot);
  void board_turn(float degrees, Vec2 pivot);
  void board_delete();
  void board_duplicate();
  void board_restack(bool front);
  void draw_board_image(const BoardItem &it);
  void draw_board_selection();
  void board_input(bool hovered);
  void board_nudge_keys();
  void board_drag_begin(int kind, Vec2 m);
  void board_drag_update(Vec2 m);
  void board_drag_end();
  void draw_board_window(const Recti &r);
  void draw_board_toolbar(const Recti &bar);
  void draw_board_menu();
  void board_add_image_dialog();
  bool board_asset_drag_over() const;
  bool board_command(const std::vector<std::string> &t);
  enum class UndoTarget { Scene, Image, Board, Paper };
  UndoTarget undo_target();  // One pointer routing rule for shortcuts and History.
  int window_action(const std::string &id);
  int pad_window_ = 0;       // (the OS window the pad last drew in: its keys are that window's)
  bool pad_busy() const;
  void pad_retire_hidden();
  void pad_finish_input(bool keep_ink);
  bool pad_hold_opens_wheel() const;
  int pad_wheel_mode_ = 0;  // (task 0303: what the wheel - a pen display's dial - does over the pad: 0 zoom, 1 size, 2 turn, 3 opacity)
  void pad_wheel(float notches, Vec2 at, bool ctrl);
  bool draw_wheel_command(const std::string &w);
  Vec2 pad_keys_point() const;
  void draw_pad_zoom_button(const Recti &zoom);
  void draw_pad_set_correct(int correct);
  double pad_render_ms_ = 0.0, pad_blit_ms_ = 0.0;
  bool pad_at_fit() const;
  Recti pad_picture_rect(const Recti &fit) const;
  Canvas::Xform pad_to_screen() const;
  Canvas::Xform pad_from_screen() const;
  void pad_keep(Vec2 q, Vec2 at);
  void pad_zoom_at(float factor, Vec2 at);
  void pad_set_angle(float degrees, Vec2 at);
  void pad_flip();
  void pad_fit();
  bool pad_takes_space() const;
  void pad_space_begin();
  void pad_space_release();
  void pad_touch(Vec2 at);
  bool pad_nav_drag();
  bool pad_navigate(bool hovered);
  void draw_pad_paper(const Recti &view, const Recti &pic);
  void draw_pad_render(const Recti &view, const Recti &fit, const Recti &pic, uint64_t key, const std::function<void(RenderTarget &)> &draw,
                       const Mat4 &v, const Mat4 &p, const GameObject *owner);
  Recti sketch_screen_rect(const Recti &view) const;
  float sketch_zoom() const;
  void draw_pad_toolbar(const Recti &bar);
  void draw_pad_brush_group(const Recti &brush, const Recti &color, const Recti &size);
  void draw_pad_more_menu();
  uint32_t draw_paper_named(const std::string &name) const;
  void draw_pad_sketch(bool navigating);
  void draw_pad_hint(const Recti &view, bool game, bool hovered);
  bool draw_source_command(const std::string &w);
  bool draw_paper_command(const std::string &w);
  bool draw_view_command(const std::vector<std::string> &t);
  bool draw_tools_command(const std::string &w);
  /* Round 318: each view's last binding (kind 0 the Scene view, 1 the Game view, 2 the Draw tab) and the frame it was
   * made, and the view the pointer was last over - where Mesh > Draw's and the Draw tab's commands act. */
  SketchView sketch_views_[3];
  uint64_t sketch_view_frame_[3] = {0, 0, 0};
  int sketch_work_view_ = 0;
  Recti sketch_bind_work_view();
  uint64_t draw_last_frame_ = 0;  // (the UI frame the tab last drew: shown again after a gap, it starts the tool)
  RenderTarget draw_rt_;
  Renderer3D draw_r3d_;
  FilterTarget draw_ft_, draw_vs_;
  void draw_draw_window(const Recti &r);
  bool draw_tab_command(const std::vector<std::string> &t);
  /* The Layers panel (task 0234, editor/sketch_layers.cpp): the sketch's layers composited in order with their opacity
   * and blend, the window that edits them, the console's verbs. */
  Image sketch_comp_[4];  // ([2] a see-through stroke's own picture, task 0297; [3] a layer mask's shapes, round 388) - a layer's picture, transparent where it didn't draw; a group's, its children composited into it)
  int sketch_solo_ = -1;  // (one layer shown alone; -1 none - the editor's, not the scene's; dropped by the stack's operations)
  int layers_rename_ = -1;
  std::string layers_rename_text_;
  bool layers_opacity_dirty_ = false;
  int layers_scroll_ = 0;
  std::vector<int> layers_shown_;  // (the rows drawn this frame, top first: a drag's slots)
  bool sketch_layer_shown(int i) const;
  bool sketch_layer_takes_strokes(int i, bool say);
  void sketch_draw_layers(const Recti &view);
  void sketch_draw_layer(int i, const std::vector<size_t> &strokes, const Recti &view, bool in_group);
  void sketch_draw_group(int i, const std::vector<std::vector<size_t>> &by_layer, const Recti &view);
  void sketch_draw_stroke(const Recti &view, const SketchStroke &st, uint32_t color);
  void sketch_composite_clear(Image &c, const Recti &view);
  void sketch_composite_over(const Image &c, const Recti &view, float opacity, int blend);
  void sketch_layers_reset();  // (an undo, a redo, another scene: the editor's indices into the stack are stale)
  void draw_layers_window(const Recti &r);
  void draw_layer_row(int i, const Recti &row, bool child);
  void draw_layer_name(int i, const Recti &name, const Recti &thumb, int top, int a);
  void draw_layer_thumb(int i, const Recti &box);
  void layers_drop(int from, int to);
  void sketch_layer_command(const std::vector<std::string> &t, const std::string &line);
  /* Round 388 (task 0365): selections, fill, delete, clipping and layer masks (sketch_select.cpp, sketch_layers.cpp). */
  std::vector<Vec2> sketch_sel_;  // (the selection's outline in the canvas's frame; empty: none)
  int sketch_select_tool_ = 0;    // (the Draw tab's Select: 0 off, 1 Rectangle, 2 Lasso)
  /* Round 390 (task 0367): More > Shapes - 0 off, 1 Rectangle, 2 Ellipse, 3 Polygon, 4 Star, 5 Pen; a shape's drag in
   * pixels; the Pen's path (an anchor, its in- and out-handle each, the canvas's frame); the fill and the stroke. */
  int sketch_vec_tool_ = 0, sketch_vec_sides_ = 5;
  int sketch_vec_view_ = -1;  // (the view a shape's drag or a handle's pull began in: sketch_view_.kind)
  std::vector<Vec2> sketch_vec_drag_, sketch_pen_;
  bool sketch_pen_drag_ = false;
  Vec2 sketch_pen_from_;
  uint32_t sketch_fill_ = 0;
  bool sketch_stroke_none_ = false;
  SketchStroke sketch_vector_stroke(std::vector<Vec2> pts, bool closed) const;
  bool sketch_vector_add(SketchStroke st, const char *label);
  bool sketch_shape_add(int kind, int sides, Vec2 a, Vec2 b);
  void sketch_pen_end(bool close);
  void sketch_vec_pick(int tool);
  bool sketch_pen_keys();
  Recti sketch_command_view() const;
  bool sketch_pen_update(const Recti &view, Vec2 px);
  void sketch_pen_pull(const Recti &view, Vec2 px);
  bool sketch_shape_update(const Recti &view, Vec2 px);
  bool sketch_vector_update(const Recti &view, Vec2 px);
  void sketch_vector_draw(const Recti &view);
  void draw_sketch_shape_items();
  void sketch_restyle();
  void sketch_shape_command(const std::vector<std::string> &t);
  void sketch_pen_command(const std::vector<std::string> &t);
  void sketch_paint_colour_command(const std::vector<std::string> &t, bool fill);
  void sketch_artboard_command(const std::vector<std::string> &t);
  void sketch_svg_command(const std::vector<std::string> &t);
  void sketch_svg_import(const std::string &path);
  int sketch_sel_view_ = -1;
  std::vector<Vec2> sketch_sel_drag_;  // (the drag under way, view pixels)
  std::unordered_map<int, std::vector<uint8_t>> sketch_clip_covs_;  // (each base's coverage, this picture: a layer or a group)
  bool sketch_clips_onto(int i) const;
  int sketch_clip_base(int i) const;
  void sketch_apply_mask(Image &c, const Recti &view, const SketchMask &m);
  void sketch_apply_clip(Image &c, const Recti &view, int base);
  void sketch_keep_clip(const Image &c, const Recti &view, int base);
  std::vector<Vec2> sketch_selection_from_px(const Recti &view, const std::vector<Vec2> &px) const;
  void sketch_select_set(std::vector<Vec2> poly, const char *what);
  void sketch_select_command(const std::vector<std::string> &t);
  bool sketch_select_update(const Recti &view, Vec2 px);
  void sketch_fill();
  void sketch_delete();
  void sketch_layer_clip(const std::string &how);
  void sketch_layer_mask(const std::string &how);
  void sketch_draw_selection(const Recti &view);
  void draw_sketch_select_items();
  /* Round 389 (task 0366): Free Transform (sketch_transform.cpp). */
  struct SketchXf {
    bool on = false;
    std::vector<SketchStroke> before, orig;  // (the whole list before; the transformed strokes as they were)
    std::vector<size_t> idx;                 // (where they are in the list)
    Vec2 lo, hi, q[4], q_from[4];
    int drag = -1, view_kind = -1;
    Vec2 drag_from;
    const Sketch *doc = nullptr;  // (the drawing it began on, its size then: review 389)
    size_t count = 0, layers = 0;
    bool from_paper = false;
    std::string paper;  // (the paper it began on: re-check 389 - another paper is the same Sketch)
  };
  SketchXf sketch_xf_;
  bool sketch_xf_begin();
  bool sketch_xf_valid();
  void sketch_xf_settle();
  void sketch_xf_drop();
  void sketch_xf_press(const Recti &view, Vec2 px);
  void sketch_xf_split(SketchStroke &st, std::vector<SketchStroke> &kept, std::vector<size_t> &idx);
  void sketch_xf_apply();
  void sketch_xf_commit();
  void sketch_xf_cancel();
  void sketch_transform_command(const std::vector<std::string> &t);
  void sketch_xf_draw(const Recti &view);
  bool sketch_xf_update(const Recti &view, Vec2 px);
  int sketch_xf_pick(const Recti &view, Vec2 px) const;
  void sketch_xf_drag(const Recti &view, Vec2 px, bool shift, bool ctrl);
  float sketch_tilted(float pressure);  // (round 389: the brush's tilt widens the line)
  void sketch_layer_op(const std::string &op, int i);
  Vec2 sketch_to_px(const Recti &view, Vec2 n) const;
  Vec2 sketch_to_canvas(const Recti &view, Vec2 px) const;
  bool sketch_pad_only_ = false;
  void sketch_begin(bool pad_only = false);
  void draw_pad_pick(bool erase);
  void draw_pad_sources();
  void draw_pad_layers();
  std::vector<Vec2> stroke_pixels_, stroke_starts_, stroke_ends_;
  std::vector<float> stroke_pressures_;
  void sketch_end();
  void sketch_guide_defaults(const Recti &view);
  std::vector<Vec2> sketch_handles() const;
  void sketch_move_handle(int index, Vec2 to);
  std::vector<Vec2> sketch_french_px(const Recti &view) const;
  Vec2 sketch_snap(const Recti &view, Vec2 p);
  void sketch_stroke_begin(const Recti &view, Vec2 px, float pressure, bool freehand);
  void sketch_stroke_add(const Recti &view, Vec2 px, float pressure);
  void sketch_snap_fit(const Recti &view, sketch::Fit &f, int join_start = 1, int join_end = 1);
  void sketch_stroke_end(const Recti &view);
  bool sketch_erase_at(const Recti &view, Vec2 px);
  bool sketch_update(const Recti &view);
  void sketch_draw(const Recti &view);
  bool sketch_command(const std::vector<std::string> &t, const std::string &line);
  /* Task 0224 (sketch_canvas.cpp): the perspective guide as the camera, canvases in the scene, construction lines. */
  bool sketch_vanishing_point(const SceneCamera &cam, const Recti &view, Vec3 axis, Vec2 &out) const;
  void sketch_guide_from_camera(const Recti &view);
  bool sketch_solve_camera(const Recti &view, const SceneCamera &start, SceneCamera &best, float &worst) const;
  bool sketch_camera_from_guide(const Recti &view);
  bool sketch_stroke_px(const Recti &view, const SketchStroke &st, const SketchPoint &p, Vec2 &px) const;
  bool sketch_segment_px(const Recti &view, Vec3 a, Vec3 b, Vec2 &pa, Vec2 &pb) const;
  void sketch_stroke_segments(const Recti &view, const SketchStroke &st, std::vector<Vec2> &a, std::vector<Vec2> &b) const;
  bool sketch_plane_hit(const Recti &view, const SketchCanvas &c, Vec2 px, Vec2 &uv) const;
  void sketch_construction_lines(std::vector<SketchStroke> &made, float reach = 0.0f);
  void sketch_draw_canvas(const Recti &view);
  bool sketch_face_canvas(const Recti &view, int mx, int my, SketchCanvas &out);
  bool sketch_canvas_command(const std::vector<std::string> &t, const std::string &line);
  bool sketch_world_stroke_command(const std::vector<std::string> &t);  // (task 0228: sketchline, sketchcircle)
  int sketch_add_canvas(SketchCanvas c, bool activate = true);
  bool sketch_snap_to_guides(const Recti &view, Vec2 &a, Vec2 &b) const;
  float cam_yaw_before_[3] = {1e9f, 1e9f, 1e9f}, cam_pitch_before_[3] = {1e9f, 1e9f, 1e9f}, cam_fov_before_[3] = {1e9f, 1e9f, 1e9f};  // (the camera the guide last followed, per view kind: task 0233)
  /* Task 0225 (sketch_build.cpp): solids from the construction lines, 3-Sweep's way. */
  bool sketch_circle_of(const SketchStroke &st, SketchCircle &out) const;
  bool sketch_stroke_shown(const SketchStroke &st) const;
  std::vector<SketchSeg> sketch_segments() const;
  std::vector<SketchCircle> sketch_circles() const;
  GameObject *sketch_new_object(const std::string &name, Vec3 pos, Quat rot);
  bool sketch_build_box();
  bool sketch_build_cylinder();
  bool sketch_build_cone();
  bool sketch_build_sweep();
  bool sketch_build_face();
  bool sketch_build_pull();
  void sketch_build_frustum(Vec3 base, Vec3 n, float r0, float r1, float height);
  void sketch_build_mesh(const std::string &op, Mesh &m, Vec3 size, int segments);
  void sketch_sweep_mesh(const std::vector<Vec3> &path, const SketchCircle &c0, const SketchCircle &c1);
  bool sketch_build_command(const std::vector<std::string> &t);
  Vec3 last_op_size_{1, 1, 1};  // (the box's lengths; the cylinder's base radius, height and top radius)
  /* Task 0226 (sketch_refine.cpp): the drawing over the model. */
  void sketch_record_layer_view(SketchLayer &layer);
  float sketch_layer_fade(const SketchLayer &layer) const;
  bool sketch_layer_view();
  float sketch_px_per_metre(const SketchCanvas &c, Vec2 uv) const;
  void sketch_stroke_end_on_plane(const Recti &view, const SketchCanvas &canvas, int level, float mean_w, const SketchStroke &base);
  void sketch_snap_to_plane_guides(const SketchCanvas &c, std::vector<SketchStroke> &made, float reach) const;
  bool sketch_outline_from(size_t index, std::vector<SketchPoint> &chain) const;
  long sketch_face_on_canvas(const Mesh &m, const Mat4 &w, const SketchCanvas &c, Vec3 at) const;
  bool sketch_project();
  bool sketch_trace(bool as_curve);
  bool sketch_trace_curve(const std::vector<Vec3> &world, bool closed);
  bool sketch_trace_cut(GameObject &g, size_t face, const std::vector<Vec3> &world, bool closed);
  void sketch_draw_overlay(const Recti &view);
  bool sketch_ruler_from_edge(const Recti &view, int mx, int my);
  bool sketch_ellipse_from_face(const Recti &view, int mx, int my);
  bool sketch_refine_command(const std::vector<std::string> &t);
  bool sketch_lift();  // (task 0227's spike)
  research::LiftResult last_lift_;
  /* ---- Drawing tool: polyline, rectangle, circle, arc, polygon (draw_tool.cpp) ---- */
  struct DrawTool {
    bool active = false;
    int shape = 0;  // kDrawShapes
    std::vector<Vec3> pts;        // clicked points (world)
    std::vector<KnifePoint> snaps;  // what each one snapped to (a corner / an edge, or not)
    Vec3 plane_p, plane_n;
    bool has_plane = false;
    int face = -1;  // the face of the edited mesh the shape is drawn on (-1: the ground / free)
    Vec3 axis_u{1, 0, 0};  // the plane's first axis: along the face's longest edge or the object's X
    Vec3 guide_dir;        // the direction the last inference locked to (drawn as a guide)
    bool guide = false;
    bool bent = false;     // the plane turned mid-polyline (X / Y / Z): a 3D path, kept as wire edges
    bool curved = false;   // the first face's smooth patch isn't flat: points follow the surface, the shape is projected (task 0437)
  } draw_;
  /* Task 0437: how a shape on a curved surface is projected - along the view, or to the closest point (Tab while drawing,
   * drawproject view|closest). Not saved. */
  meshops::ProjectMode draw_project_ = meshops::ProjectMode::View;
  bool draw_try_projected(Mesh &m, const std::vector<Vec3> &pts, bool closed, const Mat4 &inv, std::string &what);
  /* Task 0438: the cleanup after a commit (meshops::cleanup_after_draw: weld, T-junctions, UV-safe merge) and the overlap
   * guard. Empty when the result stands; otherwise why the commit must be rolled back (faces would lie on top of each
   * other). The new vertices become the vertex selection. */
  std::string draw_tidy(Mesh &m, const Mesh &before, const std::vector<Vec3> &pts);
  /* Puts the mesh and the selections back as they were before a commit the guard refused. */
  void draw_roll_back(MeshPtr &mp, const MeshPtr &before, const std::vector<uint8_t> &vsel, const std::vector<uint8_t> &fsel, const std::string &why);
 public:
  std::string draw_project_hint() const;  // the hint line's Project part (task 0437; its Tab is the drawing tool's own key)
  /* Task 0266: Adjust Last outside Edit Mode's operators (editor/adjust_last.cpp) - an added primitive, a UV operator, a
   * Draw shape - run again from before with the panel's numbers, amending the same undo step. */
  struct ObjLastOp {
    std::string kind, what;  // "primitive" Cube | "uv" unwrap / smart / pack | "draw" Circle ...
    uint64_t obj = 0, serial = 0;
    float a = 0.0f, b = 0.0f;  // size or radius / margin / fillet; height or minor radius / angle limit
    int n = 0, m = 0;          // segments, subdivisions or sides; rings or ring segments
    bool flag = true;          // Pack's rotation
    MeshPtr before;            // the mesh before (UV, Draw)
    Mat4 before_xf;
    std::vector<uint8_t> mask;
    bool has_mask = false;
    std::vector<Vec3> draw_pts;
    std::vector<KnifePoint> draw_snaps;
    Vec3 draw_plane_p, draw_plane_n, draw_axis_u;
    bool draw_has_plane = false;
    int draw_face = -1, draw_shape = 0;
    const Mesh *result = nullptr;  // the mesh the operation left on the object, and its version: anything else there ends the panel
    uint64_t result_version = 0;
    /* A Blockout piece just made (round 479): a b c = the sizes the shape reads (width / radius, depth / head, height / sill), d e f =
     * a room's wall, floor, ceiling, op = its operation; the floor's middle and the way up, so a new height keeps the floor where it was. */
    float c = 0.0f, d = 0.0f, e = 0.0f, f = 0.0f;
    int op = 0;
    Vec3 base_p, base_up;
    bool turnable = false;  // a wedge, stairs or arch: the Turn row (round 496); `turn` the quarter turns asked since the piece was made, `turn_done` those applied
    int turn = 0, turn_done = 0;
    /* A window (round 498): F9 shows its Style and the numbers the style reads (a b c above are Width, Head, Sill). style -1: not a window. */
    int style = -1, panes_across = 3, panes_up = 3;
    float frame_width = 0.06f, frame_depth = 0.1f, arch_rise = 0.0f, sill_overhang = 0.04f;
    bool glass = true, sill_board = true;
    BlockoutPiece pre;  // a preset just made (round 500, n 7): its numbers - F9 edits this copy and puts it back on the piece
    /* A door (round 499): style is then BlockoutDoorStyle (-1: not a door or window), `opening` says which (1 door, 2 window); these are its leaf's numbers. */
    int opening = 0, hinge = 0, slide = 0;
    bool leaf = true, wings = false;
    float leaf_thickness = 0.04f, open_amount = 0.0f, drum_radius = 1.0f;
    /* Paste Pose (round 541, kind "pose"): `a` is the influence, `flag` Flipped, `m` Selected Only; the transforms of the bones
     * it can touch before the paste, put back before each re-run. */
    std::vector<std::pair<uint64_t, Transform>> pose_before;
    std::vector<PoseClipBone> pose_clip;  // the pose it pasted: a later Copy Pose does not change what F9 pastes again
  };
  bool obj_last_valid() const;
  const ObjLastOp &obj_last_for_test() const { return obj_last_; }
 private:
  ObjLastOp obj_last_;
  bool obj_last_open_ = true;
  Recti obj_last_rect_{};
  uint64_t obj_last_serial_now() const;
  void record_primitive_last(GameObject *g, const std::string &kind);
  void record_uv_last(uint64_t obj, const std::string &op, MeshPtr before, const std::vector<uint8_t> *mask);
  void record_draw_last(uint64_t obj, MeshPtr before, const Mat4 &before_xf);
  void record_pose_last(std::vector<std::pair<uint64_t, Transform>> before, std::vector<PoseClipBone> clip, float influence, bool flipped, bool selected_only);  // (round 541: Paste Pose's F9)
  void pose_last_rerun();
  void amend_last_step();
  void obj_last_note_result();
  void obj_last_end() { obj_last_ = ObjLastOp{}; }
  void obj_last_rerun();
  void blockout_last_rerun();  // (round 479: a Blockout piece just made)
  void draw_obj_last_panel(const Recti &view);
  /* Round 560 (task 0542): where an Adjust Last panel goes - the view's bottom left, never above the view's top - and
   * whether its rows scroll (they do when they are taller than the room left under the header: the caller runs them in a
   * begin_scroll on `body`). */
  struct AdjustPanelPlace {
    Recti r, body;
    bool scrolls = false;
  };
  AdjustPanelPlace adjust_panel_place(const Recti &view, int w, int head_h, int body_h);
  /* Plasticity's construction lines while drawing: X / Y / Z lay a guide along that axis (local
   * or global, as Snap Axes says) through the last point or the point under the mouse; Ctrl+click
   * on an edge lays one along the edge. A polyline point on a guide may leave the drawing plane. */
  void draw_axis_guide(const Recti &view, int axis);
  bool draw_edge_guide(const Recti &view, int mx, int my);
  bool draw_perp_snap_ = true;
  bool pp_individual_ = false;  // Push/Pull Each Face: every selected face along its own normal
  /* Follow, UModeler's way: a face picked first (face mode, no wire path from it), then the path's
   * edges (edge mode) and Follow again. The face is found again by where it is. */
  struct FollowPick {
    uint64_t obj = 0;
    Vec3 center, normal;
    bool active = false;
  } follow_pick_;  // Plasticity: snap onto an edge where the segment meets it square
  int draw_segments_ = 24, draw_sides_ = 6;
  int draw_rect_mode_ = 0;    // kRectModes: from a corner, from the centre, or 3 points (any angle)
  int draw_circle_mode_ = 0;  // kCircleModes: centre + radius, 2 points across, 3 points on it
  bool draw_uniform_ = false; // rectangles come out square
  bool draw_global_axes_ = false;  // snap axes: the world's (global) or the face's / object's own (local)
  /* Drawing in open space (Plasticity's construction plane, UModeler drawing off a face). */
  void draw_space_plane(Vec3 &p, Vec3 &n) const;  // off the mesh: the ground (guides do the rest)
  bool show_guides_ = true;   // construction lines (Scene::guides)
  size_t draw_points_needed() const;
  void draw_guide_line(const Recti &view, const GuideLine &gl, uint32_t color);
  void draw_guides(const Recti &view);
  size_t guides_from_selected_edges();
  struct DrawHit {
    bool ok = false;
    Vec3 world;
    const char *label = "";
    uint32_t color = 0;
    int face = -1;
    KnifePoint snap;
    bool on_space_plane = false;  // in open space, on the drawing plane
  };
  DrawHit draw_hit(const Recti &view, int mx, int my);
  /* A drawing tool's point on an origin (within 10 px, in the drawing plane; round 535): fills `h` and returns true. */
  bool draw_origin_hit(const Recti &view, int mx, int my, DrawHit &h);
  void draw_begin(int shape);
  bool draw_update(const Recti &view);
  void draw_preview(const Recti &view);
  std::vector<Vec3> draw_outline(Vec3 cursor, bool final_point, bool &closed) const;
  void draw_commit(const std::vector<Vec3> &outline, bool closed);
  void draw_add(Vec3 world, int face, int action);
  void draw_point(Vec3 world, const std::string &mode);
  bool origin_edit_ = false;
  std::vector<std::pair<uint64_t, MeshPtr>> origin_mesh_starts_;
  std::vector<std::pair<uint64_t, Mat4>> origin_child_starts_;
  void compensate_origin_drag();
  bool origin_snap_target(const Recti &view, int mx, int my, Vec3 &world, std::string &what);
  PushPullDrag pp_;
  float pp_last_distance_ = 0.0f;
  std::vector<uint8_t> vert_sel_, face_sel_;
  /* Edge select mode keeps edges themselves (Mesh::edge_key), as Blender does:
   * vert_sel_ then holds their ends. */
  std::unordered_set<uint64_t> edge_sel_;

  /* ---- game view ---- */
  RenderTarget game_rt_;
  Renderer3D game_r3d_;
  Recti game_rect_;
  /* The Game view's camera dropdown: its labels live here because the combo's popup reads them at the
   * end of the frame (ui::Context::combo), and which object each entry is. */
  std::vector<std::string> game_cam_names_;
  std::vector<const char *> game_cam_opts_;
  std::vector<GameObject *> game_cam_objs_;
  bool game_stats_overlay_ = false;

  /* ---- rendering (render_view.cpp) ---- */
  Environment env_;
  uint64_t env_key_ = 0;
  /* ---- baked lighting (lighting.cpp, task 0012) ---- */
  LightingData lighting_data_;
  Lightmapper baker_;
  bool baking_ = false;
  std::string bake_status_;
  double bake_start_ = 0;
  std::map<uint64_t, artist126::probes::LightVolumeBakeProof> linked_volumes_;
  std::map<uint64_t, artist126::probes::ReflectionCapture> linked_reflections_;
  std::map<uint64_t, artist126::probes::LightProbeGroupBake> linked_groups_;
  uint64_t bake_key_ = 0, lighting_gen_ = 0;
  std::weak_ptr<ProceduralTexture> lightmap_painted_world_;
  uint64_t lightmap_paint_version_ = 0, lightmap_paint_hash_ = 0;
  std::string lighting_dir() const;
  uint64_t lightmap_hash_of(const GameObject &g, const Mesh &m);
  uint64_t lightmap_scene_key(bool probe_capture = false);
  uint64_t lighting_key(bool probe_capture, bool persistent);
  bool lighting_out_of_date();
  /* Whether Realtime GI has live work to do (task 0017): not when a current bake holds every light that
   * bounces. `why` says which case it is, for the Lighting window. */
  bool live_gi_needed(std::string *why = nullptr);
  /* Task 0020: Manual lighting updates, the one-off Update Lighting, and the rough preview bake. */
  bool lighting_manual() const { return scene_->lighting.update_mode == 0; }
  bool lighting_frozen() const { return scene_->lighting.realtime_gi && lighting_manual() && !lighting_update_requested_; }
  void lighting_update();
  void lighting_update_step();
  bool lighting_update_requested_ = false;
  int lighting_update_frames_ = 0;
  void preview_step();
  const LightingData &shown_lighting() const { return !preview_data_.empty() ? preview_data_ : lighting_data_; }
  Lightmapper preview_baker_;
  LightingData preview_data_;
  bool preview_running_ = false;
  int preview_stage_ = 0, preview_samples_ = 0;
  uint64_t preview_key_ = 0;
  double preview_settle_ = 0;
  /* Headless runs (tests) don't wait for the scene to settle and bake a stage a frame; the stress section
   * asks for the editor's real 0.5 s and 8 ms. */
  bool preview_like_window_ = false;
  uint64_t scene_ident_ = 1;  // a new or opened scene gets a new one; undo and redo keep it (unlike Scene::serial)
  /* Manual (task 0020): the scene as of the last Update Lighting, to say when frozen GI is stale. */
  uint64_t frozen_key_ = 0;
  bool last_realtime_gi_ = false;
  uint64_t frozen_lighting_key();
  bool frozen_out_of_date();
  /* Per object: the mesh (not its place) a bake or preview lit, for Manual's "moved, not changed". */
  std::unordered_map<uint64_t, uint64_t> lm_mesh_baked_;
  uint64_t mesh_hash_of(const Mesh &m);
  uint64_t preview_view_key_ = 0, preview_scene_key_ = 0;  // lightmap_scene_key(), recomputed only when the scene changed
  void collect_bake_scene(std::vector<BakeObject> &objects, std::vector<BakeLight> &lights);
  int choose_bake_gpu();
  std::vector<int> choose_bake_gpus();  // (round 487: every ticked card when the bake is on the GPU; empty: the CPU)
  bool bake_one_card_ = false;  // (round 487, `lighting cards one`: the gather on the first ticked card only - a measuring setting, not saved, not in the scene's key)
  void lighting_cards_command(const std::string &word);
  uint64_t vgi_updates_ = 0;  // update_voxel_gi() calls (tests: no live work once baked)
  bool probe_quad_reuse_ = true;
  void attach_lightmap(const GameObject &g, const Mesh &m, DrawItem &it);
  bool lm_stale_live_ = false;  // set per collect_items: the bake is out of date and realtime GI takes over
  void load_lighting_data();
  void save_lighting_data();
  std::string lighting_saved_dir_;  // where lighting_data_ is on disk ("" = only in memory)
  uint64_t ood_key_ = 0;            // lighting_out_of_date(), recomputed only when this changes
  bool ood_ = false;
  std::unordered_map<uint64_t, uint64_t> lm_mesh_hash_;  // RenderMesh::serial -> lightmap_mesh_hash
  void bake_start(uint64_t probe_only = 0);
  void bake_cancel(bool discard = false);  // discard (round 412): a scene going or Clear Baked Data - nothing of the job lands, not even the probes it finished
  void bake_clear();
  void step_bake();
  void draw_lighting_window(const Recti &r);
  double settle_since_ = 0;  // Auto Generate: when the lighting last went out of date
  uint64_t settle_key_ = 0;
  void auto_generate_step();
  /* ---- realtime GI (voxel GI, task 0013) ---- */
  struct VoxelObject {
    uint64_t key = 0;
    std::vector<VoxelSpan> spans;
  };
  struct VoxelGIState {
    VoxelGrid grid;
    std::unordered_map<uint64_t, VoxelObject> objects;  // by GameObject id
    uint64_t assembled = 0;
    Rsm rsm;
    uint64_t rsm_key = 0;
    VoxelGIFrame frame;
    uint64_t voxelized = 0, assemblies = 0, rsm_renders = 0;  // counters for tests and stress
    RealtimeLightmaps rtlm;  // task 0016: Contribute GI objects' realtime lightmaps for this kind of view
    std::unique_ptr<VoxelGiGpu> gpu;  // task 0018: its gathers on the GPU (opened on first use)
  };
  /* The GPU for this kind of view's gathers, its grid / RSM / world up to date; null for the CPU. */
  VoxelGiGpu *gi_gpu(VoxelGIState &st);
  bool gi_gpu_failed_ = false;
  int gi_gpu_device_seen_ = 0;
  bool bake_sobol_ = true;       // round 465 (`lighting sampler sobol|random`): a texel's samples from Owen-scrambled Sobol - a comparison switch, not saved
  bool bake_variance_denoiser_ = true;  // round 466 (`lighting denoiser variance|atrous`): the filter guided by measured noise - a comparison switch, not saved
  bool bake_light_tree_ = true;  // round 464 (`lighting tree on|off`): emitters picked by a light tree - a comparison switch, not saved
  uint32_t bake_seed_ = 0;  // round 463 (`lighting seed <n>`): a measurement setting - not saved, not in the scene key; 0 the normal bake
  /* Round 484 (`lighting pick on|off|<rays>`): about how many Baked point and spot lights a texel keeps by chance - 8 the
   * normal bake, 0 every light at every texel; a measurement setting, not saved, not in the scene key. */
  float bake_pick_rays_ = 8.0f;
  void lighting_pick_command(const std::string &word);
  /* Round 486 (`lighting variancescale auto|on|off`, task 0462): how the next Generate Lighting's filter reads the
   * noise measured in the gathered light - BakeSettings::variance_scale, or -1 for the bake's own (auto). A comparison
   * switch: not saved, not in the scene's key. */
  int bake_variance_scale_ = -1;
  void lighting_variancescale_command(const std::string &word);
  int bake_gpu_ = -1;  // task 0018: the GPU Generate Lighting gathers on (Render > Device: GPU Compute), -1 the CPU
  std::string gi_gpu_name_;  // the device in use, for the Lighting window
  bool rtlm_busy_ = false;  // a realtime lightmap pass is still gathering
  void update_realtime_lightmaps();
  /* One per kind of view: the Scene view draws viewport meshes (and Edit Mode's cage), the Game view,
   * Camera Preview and renders draw render meshes; sharing one would rebuild both every frame. */
  VoxelGIState vgi_[2];
  int vgi_last_ = 0;
  const VoxelGIFrame *update_voxel_gi(const std::vector<DrawItem> &items, const LightingEnv &env, bool game);
  GiParams gi_params_for(const LightingSettings &ls, bool views) const;  // (views: the tier's ray cap applies)
  static bool voxel_gi_build(VoxelGIState &vgi, const std::vector<DrawItem> &items, const LightingEnv &env, int n, int rsm_res, bool gi_bounce, const GiParams &p, bool lighting_shown);  // (round 412)
  /* ---- probe volumes (lighting.cpp, task 0014) ---- */
  ProbeVolumeData probes_;
  ProbeFrame probe_frame_;
  std::vector<Vec3> probe_group_points(std::vector<std::pair<uint64_t, size_t>> *counts = nullptr);  // (round 455: every enabled, active Light Probe Group's probes, in the world)
  std::array<float, 3> probe_window_ = {1.0f, 1.0f, 1.0f};  // (round 455: main thread only; frames copy it)
  void update_probe_window();  // (round 455: probes_.sh_window from the Lighting settings; none for Unity's own probes)
  size_t probe_cursor_ = 0, probe_live_left_ = 0;
  /* ---- Round 412 (ADR 0106): Generate Lighting on a worker. The job carries the scene as collect_bake_scene copies
   * it, the probes' box, the Light Volumes' grids and the Reflection Probes' places gathered on the main thread when
   * the bake starts; the worker bakes the lightmaps (baker_), the probe volume, the volumes and the probes' faces in
   * that order, publishing its status; step_bake lands the results as one change when it is done. ---- */
  struct BakeJob {
    std::vector<BakeObject> objects;
    std::vector<BakeLight> lights;
    Environment env;
    WorldTextureSnapshot world_texture;
    BakeSettings settings;
    int gpu = -1;
    uint64_t key = 0;
    /* The probe volume (task 0014). */
    bool probe_box_ok = false;
    AABB probe_box;
    std::vector<std::pair<uint64_t, size_t>> group_counts;
    std::map<uint64_t, artist126::probes::ReflectionCaptureStart> capture_starts;
    std::map<uint64_t, artist126::probes::ReflectionCapture> captures;
    std::map<uint64_t, artist126::probes::LightVolumeBakeStart> volume_starts;
    std::map<uint64_t, artist126::probes::LightVolumeBakeProof> volume_proofs;
    std::vector<ProbeSH> group_samples;
    std::vector<Vec3> group_points;  // (round 455: the Light Probe Groups' probes in the world: bake there instead of a grid)
    float probe_min_spacing = 1.0f, probe_max_spacing = 4.0f, indirect_intensity = 1.0f;
    int indirect_samples = 512, bounces = 2;
    /* The Light Volumes (round 398), each with its grid placed here. */
    struct Volume {
      uint64_t id = 0;
      std::string name;
      int res[3] = {0, 0, 0};
      std::vector<Vec3> positions;
      Quat rotation;
    };
    std::vector<Volume> volumes;
    std::set<uint64_t> volume_ids;  // (every volume with Bake in Blendity on: the others' Blendity bakes go when this lands)
    /* The Reflection Probes (round 401). */
    struct Probe {
      uint64_t id = 0;
      std::string name;
      Vec3 eye;
      int size = 128;
      float near_clip = 0.3f, far_clip = 1000.0f;
    };
    uint64_t probe_only = 0;
    std::vector<Probe> probes;
    int probe_samples = 16;
    /* The results (the main thread's, after `done`); the worker writes them to `save_dir` (the scene's lighting folder
     * when the bake started) so the frame that lands them doesn't write files - `saved` when it did. */
    std::string save_dir, saved_tmp;  // (written into <save_dir>.baking, moved over when it lands)
    bool saved = false, discard = false;
    uint64_t scene_ident = 0;  // (the scene it started in: another one's objects never get its results)
    LightingData lighting;
    ProbeVolumeData probe_volume;
    size_t probes_valid = 0;
    std::map<uint64_t, LightVolumeSH> volume_bakes;
    std::map<uint64_t, ReflectionProbeBake> probe_bakes;
    std::map<uint64_t, TexturePtr> probe_maps;  // (round 428: each bake's map with its prefiltered levels, made on the worker)
    /* What the tray and the Lighting window read while it runs. */
    std::atomic<int> phase{0};  // 0 the lightmaps, 1 the probe volume, 2 the volumes, 3 the reflection probes, 4 done, 5 the pages going to the card, 6 saving
    double phase_ms[5] = {-1, -1, -1, -1, -1};  // (round 421: the lightmaps, the probes, the Light Volumes, the reflection probes, saving; -1 not reached)
    double lightmap_finish_ms = 0;         // (the lightmaps' filter and dilation, inside phase 0)
    size_t lightmap_texels = 0;
    std::vector<uint64_t> mesh_hashes;  // (round 422: lightmap_mesh_hash of each of `objects`, on the worker - not in the landing frame)
    std::string lightmap_denoiser;      // (round 423)
    uint64_t lightmap_rays = 0;
    uint64_t lightmap_pick_texels = 0, lightmap_chance_kept = 0, lightmap_chance_dropped = 0;  // (round 484)
    float pick_rays = 8.0f;  // (round 484: what `lighting pick` was when the bake started; 0: off)
    size_t lightmap_gpu_texels = 0;
    std::string lightmap_gpu_cards;  // (round 487: Lightmapper::gpu_cards)
    std::atomic<float> progress{0.0f};
    std::atomic<bool> done{false}, cancel{false};
    std::mutex mutex;
    std::string status;
    double ms = 0.0;
    std::thread thread;
    ~BakeJob() {
      cancel.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<BakeJob> bake_job_;
  void bake_job_run(BakeJob &j);   // (the worker)
  void bake_job_land(BakeJob &j);  // (the main thread: the results into the scene, saved)
  bool bake_pages_ready(BakeJob &j);  // (round 508, ADR 0140: a finished bake's pages sent to the card before it lands)
  /* Round 421: the last Generate Lighting's phases (ms): the lightmaps, the probes, the Light Volumes, the reflection
   * probes, saving, and the frame that landed it; the lightmaps' texels, rays and GPU share. */
  struct BakeTimes {
    double phase_ms[5] = {0, 0, 0, 0, 0}, finish_ms = 0, land_ms = 0, total_ms = 0;
    double land_move_ms = 0, land_save_ms = 0;  // (round 507: the landing frame's file moves, and save_lighting_data's)
    size_t texels = 0, gpu_texels = 0;
    uint64_t rays = 0;
    std::string gpu_cards;  // (round 487: the cards that gathered, with their shares)
    uint64_t pick_texels = 0, chance_kept = 0, chance_dropped = 0;  // (round 484: light picking, counted - Lightmapper::pick_texels)
  };
  BakeTimes last_bake_times_;
  double land_move_ms_ = 0, land_save_ms_ = 0;  // (round 507: this landing's parts, read by its timer)
  /* Round 507 (lighting.cpp): a windowed bake's files moved into the scene's lighting folder on a job of their own. */
  struct LightingMove {
    std::future<bool> moved;
    std::string dir;
  };
  std::unique_ptr<LightingMove> lighting_move_;
  static bool move_baked_files(const std::string &save_dir, const std::string &tmp, bool drop_probes);
  void land_baked_files(const std::string &save_dir, bool moved);
  void lighting_move_poll(bool wait);
 public:
  bool lighting_moving_for_test() const { return lighting_move_ != nullptr; }
 private:
  double last_bake_start_ms_ = 0;  // (round 422: the frame that starts Generate Lighting)
 public:
  const BakeTimes &last_bake_times_for_test() const { return last_bake_times_; }
  const std::string &bake_status_for_test() const { return bake_status_; }  // (round 487: the Lighting window's line under the buttons)
 private:
  void bake_gather_volumes(BakeJob &j);
  void bake_gather_reflection_probes(BakeJob &j);
  void bake_volumes_on_worker(BakeJob &j);
  void apply_unity_bake_settings(const std::vector<UnityDoc> &docs, std::vector<std::string> &notes);  // (round 421)
  void bake_reflection_probes_on_worker(BakeJob &j);
  /* Round 412: Bake Textures on a worker (editor.cpp): the mesh copied bare, the materials copied and resolved, the
   * images written by the worker, the material and the UVs landed by texbake_poll when the mesh is still the one baked. */
  struct TexBakeJob {
    uint64_t notice_id = 0;
    uint64_t obj = 0, mesh_uid = 0, version = 0, deform_version = 0;
    uint64_t section = 0;
    std::vector<std::pair<uint64_t, uint64_t>> remaining;
    std::shared_ptr<Mesh> input;
    Mat4 model;
    std::vector<MaterialPtr> materials;
    TextureBakeSettings settings;
    std::string name, rel, abs;
    TextureBakeResult result;
    std::string why;
    bool ok = false;
    std::atomic<float> progress{0.0f};
    std::atomic<bool> done{false}, cancel{false};
    std::thread thread;
    ~TexBakeJob() {
      cancel.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<TexBakeJob> texbake_job_;
  /* ---- Round 413 (ADR 0107): geometry and files on workers. A mesh operator (Subdivide, DynaMesh) runs on a copy and
   * lands as one step when the mesh is still the one it started from; a slow modifier stack is evaluated on a standalone
   * copy of its object (GameObject::slow_eval_hook) and adopted; a save serializes a clone of the scene; an open parses
   * on a worker and swaps in one frame; an import reads the file on a worker; an export writes on one. ---- */
  struct MeshOpJob {
    uint64_t notice_id = 0;
    NoticeRef origin;
    uint64_t obj = 0, mesh_uid = 0, version = 0, deform_version = 0;
    std::shared_ptr<Mesh> input, result;
    std::string label, why;
    std::function<bool(Mesh &, std::string &)> op;
    std::function<void(GameObject &)> landed;
    bool ok = false;
    std::atomic<bool> done{false}, cancel{false};
    std::thread thread;
    ~MeshOpJob() {
      cancel.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<MeshOpJob> mesh_job_;
  bool mesh_job_start(GameObject &g, const std::string &label, std::function<bool(Mesh &, std::string &)> op, std::function<void(GameObject &)> landed = {});
  void mesh_job_poll();
  struct EvalJob {
    uint64_t obj = 0, key = 0;
    int kind = 0;
    std::string name;
    std::unique_ptr<GameObject> copy;
    std::atomic<bool> done{false};
    std::thread thread;
    ~EvalJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::vector<std::unique_ptr<EvalJob>> eval_jobs_;
  void eval_jobs_poll();
  void eval_jobs_wait(uint64_t obj = 0);  // (the running evaluations of `obj` - 0 all - joined and adopted: a caller that needs the mesh now)
  struct ShotJob {  // (round 418: a screenshot's PNG encoded and written on a worker; the tray shows it)
    std::vector<uint32_t> pixels;
    int w = 0, h = 0;
    std::string path;
    bool ok = false;
    std::atomic<bool> done{false};
    std::thread thread;
    ~ShotJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<ShotJob> shot_job_;
  void shot_job_start(const std::string &path, std::vector<uint32_t> pixels, int w, int h);
  void shot_job_poll();
  struct SaveJob {
    std::unique_ptr<LightingData> link_light;
    std::map<uint64_t, LightVolumeSH> link_volumes;
    uint64_t link_generation=0, identity=0;
    std::unordered_set<uint64_t> renamed;
    void inherit_name(const Scene &source, const Scene &copy) {
      if (renamed.count(source.serial)) renamed.insert(copy.serial);
    }
    std::unique_ptr<Scene> clone;
    std::string path, previous_path, previous_name;
    bool save_as = false;
    bool ok = false;
    std::atomic<bool> done{false};
    std::thread thread;
    ~SaveJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<SaveJob> save_job_;
  void save_job_start(std::string target, std::string name);
  std::string save_progress_label() const;
  void save_job_poll();
  void save_job_wait();
  void save_landed(const std::string &path);
  struct OpenJob {
    std::string path, err;
    std::unique_ptr<Scene> scene;
    std::atomic<bool> done{false};
    std::thread thread;
    ~OpenJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<OpenJob> open_job_;
  void open_job_poll();
  bool open_scene_landed(const std::string &path, std::unique_ptr<Scene> s, bool shared = false);
  struct ImportJob {
    std::string path;
    bool copy_into_assets = false, preview = false, ok = false;
    bool prepare = false;  // (round 422: the file copies made on the worker)
    int shading = -1;  // (-1: as dropped; else the shading word's index)
    double started = 0.0;
    ImportResult result;
    ImportFiles files;  // (round 422: copied on the worker when the import needs no dialog)
    std::atomic<bool> done{false};
    std::thread thread;
    ~ImportJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<ImportJob> import_job_;
  bool import_job_start(const std::string &path, bool copy_into_assets, bool preview, int shading);
  void import_job_poll();
  struct SourceImportStage {
    std::string project, directory;
    struct Texture { std::string path, staged, id; };
    std::vector<Texture> textures;
    std::vector<std::string> files;
    SourceImportStage() = default;
    SourceImportStage(const SourceImportStage &) = delete;
    SourceImportStage &operator=(const SourceImportStage &) = delete;
    ~SourceImportStage();
    bool open(std::string &error);
    std::string next_file();
  };
  struct SourcePicker {
    SourceContent content;
    std::string project;
    uint64_t scene_serial = 0;
    std::vector<SourceEntry> entries;
    std::vector<std::string> roots, diagnostics;
    std::string primary_text, root_text;
    int selected = -1;
    bool ready = false;
    ImportResult result;
  } source_picker_;
  struct SourcePickerJob {
    enum Kind { Choose, AddRoot, Read, Prepare } kind;
    SourceContent content;
    std::string path, selected_path, error;
    std::vector<SourceEntry> entries;
    SourceEntry selected;
    ImportResult result;
    SourceImportStage stage;
    bool ok = false;
    bool discarded = false;
    std::atomic<bool> done{false};
    std::thread thread;
    ~SourcePickerJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<SourcePickerJob> source_picker_job_;
  void source_import_dialog();
  void draw_source_import_dialog(const std::function<void()> &close);
  void source_picker_start(SourcePickerJob::Kind kind, const std::string &path);
  void source_picker_poll();
  void source_picker_cancel();
  static bool stage_source_import_files(ImportResult &r, SourceImportStage &stage, std::string &error);
  bool publish_source_import_files(const SourceEntry &entry, const ImportResult &r, SourceImportStage &stage,
                                   ImportFiles &out, std::string &error);
  void import_landed(ImportJob &j);
  bool begin_import_preview_with(const std::string &path, bool copy_into_assets, ImportResult &r);
  struct FileExportJob {
    std::string path, err;
    std::vector<ExportItem> items;
    ExportOptions options;
    std::vector<std::shared_ptr<Mesh>> keep;
    std::vector<std::shared_ptr<const Mesh>> held;
    std::vector<std::string> forget;  // (the texture cache's entries the baked images replace: forgotten when it lands)
    bool ok = false;
    std::atomic<bool> done{false};
    std::thread thread;
    ~FileExportJob() {
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<FileExportJob> file_export_job_;
  void file_export_poll();
  void export_landed(FileExportJob &j);
  /* Round 412: a material as a worker reads it - a copy, its textures (a surface's whole images, never the views'
   * stand-in) resolved here and frozen. */
  static MaterialPtr snapshot_material(const MaterialPtr &m);
  std::vector<std::shared_ptr<const Mesh>> *collect_hold_ = nullptr;  // (set by render_snapshot: the outline shells collect_items draws are held here)
  void texbake_poll();
  void texbake_cancel();
  /* Round 398 (light_volume_bake_ui.cpp): VRC Light Volumes baked by Generate Lighting after its probes - each volume
   * with Bake in Blendity on, its voxel grid as probes, in slices; the results by object id, saved beside the lightmaps. */
  std::map<uint64_t, LightVolumeSH> light_volume_bakes_;
  /* Round 401: the reflection probes' bakes (Unity's read back or Blendity's), their equirect maps for the renderers (made
   * once per bake), the file beside the lightmaps. */
  std::vector<uint64_t> planar_ids_;
  PlanarStats planar_stats_[2];
  void draw_reflection_settings(GameObject &g, ReflectionProbeComponent &probe, ui::Layout &lay);
  std::map<uint64_t, ReflectionProbeBake> reflection_probe_bakes_;
  std::map<uint64_t, std::pair<const ReflectionProbeBake *, TexturePtr>> reflection_probe_maps_;
  bool reflection_probe_bakes_dirty_ = false;
  uint64_t reflection_probe_gen_ = 1;
  std::vector<RenderProbe> render_reflection_probes();
  /* Round 401: Generate Lighting's last phase - each Reflection Probe's six faces rendered by the path tracer from its
   * position (the bake's meshes and lights, the world), in slices like the texels. */
  void load_reflection_probe_bakes(const std::string &dir);
  void save_reflection_probe_bakes(const std::string &dir);
  void draw_reflection_probes();
  uint64_t lv_bake_gen_ = 1;                   // (Live Link sends a volume's bake again when this moves)
  void livelink_light_volume_bakes_changed() { lv_bake_gen_++, light_volume_bakes_dirty_ = true; }
  /* Round 443 (task 0419, light_volume_bake_ui.cpp): the baked volumes the views sample (null when off or none). */
  LightVolumeFrame lv_frame_;
  std::map<uint64_t, std::shared_ptr<const LightVolumeSH>> lv_shared_;  // (the bakes' copies in Blendity's axes, made once per bake)
  uint64_t lv_shared_gen_ = 0;
  const LightVolumeFrame *light_volume_frame();
  bool light_volume_bakes_dirty_ = false;  // (saved with the scene since it last changed)
  void load_light_volume_bakes(const std::string &dir);
  void save_light_volume_bakes(const std::string &dir);
  uint64_t probe_box_key_ = 0;               // probe_volume_box(), remembered while the scene is unchanged
  AABB probe_box_;
  bool probe_box_ok_ = false;
  uint64_t probe_live_key_ = 0, probe_live_gen_ = 0, probe_layout_key_ = 0;
  bool probe_live_ready_ = false;
  bool probe_volume_box(AABB &out);
  void update_probes_live();
  /* The sun's shadow map, kept while its casters and the light are unchanged. Two entries: the Scene
   * view and the Game view collect different meshes (the Edit cage, the evaluated mesh), so views drawn
   * in turn would otherwise evict each other every frame. */
  struct ShadowEntry {
    uint64_t key = 0, used = 0;
    ShadowMap map;
  };
  ShadowEntry shadow_cache_[2];
  uint64_t shadow_clock_ = 0;
  /* Cached shadows (task 0050; Unity's cached shadow maps): the casters that haven't changed for a second, in a map
   * of their own; while something is dragged only it is drawn over a copy of that map. The frame is snapped so small
   * moves keep it. */
  struct ShadowLayer {
    uint64_t key = 0, used = 0;
    ShadowMap map;
  } shadow_static_[2];  // (two, as the maps: the Scene and Game views' still sets can differ)
  struct CasterMotion {
    uint64_t key = 0;
    double changed = -1e30;  // when its placement last changed (the views' meshes of one object can differ: not those)
  };
  std::unordered_map<uint64_t, CasterMotion> caster_motion_;
  uint64_t shadow_layer_renders_ = 0;  // the static layer drawn again (stress and tests)
  /* A view's finished picture (and, for the Scene view, the planes picking reads stay in scene_rt_),
   * reused while nothing it shows has changed (ADR 0009). */
  struct ViewCache {
    uint64_t key = 0;
    Image img;
    int card_slot = -1;      // task 0193: the card holds the picture (img is the transparent hole over it): which slot,
    uint64_t card_gen = 0;   // and its drawing then
  };
  ViewCache scene_cache_, game_cache_, draw_cache_;  // (draw_cache_: the Draw tab's picture, task 0233)
  /* Task 0193 (ADR 0061): the window drawing now is presented by the card. Its views drawn there stay there: the
   * canvas is left transparent over them (card_views_ says where each goes) and present_window shows the frame - the
   * views' pictures, the canvas over them. card_off_: its present failed, the system presents it from now on. Per
   * window (swapped with the window's state). */
  bool card_present_ = false, card_off_ = false, card_present_pref_ = true, card_present_for_test_ = false;
  bool card_ui_stale_ = false;  // task 0198: the system presented while the card kept its UI image: all of it next time
  int card_win_ = -1;
  std::string card_reason_;
  std::vector<gpu::Raster::PresentView> card_views_, card_views_shown_;
  uint64_t gpu_slot_gen_[gpu::Raster::kSlots] = {};  // each slot's pictures drawn (a cached view knows it's still there)
  uint64_t card_frames_ = 0;
  void begin_card_frame();
  bool card_view_at(const RenderTarget &rt, int &x, int &y) const;
  void card_present_failed(const std::string &why);
  void card_forget_windows();
  bool card_attach(gpu::Raster &g);
  void card_detach();
  void card_retry();
  bool card_picture_kept(const ViewCache &c) const;
  std::vector<uint32_t> window_pixels();
  bool view_cache_show(ViewCache &c, const Recti &r);  // its last picture whatever the key (a held view, task 0103)
  uint64_t cam_preview_key_ = 0;
  uint64_t cam_preview_of_ = 0;  // the camera its picture is of (a held one must be the same camera's: task 0103)
  bool cache_verify_ = std::getenv("BLENDITY_RENDER_CACHE_VERIFY") != nullptr;
  FrameProfile prof_, prof_last_, prof_total_;
  uint64_t frame_scene_hash(uint64_t *scene_hash = nullptr);
  uint64_t scene_view_key(const Recti &view);
  uint64_t raster_opt_key() const;
  bool view_cache_hit(ViewCache &c, uint64_t key, const Recti &r);
  void view_cache_store(ViewCache &c, uint64_t key, const Recti &r);
  bool view_cache_verify(const ViewCache &c, const Recti &r, const char *what);
  /* GPU render devices the user unticked (names; machine-specific, kept in the prefs). */
  std::set<std::string> render_devices_off_;
  std::vector<int> enabled_gpus() const;
  PTSettings make_pt_settings(const RenderSettings &rs) const;
  PathTracer final_pt_;
  Image render_img_;
  /* ---- Round 412 (ADR 0106): a final render off the main thread (render_view.cpp). The job owns the snapshot the
   * picture is made from - the draw items with their meshes held (copy-on-write: an edit meanwhile writes through a
   * copy), the materials copied and resolved, the lights, the world, the shadow map and the realtime lightmaps copied -
   * and points at the lightmaps, the probes and the GI grid, which the main thread leaves alone while a job holds them
   * (render_job_holds_lighting / _gi). The worker publishes its picture, status and stats under `mutex`. ---- */
  std::string mansion_reference_id_;
  uint64_t reference_serial_ = 0;
  std::string completed_reference_;
  struct RenderJob {
    std::string reference_snapshot;
    std::vector<DrawItem> items;
    std::vector<SplatDraw> splats;  // (round 532: the point clouds, their arrays held - drawn by the worker's rasterizer)
    std::vector<std::shared_ptr<const Mesh>> meshes;
    std::vector<std::shared_ptr<std::vector<MaterialPtr>>> material_lists;
    std::unordered_map<uint64_t, std::shared_ptr<RenderMesh>> snapped;  // (a filter's vertex snapping: the copies the tracer reads)
    LightingEnv env;
    Environment environment;
    WorldTextureSnapshot world_texture;
    ShadowMap shadow;  // (rendered by the worker from the casters below - the views' cache keeps its own)
    std::vector<uint32_t> shadow_casters;
    Vec3 shadow_dir;
    AABB shadow_frame;
    int shadow_res = 0;
    RealtimeLightmaps::Published rtlm;
    ProbeFrame probe_frame;
    LightVolumeFrame light_volumes;  // (round 443: a copy of the views' frame - the volumes' voxels are shared)
    /* Realtime GI for the render: its grid, voxels and RSM built by the worker into a state of the job's own. */
    VoxelGIState gi_state;
    bool want_gi = false, gi_bounce = false, gi_lighting_shown = false;
    int gi_n = 64, gi_rsm_res = 32;
    GiParams gi_params;
    bool holds_lighting = false;
    Mat4 view, proj, proj_filtered;  // (proj_filtered: a filtered camera's own, and the traced picture's)
    Vec3 eye, forward{0, 0, 1};
    int w = 0, h = 0, aa = 1;
    bool preview = false, transparent = false, traced = false, denoise = false;
    float far_distance = 1000.0f, play_time = 0.0f;
    PanoramicParams pano;  // (round 538: a panoramic camera's rasterized render - type 0 otherwise; drawn from cube faces at w x h)
    float near_clip = 0.3f;
    /* The rasterizer's. */
    RasterOptions opt;
    int clear_mode = 0;  // 0 the world, 1 a solid colour
    uint32_t clear_color = 0;
    bool dof = false;
    DofParams dof_params;
    FilterStack filters;
    bool filtered = false, boxed = false, scaled = false;
    int iw = 0, ih = 0;
    Recti dst;
    /* The path tracer's. */
    PTSettings ps;
    PTLens lens;
    int tw = 0, th = 0, target = 1;
    /* Published by the worker under `mutex`: the picture (swapped in whole), its serial, the status line, the samples,
     * the stats and the device strings the Profiler and the Render window show. */
    std::mutex mutex;
    Image img, back, small;
    uint64_t img_serial = 0;
    std::string status, gpu_error, gpu_note, device;
    int samples = 0;
    PTStats stats;
    bool gpu_adopted = false;
    /* The finished render's (read after `done`). */
    std::vector<float> linear, alpha;
    double ms = 0.0, build_ms = 0.0;
    size_t tris = 0;
    std::atomic<bool> done{false}, stop{false};
    std::atomic<int> phase{0};  // 0 building the scene, 1 drawing or sampling, 2 denoising, 3 done
    std::thread thread;
    ~RenderJob() {
      stop.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::unique_ptr<RenderJob> render_job_;
  // Captured at snapshot time. The scene camera and settings may change before this picture arrives.
  std::string render_source_, last_completed_render_;
  bool render_partial_ = false;
  static void render_size(const RenderSettings &rs, const Camera *cam, bool preview, int &w, int &h);
  static std::string render_source_name(const GameObject *owner);
  float render_progress();  // negative when the job has no measurable fraction
  uint64_t render_img_serial_ = 0;  // (the published picture render_img_ holds)
  int render_shadow_res_ = 0;        // (the last F12's shadow map resolution; a test's)
  void snapshot_reference(RenderJob &job, const GameObject &owner, const Camera &camera);
  std::string completed_reference(const RenderJob &job) const;
  std::unique_ptr<RenderJob> render_snapshot(bool preview, bool traced, int w, int h, const Mat4 &v, const Mat4 &p, Vec3 eye, GameObject *owner, Camera *cam);
  void render_job_start(std::unique_ptr<RenderJob> job);
  void render_job_poll();    // (each frame: the worker's picture and status taken; its end landed)
  void render_job_finish();  // (the worker done: the picture, the light and the alpha taken, said)
  bool render_job_wait(const char *why);  // a running job stopped and waited for, its picture landed; true when there was one
  void render_job_stop();                 // the job told to stop; rendering_ off; its last picture lands when it has resolved it
  static void raster_picture(RenderJob &j);  // (the worker's: the rasterized picture, as render_deferred drew it)
  static void trace_picture(RenderJob &j, PathTracer &pt);  // (the worker's: the scene built, the samples, the denoise)
  static void trace_resolve(RenderJob &j, PathTracer &pt, bool finished, Image &out);
  static void trace_alpha(RenderJob &j, PathTracer &pt, const std::vector<float> &lin, Image &out, bool keep);
  static void trace_publish(RenderJob &j, PathTracer &pt, int done, double seconds, bool finished, Image *picture);
  bool render_job_holds_lighting() const { return render_job_ && render_job_->holds_lighting && !render_job_->done.load(std::memory_order_acquire); }
  PTStats render_stats();          // (the Profiler: the worker's published copy while it renders)
  int render_samples();            // (the Render window's bar and the tray)
  std::string render_gpu_error();  // (the Render window's warnings)
  std::string render_gpu_note();
  /* Round 412: whether jobs run on workers in a headless editor. A test's editor keeps the old one-frame behaviour (a
   * render or a bake lands in the frame that started it) unless it asks; the app's headless runner and the stress rows
   * ask, so they measure what the windowed editor does. */
  bool jobs_async() const { return !headless_ || async_jobs_; }
  bool async_jobs_ = false;
  /* A path-traced picture's depth and id planes and its FilterFrame, from the tracer's first hits
   * (ADR 0016): the depth is re-expressed as the rasterizer's z / w, so every pass reads it alike. */
  FilterFrame trace_filter_frame(PathTracer &pt, RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, Vec3 forward, const Camera *cam);
  bool rendering_ = false, render_has_result_ = false;
  bool render_preview_ = false;  // the current / last render is a preview
  uint64_t live_preview_hash_ = 0;
  double live_preview_time_ = -100;
  Image cam_preview_img_;
  RenderTarget cam_preview_rt_;
  ImportPreview ipv_;  // (task 0152)
  std::vector<std::pair<std::string, bool>> ipv_queue_;  // files dropped while a preview is open, each with copy_into_assets
  bool ipv_force_ = false;
  Image ipv_img_;
  RenderTarget ipv_rt_;
  Renderer3D ipv_r3d_;
  bool import_preview_pref_ = true;  // Preferences > Import: the preview before importing; the shading it opens with
  int import_shading_pref_ = 0;
  /* Camera filters: the internal-resolution image and target (render_camera); the Scene view
   * shows the main camera's filters when scene_filters_ is on. */
  FilterTarget scene_ft_, game_ft_, preview_ft_, render_ft_;  // one per view that can be filtered
  /* Viewport Resolution Scale (task 0050): the views' 3D drawn this much smaller and scaled up (1 = full size). */
  FilterTarget scene_vs_, game_vs_, preview_vs_;
  void render_scaled(Renderer3D &r3d, RenderTarget &rt, FilterTarget &vs, const Mat4 &v, const Mat4 &p,
                     const std::function<void(RenderTarget &)> &draw, const GameObject *filter_owner = nullptr, bool fill = false,
                     bool planes = true, bool full_size = false);  // planes: depth and ids at full size too (for picking)
  int scene_planes_slot_ = -1;  // (task 0204: the card's slot holding the Scene view's depth and ids not yet copied back)
  int scene_planes_w_ = 0, scene_planes_h_ = 0;  // (the size they were drawn at)
  void ensure_scene_planes();   // (task 0204: those planes into scene_rt_ before the CPU reads them)
  bool planes_wanted_ = true;  // (render_scaled's `planes` while it draws: a filter stack's upscale follows it too)
  bool planes_always_ = false;  // tests: every view copies its planes, as before task 0092
  /* Task 0096 (ADR 0036): the views' deferred 3D on the GPU (gpu_views.cpp). One device for every view, each view its
   * own slot of targets; the meshes kept on the card while they're drawn. */
  struct GpuMesh {
    std::vector<std::array<uint32_t, 3>> parts;  // task 0101: per material slot, its triangles' (slot, first index, count)
    int id = -1;
    uint64_t serial = 0;
    uint32_t vertices = 0, indices = 0;
    bool tangents = false;  // (round 337) sent with tangents: Mesh::render_mesh_tangents adds them in place, the serial kept
    uint64_t used = 0;  // the gpu_calls_ count it was last drawn at
    uint64_t bytes = 0;
    float uv_stretch = -1.0f;     // task 0196: its UVs' most stretch (live_close_up_of), -1 not measured
    uint64_t stretch_serial = 0;  // the mesh it was measured on
    /* Round 415: the triangles of its see-through slots, listed once per (mesh serial, which slots are see-through), so a
     * frame transforms and sorts only those instead of walking every triangle of a mesh with one glass slot. */
    std::vector<uint32_t> see_prims;
    uint64_t see_serial = 0, see_mask = 0;
    uint32_t see_slots = 1;  // its material slots (the triangles' highest slot + 1), counted once per serial
    uint64_t see_frame = 0;  // the call the list was made or used in (a second item of the mesh with other slots walks every triangle that frame)
    bool see_mask_valid = false;  // see_prims lists see_mask's slots (a mesh whose 64 slots are all see-through has the mask ~0: no sentinel)
    bool see_listed = false;
    uint64_t queued_at = 0;  // round 458: the frame (hash_frame_) that left it waiting for the card's upload budget
  };
  /* Round 458 (ADR 0115's pattern): a view slot's instance array kept while what raster_instance reads holds still -
   * the items' fields, their materials' versions, the textures' generation, the shade mode - and the card ids it holds
   * (meshes, material textures) answer as they did: re-asked on every kept frame, which also keeps them from being let
   * go. Frames with a baked (lightmap, probe, Light Volume), see-through, volume, highlighted, vertex-coloured or
   * live-procedural item gather as before. */
  struct InstanceKeep {
    const gpu::Raster *card = nullptr;
    bool valid = false;
    uint64_t key = 0;
    std::vector<gpu::RasterInstance> inst;
    std::vector<std::pair<const RenderMesh *, int>> meshes;
    std::vector<std::pair<std::weak_ptr<const Texture>, int>> textures;
    std::string approx;
    uint64_t approximated = 0;
    bool toon_maps = false;
  };
  InstanceKeep instance_keep_[gpu::Raster::kSlots];
  /* Round 471 (ADR 0125): the same array kept by item, for the frames the whole array can't be kept for - a baked or
   * see-through scene, or one object moving in a still world (a posed avatar). A row is an item's instances in the last
   * frame's array and its see-through triangles; an item whose words (instance_item_sum: placement, mesh serial,
   * materials' versions, lightmap pages) and mesh id are the row's takes a copy instead of raster_instance and the
   * baked path. The texture ids inside a copy are not asked again: a texture let go bumps card_ids_gen_ (the rows are
   * dropped). Periodic rebuilds mark resources as drawn: opaque rows use their position in the gather, and rows with
   * see-through jobs refresh together (ADR 0160). Items that are per-frame (a highlight, vertex colours, a volume, a
   * live texture, an axis material, a texture still waiting) are made again every frame. */
  struct InstanceRows {
    struct Row {
      uint64_t key = 0;      // the item's words and its mesh's card id
      uint64_t see_key = 0;  // its see-through job: the view's matrix times its own, its culling, its fog side
      uint32_t first = 0, count = 0;          // its instances in `inst`
      uint32_t see_first = 0, see_count = 0;  // its see-through triangles in `see`
      uint32_t dep_first = 0, dep_count = 0;  // the material textures its instances hold, in `deps`
      bool keep = false, has_see = false;
      uint64_t approximated = 0;  // what it noted for the view (round 414): its approximated materials, counted each
      std::string approx, caps;   // ... their notes, and its capped textures' (those count once a frame, whatever the rows)
    };
    struct SeeRel {  // a see-through triangle of a row; `inst` counted from the row's first instance
      float key;
      uint32_t inst, prim;
    };
    struct SeeSource {  // identity only, never dereferenced after packing
      uintptr_t mesh = 0;
      uint64_t serial = 0;
    };
    const gpu::Raster *card = nullptr;
    bool valid = false;
    uint64_t global = 0, ids_gen = 0;  // what every row shares; the ids' generation
    uint64_t last_gather_call = 0;     // gpu_calls_ at the last valid publication for this slot
    std::vector<Row> rows;
    std::vector<gpu::RasterInstance> inst;
    std::vector<SeeRel> see;
    std::vector<std::pair<std::weak_ptr<const Texture>, int>> deps;  // (for the whole keep made from a frame of copies)
    std::vector<gpu::SeeCorner> see_frame;  // the last frame's sorted corners, taken back after the render
    std::vector<SeeSource> see_sources;  // one source per contributing row, in gather order, if all supported
    uint64_t see_frame_generation = 0;  // gpu_calls_ when these sorted corners were packed
    bool see_frame_ok = false;
  };
  InstanceRows instance_rows_[gpu::Raster::kSlots];
  /* Bumped whenever a texture leaves the card, and when a mesh or a corner block is let go for age or the budget. Not
   * when a mesh is sent again under a new serial: a row's key holds its mesh's serial and card
   * id and the mesh is asked for on every frame, so a mesh sent again makes its row again - a posed mesh is sent again
   * on every frame and must not drop the world's rows. */
  uint64_t card_ids_gen_ = 0;
  uint64_t instance_rows_kept_ = 0, instance_rows_built_ = 0, see_lists_kept_ = 0, see_frames_kept_ = 0;
  bool instance_rows_off_for_test_ = false;
  const void *card_instances_ = nullptr;  // the vector the card's raster device holds now (a kept array isn't sent again)
  uint64_t instances_kept_ = 0, instances_built_ = 0;
  bool instance_keep_valid(InstanceKeep &k, uint64_t key);
  const char *live_close_up_of(const DrawItem &it, GpuMesh &e, const Mat4 &vp, const Mat4 &p, Vec3 eye, int height);
  /* Round 415 (ADR 0109): a baked-lit object's corners kept on the card - a block per (render mesh, its lightmap UVs, its
   * realtime UVs), keyed by the mesh's serial and the UV vectors' addresses and sizes; let go with the meshes. */
  struct GpuCorners {
    int base = -1;
    size_t floats = 0;
    uint64_t serial = 0, used = 0;
    const void *lm_uv = nullptr, *rt_uv = nullptr;
    size_t lm_n = 0, rt_n = 0;
    /* The pages' serials the block was keyed under and the UVs' hash: a bake or a realtime publish replaces the UV
     * vectors, and a new one can land at a freed one's address - when the page serial differs the UVs are hashed, and
     * the block stays only when the hash is the block's. `failed`: the card had no room (not tried every frame). */
    uint64_t page_serial = 0, uv_hash = 0;
    bool failed = false;
  };
  std::unordered_map<const RenderMesh *, std::vector<GpuCorners>> gpu_corners_;
  int gpu_corners(const DrawItem &it, const GpuMesh &e, bool lm, bool rt, std::string &err);
  void gpu_forget_corners(const RenderMesh *rm);
  uint64_t gpu_corner_floats_ = 0;  // what the blocks on the card hold
  /* Task 0197: lightmap pages and the probe volume on the card. */
  int gpu_lightmap(const Lightmap &lm, std::string &err);
  void gpu_forget_texture(const Texture *t);
  bool read_linear_light(RenderTarget &rt, int slot, bool want, const LightingEnv &env);
  std::vector<float> gpu_hdr_scratch_;  // (task 0197: the card's linear light, read back, kept between frames)
  void prune_gpu_lightmaps();
  static constexpr size_t kCardMaxProbes = 262144;  // (task 0197: 54 MB packed, 84 MB with round 442's SH - a buffer every card binds whole)
  static constexpr int kCardMaxTexture = 2048;      // round 414 (ADR 0108): a material's texture goes up from its first level within this (Unity's default import size)
  void gpu_probe_volume(const ProbeVolumeData *d, const LightVolumeFrame *lv);  // (round 443: with the Light Volumes)
  std::unordered_map<const Lightmap *, std::pair<uint64_t, std::shared_ptr<Texture>>> gpu_lightmaps_;
  uint64_t gpu_probe_key_ = 0;
  int viewport_device_ = 0;          // Preferences > Viewport Device: 0 Auto, 1 CPU, 2 GPU
  std::unique_ptr<gpu::Raster> gpu_view_;
  bool gpu_view_tried_ = false;      // opening it was tried (not again until the setting changes)
  bool gpu_view_off_ = false;        // while F12 draws: the CPU (the reference)
  std::string gpu_view_error_;       // why there is no GPU view at all (none here, an error)
  std::string gpu_view_reason_;      // why the last view the GPU was wanted for drew on the CPU ("" = it didn't)
  double picker_ms_ = 0.0;           // round 411: the time a native file dialog blocked this frame (not the frame's own work: taken off the deferred time)
  std::string gpu_slot_reason_[gpu::Raster::kSlots];  // the same per view (Preferences lists them all)
  std::string gpu_slot_approx_[gpu::Raster::kSlots];  // round 414: per view, what the card drew approximately ("" nothing; the Profiler lists them)
  bool gpu_slot_filters_cpu_[gpu::Raster::kSlots] = {};  // round 416: per view, its camera filters ran on the CPU over the picture read back
  bool light_cull_off_for_test_ = false;
  /* Round 416: what render_camera knows about the stack the view is drawn through, for gpu_view_draw - whether its
   * passes may all run on the card (none the card lacks, no raster stage, the view's own size, no depth of field), the
   * grain's clock and the pixel scale of the picture. */
  bool filters_card_ok_ = false, filters_animate_ = false, filters_off_card_for_test_ = false;
  float filters_time_ = 0.0f, filters_pixel_scale_ = 1.0f;
  struct GpuViewOpen {
    std::unique_ptr<gpu::Raster> raster;
    std::string error;
    double ms = 0;
  };
  std::future<GpuViewOpen> gpu_view_opening_;  // publish all worker results together
  double gpu_view_open_ms_ = 0;      // how long opening took (device, pipelines, shaders)
  bool gpu_split_readback_for_test_ = false;  // (task 0160: render and read back as two submissions, for the test)
  ShadowMap gpu_shadow_;             // the shadow map's frame for the GPU views (no depth: they render it)
  std::vector<uint32_t> gpu_color_;  // a view's colour when its rows aren't contiguous in the canvas
  uint64_t gpu_mesh_bytes_ = 0;      // what the meshes on the card take
  std::unordered_map<const RenderMesh *, GpuMesh> gpu_meshes_;
  uint64_t gpu_calls_ = 0;
  const RenderTarget *gpu_slot_rt_[gpu::Raster::kSlots] = {};
  int gpu_slot_win_[gpu::Raster::kSlots] = {};  // (task 0232: the targets are swapped by value, so the window keys the slot too)
  uint64_t gpu_slot_used_[gpu::Raster::kSlots] = {};
  void set_viewport_device(int d);
  bool gpu_view_wanted() const;
  gpu::Raster *gpu_view();
  const char *gpu_view_unsupported(const RenderTarget &rt, const LightingEnv &env, const std::vector<DrawItem> &items, const FilterStack *filters) const;
  bool gpu_view_may_draw(const RenderTarget &rt, const LightingEnv &env, const std::vector<DrawItem> &items, const FilterStack *filters);
  bool gpu_view_draw(RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, const LightingEnv &env, const std::vector<DrawItem> &items,
                     const Camera *cam, bool scene_lights, const FilterStack *filters, const RasterOptions &opt);
  int gpu_mesh(const RenderMesh &rm, std::string &err, uint64_t owner = 0);  // (round 458: a mesh of an unselected, unedited object `owner` may be deferred past the frame's budget: -1 with mesh_deferred_now_; owner 0: never)
  bool gpu_mesh_moved(GpuMesh &e, const RenderMesh &rm, std::string &err);
  struct GpuTexture {
    int id = -1;
    TexturePtr keep;  // (held while the card has it: its address stays this texture's)
    uint64_t used = 0;
    std::string refused;  // id -1: why the card can't hold it
    std::string approx;   // round 414: the card holds a smaller copy (the note for the view), "" the texture as it is
  };
  std::unordered_map<const Texture *, GpuTexture> gpu_textures_;
  /* `approx`: a material's texture (round 414) - capped at kCardMaxTexture a side, and at 64 when the card's buffers
   * are full - with the note added there; null: the texture as it is (lightmaps, the world's and the probes' maps). */
  int gpu_texture(const TexturePtr &t, std::string &err, std::string *approx = nullptr);
  const Texture *gpu_world_tex_ = nullptr;  // the world's map the card holds (task 0102)
  void gpu_forget_old_world(const LightingEnv &env);
  bool gpu_view_refuse(int slot, const std::string &why);
  /* Task 0100: the Scene view's 3D drawn by the card at full size (the Viewport Resolution Scale saves the CPU's
   * per-pixel work), and its Edit Mode cage drawn there too, before the read-back. */
  bool scene_gpu_call_ = false;   // this render_deferred is the Scene view's (render_scene_view sets it)
  bool scene_full_call_ = false;  // ... and at full size: the card may draw the cage (its pixels and dots are the view's)
  bool scene_on_gpu_ = false;     // its last frame drew on the card: this one draws at full size
  bool scene_full_size() const { return scene_on_gpu_ && gpu_view_wanted(); }  // (scene_view_key mixes it in)
  bool cage_err_logged_ = false;
  static constexpr float kCageBias = 5e-4f;  // the cage's lines' depth bias, on either device
  void gpu_view_drop();
  bool cage_on_gpu_ = false;     // the card drew this frame's cage: render_overlays leaves it out
  std::vector<gpu::CageVertex> gpu_cage_v_;  // what the card holds
  std::vector<gpu::CageEdge> gpu_cage_e_;
  const gpu::Raster *gpu_cage_owner_ = nullptr;
  uint64_t gpu_cage_edges_key_ = 0;  // what the edges' colours were worked out from
  uint64_t gpu_cage_verts_key_ = 0;  // (task 0205) what the vertices were worked out from: the mesh's version, the object's matrix, the dots' colours
  bool gpu_cage(gpu::Raster &g, gpu::RasterFrame &fr, std::string &err);
  uint32_t cage_edge_color(const Mesh &m, uint32_t a, uint32_t b) const;  // 0: not drawn
  uint32_t cage_dot_color(size_t v) const;
  uint64_t cage_edges_key(const Mesh &m) const;
  float cage_dot_radius() const;
  int gpu_slot(const RenderTarget &rt);
  void gpu_sweep_meshes(uint64_t budget);
  void gpu_forget_meshes(bool meshes_swept);
  Image cam_preview_small_;  // a Rendered Camera Preview at its filters' resolution
  /* A choice from a component's or modifier's menu in the Inspector. Popup menus run at the end
   * of the frame, after draw_inspector has returned, so they record the choice here and the
   * next draw applies it (they used to write to draw_inspector's locals: nothing happened). */
  struct InspectorAction {
    uint64_t obj = 0;
    const Component *comp = nullptr;
    int act = 0;  // the modifier stack's Act values, or kComp* below
    uint64_t frame = 0;  // ui frame it was chosen in: used on the next draw or dropped
  };
  InspectorAction inspector_action_;
  /* Task 0232: the secondary windows' view caches and overlay records, by window id, swapped in with the window
   * (EditorViewState holds the public-typed state; these are the editor's own types). */
  struct WindowCaches {
    ViewCache scene, game;
    Renderer3D::OverlayRecord overlays;
    bool overlays_recorded = false;
    InspectorAction inspector_action;
  };
  std::map<int, WindowCaches> window_caches_;
  /* The window whose Scene view an interaction (a drag, a stroke, a gizmo, G / R / S, a brush) began in: the other
   * windows' Scene views draw and leave the tools alone until it ends (-1: none). */
  int interaction_window_ = -1;
  bool scene_interacting() const;
  bool scene_tool_updates(const Recti &view, bool busy);
  void solve_after_tools(uint64_t transforms_before);  // (round 472: the constraints again when the view's tools moved something)
  uint64_t solves_after_tools_ = 0;
  void queue_window_move(WindowMove m);  // (from the window drawing now: its id is the move's source)
  int inspector_content_h_ = 0;
  std::map<std::string, Recti> inspector_menu_rects_;  // each section's menu button, by key (tests click them)
  static constexpr int kCompRemove = 100, kCompMoveUp = 101, kCompReset = 102;
  bool scene_filters_ = false;
  /* A path-traced render through a filtered camera: traced at the filters' resolution into
   * render_small_, then the image passes, then scaled into render_dst_ of render_img_. */
  bool render_filtered_ = false;
  /* Film > Transparent (task 0035): this render's alpha is meaningful (PNG / EXR keep it, the Render window shows a
   * checkerboard behind it); the rasterizer clears to a flat colour for its two passes; the alpha of a path-traced
   * render as linear floats (EXR). */
  bool render_transparent_ = false;
  bool render_clear_override_on_ = false;  // (the GPU views' transparent pass, task 0195; the F12 worker carries its own)
  uint32_t render_clear_override_ = 0;
  std::vector<float> render_alpha_lin_;
  /* Vertex-snapped copies of the meshes a filtered camera's trace uses (task 0032), kept while it renders. */
  std::unordered_map<uint64_t, std::shared_ptr<RenderMesh>> render_snapped_, cam_preview_snapped_;
  FilterStack render_filters_;
  static void fill_hdr_from_linear(RenderTarget &rt, const std::vector<float> &lin, ViewTransform vt, float exposure);
  std::vector<float> cam_preview_lin_;  // a finished Rendered Camera Preview's linear light (its bloom reads it)
  Renderer3D cam_preview_r3d_;
  bool cam_preview_rendered_ = false;  // Camera Preview shows the render engine (path traced)
  uint64_t cam_preview_lock_ = 0;      // Camera Preview pinned to this camera (0: the selected one)
  PathTracer cam_preview_pt_;
  uint64_t cam_preview_pt_hash_ = 0;
  bool cam_preview_done_ = false;
  double render_start_ = 0, render_time_ = 0;
  std::string render_status_;
  float render_zoom_ = 0;  // 0 = fit
  Vec2 render_pan_;
  bool render_pan_drag_ = false;  // (a left drag that began on the image: task 0257)
  std::vector<float> render_linear_;  // for .hdr output
  std::vector<std::string> image_assets_;
  double image_assets_time_ = -100;
  int assign_slot_ = 0;

  /* ---- UV editor (uv_editor.cpp) ---- */
  MeshPtr *uv_target(GameObject **owner);
  ActionAvailability unwrap_availability();
  void uv_op(const std::string &op);
  std::vector<uint8_t> uv_sel_;  // per corner
  float uv_zoom_ = 1.0f;
  Vec2 uv_pan_;
  bool uv_hand_ = false;  // (task 0265: the UV editor's Pan toggle - a left drag pans, for a pen with no middle button)
  int uv_pan_button_ = 2;  // (the button whose release ends the pan)
  /* Task 0265: the modal operator's step bar - the value the wheel and ] [ step, with - and + a pen can tap. */
  struct ModalStepBar { Recti bar, minus, plus; const char *name = nullptr; std::string value; };
  ModalStepBar modal_step_bar(const Recti &view) const;
  bool modal_over_bar_ = false;
  int uv_bg_ = 0;  // 0 material texture, 1 UV grid, 2 color grid, 3 none
  bool uv_stretch_ = false;
  /* Task 0186: the material slots the UV Editor edits (empty: all); the other faces dimmed or (hide) not drawn. */
  std::vector<int> uv_slots_;
  bool uv_hide_others_ = false;
  bool uv_slot_active(const Mesh &m, size_t f) const {
    return uv_slots_.empty() || std::find(uv_slots_.begin(), uv_slots_.end(), m.material_of(f)) != uv_slots_.end();
  }
  void uv_clip_selection(const Mesh &m);              // corners of faces out of the filter unselected
  bool uv_material_command(const std::string &arg);   // `uv material <name>|+<name>|all`
  void uv_edit_material(const MaterialPtr &mat);       // Materials window > Edit UVs
  void draw_uv_material_filter(const Recti &r);
  enum class UvDrag { None, Box, Move, Rotate, Scale, Pan } uv_drag_ = UvDrag::None;
  int uv_press_x_ = 0, uv_press_y_ = 0;
  std::vector<std::pair<uint32_t, Vec2>> uv_drag_start_;
  Vec2 uv_pivot_;

  /* ---- dock ---- */
  std::unique_ptr<DockNode> dock_;
  int layout_index_ = 0;  // toolbar Layout dropdown

 public:
  /* Layouts for each stage of the work (task 0055, ADR 0027, workspaces.cpp): a window arrangement plus the tool groups
   * the stage shows. */
  enum Focus : uint32_t {
    FocusCreate = 1, FocusDraw = 2, FocusObject = 4, FocusEdit = 8, FocusCheck = 16, FocusUV = 32, FocusSnap = 64,
    FocusLight = 128, FocusMaterial = 256, FocusDeform = 512, FocusRig = 1024, FocusReference = 2048, FocusAll = 0xFFFFFFFFu
  };
  struct Workspace {
    const char *name;
    const char *dock;
    uint32_t focus;
    bool stage;  // a stage of the work (false: one of the arrangements)
  };
  static const Workspace *builtin_workspaces(int &count);
  const Workspace *find_workspace(const std::string &name) const;
  std::vector<std::string> workspace_names() const;
  bool apply_workspace(const std::string &name);
  bool shows(uint32_t groups) const;  // the current layout shows these tool groups (or Show All Tools is on)
  bool save_user_layout(const std::string &name);
  bool delete_user_layout(const std::string &name);
  GameObject *create_reference_image(const std::string &path, const std::string &view);
  const std::string &workspace_name() const { return workspace_; }
  uint32_t focus_for_test() const { return focus_; }
  bool show_all_tools() const { return show_all_tools_; }

 private:
  struct UserLayout {
    std::string name, dock;
    Workspace ws{};
  };
  std::vector<UserLayout> user_layouts_;
  void fix_user_layout_pointers();
  uint32_t focus_ = FocusAll;
  bool show_all_tools_ = false;
  std::string workspace_ = "Default";
  std::string control_workspace_, control_bytes_;
  bool control_valid_ = true;
  artist126::ui126::WorkspaceLayout control_layout_;
  std::unordered_map<std::string, artist126::ui126::PanelState> control_states_;
  std::string workspace_controls(ui::Layout &lay, const std::string &panel,
                                 const std::vector<artist126::ui126::Control> &controls);
  bool layout_save_open_ = false, layout_delete_open_ = false;
  bool prefs_for_test_ = false;
  std::string layout_save_name_;
  void draw_layout_dialogs();
  WindowKind focused_ = WindowKind::Scene;
  DockNode *split_drag_ = nullptr;
  std::vector<WindowKind> tab_close_queue_;  // tabs closed this frame (applied after dock_draw)
  WindowKind tab_drag_ = WindowKind::Count;
  DockNode *tab_drag_from_ = nullptr;
  int tab_press_x_ = 0, tab_press_y_ = 0;
  bool tab_dragging_ = false;

  /* ---- hierarchy ---- */
  std::unordered_set<uint64_t> expanded_;
  std::unordered_map<std::string, Recti> hierarchy_rows_;
  std::map<WindowKind, Recti> window_rects_;  // tests: where each window's content was drawn  // tests: where each object's row was drawn
  uint64_t rename_id_ = 0;
  std::string rename_buf_;
  std::string hierarchy_search_;
  /* Round 506: the Hierarchy's flattened rows, kept between frames and made again when what they are made from changes - the scene, its
   * structure counter (an object added, deleted, re-parented, renamed, re-ordered, activated), the folds and the search text. */
  struct HierRow {
    GameObject *g;
    int depth;
  };
  std::vector<HierRow> hier_rows_;
  struct HierKey {
    const Scene *scene = nullptr;
    uint64_t serial = 0, structure = 0, folds = 0, names = 0, frame = 0;  // (names: the names' fold, under a search only)
    std::string search;
    bool valid = false;
  } hier_key_;
  uint64_t hier_drag_ = 0;
  bool hier_dragging_ = false;
  int hier_press_x_ = 0, hier_press_y_ = 0;
  uint64_t hier_pending_select_ = 0;  // a pressed, unselected row: selected when the button comes up...
  bool hier_field_took_drop_ = false;  // ...unless an object field took it
  void finish_hierarchy_drag();        // once a frame, after every window drew
  uint64_t last_clicked_ = 0;
  bool scroll_to_active_ = false;

  /* ---- inspector ---- */
  std::unordered_map<std::string, bool> foldouts_;
  std::string add_component_search_;
  float subdiv_levels_ = 1, smooth_factor_ = 0.5f, extrude_dist_ = 0.5f, inset_amount_ = 0.3f, merge_dist_ = 0.001f;
  /* ---- Overlapping vertices and edges (zfight.cpp): shown live in Edit Mode ---- */
  struct OverlapCache {
    const Mesh *mesh = nullptr;
    uint64_t version = 0, deform = 0, obj = 0, topology = 0;
    uint64_t key = 0;  // what was checked (task 0108: the topology, eps and positions), 0: nothing yet
    std::vector<std::pair<uint32_t, uint32_t>> verts;
    std::vector<std::pair<uint64_t, uint64_t>> edges;
  } overlap_;
  uint64_t overlap_marker_result_ = 0;  // serial of the published pair lists
  struct OverlapMarkerKey {
    const Scene *scene = nullptr;
    const Mesh *mesh = nullptr;
    const Image *target = nullptr;
    uint64_t object = 0, result = 0, version = 0, deform = 0;
    Mat4 world, projection;
    Recti view, clip;
    int window = 0, width = 0, height = 0, project_width = 0, project_height = 0, radius = 0;
    float ui_scale = 1.0f;
    bool operator==(const OverlapMarkerKey &other) const;
  };
  struct OverlapMarkerCache {
    enum class State { Observe, Snapshot, Verify, Ready, Bypass };
    OverlapMarkerKey key;
    State state = State::Observe;
    Recti patch;
    std::unique_ptr<uint32_t[]> before, after;
    size_t pixels = 0;
    uint64_t seen_frame = 0;
  } overlap_marker_cache_;
  bool overlap_show_ = true;   // dots and lines over overlapping vertices / edges while editing
  bool overlap_panel_drawn_ = false;  // intent to check even when the Scene overlay is off, reset each frame
  float overlap_eps_ = 0.0f;   // 0: 1e-5 of the mesh's size
  /* Task 0108 (ADR 0040): results kept by what was checked (an undo, a redo or a selection that copied the mesh finds
   * its answer), the last full check's cells (a drag's release re-tests only what moved), and a worker for meshes past
   * overlap_background_from_ vertices. */
  struct OverlapKnown {
    uint64_t key = 0;
    std::vector<std::pair<uint32_t, uint32_t>> verts;
    std::vector<std::pair<uint64_t, uint64_t>> edges;
  };
  std::vector<OverlapKnown> overlap_known_;  // the last used last, at most 4
  meshops::OverlapIndex overlap_index_;
  std::future<meshops::OverlapIndex> overlap_job_;
  uint64_t overlap_job_key_ = 0;
  struct OverlapDeferred {
    uint64_t key = 0;
    double due = 0;
  } overlap_deferred_;
  size_t overlap_background_from_ = 200000;
  int overlap_worker_delay_ms_ = 0;
  std::shared_future<void> overlap_worker_gate_;
  int overlap_cpu_budget_override_ = 0;
  double overlap_ms_per_vertex_ = 6e-4;  // a full check's time a vertex on this machine (learned; the laptop's ~5e-4)
  double overlap_budget_ms_ = 12.0;      // a full check predicted past it goes to the worker (task 0109)
  bool overlap_on_worker(size_t verts) const;
  bool overlap_low_cpu_budget() const;
  void overlap_learn_rate(size_t verts, double ms);
  bool overlap_pending() const { return overlap_job_.valid() || overlap_deferred_.key != 0; }
  void overlap_cancel_deferred();
  void overlap_reset_edit();
  void overlap_poll();
  void overlap_wake(double at);
  void overlap_keep(uint64_t key, const std::vector<std::pair<uint32_t, uint32_t>> &verts, const std::vector<std::pair<uint64_t, uint64_t>> &edges);
  void overlap_start_job(uint64_t key, float eps);
  void overlap_take_job(bool wait);
  void overlap_refresh(bool wait = false);  // re-check the edited mesh when it changed (wait: for a worker's check too)
  void set_overlap_show(bool show);
  size_t overlap_marker_cache_bytes() const { return overlap_marker_cache_.pixels * sizeof(uint32_t) * 2; }
  void draw_overlap_overlay(const Recti &view, bool force_fresh = false);
  void draw_overlap_panel(ui::Layout &lay);
  size_t overlap_select();     // select the vertices involved (Edit Mode)
  size_t overlap_merge();      // weld the overlapping vertices (doubled edges go with them)
  /* ---- Z-fighting check (zfight.cpp) ---- */
  struct ZFightIssue {
    uint64_t obj_a = 0, obj_b = 0;
    uint32_t face_a = 0, face_b = 0;
    meshops::ZFightPair pair;
    std::vector<Vec3> outline[2];  // world space, for the overlay
    uint64_t version_a = 0, version_b = 0;  // the meshes as they were when checked
  };
  std::vector<ZFightIssue> zfight_;
  bool zfight_scene_ = false, zfight_show_ = true;
  bool zfight_from_panel_ = false;  // the list came from the panel (shown while it is open), not Select Z-Fighting
  uint64_t zfight_panel_frame_ = 0; // the last frame the panel was drawn
  void zfight_prune();              // drop issues whose object is gone or whose mesh changed
  std::string zfight_describe(const ZFightIssue &z) const;
  void zfight_select(int index);
  void draw_zfight_overlay(const Recti &view);
  void draw_zfight_panel(ui::Layout &lay);

 public:
  size_t zfight_scan(bool scene_wide);
  size_t zfight_fix(int index = -1);  // remove the suggested faces (-1: all)
  size_t zfight_count() const { return zfight_.size(); }
  bool zfight_outlines_visible() const;

 private:
  /* ---- UV editor selection and transforms (uv_editor.cpp) ---- */
  int uv_select_mode_ = 0;     // 0 vertex, 1 face, 2 island
  int uv_axis_ = 0;            // the UV gizmo handle being dragged: 0 free / uniform, 1 U, 2 V
  int uv_gizmo_hot_ = -1;      // the handle under the mouse (for highlighting)
  bool uv_gizmo_valid_ = false;  // tests: where the gizmo was drawn
  Vec2 uv_gizmo_centre_;
  float uv_gizmo_arm_ = 0;
  bool uv_sync_ = true;        // UV face selection = Edit Mode face selection (Blender: UV Sync Selection)
  float uv_rot_field_ = 90.0f, uv_scale_field_ = 2.0f, uv_move_u_ = 0.1f, uv_move_v_ = 0.0f;
  void uv_sync_to_faces(const Mesh &m);
  int draw_uv_tool_row(const Recti &bar);  // (the rows it used: 2 when narrow, task 0293)

 public:
  /* The UV editor's selection (all / none / invert / islands / face f / island f) and transforms of it
   * (rotate deg, scale k, move du dv, flip_u, flip_v, fit, center, align_left|right|top|bottom). */
  bool uv_select(const std::string &what, int face = -1);
  bool uv_transform(const std::string &op, float a = 0.0f, float b = 0.0f);
  size_t uv_selected_corners() const { return (size_t)std::count(uv_sel_.begin(), uv_sel_.end(), 1); }

 private:
  bool auto_smooth_ = true;          // operators that make curved surfaces turn on smooth-by-angle shading
  float auto_smooth_angle_ = 30.0f;  // Blender's Auto Smooth default
  void auto_smooth_after(Mesh *m, size_t shallow_before);
  bool inset_individual_ = true;
  bool extrude_individual_ = false;  // Extrude: each face on its own (Blender: Extrude Individual Faces)  // Blender's Inset > Individual: each face on its own, or the selection as one region
  float inset_thickness_ = 0.1f;  // region inset: how far the outline moves in (local units)
  bool draw_face_center_ = false; // centre-based shapes start at the face's centre (Plasticity)

  /* ---- project ---- */
  std::string project_dir_;
  std::vector<DirEntry> project_entries_;
  ui::ProjectRows project_rows_;
  /* The folder tree's listings, refreshed with project_entries_ (every 2 s or on a change): the tree
   * draws every frame and a directory listing is a system call per folder. */
  std::unordered_map<std::string, std::vector<DirEntry>> project_dir_cache_;
  double project_listed_ = -100;
  bool project_folder_missing_ = false;
  std::string project_selected_;
  MultiSelect<std::string> project_multi_;  // task 0053
  std::vector<std::string> project_delete_many_;
  std::string project_search_;
  /* ---- Project window: folders, rename, delete (project_window.cpp) ---- */
  std::string project_rename_;  // the entry being renamed (absolute path)
  std::string project_rename_buf_;
  std::string project_delete_;  // waiting for the user to confirm
  std::vector<std::pair<Recti, std::string>> drop_folders_;  // folders a dragged asset moves into
  std::vector<std::string> material_paths_;
  double material_paths_listed_ = -100;

 public:
  const std::vector<std::string> &material_asset_paths();  // every .mat under Assets, project-relative
  bool move_project_entry(const std::string &from, const std::string &to_dir, const std::string &new_name = "");
  bool rename_project_entry(const std::string &path, const std::string &new_name);
  bool delete_project_entry(const std::string &path);
  std::string create_project_folder(const std::string &dir);
  void sync_material_asset_names();  // a material's new name renames its file (Unity)
  void invalidate_project_listing();
  void refresh_project_assets();
  void retarget_asset_references(const std::string &from, const std::string &to);

 private:

  /* ---- console ---- */
  std::vector<LogEntry> log_;
  size_t log_seen_ = 0, log_gen_ = 0;  // log_seen_ counts historical lines preceding log_.
  void restore_console_history();
  /* Toasts (task 0252, ADR 0085 F1; editor/toasts.cpp): every new warning or error of the log shown over the Scene view
   * for three seconds, a refusal that knows its remedy with a Fix button running a console command. */
  std::vector<Toast> toasts_;
  size_t toast_seen_ = 0;
  bool toast_started_ = false;
  double toast_last_ = 0.0;
  struct PendingFix {
    Log::Position line;
    std::string cmd, label;
    uint64_t notice = 0;
  };
  std::vector<PendingFix> refuse_pending_;  // (this frame's refusals: each matching log line gets its fix; cleared after the poll)
  void toast(LogLevel level, const std::string &text, const std::string &fix_cmd = "", const std::string &fix_label = "", uint64_t notice = 0);
  void refuse(const std::string &text, const std::string &fix_cmd, const std::string &fix_label);
  void toasts_poll();
  bool toasts_update(const Recti &view);  // (the clicks, before the view's own: a toast's text opens the Console, its Fix runs)
  void draw_toasts(const Recti &view);
  /* The job tray (task 0253, ADR 0085 F2): the running jobs listed from their own state, drawn in the status bar. */
  std::vector<JobView> jobs_running();
  void jobs_poll();
  int draw_job_tray(int right_x, int y, int h, const std::vector<JobView> &jobs);
  bool jobs_cancel(const std::string &label);
  void jobs_command(const std::vector<std::string> &t);
  void busy(const std::string &label, std::function<void()> fn);
  void render_stop();
  struct JobSeen {
    std::string label;
    double started = 0.0;
    bool cancelled = false, alive = true;
    std::string key;             // (round 564: JobView::key, or the label)
    double label_started = 0.0;  // (when the label it has now was first seen: the tray's time and estimate are the phase's)
    NoticeRef origin;
    bool owner_reports = false;
  };
  std::vector<JobSeen> jobs_seen_;
  void jobs_note_cancelled(const std::string &key);  // (round 564: a cancel made past the tray, before the job leaves it)
  void jobs_end(const JobSeen &s, double now);       // (its end toast and HCI log line)
  std::string busy_label_;  // (a main-thread job about to block: shown for a frame first)
  /* The History window and the unsaved-changes prompt (task 0254, editor/history_window.cpp). */
  std::shared_ptr<VersionControlState> version_control_;
  VersionControlState &version_control_state();
  int draw_branch_status(const Recti &r, bool toolbar);
  void refresh_branch_picker();
  void review_picker_branch(project_git::Operation op, const std::string &name, bool remote);
  void draw_branch_picker(const Recti &r, const std::function<void(project_git::Operation, const std::string &, bool)> &review,
                          const std::function<void()> &back = {});
  void open_version_control_clone();
  void draw_version_control(const Recti &r);
  void draw_version_control_git(const Recti &r);
  void draw_version_control_github(const Recti &r);
  void version_control_poll();
  bool version_control_save_blocked();
  bool version_control_mutating() const;
  bool version_control_documents_ready() const;
  void version_control_close_documents();
  bool collaboration_paused_for_git_ = false;
  void draw_history_window(const Recti &r);
  void history_jump(size_t steps);
  void ask_unsaved(const std::string &what, std::function<void()> then);
  void unsaved_save_then();
  void unsaved_discard();
  void unsaved_cancel();
  void run_after_save();
  std::function<void()> unsaved_then_, after_save_;
  std::string unsaved_what_;
  struct ToastRects {
    Recti frame, text, fix;
    uint64_t notice = 0;
    std::string key;  // (key: the toast's text - the poll may have inserted a toast since the draw)
  };
  std::vector<ToastRects> toast_rects_;  // (laid out by the last draw, read by the next update)
  /* The HCI study's instrument (BLENDITY_HCI_LOG=<file>): toasts, fixes clicked, hint changes, undo labels, layouts. */
  std::string hci_log_path_, hci_last_hint_, hci_last_layout_;
  uint64_t hci_last_undo_ = 0, undo_serial_ = 0;  // (undo_serial_ counts every push: undo_ is trimmed at its cap)
  bool hci_started_ = false;
  void hci_log(const std::string &line);
  void hci_log_poll();
  bool show_info_ = true, show_warn_ = true, show_error_ = true, collapse_ = false;
  int console_sel_ = -1;
  std::string console_input_;
  std::vector<std::string> console_history_;
  int console_hist_pos_ = -1;  // (task 0260: Up / Down recall; -1 past the newest)
  void console_recall(int dir);
  std::vector<std::string> command_suggestions(const std::string &typed);
  bool console_autoscroll_ = true;

  /* ---- learn ---- */
  int lesson_ = 0;
  std::set<int> lessons_done_;

  /* ---- research ---- */


  /* ---- profiler ---- */
  int stress_count_ = 500;
  int stress_kind_ = 0;

  /* ---- dialogs ---- */
  enum class Dialog { None, SaveAs, OpenScene, ImportObj, About, Preferences, Export, FirstRunTier, Update, History, Libraries, MoonRay, Ai, ImportPreview, UnsavedChanges, Boolean, ExportTextures, Report, Bake, SaveSmat, HairRig, Unbake, SourceImport, Collaboration, ProjectHome, ConfirmExport, ReviewComponents, BlockoutReview } dialog_ = Dialog::None;
  int dialog_shown_ = 0;  // which dialog has had its popup opened (task 0290: this editor's own - a file static carried one editor's open dialog into the next)
  /* Updates (task 0079, updater.cpp): the releases list asked for in the background, the build offered or picked,
   * and an installer being downloaded. */
  struct UpdateCheck {
    enum { Running, Done, Failed };
    std::atomic<int> state{Running};
    std::string body, own, extras, error;  // own: this build's release when the newest 100 don't include it
  };
  struct UpdateDownload {
    enum { Running, Verifying, Done, Failed };
    std::atomic<int> state{Running};
    std::atomic<uint64_t> done{0}, total{0};
    std::atomic<bool> cancel{false};
    bool libraries = false;  // (Blender's libraries for the fallback, task 0080: unpacked, not installed)
    bool moonray = false;    // (MoonRay, task 0112: unpacked where it runs, then its test scene rendered)
    bool ai = false;         // (AI inbetweening, task 0129: unpacked into ~/.blendity/ai, then a test inference)
    moonray::Install mr;     // (where: located before the download)
    std::string file, path, error;
  };
  struct UpdateState {
    bool check_failed = false;
    std::shared_ptr<UpdateCheck> check;
    std::shared_ptr<UpdateDownload> download;
    std::vector<releases::Release> list;
    std::vector<releases::Release> extras;  // the libraries archives' release (task 0082), when GitHub has it
    std::string offer, selected;  // tags
    bool manual = false, history = false, want_libs = false, want_updates = false, want_moonray = false, want_ai = false;
    bool offer_waiting = false, waiting_manual = false, waiting_updates = false;  // (task 0261: a finished check waiting for the open dialog)
  } upd_;
  /* ---- MoonRay, an external renderer (tasks 0112-0114, ADR 0041; moonray_ui.cpp) ---- */
  struct MoonRayLocate {
    std::atomic<bool> done{false};
    std::string folder;  // (what it looked in: a search for a folder since changed is dropped)
    moonray::Install found;
  };
  /* A slow MoonRay chore (check, remove, install from a file) on a thread of its own: never on the editor's. */
  struct MoonRayTask {
    std::atomic<bool> done{false};
    bool ok = false;
    std::string message;
    moonray::Install install;  // (where things stand after it)
  };
  std::shared_ptr<MoonRayTask> mr_task_;
  std::vector<std::string> mr_queued_;  // a console command waiting for MoonRay to be located
  bool mr_installed_ = false;           // (saved: MoonRay was installed - not looked for at every start)
  void moonray_task(const std::string &what, const std::function<bool(moonray::Install &, std::string &)> &chore);
  struct MoonRayJob {
    enum { Running, Done, Failed, Cancelled };
    std::atomic<int> state{Running};
    std::atomic<float> progress{0.0f};
    std::atomic<bool> cancel{false};
    std::string image, error;  // (the EXR it writes; what went wrong, with its output's end)
    std::vector<std::string> complaints;  // (MoonRay's own "Error:" lines: logged even when it renders)
    /* The image filling in: MoonRay's newest checkpoint, read on the job's thread (a 14 MB EXR: never the editor's). */
    std::string progress_path;
    std::mutex preview_mu;
    Bitmap preview;
    std::atomic<int> preview_version{0};
    int preview_shown = 0;  // (the editor's: the version it shows)
    std::thread thread;
    ~MoonRayJob() {
      cancel.store(true);
      if (thread.joinable()) thread.join();
    }
  };
  std::shared_ptr<MoonRayLocate> mr_locate_;
  moonray::Install mr_;          // where MoonRay runs and what is installed (moonray_locate)
  bool mr_located_ = false;      // mr_ has been found at least once
  std::string mr_folder_;        // Preferences > Renderers: the user's own MoonRay ("" = Blendity's download)
  bool mr_never_ask_ = false;    // "Never ask" to the install question
  bool mr_offer_pending_ = false;  // ask when MoonRay is located (the first run, or a day after Not now)
  double mr_last_ask_ = 0.0;
  std::shared_ptr<MoonRayJob> mr_job_;  // an F12 render running in MoonRay
  struct MoonRayFrame {
    int width = 0, height = 0;
    bool transparent = false, solid = false;
    Vec3 background{0.0f};
    ViewTransform view_transform = ViewTransform::Filmic;
    float exposure = 0.0f;
  } mr_frame_;
  std::vector<std::string> mr_notes_shown_;  // export notes already logged (each once a session)
  void moonray_locate();
  void poll_moonray();
  bool offer_moonray();
  void draw_moonray_dialog(const std::function<void()> &close);
  void draw_moonray_settings();
  void moonray_command(const std::vector<std::string> &t);
  bool begin_moonray_render(const moonray::ExportScene &sc, const MoonRayFrame &frame);
  void step_moonray_render();
  void moonray_frame_failed();
  bool show_moonray_image(const Bitmap &bm);
  bool start_moonray(int w, int h, const Mat4 &v, const Mat4 &p, const Camera *cam, Vec3 eye);  // F12 (render_view.cpp)
  bool mr_waiting_render_ = false;  // F12 asked for MoonRay before it was located: started once it is
  bool moonray_pref(const std::string &key, const std::string &value);  // (load_prefs: its keys)
 public:
  /* Tests: MoonRay as given (a program standing in for it: Install::launcher), without looking for WSL. */
  void moonray_set_for_test(const moonray::Install &in) {
    mr_ = in;
    mr_located_ = true;
    mr_locate_.reset();
  }
  const moonray::Install &moonray_for_test() const { return mr_; }
  bool moonray_rendering_for_test() const { return mr_job_ != nullptr; }
  const std::string &render_status_for_test() const { return render_status_; }
  void stop_render_for_test() { render_stop(); }  // (the Render window's Stop)
  /* Round 502 (task 0486), blockout_modifiers.cpp: a Blockout that carries a modifier stack. */
  bool blockout_stack_changes_faces(const GameObject &g) const;  // (a shown modifier that is no deformer: the drawn faces are not the pieces' own)
  bool blockout_pick_takes_whole(const GameObject &g);           // (a click on such a Blockout selects it, not a piece; says why once)
  uint64_t blockout_whole_said_ = 0;                             // the Blockout that was last told so
  uint64_t blockout_pick_piece_shown(GameObject &g, int view_x, int view_y, const std::unique_ptr<blockout::FaceOwners> *owners = nullptr, uint32_t *picked_side = nullptr);  // (the piece of the DRAWN face under a pixel: through deformers; 0: none)
  bool blockout_box_select_shown(GameObject &g, const Recti &view, const Recti &box);  // (a box's pieces, through the drawn mesh)
  void blockout_stacks_settle(uint64_t obj = 0);                 // (the Blockouts' stacks brought to their pieces' meshes now: `blockout wait`)
  uint64_t eval_started_ = 0, eval_adopted_ = 0, eval_dropped_ = 0;  // (the worker's evaluations: begun, taken by the object, thrown away)
  int eval_delay_ms_for_test_ = 0;                               // (each worker evaluation waits this long first: a slow machine in a test)
  uint64_t eval_started_for_test() const { return eval_started_; }
  uint64_t eval_adopted_for_test() const { return eval_adopted_; }
  uint64_t eval_dropped_for_test() const { return eval_dropped_; }
  void set_eval_delay_ms_for_test(int ms) { eval_delay_ms_for_test_ = ms; }
  int blockout_delay_ms_for_test_ = 0;                           // (each Blockout build on a worker waits this long first: a slow build in a test)
  void set_blockout_delay_ms_for_test(int ms) { blockout_delay_ms_for_test_ = ms; }
  /* Round 501 (task 0485), blockout_join.cpp: snapping between Blockouts, and joining Blockouts that touch. */
  void blockout_cross_candidates(const GameObject &own_blockout, Vec3 origin, Vec3 dir, std::vector<float> &out);  // (the other Blockouts' planes and corners along a line: a piece's snap and a face handle's)
  bool blockout_whole_snap(const GameObject &lead, Vec3 start_pos, Vec3 axis, const std::vector<uint64_t> &roots, float &d, Vec3 *marker = nullptr);  // (moved Blockouts' corners onto other Blockouts' along an axis; marker: where the landed corner is)
  bool blockout_gizmo_snap(Vec3 axis, float &along);   // (the Move gizmo's axis drag, scene_view.cpp)
  bool blockout_modal_snap(Vec3 axis, float &along);   // (the modal G's axis move, modal_transform.cpp)
  void blockout_touching(const GameObject &a, std::vector<GameObject *> &out);  // (the Blockouts whose result touches or overlaps a's; kept per edit epoch)
  bool blockout_touches(const GameObject &a, const GameObject &b);
  bool blockout_join_available();  // (the Mesh menu's entry: two Blockouts selected, or one that touches another)
  bool has_blockout_selection() const;
  void open_blockout_review(bool convert);
  void open_blockout_review(bool convert, bool force_finished);
  void draw_blockout_review();
  void build_blockout_review();
  void apply_blockout_review();
  std::shared_ptr<BlockoutReview> blockout_review_;
  void blockout_combine_command(const std::vector<std::string> &t);
  void blockout_union_poll(bool wait);
  void blockout_combined(GameObject *result, const char *label, const std::string &error);
  std::shared_ptr<BlockoutJoinPreview> combine_preview_;
  uint64_t combine_preview_scene_ = 0;
  std::shared_ptr<BlockoutUnion> combine_union_;
  std::vector<uint64_t> combine_sources_;
  std::future<std::string> combine_worker_;
  void draw_blockout_join_row(GameObject &g, Blockout &b, ui::Layout &lay);  // (the Inspector's "touches 'Name'" and Join Blockouts)
  void blockout_join_command(const std::vector<std::string> &t);  // (`blockout join [name ...]`)
  bool blockout_join(GameObject &active, std::vector<GameObject *> others);  // (the others' pieces under the active Blockout, each in its place in the world; one undo step)
  const std::vector<Vec3> &blockout_targets(std::vector<uint64_t> excluded);  // (the other Blockouts' world corners, kept for the length of a drag)
  struct BlockoutCross {
    uint64_t scene = 0;  // (Scene::serial: an address an open hands back would keep another scene's corners - round 552)
    uint64_t structure = 0;
    int frame = -10;
    std::vector<uint64_t> excluded;
    std::vector<Vec3> points;
    Vec3 axis;
    bool axis_valid = false;
    std::vector<float> sorted;  // (the points along `axis`, ascending)
  } blockout_cross_;
  struct BlockoutTouch {
    const void *scene = nullptr;
    uint64_t epoch = 0;
    std::unordered_map<uint64_t, std::vector<uint64_t>> by;  // (a Blockout's id -> the ids of those touching it)
  } blockout_touch_;
  void set_async_jobs_for_test(bool on) { async_jobs_ = on; }  // (round 412: a headless editor's renders and bakes on workers, as the windowed one's)
  void stream_textures_for_test(bool on) { stream_textures_ = on; }  // (round 447)
  bool texture_streaming_for_test() const { return tex_stream_ != nullptr; }
  uint64_t streamed_files_for_test() const { return streamed_files_; }
  void texture_stream_start_for_test(std::vector<std::pair<std::string, bool>> files) { texture_stream_start(std::move(files)); }  // (round 552)
  bool render_job_running_for_test() const { return render_job_ && !render_job_->done.load(); }
  bool bake_job_running_for_test() const { return bake_job_ && !bake_job_->done.load(); }
  bool texbake_running_for_test() const { return texbake_job_ && !texbake_job_->done.load(); }
  /* Round 413. */
  bool eval_job_request(const GameObject &g, int kind, uint64_t key);  // (GameObject::slow_eval_hook's: true when a worker is on it)
  bool eval_jobs_running_for_test() const { return !eval_jobs_.empty(); }
  /* Round 477 (ADR 0129): the live Blockout rebuild's counters - kernel calls made on the main thread (0 while workers are on),
   * builds started on a worker, meshes landed, jobs cancelled or superseded. */
  uint32_t blockout_face_for_test(uint64_t piece) const { return piece == blockout_face_owner_ ? blockout_face_side_ : UINT32_MAX; }
  uint64_t blockout_main_builds_for_test() const { return blockout_main_builds_; }
  bool unbake_dialog_open_for_test() const { return dialog_ == Dialog::Unbake; }  // (round 482: Unbake of an edited mesh waits for the dialog's answer)
  bool blockout_baked_edited_for_test(const GameObject &g) const { return blockout_baked_edited(g); }
  void sculpt_mask_stroked_for_test() { sculpt_mask_version_++; }  // (what a mask stroke does besides writing the mask in place: the Inspector's cache must follow it)
  uint64_t blockout_started_for_test() const { return blockout_started_; }
  std::vector<std::pair<std::string, bool>> blockout_status_lines_for_test(const GameObject &g) const { return blockout_status_lines(g, *g.get<Blockout>()); }  // (round 515: what the Inspector says of the Blockout)
  bool blockout_wall_under_mouse_for_test(GameObject &bo) {
    BlockoutHit h;
    return blockout_wall_under_mouse(bo, h);
  }
  uint64_t blockout_landed_for_test() const { return blockout_landed_; }
  uint64_t blockout_cancelled_for_test() const { return blockout_cancelled_; }
  bool blockout_jobs_running_for_test() const { return !blockout_jobs_.empty(); }
  bool blockout_jobs_done_for_test() const {  // (every worker has returned; its result may still wait for the poll)
    for (const auto &j : blockout_jobs_)
      if (!j->done.load()) return false;
    return true;
  }
  /* Round 479: the handles' drag and the Room tool, for the tests. */
  bool blockout_dragging_for_test() const { return blockout_drag_.active; }
  const std::string &blockout_drag_text_for_test() const { return blockout_drag_.text; }
  bool blockout_drag_snapped_for_test() const { return blockout_drag_.snapped; }
  bool room_tool_active_for_test() const { return room_.active; }
  int room_tool_shape_for_test() const;  // (round 496: the Shape dropdown's entry, 0 Room .. 8 Arch: blockout_pick.h)
  const std::string &room_tool_label_for_test() const { return room_.shown; }  // (round 496: the text beside the mouse)
  size_t room_tool_points_for_test() const { return room_.points.size(); }   // (round 480: the Polyline option's corners so far)
  bool room_tool_polyline_for_test() const { return room_.polyline; }
  const DrawnPiece &room_tool_preview_for_test() const { return room_.preview; }  // (round 496: the piece the preview showed, and its line count)
  int room_tool_preview_lines_for_test() const { return room_.preview_lines; }
  int room_tool_turn_for_test(int piece) const { return room_turn(piece); }
  uint64_t lightmap_scene_key_for_test() { return lightmap_scene_key(); }    // (round 480: what a bake would be made from)
  int room_tool_stage_for_test() const { return room_.stage; }
  /* Where the active piece's handle `name` is on the screen now (the window's pixels); false when it has none or is behind the camera. */
  bool blockout_handle_pixel_for_test(const std::string &name, int &x, int &y) {
    GameObject *g = blockout_handle_target();
    if (!g) return false;
    std::vector<BlockoutHandle> hs;
    blockout_handle_view(*g, hs);
    const BlockoutHandle *h = blockout_handle_named(hs, name);
    return h && project_to_window(g->world_matrix().point(h->at), x, y);
  }
  void blockout_poll_for_test() { blockout_jobs_poll(); }  // (the frame's poll alone: what a frame does after its views moved a piece)
  void set_blockout_cancel_stale_for_test(bool on) { blockout_cancel_stale_ = on; }  // (the stress row measures both)
  void hold_blockout_landing_for_test(bool on) { blockout_hold_ = on; }  // (the poll adopts nothing while held: the mesh is the last one, as during a slow build)
  bool mesh_job_running_for_test() const { return mesh_job_ && !mesh_job_->done.load(); }
  bool mesh_job_started_for_test() const { return mesh_job_ != nullptr; }  // (round 420: started, landed or not)
  bool save_job_running_for_test() const { return save_job_ && !save_job_->done.load(); }
  bool open_job_running_for_test() const { return open_job_ && !open_job_->done.load(); }
  bool import_job_running_for_test() const { return import_job_ && !import_job_->done.load(); }
  bool file_export_running_for_test() const { return file_export_job_ && !file_export_job_->done.load(); }
  bool file_jobs_running() const { return downloading_material() || save_job_ || open_job_ || import_job_ || file_export_job_ || shot_job_ || edit_doc_.loading(); }  // (the headless runner waits for these between its lines; round 508: the Editing window's picture read)
  int render_job_phase_for_test() const { return render_job_ ? render_job_->phase.load() : -1; }
  int render_shadow_size_for_test() const { return render_shadow_res_; }  // (round 412: the F12's map is the job's, not the views' cache's)
  const AABB *render_shadow_frame_for_test() const {
    return render_job_ && render_job_->shadow_res > 0 ? &render_job_->shadow_frame : nullptr;
  }
  void moonray_offer_pending_for_test(bool on) { mr_offer_pending_ = on; }
  bool moonray_offer_pending_for_test() const { return mr_offer_pending_; }
  bool moonray_busy_for_test() const { return mr_task_ || mr_locate_; }
  size_t body_builds_for_test() const { return body_.builds; }
  bool body_ghost_for_test() const { return body_.ghost; }
  bool body_show_com_for_test() const { return body_.show_com; }
  bool autopose_on_for_test() const { return autopose_.on; }
  const gait::WalkSettings &walk_settings_for_test() const { return walk_.settings; }
  void ai_set_runtime_for_test(std::shared_ptr<ai::Runtime> r) { ai_.rt = std::move(r); }
  bool ai_busy_for_test() const { return (bool)ai_.job; }
  bool ai_ghost_for_test() const { return ai_.ghost; }
  const AnimationClip &ai_result_for_test() const { return ai_.result; }
  bool ai_tuning_for_test() const { return (bool)ai_.tune; }
  bool ai_chore_busy_for_test() const { return (bool)ai_.chore; }
  const ai::Head &ai_head_for_test() const { return ai_.head; }
  bool body_solving_for_test() const { return body_.solve != nullptr; }
  const body::FlightResult &body_result_for_test() const { return body_.flight; }
 private:
  double libs_last_check_ = 0.0;  // (the libraries are asked about at most once a day)
  static bool prepare_install(UpdateDownload &job, std::string &error);  // (on the downloading thread: no editor state)
  void cancel_update_download();
  bool use_libs_ = true, libs_never_ask_ = false;  // Preferences > Libraries (read by the launcher too, task 0080)
  void check_libraries_at_start();
  bool offer_libraries(bool manual = false);
  void offer_after_check(bool manual, bool updates);  // (task 0261: MoonRay, AI, the libraries, a newer build - once no dialog is open)
  void draw_libraries_dialog(const std::function<void()> &close);
  void download_verified(const releases::Asset &a, const releases::Asset &sums, bool libraries, bool moonray = false, bool ai = false);
  static bool unpack_libraries(const std::string &archive, std::string &error);
  void restart_program();
  static std::string editor_executable();
  void draw_libraries_settings();
  bool update_check_ = true, update_previews_ = true;  // Preferences > Updates
  double update_last_check_ = 0.0;                     // (seconds since 1970)
  std::string update_skip_;                            // "Skip this one"
  void start_update_check(bool manual, bool updates = true);
  void poll_updates();
  void poll_update_download();
  const releases::Release *update_release(const std::string &tag) const;
  const releases::Release *extras_release() const;
  void draw_release_notes(const releases::Release &r, int h);
  bool draw_update_progress();
  void draw_update_dialog(const std::function<void()> &close);
  void draw_history_dialog(const std::function<void()> &close);
  void install_release(const std::string &tag);
  void run_installer(const std::string &path);
  void update_command(const std::vector<std::string> &t);
  void draw_first_run_tier(const std::function<void()> &close);  // task 0075
  bool draw_origin_picker();                                      // task 0261 (true: Just start, close the welcome)
  std::string origin_chosen_;                                     // (the welcome's pressed button)
  bool welcome_low_ = false;                                      // (the welcome opened on a Low-tier machine: its tier rows show)
  std::string dialog_text_;
  std::vector<std::string> dialog_files_;
};

}  // namespace bl
