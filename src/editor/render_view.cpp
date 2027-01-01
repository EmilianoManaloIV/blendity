// SPDX-License-Identifier: GPL-2.0-or-later
// Rendering glue between the scene and the two render engines:
//   * Shaded viewport / Game view: deferred PBR rasterizer + sun shadow map
//     (Blender: EEVEE "Material Preview"/"Rendered"; Unity: Scene view "Shaded")
//   * Rendered viewport + final render: progressive path tracer (Blender: Cycles)
//   * World environment: gradient / Hosek-Wilkie sky / HDRI / colour
#include "editor.h"
#include "../core/project_settings.h"
#include "../core/net.h"
#include <iomanip>
#include <locale>
#include <sstream>
#include "view_keeps.h"
#include "panoramic_view.h"
#include "scene_splats.h"
#include "../scene/pointcloud_object.h"
#include "../scene/vg124/runtime.h"
#include "../core/view_perf.h"
#include "../core/profiling.h"
#include "../render/dof.h"
#include "../scene/curve.h"
#include "../render/display.h"
#include "../texture/paint_layer.h"
#include "../texture/artist126/a126_codec_canvas.h"

#include "../core/core.h"
#include "../core/jobs.h"
#include "../render/sky.h"
#include "../render/sky_sun.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <atomic>
#include <cstring>
#include <chrono>
#include <ctime>
#include <limits>
#include <set>
#include <thread>

namespace bl {

/* ===================================================================== */
/* Scene -> render data                                                   */
/* ===================================================================== */

/* An object's scale as one number (the mean of its axes), for a thickness given in metres. */
static float world_scale_of(const Mat4 &w) { return (length(w.dir(Vec3(1, 0, 0))) + length(w.dir(Vec3(0, 1, 0))) + length(w.dir(Vec3(0, 0, 1)))) / 3.0f; }

static bool needs_tangents(const std::vector<MaterialPtr> &mats) {
  for (auto &m : mats)
    if (m && (!m->normal_map.empty() || (m->shading_model == 1 && m->toon_hair_highlight))) return true;  // (the hair band runs across the strands: task 0148)
  return false;
}

/* Round 334: the camera a view flattens toward - its eye and forward, and whether it is orthographic. */
void Editor::set_flatten_view(const Mat4 &view, const Mat4 &proj, Vec3 eye, int role, const Camera *cam) {
  flatten_view_.on = true;
  flatten_view_.role = std::max(0, std::min(2, role));
  flatten_view_.eye = eye;
  const Vec3 f = view.inverse().dir({0, 0, 1});
  const float len = length(f);
  flatten_view_.forward = finite_bits(len) && len > 1e-6f ? f / len : Vec3(0, 0, 1);
  flatten_view_.ortho = proj.m[15] == 1.0f;
  /* (Review 343: the camera's own lens, the same in every view whatever its shape - a physical camera's Focal Length,
   * the one an object's lens is chosen against; else its vertical field of view on a 36 x 24 frame, which doesn't
   * change with the window's aspect as the horizontal term does.) */
  const Camera *c = cam ? cam : main_camera(*scene_);
  const float from_fov = finite_bits(proj.m[5]) ? 12.0f * std::fabs(proj.m[5]) : 0.0f;
  flatten_view_.focal = flatten_view_.ortho ? 0.0f : c && c->physical && finite_bits(c->focal_length) && c->focal_length > 0.0f ? c->focal_length : from_fov;
  const Vec3 up = view.inverse().dir({0, 1, 0});
  flatten_view_.up = finite_bits(up.x + up.y + up.z) && length(up) > 1e-6f ? normalize(up) : Vec3(0.0f, 1.0f, 0.0f);
}

/* The object a Camera Flatten's Pivot Object names (round 338): a bone of that name below it first (round 334's files
 * name bones, and a face mesh may share the head bone's name), then any object below it, then the scene's; null when
 * none is (or the pivot isn't an object). */
const GameObject *Editor::camera_flatten_pivot_object(const GameObject &owner, const CameraFlatten &cf) {
  if (cf.pivot != 2 || cf.bone.empty()) return nullptr;
  return named_from(owner, cf.bone);
}

const GameObject *Editor::named_from(const GameObject &owner, const std::string &name) {
  if (name.empty()) return nullptr;
  const GameObject *bone = nullptr, *any = nullptr;
  std::function<void(const GameObject &)> walk = [&](const GameObject &o) {
    if (o.name == name && !any) any = &o;
    if (o.name == name && !bone && o.get<Bone>()) bone = &o;
    for (const GameObject *c : o.children) walk(*c);
  };
  walk(owner);
  if (bone) return bone;
  return any ? any : scene_->find_by_name(name);
}

const GameObject *Editor::view_shapes_reference(const GameObject &owner, const ViewAngleShapes &vs) {
  if (const auto it = view_refs_.find(owner.id); it != view_refs_.end())
    if (const GameObject *known = scene_->find(it->second)) return known;
  const GameObject *ref = named_from(owner, vs.reference);
  if (!ref) ref = &owner;
  view_refs_[owner.id] = ref->id;
  return ref;
}

void Editor::set_view_lattices(bool on) {
  view_lattices_any_ = false;
  scene_->for_each([&](GameObject &g) {
    const Lattice *lt = g.lattice();
    if (!lt || !lt->align_to_camera) return;
    lt->view_on = on;
    lt->view_eye = flatten_view_.eye, lt->view_forward = flatten_view_.forward, lt->view_ortho = flatten_view_.ortho, lt->view_up = flatten_view_.up;
    view_lattices_any_ = view_lattices_any_ || on;
  });
}

bool Editor::view_lattice_on(const GameObject &g, bool game) const {
  if (!view_lattices_any_) return false;
  for (const auto &c : g.components) {
    const auto *lm = dynamic_cast<const LatticeModifier *>(c.get());
    if (!lm || !(game ? lm->show_in_render : lm->enabled) || lm->object.empty() || lm->strength == 0.0f) continue;  // (as the kind evaluates it)
    const GameObject *t = scene_->find_by_name(lm->object);
    if (t && t != &g && t->lattice() && t->lattice()->align_to_camera && t->lattice()->moved()) return true;
  }
  return false;
}

bool Editor::set_view_shapes(const GameObject &g, const MeshRenderer &mr, const Mesh &mesh) {
  mr.view_weights.clear();
  if (!flatten_view_.on || !view_shapes_any_ || mesh.shape_keys.empty()) return false;
  const GameObject *owner = nullptr;
  const ViewAngleShapes *vs = nullptr;
  for (const GameObject *o = &g; o && !vs; o = o->parent) {
    const auto *c = static_cast<const ViewAngleShapes *>(o->find_role(Component::RenderRole::ViewShapes));
    if (c && c->enabled && (o == &g || c->children)) vs = c, owner = o;
  }
  if (!vs) return false;
  float yaw = 0.0f, pitch = 0.0f;
  if (!view_angle_of(view_shapes_reference(*owner, *vs)->world_matrix(), flatten_view_.eye, flatten_view_.forward, flatten_view_.ortho, yaw, pitch)) return false;
  view_angle_weights(*vs, yaw, pitch, [&](const std::string &k) { return mesh.find_shape(k) >= 0; }, mr.view_weights);
  return !mr.view_weights.empty();
}

/* The pivot of a Camera Flatten: the middle of its object's and the meshes' below it bounds, its origin, or the object
 * its Pivot Object names (camera_flatten_pivot_object) - else the bounds' middle. */
Vec3 Editor::camera_flatten_pivot(const GameObject &owner, const CameraFlatten &cf) {
  const auto it = flatten_pivots_.find(owner.id);
  if (it != flatten_pivots_.end()) return it->second;
  Vec3 p = owner.world_position();
  AABB b;
  std::function<void(const GameObject &)> walk = [&](const GameObject &o) {
    if (o.get<MeshFilter>()) b.add(o.world_bounds());
    for (const GameObject *c : o.children) walk(*c);
  };
  walk(owner);
  const GameObject *bone = camera_flatten_pivot_object(owner, cf);
  if (bone) p = bone->world_position();
  else if (cf.pivot != 1 && b.valid()) p = b.center();
  flatten_pivots_[owner.id] = p;
  return p;
}

/* Round 334: the nearest Camera Flatten on the object or above it (one above only with Children on), applied to the
 * item's placement - T(p) . S_d(keep) . T(-p) . model - the true one kept for shading. */
void Editor::apply_camera_flatten(const GameObject &g, DrawItem &it) {
  const GameObject *owner = nullptr;
  const CameraFlatten *cf = nullptr;
  if (!flatten_any_) return;  // (none in the scene: no walk up for each item)
  for (const GameObject *o = &g; o && !cf; o = o->parent) {
    const CameraFlatten *c = static_cast<const CameraFlatten *>(o->find_role(Component::RenderRole::CameraFlatten));
    if (c && c->enabled && (o == &g || c->children)) cf = c, owner = o;
  }
  if (!cf) return;
  /* (Round 343: below 0 the depth is stretched - forced perspective; Focal Length mode keeps the camera's focal length
   * over the object's own, as if seen through that lens from where the pivot keeps its size.) */
  const float amount = finite_bits(cf->amount) ? std::max(-1.0f, std::min(1.0f, cf->amount)) : 0.0f;
  const bool lens = cf->mode == 1 && flatten_view_.focal > 0.0f && finite_bits(cf->focal) && cf->focal > 0.0f;
  if (cf->mode == 1 && !lens) return;  // (Focal Length through an orthographic camera: no lens to match - as modelled)
  const float keep = lens ? std::max(0.02f, std::min(4.0f, flatten_view_.focal / cf->focal)) : std::max(0.02f, 1.0f - amount);
  if (std::fabs(keep - 1.0f) < 1e-4f) return;  // (a lens equal to the camera's, give or take float noise: as modelled - the GPU views keep it)
  const Vec3 p = camera_flatten_pivot(*owner, *cf);
  Vec3 d = cf->direction == 0 && !flatten_view_.ortho ? flatten_view_.eye - p : -flatten_view_.forward;
  const float len = length(d);
  if (!(len > 1e-6f)) d = -flatten_view_.forward;
  else d = d / len;
  it.shade_model = it.model;
  it.flattened = true;
  it.model = flatten_matrix(p, d, keep) * it.model;
}

/* Round 418: the render meshes a gather would build one after another (10,000 parts freshly separated or imported: 96 ms
 * inside the frame), built on every core first; each mesh's own build parallelises inside only when it is big. */
void Editor::prebuild_render_meshes(const Scene &s, bool game) {
  struct Cold {
    const Mesh *m;
    bool plain = false, editing = false;  // the variants wanted (a mesh shared with the Edit Mode object: both)
  };
  std::vector<Cold> cold;
  /* Each mesh once, all its variants in one job: objects share meshes (10,000 cubes are one) and a mesh's caches are
   * built on one thread (review 418: the plain and the Edit Mode variant of one mesh in two jobs raced). */
  std::unordered_map<const Mesh *, size_t> at;
  s.for_each([&](GameObject &g) {
    if (!g.active_in_hierarchy()) return;
    auto *mr = g.get<MeshRenderer>();
    auto *mf = g.get<MeshFilter>();
    if (!mr || !mr->enabled || !mf || !mf->mesh || blockout_uses_as_piece(g)) return;  // (round 480: a Blockout's mesh piece is not drawn)
    if (game ? !mr->show_in_renders : mr->display_as != 0) return;
    bool editing = !game && edit_mode_ && g.id == edit_obj_;
    const Mesh *m = g.evaluated_mesh(editing ? 2 : game ? 1 : 0);
    if (editing && m != mf->mesh.get()) editing = false;
    if (!m || (!editing && items_card_skin_ && m->skin_pose_holds()) || m->render_cache_warm(editing)) return;  // (round 519: the card poses it - the CPU kernel is not run for it)
    auto [it, fresh] = at.emplace(m, cold.size());
    if (fresh) cold.push_back({m});
    (editing ? cold[it->second].editing : cold[it->second].plain) = true;
  });
  if (cold.size() < 16) return;
  JobSystem::global().parallel_for((int64_t)cold.size(), 8, [&](int64_t a, int64_t b) {
    for (int64_t i = a; i < b; i++) {
      const Cold &c = cold[(size_t)i];
      if (c.plain) c.m->render_mesh(false);
      if (c.editing) c.m->render_mesh(true);
    }
  });
}

/* Round 436 (ADR 0115): whether a per-frame walk has anything to find. */
bool Editor::walk_due(const WalkMark &m) const {
  if (m.scene != scene_.get() || m.serial != scene_->serial || m.epoch != edit_epoch::now()) return true;
  return scene_hash_volatile() || hash_frame_ - m.frame >= (uint64_t)scene_hash_check_every_;
}

/* After the walk, with the counter as it was before it: what the walk changed itself (a shape rebuilt, a collider
 * fitted), or a worker's bump meanwhile, walks once more next frame - then it settles. */
void Editor::walk_done(WalkMark &m, uint64_t epoch_before) const {
  m.scene = scene_.get(), m.serial = scene_->serial, m.epoch = epoch_before, m.frame = hash_frame_;
}

/* Round 437: the files a render's materials read and the texture cache doesn't hold, loaded on a worker; the render
 * shows "preparing" and starts when they land (render_prefetch_poll). Only where jobs run on workers (a window, or a
 * headless editor that asked) - elsewhere the snapshot decodes them in its frame, on every core, as before. */
bool Editor::render_prefetch_start(bool preview, bool open_window) {
  const bool loaded = render_prefetched_;  // (the render its load was for: no second load)
  render_prefetched_ = false;
  if (!jobs_async() || render_prefetch_ || loaded) return false;
  std::vector<MaterialPtr> used;
  scene_->for_each([&](GameObject &g) {
    const MeshRenderer *mr = g.active_in_hierarchy() ? g.get<MeshRenderer>() : nullptr;
    if (mr && mr->enabled && mr->show_in_renders) used.insert(used.end(), mr->materials.begin(), mr->materials.end());
  });
  std::vector<std::pair<std::string, bool>> files;
  for (const MaterialPtr &m : used)
    if (m) m->texture_files(files);
  std::sort(files.begin(), files.end());
  files.erase(std::unique(files.begin(), files.end()), files.end());
  files.erase(std::remove_if(files.begin(), files.end(), [](const auto &f) { return texture_cached(f.first, f.second) != nullptr; }), files.end());
  if (files.size() < 2) return false;  // (one file: the snapshot's own decode is as quick)
  auto pf = std::make_unique<RenderPrefetch>();
  pf->preview = preview, pf->open_window = open_window, pf->scene = scene_.get(), pf->serial = scene_->serial, pf->files = files.size();
  RenderPrefetch *raw = pf.get();
  pf->thread = std::thread([raw, files = std::move(files)] {
    JobSystem::global().run_background([&] {
      JobSystem::global().parallel_for((int64_t)files.size(), 1, [&](int64_t a, int64_t b) {
        for (int64_t i = a; i < b; i++) (void)texture_load(files[(size_t)i].first, files[(size_t)i].second);
      });
    });
    raw->done.store(true, std::memory_order_release);
  });
  completed_reference_.clear();  // A cancelled prefetch must not certify the previous picture.
  render_prefetch_ = std::move(pf);
  render_prefetches_++;
  rendering_ = true;
  render_preview_ = preview;
  render_status_ = strprintf("%s: loading %zu textures...", preview ? "Preview" : "Render", render_prefetch_->files);
  ui_.redraw = true;
  return true;
}

/* Round 447: a landed batch makes every material resolve again (what landed shows; a file that won't decode is
 * published as failed, so its material resolves as missing for good); the next batch is what the views found missing
 * meanwhile, less what the cache holds. */
void Editor::texture_stream_land() {
  std::vector<std::pair<std::string, bool>> failed;
  std::vector<int64_t> failed_mtimes;
  for (size_t i = 0; i < tex_stream_->files.size(); i++) {
    if (tex_stream_->loaded[i]) continue;
    failed.push_back(tex_stream_->files[i]);
    failed_mtimes.push_back(tex_stream_->mtimes[i]);
  }
  texture_stream_set_failed(failed, failed_mtimes);
  streamed_files_ += tex_stream_->files.size();
  tex_stream_.reset();
  refresh_material_textures();
  ui_.redraw = true;
}

void Editor::texture_stream_poll() {
  if (tex_stream_ && tex_stream_->scene != (scene_ ? scene_->serial : 0)) tex_stream_.reset();  // (another scene: cancelled between two files, dropped)
  if (tex_stream_ && tex_stream_->done.load(std::memory_order_acquire)) texture_stream_land();
  if (upload_waiting_) {  // (the card's budget ran out last frame: the views draw again with the rest)
    upload_waiting_ = false;
    refresh_material_textures();
    ui_.redraw = true;
  }
  /* Round 458: meshes the card's byte budget held back - the views draw again with the next share; the frame no mesh was
   * left waiting ends the queue (its life printed, for the timing runs). */
  if (mesh_waiting_) {
    mesh_waiting_ = false;
    refresh_material_textures();  // (the views' keys move: the Scene view draws again, its items' instances rebuilt)
    ui_.redraw = true;
  }
  else if (mesh_drain_t0_ >= 0) {
    mesh_drain_ms_ = (clock_now() - mesh_drain_t0_) * 1000.0;
    mesh_drain_t0_ = -1;
    Log::info("Every mesh is on the card, %.0f ms after the first was left waiting", mesh_drain_ms_);
  }
  std::vector<std::pair<std::string, bool>> files;
  if (tex_stream_) return;  // (what the views note meanwhile waits: the landed batch makes them resolve - and note - again)
  if (!take_texture_stream_misses(files)) return;
  /* (Round 458: nor a file whose failure holds - a view drawn later, a mesh that waited for the card's budget, can note a file while its batch is in flight, and the batch's failure is published after: it is not tried again.) */
  files.erase(std::remove_if(files.begin(), files.end(), [&](const auto &f) { return texture_cached(f.first, f.second) != nullptr || texture_stream_failed(f.first, f.second); }), files.end());
  if (files.empty()) refresh_material_textures();  // (the cache held them all: the materials resolve again with them)
  else texture_stream_start(std::move(files));
}

void Editor::texture_stream_run(TextureStream &st) {
  auto load_one = [&st](int64_t i) {
    if (st.cancel.load(std::memory_order_relaxed)) return;
    const auto &f = st.files[(size_t)i];
    st.loaded[(size_t)i] = texture_load(f.first, f.second) != nullptr;
  };
  JobSystem::global().run_background([&] {
    JobSystem::global().parallel_for((int64_t)st.files.size(), 1, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++) load_one(i);
    });
  });
  st.done.store(true, std::memory_order_release);
}

void Editor::texture_stream_start(std::vector<std::pair<std::string, bool>> files) {
  auto st = std::make_unique<TextureStream>();
  st->files = std::move(files);
  st->loaded.assign(st->files.size(), 0);
  st->scene = scene_ ? scene_->serial : 0;
  for (const auto &f : st->files) st->mtimes.push_back(texture_file_mtime(f.first));
  TextureStream *raw = st.get();
  st->thread = std::thread([raw] { texture_stream_run(*raw); });
  tex_stream_ = std::move(st);
  stream_batches_++;
  ui_.redraw = true;
}

void Editor::render_prefetch_poll() {
  if (!render_prefetch_ || !render_prefetch_->done.load(std::memory_order_acquire)) return;
  std::unique_ptr<RenderPrefetch> pf = std::move(render_prefetch_);  // (joined as it goes)
  const bool preview = pf->preview, open_window = pf->open_window;
  pf.reset();
  const bool wanted = rendering_;  // (a Stop while the textures loaded: nothing follows)
  rendering_ = false;
  if (!wanted) {
    render_status_ = "Render stopped while its textures loaded";
    return;
  }
  /* (The scene shown now, even if an undo or an open replaced it meanwhile - the render was asked for: review 437.) */
  render_prefetched_ = true;
  start_final_render(preview, open_window);
}

/* Round 437: `perf mark`'s note on its longest frame - the parts over 5 ms, so a stall says where it was. */
std::string Editor::worst_frame_parts() const {
  const FrameProfile &p = perf_mark_worst_prof_;
  // These scopes nest. In particular, UI includes input and job landing.
  if (p.detailed_mark)
    return strprintf(" (input events %.2f, job landing %.2f, UI %.2f, geometry gather %.2f, Scene view %.2f, Game view %.2f, "
                     "preview %.2f, GPU path %.2f, mesh uploads %.2f, present %.2f, deferred %.2f, undo %.2f, render start %.2f, render landing %.2f ms)",
                     p.ms_input_events, p.ms_job_landing, p.ms_ui, p.ms_collect, p.ms_scene3d, p.ms_game,
                     p.ms_preview, p.ms_gpu, p.ms_mesh_uploads, p.ms_present, p.ms_deferred, p.ms_undo, p.ms_render_start, p.ms_render_land);
  const std::pair<const char *, double> parts[] = {{"Scene view", p.ms_scene3d}, {"Game view", p.ms_game}, {"preview", p.ms_preview},
                                                   {"GPU path", p.ms_gpu}, {"render start", p.ms_render_start}, {"render landing", p.ms_render_land},
                                                   {"UI", p.ms_ui}, {"undo", p.ms_undo}, {"deferred", p.ms_deferred}, {"present", p.ms_present}};
  std::string s;
  for (const auto &[name, ms] : parts)
    if (ms > 5.0) s += strprintf("%s%s %.1f", s.empty() ? "" : ", ", name, ms);
  return s.empty() ? std::string() : " (" + s + " ms)";
}

/* Round 436: the windowed check's line of the docked windows' own times, slowest first (those over 0.05 ms). */
void Editor::print_window_times(const FrameProfile &p0, const FrameProfile &p1, double frames) {
  std::vector<std::pair<double, int>> t;
  for (int k = 0; k < (int)WindowKind::Count && k < 32; k++) {
    const double ms = (p1.ms_window[k] - p0.ms_window[k]) / frames;
    if (ms > 0.05) t.push_back({ms, k});
  }
  std::sort(t.begin(), t.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  std::string line;
  for (const auto &[ms, k] : t) line += strprintf("%s%s %.2f", line.empty() ? "" : ", ", window_title((WindowKind)k), ms);
  std::printf("    the windows' own time: %s ms\n", line.empty() ? "none over 0.05" : line.c_str());
}

/* Round 436: two gathers of the same view the same (verify mode's check of a kept list): every field a view draws by. */
static bool same_draw_item(const DrawItem &a, const DrawItem &b) {
  if (a.mesh != b.mesh || a.id != b.id || a.materials != b.materials || a.lightmap != b.lightmap || a.lightmap_uv != b.lightmap_uv) return false;
  if (a.lightmap_dir != b.lightmap_dir || a.shadowmask != b.shadowmask || a.face_highlight != b.face_highlight || a.vertex_colors != b.vertex_colors) return false;
  if (a.material_colors != b.material_colors) return false;  // (task 0533)
  if (a.unlit != b.unlit || a.double_sided != b.double_sided || a.receive_shadows != b.receive_shadows || a.cast_shadows != b.cast_shadows) return false;
  if (a.use_probes != b.use_probes || a.realtime_lm != b.realtime_lm || a.always_cull != b.always_cull || a.flattened != b.flattened) return false;
  if (a.view_shaped != b.view_shaped || std::memcmp(&a.albedo, &b.albedo, sizeof(Vec3)) != 0 || a.specular != b.specular) return false;
  if (a.skin != b.skin || a.skin_stamp != b.skin_stamp || a.skin_note != b.skin_note) return false;  // (round 519)
  return std::memcmp(a.model.m, b.model.m, sizeof(a.model.m)) == 0;
}

static bool same_draw_items(const std::vector<DrawItem> &a, const std::vector<DrawItem> &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (!same_draw_item(a[i], b[i])) return false;
  return true;
}

/* Round 436 (ADR 0115): what a gather reads beside the scene - the view kind, Edit Mode's object and element, the
 * scene's lights or the headlight, the lighting shown (the bake or its preview) and whether it is stale. */
uint64_t Editor::items_key(bool game, bool want_tangents) {
  uint64_t h = scene_render_hash();
  auto mix = [&](uint64_t v) { h = (h ^ v) * kFnvPrime; };
  mix((uint64_t)game | (uint64_t)want_tangents << 1 | (uint64_t)edit_mode_ << 2 | (uint64_t)scene_lighting_ << 3 | (uint64_t)lm_stale_live_ << 4 |
      (uint64_t)lighting_manual() << 5 | (uint64_t)scene_->lighting.baked_gi << 6 | (uint64_t)(int)elem_ << 8 | (uint64_t)items_card_skin_ << 16);  // (round 519: a card view's items hold the rest render meshes of skinned objects)
  mix(edit_mode_ ? edit_obj_ : 0);
  /* (Review 436: whether this gather draws outlines by distance, LOD Groups' levels and Camera Flatten - F12 and
   * MoonRay gather into the Game view's slot with all three off.) */
  mix((uint64_t)outline_view_.on | (uint64_t)lod_view_.on << 1 | (uint64_t)flatten_view_.on << 2 | (uint64_t)flatten_view_.role << 4);
  const LightingData &ld = shown_lighting();
  mix((uint64_t)(uintptr_t)&ld);
  mix((uint64_t)(uintptr_t)ld.pages.data() ^ (uint64_t)ld.pages.size() << 48);
  mix((uint64_t)ld.entries.size() ^ (uint64_t)ld.dir_pages.size() << 32 ^ (uint64_t)ld.mask_pages.size() << 48);  // (round 444: the masks too)
  mix((uint64_t)scene_->lighting.directional_mode);
  mix((uint64_t)scene_->lighting.shadowmask_mode);  // (round 454)
  mix((uint64_t)std::hash<float>()(scene_->lighting.shadow_distance));
  return h;
}

/* The eye an outline's width and an LOD Group's level read (only when an item did). */
uint64_t Editor::items_view_key() const {
  uint64_t h = kFnvBasis;
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };
  const float o[5] = {outline_view_.eye.x, outline_view_.eye.y, outline_view_.eye.z, outline_view_.px_per_m, (float)(outline_view_.on | outline_view_.ortho << 1)};
  const float l[5] = {lod_view_.eye.x, lod_view_.eye.y, lod_view_.eye.z, lod_view_.half_focal, (float)(lod_view_.on | lod_view_.ortho << 1)};
  const FlattenView &fv = flatten_view_;  // (a camera-aligned lattice faces it)
  const float f[14] = {fv.eye.x, fv.eye.y, fv.eye.z, fv.forward.x, fv.forward.y, fv.forward.z, fv.up.x, fv.up.y, fv.up.z, fv.focal,
                       (float)fv.on, (float)fv.ortho, (float)fv.role, 0.0f};
  mix(o, sizeof(o));
  mix(l, sizeof(l));
  mix(f, sizeof(f));
  return h;
}

/* Round 436 (ADR 0115): a view's draw items kept while nothing they are made from changed - the scene's hash (the
 * change counter keeps that cheap) and items_key's rest; with an item that depends on the eye, the eye too. A scene
 * with a Camera Flatten or View Angle Shapes gathers every time in a camera's view: the gather fills per-collect side
 * tables. In verify mode (the render cache's) a kept list is gathered again and compared: a difference is a stale
 * picture. */
std::vector<DrawItem> Editor::collect_items(bool game, bool want_tangents) {
  uint64_t gen = 0;
  const bool card_skin = items_card_skin_;  // (round 519: this copy is for readers that draw or trace the posed render meshes)
  items_card_skin_ = false;
  const std::vector<DrawItem> &kept = collect_items_ref(game, want_tangents, &gen);
  items_card_skin_ = card_skin;
  view_perf::counters.item_copies++;
  view_perf::miss(view_perf::ItemsCopy);
  view_perf::Timed copy_time(view_perf::counters.items_copy_ms);
  return kept;
}

/* Round 563 (task 0545): the stand-ins a list just gathered points at, noted with the list when it is kept ... */
void Editor::skin_list_stands(ItemsCache &c) {
  c.stands.clear();
  if (!c.valid) return;
  for (const DrawItem &it : c.items) {
    if (!it.skin) continue;
    if (SkinStand *st = skin_stand_of(it)) c.stands.push_back(st);
  }
}

/* ... and stamped as seen each time the kept list is used in place of a gather: a view that keeps its list draws its stand-ins
 * as much as one that gathers them, so skin_prune_stands never lets go of one a kept list in use points at (before, another
 * view gathering every frame aged it out in 600 gathers - the kept list was dropped and the skin sent to the card again, a
 * hitch about every ten seconds: review 520's follow-up). The pointers are read only while the list is valid, and every
 * stand-in let go or replaced clears that first (skin_forget_kept_lists). */
void Editor::skin_stamp_kept(const ItemsCache &c) {
  for (SkinStand *st : c.stands) st->seen = skin_builds_;
}

/* The list itself, a reference into items_cache_: it holds until the next gather of the same [game][tangents] replaces it, so a
 * caller that keeps the reference (render_deferred) must not run another collect_items of that variant meanwhile. `gen` is the
 * list's generation, 0 for a list that isn't kept (it is still the cache's vector - cleared by the next gather). */
const std::vector<DrawItem> &Editor::collect_items_ref(bool game, bool want_tangents, uint64_t *gen) {
  /* (Of what is shown: the preview's own staleness while there is one.) */
  lm_stale_live_ = scene_->lighting.realtime_gi && !lighting_manual() &&
                   (!preview_data_.empty() ? preview_data_.scene_key != preview_scene_key_ : !lighting_data_.empty() && lighting_out_of_date());
  bool view_dep = false, lod = false;
  const int variant = game ? (lod_view_.on ? 1 : 2) : 0;  // (the Game view sets lod_view_; the Camera Preview and the rest do not: items_key differs, so each has an entry)
  ItemsCache &c = items_cache_[variant][want_tangents];
  const uint64_t base = items_key(game, want_tangents);
  const uint64_t view = items_view_key();
  /* (A render job's gather holds the outline shells its items point at - collect_hold_ - so it gathers: review 436.) */
  const bool hit = c.valid && c.base == base && (!c.view_dep || c.view == view) && !collect_hold_;
  assert(keeps_.cur_items != &c.items || hit);  // (a gather that replaces the list render_deferred is working on)
  if (hit && !cache_verify_) {
    prof_.items_kept++;
    flatten_pivots_.clear(), view_refs_.clear();  // (as the gather leaves them for a scene without either)
    flatten_any_ = view_shapes_any_ = false;
    *gen = keeps_.items_gen[variant][want_tangents];
    skin_stamp_kept(c);
    return c.items;
  }
  view_perf::counters.item_gathers++;
  // Only verification needs the old list during a gather. A moving object can invalidate a
  // large list every frame; refill its storage without growing a second list beside it.
  std::vector<DrawItem> verification_items;
  std::vector<DrawItem> &items = hit ? verification_items : c.items;
  items.clear();
  collect_items_build(game, want_tangents, view_dep, lod, items);
  if (items.capacity() > 1024 && items.size() < items.capacity() / 4)
    items.shrink_to_fit();  // A smaller scene or a newly hidden hierarchy releases the old allocation.
  const bool same = hit && same_draw_items(items, c.items);  // (verify mode: the kept list gathered again)
  if (hit && !same) note_render_cache_mismatch();
  c.base = base, c.view = view, c.view_dep = view_dep;
  c.flattening = flatten_any_ || view_shapes_any_;
  c.lod = lod;
  c.valid = !c.flattening && !c.lod && !skin_settling_;  // (round 519: a rest settling after shape keys counts gathers until it is back on the card)
  if (hit && !same) c.items = std::move(verification_items);
  skin_list_stands(c);
  if (c.valid && !same) keeps_.items_gen[variant][want_tangents] = view_keeps::next_items_gen();  // (a new list: what was kept of the old one is stale)
  *gen = c.valid ? keeps_.items_gen[variant][want_tangents] : 0;
  return c.items;
}

/* Round 506: Solid shading's items kept on the scene's hash, as the other lists are (its own cache per [game], its own generation:
 * the card's keeps below it work there too). The hash holds everything the items are made from - the objects' flags, meshes,
 * materials, placements - except what Edit Mode, Weight Paint and Sculpt put in them (the cage, the highlight, the weight colours:
 * per-frame state), so those frames gather as before. Verify mode gathers again and compares. */
const std::vector<DrawItem> &Editor::solid_items_ref(const Scene &s, bool game, uint64_t *gen) {
  ItemsCache &c = solid_cache_[game];
  *gen = 0;
  const bool kept_kind = view_perf::on(view_perf::SolidItems) && &s == scene_.get() && !edit_mode_ && !weight_paint_ && !vertex_paint_ && !sculpt_;
  uint64_t base = 0;
  bool hit = false;
  if (kept_kind) {
    base = scene_render_hash() ^ ((uint64_t)game + 1) * 0x9E3779B97F4A7C15ull ^ (items_card_skin_ ? 0xC2B2AE3D27D4EB4Full : 0);  // (round 520: a card view's items hold the rest render meshes of skinned objects)
    hit = c.valid && (c.base == base || view_perf::stale(view_perf::SolidItems));
    if (hit && !cache_verify_) {
      *gen = keeps_.solid_gen[game];
      view_perf::hit(view_perf::SolidItems);
      skin_stamp_kept(c);
      return c.items;
    }
  }
  view_perf::miss(view_perf::SolidItems);
  view_perf::counters.solid_item_builds++;
  std::vector<DrawItem> items = solid_items(s, game);
  const bool same = hit && same_draw_items(items, c.items);
  if (hit && !same) note_render_cache_mismatch();
  c.valid = kept_kind && !skin_settling_, c.base = base;  // (a rest settling after shape keys: gathered again until it is back on the card)
  if (!same) c.items = std::move(items);
  skin_list_stands(c);
  if (kept_kind && !same) keeps_.solid_gen[game] = view_keeps::next_items_gen();
  *gen = kept_kind ? keeps_.solid_gen[game] : 0;
  return c.items;
}

void Editor::collect_items_build(bool game, bool want_tangents, bool &view_dep, bool &lod, std::vector<DrawItem> &items) {
  BL_ZONE("collect_items");
  ProfileScope prof{prof_.ms_collect, {}};
  skin_settling_ = false;
  prebuild_render_meshes(*scene_, game);
  flatten_pivots_.clear();
  view_refs_.clear();
  flatten_any_ = view_shapes_any_ = false;
  set_view_lattices(flatten_view_.on);  // (round 342: an aligned lattice faces this view's camera, or moves nothing)
  if (flatten_view_.on)
    scene_->for_each([&](GameObject &g) {
      flatten_any_ = flatten_any_ || g.find_role(Component::RenderRole::CameraFlatten);
      view_shapes_any_ = view_shapes_any_ || g.find_role(Component::RenderRole::ViewShapes);  // (round 339)
    });
  scene_->for_each([&](GameObject &g) {
    if (!g.active_in_hierarchy()) return;
    auto *mr = g.get<MeshRenderer>();
    auto *mf = g.get<MeshFilter>();
    if (!mr || !mr->enabled || !mf || !mf->mesh || blockout_uses_as_piece(g)) return;  // (round 480: a Blockout's mesh piece is not drawn)
    if (game ? !mr->show_in_renders : mr->display_as != 0) return;  // wire / bounds: drawn as overlays
    bool editing = !game && edit_mode_ && g.id == edit_obj_;
    /* Edit Mode shows the modifiers set to Show in Edit Mode over the cage; renders use Show in Renders. */
    /* (Round 339: through a camera, View Angle Shapes' weights - the camera views' own slots, 3 and 4.) */
    const bool shaped_keys = !editing && set_view_shapes(g, *mr, *mf->mesh);
    const bool view_shaped = shaped_keys || (!editing && view_lattice_on(g, game));  // (round 342: a camera-aligned lattice too)
    const Mesh *m = g.evaluated_mesh(editing ? 2 : (game ? 1 : 0) + (view_shaped ? 3 + 2 * flatten_view_.role : 0));
    if (game && m && lod_view_.on && g.get<LODGroupComponent>()) lod = true;  // (round 436: its level is the eye's, its mesh a cache's)
    if (game && m) m = lod_for_view(g, *m);  // (round 363: an LOD Group's level for its height on screen; nullptr culled)
    if (editing && m != mf->mesh.get()) editing = false;  // a modifier result: shade it normally
    if (!m) return;
    /* (Round 519: a camera's reshaping of the vertices - view-angle shape keys, a camera-aligned lattice - reads the posed
     * vertices: such a mesh never becomes a card-skin item, nor touches the stand-ins of the views' own rests. Round 522: a
     * Camera Flatten only moves the item's matrix, and the Game view turns the flatten view on for every gather - so it no
     * longer keeps every skin in the Game view on the CPU, as the timed rows found: 8 MB of posed meshes sent a frame.) */
    const bool card_skin = items_card_skin_;
    if (view_shaped) items_card_skin_ = false;
    skin_kind_ = game ? 1 : 0;
    DrawItem it = mesh_draw_item(g, *m, *mr, want_tangents, editing);
    items_card_skin_ = card_skin;
    if (items_card_skin_ && editing && g.get<SkinModifier>()) it.skin_note = "a skinned mesh in Edit Mode, its cage drawn on the CPU", skin_reason_ = it.skin_note;
    it.view_shaped = view_shaped;
    view_dep = view_dep || view_shaped;
    if (flatten_view_.on && !editing) apply_camera_flatten(g, it);  // (round 334: the Game view and renders only)
    if (editing && elem_ == EditElement::Face) it.face_highlight = &face_sel_;
    /* (A view-shaped mesh has the plain one's topology and UVs: its lightmap is the plain mesh's - round 339.) */
    const Mesh *lit = view_shaped ? g.evaluated_mesh(game ? 1 : 0) : m;
    if (!editing && lit && mr->contribute_gi && mr->receive_gi == 0 && (game || scene_lighting_)) attach_lightmap(g, *lit, it);  // not under the headlight
    it.use_probes = !editing && !it.lightmap && (game || scene_lighting_);
    it.realtime_lm = !editing && mr->contribute_gi && mr->receive_gi == 0 && (game || scene_lighting_);
    items.push_back(it);
    if (editing) return;  // (no outline over the cage)
    /* The line's width by the object's distance from this view's eye (task 0149); a scaled shell keeps its own slot,
     * so a path tracer holding the plain one isn't left with a freed mesh. */
    const Component *oc = g.find_role(Component::RenderRole::Outline);
    if (!oc || !oc->enabled) return;
    const Outline &ol = *static_cast<const Outline *>(oc);
    view_dep = view_dep || outline_view_.on;  // (round 436: the line's width is the eye's)
    const float scale = world_scale_of(it.flattened ? it.shade_model : it.model);  // (a flattened object's true size: the line's width)
    const float dist = outline_view_.ortho ? 1.0f : length(g.world_bounds().center() - outline_view_.eye);
    const float tscale = outline_view_.on ? ol.outline_distance_scale(dist, outline_view_.px_per_m, scale, game ? 1 : 0) : 1.0f;
    DrawItem o;
    const int shell_slot = view_shaped && tscale == 1.0f ? 6 + flatten_view_.role : (game ? 1 : 0) + (tscale != 1.0f ? 4 : 0);  // (round 339: a role's own)
    if (outline_draw_item(g, *m, it, shell_slot, tscale, o)) items.push_back(o);
  });
  set_view_lattices(false);  // (out of this collect: the Scene view, exports and bakes see the model)
  if (items_card_skin_) skin_prune_stands();
}

/* A mesh's draw item as every view builds it (the import preview too, task 0152). */
DrawItem Editor::mesh_draw_item(const GameObject &g, const Mesh &m, const MeshRenderer &mr, bool want_tangents, bool editing) {
  DrawItem it;
  if (!(items_card_skin_ && !editing && skin_card_item(g, m, want_tangents && needs_tangents(mr.materials), it)))  // (round 519: a skinned mesh the card poses is not given its posed render mesh)
    it.mesh = want_tangents && needs_tangents(mr.materials) ? &m.render_mesh_tangents(editing) : &m.render_mesh(editing);
  it.model = g.world_matrix();
  const Material &mat0 = *mr.material(0);
  it.albedo = mat0.base_color;
  it.specular = mat0.specular * 0.5f;
  it.unlit = mat0.unlit || mat0.shading_model == 2;  // (task 0247)
  it.double_sided = editing;
  for (auto &mp : mr.materials)
    if (mp && mp->double_sided) it.double_sided = true;
  it.materials = &mr.materials;
  it.receive_shadows = mr.receive_shadows;
  it.cast_shadows = mr.cast_shadows;  // (round 415)
  it.id = (uint32_t)g.id;
  /* Task 0533: the vertex colours, only where a material reads them (worked out here, on the main thread). */
  for (const MaterialPtr &mp : mr.materials)
    if (mp && mp->vertex_color) {
      it.material_colors = m.render_vertex_colors(*it.mesh);
      break;
    }
  return it;
}

/* Toon outlines (ADR 0020): the inverted hull as its own item, back faces always culled. False without a hull. */
bool Editor::outline_draw_item(const GameObject &g, const Mesh &m, const DrawItem &it, int slot, float thickness_scale, DrawItem &o) {
  const Component *oc = g.find_role(Component::RenderRole::Outline);
  if (!oc || !oc->enabled) return false;
  const Outline &ol = *static_cast<const Outline *>(oc);
  const Mesh *shell = ol.shell(m, world_scale_of(it.flattened ? it.shade_model : it.model), slot, thickness_scale);  // (a flattened object's true size: the same shell from any camera)
  if (!shell) return false;
  if (collect_hold_) collect_hold_->push_back(ol.shell_held(shell));  // (round 412: a render job keeps the shell while it draws)
  o = DrawItem();
  /* Round 521: the shell of a posed skin is a skin of its own (the rest's shell, the body's bones): a card view gets its stand-in and
   * palette, the CPU its render mesh posed once, lazily - the shell is never built again for a pose. Its stand-ins are the views' kinds
   * 2 and 3, apart from the body's. */
  const int kind = skin_kind_;
  skin_kind_ = kind + 2;
  const bool on_card = items_card_skin_ && it.skin && shell->skin_pose && skin_card_item(g, *shell, false, o);
  skin_kind_ = kind;
  if (!on_card) o.mesh = &shell->render_mesh();
  o.model = it.model;
  o.albedo = ol.materials()[0]->base_color;  // (NaN-free)
  o.unlit = true;
  o.materials = &ol.materials();
  o.receive_shadows = false;
  o.always_cull = true;
  o.id = it.id;
  return true;
}

/* A Light component as the renderers see it (all four types, temperature applied). */
RenderLight to_render_light(const GameObject &g, const Light &l, bool gamma_intensity) {
  RenderLight rl;
  rl.type = l.type == 1 ? RenderLight::Point : l.type == 2 ? RenderLight::Spot : l.type == 3 ? RenderLight::Area : RenderLight::Directional;
  const Quat q = g.world_rotation();
  rl.direction = normalize(q.rotate({0, 0, 1}));
  rl.right = normalize(q.rotate({1, 0, 0}));
  rl.position = g.world_position();
  rl.color = l.final_color();
  rl.intensity = l.intensity;
  if (gamma_intensity) {  // (Unity's built-in pipeline, lightsUseLinearIntensity off: (colour x intensity) in gamma, then linear - every renderer and bake alike)
    auto lin = [](float v) { return v <= 1.0f ? srgb_to_linear(v) : std::pow(v, 2.2f); };
    const Vec3 c = rl.color;
    rl.color = Vec3(lin(linear_to_srgb(std::max(0.0f, c.x)) * l.intensity), lin(linear_to_srgb(std::max(0.0f, c.y)) * l.intensity), lin(linear_to_srgb(std::max(0.0f, c.z)) * l.intensity));
    rl.intensity = 1.0f;
  }
  rl.bake_mode = std::max(0, std::min(2, l.mode));
  rl.range = l.range;
  const float outer = std::max(1.0f, std::min(179.0f, l.spot_angle)) * 0.5f;
  const float inner = std::min(outer, std::max(0.0f, l.inner_spot_angle) * 0.5f);
  rl.cos_outer = std::cos(outer * kDeg2Rad);
  rl.cos_inner = std::cos(inner * kDeg2Rad);
  rl.disk = l.area_shape == 1;
  rl.shadows = l.shadows != 0;  // (round 401: Unity's No Shadows)
  if (l.shadows == 2) rl.shadow_radius = l.shadow_radius, rl.shadow_angle = l.shadow_angle;  // (round 424: the bake's - Soft Shadows only, as Unity's LightmapperUtils takes them)
  /* The object's scale stretches an area light, as in Blender. */
  const Mat4 &w = g.world_matrix();
  rl.width = l.area_width * length(w.dir({1, 0, 0}));
  rl.height = l.area_height * length(w.dir({0, 1, 0}));
  return rl;
}

// ADR 0205. Use only light-owned stacks. A mesh on the same object retains all modifiers.
static bool light_stage(const Component &c, bool render) {
  return (render ? c.show_in_render : c.enabled) && c.is_modifier() &&
         (dynamic_cast<const ArrayModifier *>(&c) || dynamic_cast<const CurveModifier *>(&c) ||
          dynamic_cast<const MirrorModifier *>(&c));
}

uint64_t light_stack_key(const GameObject &g, bool render) {
  if (g.components.size() < 2 || !light_stack_owner(g)) return 0;
  uint64_t key = 0;
  for (const auto &c : g.components) if (light_stage(*c, render)) {
    // The eye and camera toggles are independent. Hash fields only after filtering the stage.
    key = fnv1a_str(c->type_name(), key);
    key = (key ^ hash_reflect([&](Reflector &r) { c->reflect(r); })) * kFnvPrime;
    key = (key ^ c->modifier_dependency_hash()) * kFnvPrime;
  }
  return key;
}

// Channel assignment lives in LightingData::light_modes. Keep the owner's existing
// slot for its first light. The others need distinct slots even for the fifth
// Mixed light, which spills from a four-channel Shadowmask to a fully baked copy.
LightBakeKeys::LightBakeKeys(const Scene &scene) {
  // Normal sources use 10 | owner (52 bits) | ordinal (10 bits). Reserve the
  // separate 11 prefix for oversized owners and blocks occupied by loaded IDs.
  constexpr uint64_t large = uint64_t(1) << 52, escape = uint64_t(3) << 62;
  // An imported UINT64_MAX cannot advance the next-ID counter.
  if (scene.next_id() <= large && !scene.find(~uint64_t(0))) return;
  std::set<uint64_t> displaced, occupied;
  scene.for_each([&](GameObject &g) {
    if (g.id >= large) displaced.insert(g.id);
    if (g.id >= escape) occupied.insert(g.id & ~uint64_t(1023));
    else if (g.id >> 63) displaced.insert((g.id >> 10) & (large-1));
  });
  // Reserve whole blocks in canonical order, independently of traversal, the
  // current modifier count and the choice of viewport or render stack.
  for (uint64_t owner : displaced) {
    uint64_t block = escape | (fnv1a(&owner, sizeof(owner)) << 10);
    while (!occupied.insert(block).second) block = escape | (block + 1024);
    overflow_.emplace(owner, block);
  }
}

uint64_t LightBakeKeys::key(uint64_t owner, size_t ordinal) const {
  if (!ordinal) return owner;
  const auto it = overflow_.find(owner);
  const uint64_t block = it == overflow_.end() ? (uint64_t(1) << 63) | (owner << 10) : it->second;
  return block | ordinal;
}

namespace {
struct EmitterPose {
  Vec3 p{}, forward{0,0,1}, right{1,0,0};
  bool oriented = false;  // Translation alone keeps the authored light frame.
};
bool finite_pose(Vec3 p) { return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z); }

void array_emitters(std::vector<EmitterPose> &poses, const ArrayModifier &a) {
  constexpr size_t limit = 1000;
  const bool radial = a.mode == 1;
  const Vec3 offset = a.relative_offset + a.constant_offset;
  const float step = length(offset);
  if (!finite_bits(step) || step <= 1e-6f) return;
  int n = std::clamp(a.count, 1, int(limit));
  if (!radial && (a.fit_type == 1 || a.fit_type == 2)) {
    const float len = a.fit_type == 1 ? a.fit_length : array_curve_length(a);
    if (!finite_bits(len) || len <= 0) return;
    n = int(std::clamp(std::floor(double(len)/step + 1e-4), 1.0, double(limit)));
  }
  if (n == 1) return;
  const size_t original = poses.size();
  poses.reserve(std::min(limit, original * n));
  Vec3 axis{};
  axis[std::clamp(a.radial_axis, 0, 2)] = 1;
  if (radial) {
    if (!finite_bits(a.radial_angle) || std::fabs(a.radial_angle) < 1e-6f ||
        length(cross(axis,offset)) <= 1e-6f) return;
    for (auto &pose : poses) pose.p += offset;
  }
  for (int i = 1; i < n && poses.size() < limit; ++i) {
    const Quat turn = radial ? Quat::axis_angle(axis, a.radial_angle*kDeg2Rad*i/n) : Quat{};
    for (size_t j = 0; j < original && poses.size() < limit; ++j) {
      auto pose = poses[j];
      if (radial) {
        pose.p = turn.rotate(pose.p);
        pose.forward = turn.rotate(pose.forward);
        pose.right = turn.rotate(pose.right);
        pose.oriented = true;
      } else pose.p += offset * float(i);
      poses.push_back(pose);
    }
  }
}

void bend_emitters(std::vector<EmitterPose> &poses, const GameObject &g, const CurveModifier &bend) {
  const auto *target = g.scene && !bend.object.empty() ? g.scene->find_by_name(bend.object) : nullptr;
  const auto *curve = target && target != &g ? target->get<Curve>() : nullptr;
  if (!curve) return;
  const int k = std::clamp(bend.deform_axis, 0, 5), ax = k % 3, up = ax == 1 ? 2 : 1, side = 3-ax-up;
  const auto path = curve_deform_path(*curve, g.world_matrix().inverse() * target->world_matrix(), k);
  if (!path.valid()) return;
  const float sign = k >= 3 ? -1.f : 1.f;
  for (auto &pose : poses) {
    Vec3 p, tangent, normal;
    float radius;
    path.at(sign * pose.p[ax], p, tangent, normal, radius);
    const auto binormal = cross(tangent, normal) * (ax == 2 ? -sign : sign);
    auto lateral = [&](Vec3 v) { return normal * v[up] + binormal * v[side]; };
    auto rotate = [&](Vec3 v) { return tangent * (sign * v[ax]) + lateral(v); };
    pose.p = p + lateral(pose.p) * radius;
    pose.forward = rotate(pose.forward);
    pose.right = rotate(pose.right);
    pose.oriented = true;
  }
}
}  // namespace

void append_render_lights(std::vector<RenderLight> &out, const GameObject &g, const RenderLight &base, bool render) {
  std::vector<EmitterPose> poses;
  if (g.components.size() > 1 && light_stack_owner(g)) for (const auto &c : g.components) {
    if (!light_stage(*c, render)) continue;
    if (poses.empty()) poses.emplace_back();
    if (auto *a = dynamic_cast<ArrayModifier *>(c.get())) array_emitters(poses, *a);
    else if (auto *bend = dynamic_cast<CurveModifier *>(c.get())) bend_emitters(poses, g, *bend);
    else if (auto *mirror = dynamic_cast<MirrorModifier *>(c.get())) {
      const bool axes[] = {mirror->x, mirror->y, mirror->z};
      for (int axis = 0; axis < 3; ++axis) if (axes[axis]) {
        const auto original = poses.size();
        for (size_t i = 0; i < original && poses.size() < 1000; ++i) {
          auto copy = poses[i];
          if (std::fabs(copy.p[axis]) <= 1e-6f) continue;  // No double intensity on the mirror plane.
          copy.p[axis] *= -1;
          copy.forward[axis] *= -1;
          copy.right[axis] *= -1;
          copy.oriented = true;
          poses.push_back(copy);
        }
      }
    }
  }
  const size_t before = out.size();
  if (!poses.empty()) {
    const auto &world = g.world_matrix();
    for (const auto &pose : poses) {
      auto light = base;
      light.position = world.point(pose.p);
      if (pose.oriented) {
        // The path was sampled in inverse world space. Undo that full linear transform,
        // including reflection, and rebuild a perpendicular right axis for area lights.
        const Vec3 forward = normalize(world.dir(pose.forward));
        const Vec3 up = cross(forward, world.dir(pose.right));
        const Vec3 right = normalize(cross(up, forward));
        if (length_sq(forward) > 0.5f && length_sq(right) > 0.5f) {
          light.direction = forward;
          light.right = right;
        }  // A collapsed frame falls back to the source orientation.
      }
      if (finite_pose(light.position) && finite_pose(light.direction) && finite_pose(light.right))
        out.push_back(light);
    }
  }
  if (before == out.size()) out.push_back(base);
}


/* Round 415 (ADR 0109): point and spot lights whose range sphere lies wholly outside the view's frustum light nothing
 * the view shows (every visible point is in the frustum, and a lit point is within the range): left out of the view's
 * list before the CPU's per-pixel loop and the card's, so the picture is the same to the bit with fewer lights
 * walked. Suns and area lights stay. Returns how many were left out. */
static size_t cull_lights_to_view(LightingEnv &env, const Mat4 &vp) {
  float planes[6][4];
  for (int k = 0; k < 6; k++) {  // (Gribb-Hartmann: the clip rows; the near plane is the z row alone - z in 0..1, as the renderers clip)
    const int row = k / 2;
    const float sign = k % 2 ? -1.0f : 1.0f;
    for (int c = 0; c < 4; c++) planes[k][c] = k == 4 ? vp.at(2, c) : vp.at(3, c) + sign * vp.at(row, c);
    const float len = std::sqrt(planes[k][0] * planes[k][0] + planes[k][1] * planes[k][1] + planes[k][2] * planes[k][2]);
    if (!(len > 1e-20f) || !finite_bits(len)) return 0;  // (a degenerate view: every light kept)
    for (int c = 0; c < 4; c++) planes[k][c] /= len;
  }
  auto outside = [&](const RenderLight &l) {
    if ((l.type != RenderLight::Point && l.type != RenderLight::Spot) || !(l.range > 0.0f) || !finite_bits(l.range)) return false;
    const float range = std::max(l.range, 1e-3f);  // (the shaders' floor on the range)
    for (int k = 0; k < 6; k++)
      if (planes[k][0] * l.position.x + planes[k][1] * l.position.y + planes[k][2] * l.position.z + planes[k][3] < -range) return true;
    return false;
  };
  const size_t before = env.lights.size();
  env.lights.erase(std::remove_if(env.lights.begin(), env.lights.end(), outside), env.lights.end());
  return before - env.lights.size();
}

/* Round 451 (task 0427): the split's pieces. A black world (made once, never written after): no sky light or reflection. */
static const Environment &black_environment() {
  static const Environment black = [] {
    Environment e;
    e.mode = Environment::Color, e.color = Vec3(0.0f), e.strength = 0.0f;
    e.sky = e.equator = e.ground = Vec3(0.0f);
    e.compute_sh();
    return e;
  }();
  return black;
}

static void components_direct_only(LightingEnv &env, std::vector<DrawItem> &items) {
  for (DrawItem &it : items) {
    it.lightmap = it.lightmap_dir = it.shadowmask = nullptr, it.lightmap_uv = nullptr;
    it.rt_bounce = it.rt_sky = nullptr, it.rt_uv = nullptr;
    it.use_probes = false;
  }
  env.probes = nullptr, env.light_volumes = nullptr, env.gi = nullptr;
  env.reflection_probes.clear();
  env.environment = &black_environment();
  env.sky = env.equator = env.ground = Vec3(0.0f);
  /* Review 451: a Baked or Subtractive light is the lightmaps' (light_baked_here skips it only where a lightmap is) -
   * without them it would shine in realtime and count twice beside `indirect`. */
  std::vector<RenderLight> kept;
  int shadow_light = -1;
  for (size_t i = 0; i < env.lights.size(); i++) {
    if (env.lights[i].bake_mode == 2 || env.lights[i].bake_mode == 3) continue;
    if ((int)i == env.shadow_light) shadow_light = (int)kept.size();  // (the shadowed sun keeps its map at its new place)
    kept.push_back(env.lights[i]);
  }
  env.lights = std::move(kept);
  env.shadow_light = shadow_light;
  if (shadow_light < 0) env.shadow = nullptr;
}

std::string apply_render_components(const std::string &spec, LightingEnv &env, std::vector<DrawItem> &items) {
  std::string applied;
  for (const std::string &raw : split_list(spec, ',')) {
    const std::string w = to_lower(raw);
    if (w == "direct") components_direct_only(env, items);
    else if (w == "indirect") env.lights.clear(), env.shadow = nullptr, env.shadow_light = -1;
    else if (w == "noprobes") env.probes = nullptr, env.light_volumes = nullptr;
    else if (w == "noreflections") env.reflection_probes.clear();
    else {
      if (!w.empty()) Log::warn("BLENDITY_RENDER_COMPONENTS: %s isn't direct, indirect, noprobes or noreflections - ignored", w.c_str());
      continue;
    }
    applied += (applied.empty() ? "" : ",") + w;
  }
  return applied;
}

namespace {
bool same_light(const RenderLight &a, const RenderLight &b) {
  return a.type == b.type && a.bake_mode == b.bake_mode && std::memcmp(&a.direction, &b.direction, sizeof(Vec3)) == 0 &&
         std::memcmp(&a.right, &b.right, sizeof(Vec3)) == 0 && a.cos_outer == b.cos_outer && a.cos_inner == b.cos_inner && a.width == b.width &&
         a.height == b.height && a.disk == b.disk && std::memcmp(&a.position, &b.position, sizeof(Vec3)) == 0 &&
         std::memcmp(&a.color, &b.color, sizeof(Vec3)) == 0 && a.intensity == b.intensity && a.range == b.range && a.shadows == b.shadows &&
         a.shadow_radius == b.shadow_radius && a.shadow_angle == b.shadow_angle && a.baked_falloff == b.baked_falloff;
}

bool same_probe(const RenderProbe &a, const RenderProbe &b) {
  return std::memcmp(&a.position, &b.position, sizeof(Vec3)) == 0 && std::memcmp(&a.box_min, &b.box_min, sizeof(Vec3)) == 0 &&
         std::memcmp(&a.box_max, &b.box_max, sizeof(Vec3)) == 0 && a.projection == b.projection && a.intensity == b.intensity && a.blend == b.blend &&
         a.importance == b.importance && a.map == b.map;
}

/* Verify mode: the walks just made are what the keep held. */
bool same_lighting(const std::vector<RenderLight> &lights, const std::vector<RenderProbe> &probes, const Vec3 &sun, const view_keeps::LightingKeep &k) {
  if (lights.size() != k.lights.size() || probes.size() != k.probes.size() || std::memcmp(&sun, &k.sun, sizeof(Vec3)) != 0) return false;
  for (size_t i = 0; i < lights.size(); i++)
    if (!same_light(lights[i], k.lights[i])) return false;
  for (size_t i = 0; i < probes.size(); i++)
    if (!same_probe(probes[i], k.probes[i])) return false;
  return true;
}
}  // namespace

LightingEnv Editor::make_lighting(Vec3 eye, bool use_scene_lights, bool rasterized, bool render) {
  LightingEnv env;
  const EnvironmentSettings &es = scene_->environment;
  env.sky = es.sky;
  env.equator = es.equator;
  env.ground = es.ground;
  env.camera_pos = eye;
  env.shadowmask_mode = scene_->lighting.shadowmask_mode;  // (round 454: view settings - no rebake)
  env.shadow_distance = scene_->lighting.shadow_distance;
  env.view_transform = view_transform_from_setting(scene_->render.view_transform);
  env.exposure = scene_->render.exposure;
  env.unity_brdf = !scene_->unity.file.empty() && !unity_brdf_off();  // (round 405: a Unity scene's reflections weigh as Unity's BRDF does - lights or none)
  if (!use_scene_lights) {
    /* Blender "Studio" style headlight so unlit scenes stay readable. */
    RenderLight head;
    head.direction = normalize(cam_.forward() + cam_.up() * -0.3f + cam_.right() * 0.2f);
    head.intensity = 0.85f;
    env.lights.push_back(head);
    env.sky = env.equator = env.ground = Vec3(0.35f);
    return env;
  }
  /* The scene's lights (a Baked one only before its bake shows), its reflection probes with a bake, and the sky's sun: three
   * walks of the scene. Round 506 (keep 2): kept while the scene and what else they are made from hold still - the change counter,
   * or, when it moved only by transforms (a cube dragged: no structure bump), the placement of the lights and probes themselves -
   * walked again on an edit and, as the other walks are, on the interval. Everything made from the camera or the frame - the headlight, the exposure, the view transform - is above
   * and is made every frame. */
  // Scene and Game normally read identical lighting. Keep a second raster list only when a
  // light stack has different visibility. Either view can be the first to draw after an edit.
  using Visibility = view_keeps::LightingKeep::Visibility;
  const Visibility requested = render ? Visibility::Render : Visibility::Scene;
  const Visibility primary = keeps_.lighting[1].visibility;
  const bool other = primary != Visibility::Both && primary != requested;
  view_keeps::LightingKeep &lk = keeps_.lighting[!rasterized ? 0 : other ? 2 : 1];
  /* What the walks read beside the scene's objects: how they are asked, the gamma Unity's lights shine by, the bake shown (whose
   * light modes each light takes) and the probe bakes (their places in memory: a bake that lands is a new one). */
  const LightingData &ld = shown_lighting();
  uint64_t key = kFnvBasis;
  auto mix = [&](uint64_t v) { key = (key ^ v) * kFnvPrime; };
  mix((uint64_t)rasterized | (uint64_t)unity_lights_gamma() << 1 | (uint64_t)scene_->lighting.baked_gi << 2);
  mix((uint64_t)(uintptr_t)&ld), mix((uint64_t)ld.light_modes.size()), mix(lighting_gen_);
  mix((uint64_t)reflection_probe_bakes_.size()), mix(reflection_probe_gen_);
  mix(sky_world_orientation_key(es));
  mix(sky_sun_key(es));  // (round 542: the sky's sun is in the list)
  for (const auto &[id, bake] : reflection_probe_bakes_) mix(id), mix((uint64_t)(uintptr_t)&bake);
  const uint64_t epoch = edit_epoch::now(), structure = edit_epoch::structure();  // (read before the walks: a bump during them walks again next frame)
  const bool stale = view_perf::stale(view_perf::Lighting);  // (a test's: the invalidation skipped)
  auto tracked_stand = [&] {  // (the lights and probes are where the walks found them)
    if (view_perf::stale_for_test & view_perf::kStaleTrackedBit) return true;  // (a test's)
    for (const view_keeps::LightingKeep::Tracked &t : lk.tracked) {
      GameObject *o = scene_->find(t.id);
      if (!o || std::memcmp(o->world_matrix().m, t.world, sizeof(t.world)) != 0 ||
          t.light_stack != light_stack_key(*o, render)) return false;
    }
    return true;
  };
  const bool holds = view_perf::on(view_perf::Lighting) && in_frame_ && lk.valid &&
                     (lk.visibility == Visibility::Both || lk.visibility == requested) &&
                     (stale || (lk.stamp.scene == scene_.get() && lk.stamp.serial == scene_->serial && lk.key == key && lk.stamp.frame <= hash_frame_ &&
                                !scene_hash_volatile() && (lk.stamp.epoch == epoch || (lk.stamp.structure == structure && tracked_stand()))));
  const bool interval = holds && !stale && hash_frame_ - lk.stamp.frame >= (uint64_t)scene_hash_check_every_;
  if (holds && !interval && !cache_verify_) {
    env.lights = lk.lights;
    env.reflection_probes = lk.probes;
    view_perf::hit(view_perf::Lighting);
    lk.stamp.epoch = epoch;  // (checked against this counter now)
    const Vec3 kept_sun = lk.sun;
    update_environment(&kept_sun, nullptr);
    env.environment = &env_;
    return env;
  }
  view_perf::miss(view_perf::Lighting);
  view_perf::counters.light_walks++;
  {
    view_perf::Timed walk_time(view_perf::counters.lighting_ms);
    const LightBakeKeys bake_keys(*scene_);
    std::vector<view_keeps::LightingKeep::Tracked> tracked;
    bool split = false;
    bool sun_light = false;  // (an enabled Directional Light: it is the sky's sun)
    scene_->for_each([&](GameObject &g) {
      auto *l = g.get<Light>();
      if (l || g.get<ReflectionProbeComponent>()) {  // (their placement is what the keep is kept on)
        view_keeps::LightingKeep::Tracked t;
        t.id = g.id;
        t.light_stack = light_stack_key(g, render);
        std::memcpy(t.world, g.world_matrix().m, sizeof(t.world));
        tracked.push_back(t);
      }
      if (!g.active_in_hierarchy()) return;
      if (!l || !l->enabled) return;
      if (l->type == 0) sun_light = true;  // (a Baked one too: it still turns the sky, as update_environment's walk)
      /* A Baked light exists only through the bake (task 0021, as Unity): never rasterized, so no direct
       * light, shadow map or live bounce from it. Before a bake, Preview Lighting shows it (Bakery's way). */
      if (rasterized && l->mode == 2) return;
      RenderLight rl = to_render_light(g, *l, unity_lights_gamma());  // (review 401: a Unity scene's lights shine as Unity's do)
      /* What the lightmaps hold, not the light's current mode: a light baked as Baked and switched to
       * Realtime since must not shine twice, and one added since must not vanish. */
      if (!split && g.components.size() > 1 && light_stack_owner(g))
        for (const auto &c : g.components)
          if (light_stage(*c, false) != light_stage(*c, true)) {
            split = true;
            break;
          }
      const size_t first = env.lights.size();
      append_render_lights(env.lights, g, rl, render);
      for (size_t i = first; i < env.lights.size(); ++i) {
        const auto baked = ld.light_modes.find(bake_keys.key(g.id, i-first));
        env.lights[i].bake_mode = baked != ld.light_modes.end() && scene_->lighting.baked_gi ? baked->second : 0;
      }
    });
    env.reflection_probes = render_reflection_probes();  // (round 401)
    Vec3 sun = lk.sun;
    update_environment(nullptr, &sun);
    /* Round 542 (task 0522, Blender 5.3): with no Directional Light, the Sky world's sun lights the scene - in this list,
     * so the rasterizers and the path tracer take the same light. */
    const std::optional<RenderLight> sky_sun = sun_light ? std::nullopt : sky_sun_light(es, sun);
    if (sky_sun) env.lights.push_back(*sky_sun);
    /* Verify mode: the walks the keep would have answered with, compared to these. */
    if (holds && !interval && !same_lighting(env.lights, env.reflection_probes, sun, lk)) note_render_cache_mismatch();
    lk.lights = env.lights, lk.probes = env.reflection_probes, lk.sun = sun, lk.key = key, lk.valid = true;
    lk.visibility = split ? requested : Visibility::Both;
    lk.tracked = std::move(tracked);
    lk.stamp = {scene_.get(), scene_->serial, epoch, hash_frame_, structure, true};
  }
  env.environment = &env_;
  return env;
}

/* Round 401: every bake's map for the renderers, made when the bakes change (a fetch, a bake, a load) - on the main
 * thread, but capped at 1024 x 512 (review 401). */
void Editor::build_reflection_probe_maps() {
  for (const auto &[id, bake] : reflection_probe_bakes_) {
    auto &slot = reflection_probe_maps_[id];
    if (slot.first != &bake || !slot.second) slot = {&bake, reflection_probe_texture(bake)};
  }
}

/* Round 401: the reflection probes with a bake, as the rasterizers light with them - each box in world space, its map
 * built once per bake. */
std::vector<RenderProbe> Editor::render_reflection_probes() {
  std::vector<RenderProbe> out;
  scene_->for_each([&](GameObject &g) {
    const ReflectionProbeComponent *c = g.get<ReflectionProbeComponent>();
    if (!c || !c->enabled || !g.active_in_hierarchy()) return;
    const auto bake = reflection_probe_bakes_.find(g.id);
    if (bake == reflection_probe_bakes_.end()) return;
    auto &slot = reflection_probe_maps_[g.id];
    if (slot.first != &bake->second || !slot.second) slot = {&bake->second, reflection_probe_texture(bake->second)};
    if (!slot.second) return;
    RenderProbe p;
    p.position = g.world_position();
    c->world_box(g, p.box_min, p.box_max);
    p.projection = c->box_projection, p.intensity = c->intensity, p.blend = c->blend_distance, p.importance = c->importance;
    p.map = slot.second;
    out.push_back(p);
  });
  return out;
}

ProceduralTexturePtr Editor::world_texture(int &output) {
  auto &world = scene_->environment;
  std::string path;
  if (world.mode != 2 || !split_texture_ref(world.hdri.path, path, output)) return nullptr;
  ProceduralTexturePtr texture = texture_asset(path);
  if (texture && texture->surface) load_surface_record(*texture);
  return texture;
}

// Layer clones share mutable brush pixels. Workers must retain the pixels at dispatch.
size_t Editor::freeze_layer_paint(TextureLayerList &layers) {
  size_t bytes = 0;
  for (auto &layer : layers) {
    if (auto *paint = dynamic_cast<PaintLayer *>(layer.get()); paint && paint->images) {
      paint->images = std::make_shared<PaintImages>(*paint->images);
      const PaintImages &im = *paint->images;
      bytes += sizeof(im) + (im.color.capacity() + im.emit.capacity()) * sizeof(uint32_t) +
               im.rough.capacity() + im.metal.capacity() + im.height.capacity() + im.cover.capacity() + im.channels.capacity();
    }
    if (auto *children = layer->children()) bytes += freeze_layer_paint(*children);
    bytes += freeze_layer_paint(layer->mask_layers);
  }
  return bytes;
}

Editor::WorldTextureSnapshot Editor::snapshot_world_texture() {
  WorldTextureSnapshot snapshot;
  auto texture = world_texture(snapshot.output);
  if (texture && !procedural_texture_current_image(*texture, snapshot.output, env_.map)) {
    // A view may hold the previous surface or a small preview. Capture this revision for the job's worker.
    snapshot.texture = std::make_unique<ProceduralTexture>(*texture);
    freeze_layer_paint(snapshot.texture->layers);
  }
  return snapshot;
}

void Editor::WorldTextureSnapshot::finish(Environment &env) {
  if (!texture) return;
  auto image = std::make_shared<Texture>();
  image->name = texture->name + "#" + texture_output_name(output);
  image->build(texture->output(output), output == (int)TextureOutput::Albedo);
  env.map = std::move(image);
  env.compute_sh();
  texture.reset();
}

void Editor::update_environment(const Vec3 *sun_in, Vec3 *sun_out) {
  const EnvironmentSettings &es = scene_->environment;
  Vec3 sun = sun_in ? *sun_in : sky_world_sun(es);
  if (!sun_in) {
    scene_->for_each([&](GameObject &g) {
      if (auto *l = g.get<Light>())
        if (l->enabled && l->type == 0 && g.active_in_hierarchy()) sun = -normalize(g.world_rotation().rotate({0, 0, 1}));
    });
  }
  if (sun_out) *sun_out = sun;
  /* Cache key: everything the baked environment depends on. */
  uint64_t key = kFnvBasis;
  auto mix = [&](const void *p, size_t n) { key = fnv1a(p, n, key); };
  mix(&es.mode, 4);
  mix(&es.turbidity, 4);
  mix(&es.ground_albedo, 4);
  mix(&es.rotation, 4);
  mix(es.hdri.path.data(), es.hdri.path.size());
  if (es.mode == 1) mix(&sun, sizeof(sun));
  std::string asset;
  int output = 0;
  const bool procedural = es.mode == 2 && split_texture_ref(es.hdri.path, asset, output);
  if (procedural) {
    // An edit and a surface worker publishing its result both invalidate resolved material textures.
    const size_t generation = material_textures_generation();
    mix(&generation, sizeof(generation));
    const uint64_t registry = texture_assets_generation();
    mix(&registry, sizeof(registry));
  }
  env_.sky = es.sky;
  env_.equator = es.equator;
  env_.ground = es.ground;
  env_.color = es.color;
  env_.strength = es.strength;
  env_.rotation = es.rotation;
  env_.mode = (Environment::Mode)std::max(0, std::min(3, es.mode));
  /* The stylized sky and the fog (task 0248): cheap fields, copied every time (no key: they change nothing baked). */
  env_.sun_dir = length(sun) > 1e-6f ? normalize(sun) : Vec3(0.3f, 0.8f, 0.5f);
  env_.disc_cos = es.sun_disc > 0.0f ? std::cos(std::min(89.0f, es.sun_disc) * 0.5f * kDeg2Rad) : 2.0f;
  env_.disc_soft = es.sun_disc_softness, env_.disc_color = es.sun_disc_color;
  env_.band_width = std::max(0.0f, es.horizon_band), env_.band_color = es.horizon_band_color;
  env_.fog = es.fog, env_.fog_start = es.fog_start, env_.fog_end = es.fog_end, env_.fog_color = es.fog_color, env_.fog_far = es.fog_color_far;
  env_.fog_mode = es.fog_mode, env_.fog_density = es.fog_density;  // (round 401)
  if (key == env_key_) return;
  env_key_ = key;
  env_.map = nullptr;
  if (es.mode == 1) {
    env_.map = generate_sky_texture(sun, es.turbidity, es.ground_albedo, 512);
    env_.rotation = 0.0f;  // the sky is baked in world space
  }
  else if (es.mode == 2 && !es.hdri.empty()) {
    std::string err;
    if (procedural) {
      if (auto texture = world_texture(output)) {
        if (texture->surface) procedural_texture_set_async(texture->asset_path, true);
        env_.map = procedural_texture_output(*texture, output);
      }
    }
    else env_.map = generated_grid_texture(es.hdri.path);
    if (!env_.map) env_.map = texture_load(resolve_asset_path(es.hdri.path), false, &err);
    if (!env_.map) Log::warn("World HDRI: %s", err.c_str());
  }
  if ((es.mode == 1 || es.mode == 2) && !env_.map) env_.mode = Environment::Gradient;
  env_.compute_sh();
}

/* One object's part of the scene render hash (ADR 0009 / 0015). The parts that only change with a
 * transform, a material or the hierarchy (the world matrix, the flags, the material versions) are
 * memoised on the object, keyed by its transform version and the material pointers and versions;
 * everything that can change on its own (the evaluated-mesh keys with their modifiers, the light, the
 * probe volume) is hashed every time. `memo` false hashes everything from scratch (the tests compare). */
uint64_t Editor::object_render_hash(GameObject &g, bool memo) {
  uint64_t h = kFnvBasis;
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };  // 8 bytes a step: it runs for every view, every frame
  /* One pass over the components: a virtual call each instead of a dynamic_cast per type. */
  MeshRenderer *mr = nullptr;
  const PlanarReflection *plane = nullptr;
  Light *l = nullptr;
  ProbeVolume *pv = nullptr;
  Component *outline = nullptr, *flatten = nullptr, *vshapes = nullptr;
  bool bone = false;
  const LightProbeGroupComponent *pgroup = nullptr;
  const PointCloudObject *cloud = nullptr;  // (round 532: the views draw its splats)
  Component *pcloud = nullptr;  // (round 533: the path tracers trace splat clouds)
  for (auto &c : g.components) switch (c->render_role()) {
      case Component::RenderRole::PointCloud:
        if (!cloud) cloud = static_cast<const PointCloudObject *>(c.get()), pcloud = c.get();
        break;
      case Component::RenderRole::Outline: if (!outline) outline = c.get(); break;
      case Component::RenderRole::CameraFlatten: if (!flatten) flatten = c.get(); break;
      case Component::RenderRole::ViewShapes: if (!vshapes) vshapes = c.get(); break;
      case Component::RenderRole::Bone: bone = true; break;
      case Component::RenderRole::Planar: if (!plane) plane = static_cast<const PlanarReflection *>(c.get()); break;
      case Component::RenderRole::ProbeGroup: if (!pgroup) pgroup = static_cast<const LightProbeGroupComponent *>(c.get()); break;
      case Component::RenderRole::MeshRenderer: if (!mr) mr = static_cast<MeshRenderer *>(c.get()); break;
      case Component::RenderRole::Light: if (!l) l = static_cast<Light *>(c.get()); break;
      case Component::RenderRole::ProbeVolume: if (!pv) pv = static_cast<ProbeVolume *>(c.get()); break;
      default: break;
    }
  /* The hierarchy: a selected object's children get an outline of their own. */
  const uint64_t parent = g.parent ? g.parent->id : 0;
  /* Camera Flatten (round 334): what the Game view and the previews draw - its fields and its tick; on a root without
   * a mesh too, so the scene's hash moves for its children. */
  uint64_t flat_key = flatten ? hash_component(*flatten) ^ (uint64_t)flatten->enabled << 63 : 0;
  /* (Round 338: where its pivot object is - an empty moved by hand is hashed nowhere else.) */
  if (const GameObject *po = flatten ? camera_flatten_pivot_object(g, *static_cast<const CameraFlatten *>(flatten)) : nullptr) {
    const Vec3 at = po->world_position();
    flat_key = mix_bytes(flat_key, &at, sizeof(at));
  }
  /* (Round 339: View Angle Shapes' rows and where its reference is - the camera views' weights follow them.) */
  uint64_t view_key = 0;
  if (vshapes) {
    const Mat4 rw = view_shapes_reference(g, *static_cast<const ViewAngleShapes *>(vshapes))->world_matrix();
    view_key = mix_bytes(hash_component(*vshapes) ^ (uint64_t)vshapes->enabled << 63, rw.m, sizeof(rw.m));
  }
  if (!mr && !l && !pv) {
    mix(&parent, 8);
    mix(&flat_key, 8);
    mix(&view_key, 8);
    if (bone) {  // (the Scene view draws bones: a pose that moves only them - no skin - is a new picture: task 0281)
      const Mat4 w = g.world_matrix();
      mix(w.m, sizeof(w.m));
    }
    if (cloud) {  // (round 532: the views draw its splats - where it is, which cloud and its version, how)
      const Mat4 w = g.world_matrix();
      const PointCloud *d = cloud->data.get();
      const uint64_t key[4] = {d ? d->uid.v : 0, d ? d->version : 0,
                               (uint64_t)cloud->enabled | (uint64_t)g.active_in_hierarchy() << 1 | (uint64_t)(d ? (int)d->type : 0) << 2,
                               (uint64_t)std::hash<float>()(cloud->point_size)};
      mix(w.m, sizeof(w.m));
      mix(key, sizeof(key));
    }
    if (pcloud) {  // (round 533: a splat cloud moved or edited is a new traced picture and a new bake - its cloud's pointer and version)
      const Mat4 w = g.world_matrix();
      const uint64_t key = hash_component(*pcloud) ^ (uint64_t)pcloud->enabled << 63 ^ (uint64_t)g.active_in_hierarchy() << 62;
      mix(w.m, sizeof(w.m));
      mix(&key, 8);
    }
    if (pgroup) {  // (round 455: a probe moved - or the group - is a new bake: the lighting's out-of-date check re-runs; the Scene view draws them)
      const Mat4 w = g.world_matrix();
      const uint64_t key = pgroup->content_key() ^ (uint64_t)pgroup->enabled << 63 ^ (uint64_t)g.active_in_hierarchy() << 62;
      mix(w.m, sizeof(w.m));
      mix(&key, 8);
    }
    return h;
  }
  /* The flags the views draw by (Show in Renders, shadows, wireframe, Display As). */
  uint64_t flags = 0, materials_key = 0;
  if (mr) {
    flags = 1ull << 63 | (uint64_t)mr->enabled | (uint64_t)mr->show_wireframe << 1 | (uint64_t)mr->cast_shadows << 2 |
            (uint64_t)mr->receive_shadows << 3 | (uint64_t)mr->show_in_renders << 4 | (uint64_t)(uint32_t)mr->display_as << 8 |
            (uint64_t)mr->materials.size() << 16 | (uint64_t)mr->contribute_gi << 40 | (uint64_t)(uint32_t)mr->receive_gi << 41 | (uint64_t)blockout_uses_as_piece(g) << 50;  // (round 480: a Blockout's mesh piece drops out of the views)
    if (mr->enabled) {
      materials_key = kFnvBasis;
      for (auto &mp : mr->materials) {  // a material's version is an input of every object using it
        materials_key = (materials_key ^ (uint64_t)(uintptr_t)mp.get()) * kFnvPrime;
        materials_key = (materials_key ^ (mp ? mp->version : 0)) * kFnvPrime;
        if (mp && mp->axis_mode != 0)  // an axis material's parts as resolved (what is rendered; ADR 0018, one level)
          for (const MaterialPtr &part : mp->textures().axis) {
            materials_key = (materials_key ^ (uint64_t)(uintptr_t)part.get()) * kFnvPrime;
            materials_key = (materials_key ^ (part ? part->version : 0)) * kFnvPrime;
          }
      }
    }
  }
  GameObject::RenderHashMemo &m = g.render_memo;
  const Mat4 &world = g.world_matrix();  // cleans the dirty flag: a later change bumps the version
  if (memo && m.valid && m.transform_version == g.transform_version && m.id == g.id && m.parent_id == parent && m.flags == flags &&
      m.materials_key == materials_key)
    h = m.hash;
  else {
    mix(&parent, 8);
    mix(&g.id, 8);
    mix(world.m, sizeof(float) * 16);
    if (mr) {
      const uint64_t f = flags & ~(1ull << 63);
      mix(&f, 8);
      mix(&materials_key, 8);  // the materials' pointers and versions, an axis material's parts included
    }
    m.transform_version = g.transform_version;
    m.id = g.id;
    m.parent_id = parent;
    m.flags = flags;
    m.materials_key = materials_key;
    m.hash = h;
    m.valid = true;
  }
  if (mr && mr->enabled) {
    /* What each kind of evaluated mesh is made from, without evaluating it (a modifier stack would
     * run every frame): renders (Show in Renders), the viewport, and Edit Mode's cage. Every time: a
     * modifier's fields change on their own. */
    uint64_t k[3];
    g.evaluated_keys(k);
    const uint64_t egen = g.eval_generation();  // (round 413: a stack's result adopted from a worker is a new picture)
    mix(&egen, 8);
    mix(k, sizeof(k));
    /* Settled tangents (ADR 0034): the same mesh drawn a little differently - the views draw again, nothing that
     * keys on the evaluated meshes (a modifier stack's cache) sees a change. */
    if (const MeshFilter *mf = g.mesh_filter(); mf && mf->mesh) mix(&mf->mesh->looks, 8);
  }
  if (outline) {  // a toon outline's thickness, colour and on / off (ADR 0020)
    const uint64_t oh = hash_component(*outline) ^ (uint64_t)outline->enabled << 63;
    mix(&oh, 8);
  }
  if (flatten) mix(&flat_key, 8);
  if (vshapes) mix(&view_key, 8);
  if (pv) {  // where the probes go (the volume box, remembered between frames, keys on this)
    const uint64_t ph = hash_component(*pv) ^ (uint64_t)pv->enabled << 63;
    mix(&ph, 8);
  }
  if (plane && plane->enabled && mr && mr->enabled && plane->strength > 0) {
    planar_ids_.push_back(g.id);
    mix(&plane->quality, sizeof(plane->quality));
    mix(&plane->strength, sizeof(plane->strength));
  }
  if (pgroup) {  // (round 455: a group on an object that also draws a mesh or a light; the world matrix is hashed above)
    const uint64_t key = pgroup->content_key() ^ (uint64_t)pgroup->enabled << 63 ^ (uint64_t)g.active_in_hierarchy() << 62;
    mix(&key, 8);
  }
  if (l && l->enabled) {
    /* Every field of the light (colour temperature, spot angles, area size, shadows...):
     * a change to any of them re-renders the Camera Preview and the Rendered view. */
    const uint64_t lh = hash_component(*l);
    mix(&lh, 8);
    const uint64_t viewport = light_stack_key(g, false), render = light_stack_key(g, true);
    if (viewport || render) { mix(&viewport, 8); mix(&render, 8); }
  }
  return h;
}

/* Round 435 (ADR 0115): while nothing an edit goes through has moved the change counter, the scene is the one last
 * hashed - kept, not walked (Shinano's views walked it 0.98 ms a frame, 50,000 cubes far more). Walked again when the
 * counter, the scene, the tail (the environment, a bake's or a texture's generation) moves, while the scene changes
 * behind the counter (Play, a clip, a stroke, Live Link), and on the first call of every `scene_hash_check_every_`th
 * frame - where a walk that disagrees with the kept hash is a writer the counter missed: counted, warned once, and the
 * walked hash used. */
uint64_t Editor::scene_render_hash(bool memo) {
  if (!memo) return scene_render_hash_walk(false);
  const uint64_t tail = scene_hash_tail();
  SceneHashMemo &m = scene_hash_memo_;
  /* (Outside a frame - a test asking between frames - every call walks. A write made between frames and asked about
   * only inside the next one is the check's to find: every frame in a headless editor, every 8th in a window.) */
  const bool same = in_frame_ && m.valid && m.scene == scene_.get() && m.serial == scene_->serial && m.epoch == edit_epoch::now() &&
                    m.tail == tail && !scene_hash_volatile();
  const bool check_due = m.frame != hash_frame_ && hash_frame_ - m.checked >= (uint64_t)scene_hash_check_every_;
  if (same && !check_due) {
    prof_.scene_hash_reuses++;
    m.frame = hash_frame_;
    return m.hash;
  }
  const uint64_t epoch = edit_epoch::now();  // (read before the walk: a bump during it walks again next call)
  const uint64_t h = scene_render_hash_walk(true) ^ tail;
  if (same && h != m.hash) {
    prof_.scene_hash_misses++;
    if (scene_hash_misses_++ == 0) Log::warn("The views' scene hash: a change the counter missed (ADR 0115) - walked and drawn");
  }
  m.scene = scene_.get(), m.serial = scene_->serial, m.epoch = epoch, m.tail = tail, m.hash = h;
  m.frame = m.checked = hash_frame_;
  m.valid = true;
  return h;
}

/* Round 435: the scene changes on its own here - every call walks. */
bool Editor::scene_hash_volatile() const {
  if (playing_ || anim_.playing || seqr_.playing || sculpt_stroking_ || paint_stroking_ || paint_2d_stroking_ || wp_stroking_) return true;
  return livelink_ && livelink_->clients() > 0;
}

uint64_t Editor::scene_render_hash_walk(bool memo) {
  planar_ids_.clear();
  ProfileScope prof{prof_.ms_hash, {}};
  prof_.scene_hashes++;
  uint64_t h = kFnvBasis;
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };
  scene_->for_each([&](GameObject &g) {
    if (!g.active_in_hierarchy()) return;
    const uint64_t oh = object_render_hash(g, memo);
    mix(&oh, 8);
  });
  return memo ? h : h ^ scene_hash_tail();
}

uint64_t Editor::scene_hash_tail() {
  uint64_t h = kFnvBasis;
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };
  const EnvironmentSettings &es = scene_->environment;
  mix(&es.mode, 4);
  mix(&es.strength, 4);
  mix(&es.rotation, 4);
  mix(&es.turbidity, 4);
  const uint64_t sky_sun = sky_sun_key(es);  // (round 542)
  mix(&sky_sun, 8);
  const uint64_t orientation = sky_world_orientation_key(es);
  mix(&orientation, sizeof(orientation));
  mix(&es.color, sizeof(Vec3));
  mix(&es.sky, sizeof(Vec3) * 3);
  mix(es.hdri.path.data(), es.hdri.path.size());
  /* (Not Edit Mode: only the Scene view draws the cage - collect_items and submit_scene edit only for it - and its own
   * key, scene_view_key, holds the edit state. Here it redrew the Game view and staled the lighting keys on every
   * entry: task 0185.) */
  mix(&scene_lighting_, 1);
  mix(&scene_->serial, 8);
  mix(&lighting_gen_, 8);  // a bake finished, was cleared or loaded
  const uint64_t tex_gen = material_textures_generation();  // a texture reloaded or a procedural texture edited
  mix(&tex_gen, 8);
  if (es.mode == 2 && texture_ref_is_procedural(es.hdri)) {
    const uint64_t registry = texture_assets_generation();
    mix(&registry, sizeof(registry));
  }
  /* Round 532 (review): a worker's splat order landed - here, not in an object's part, which the scene hash reuses while
   * the edit counter holds (a landing sort moves no counter: it would be a change the counter missed). */
  const uint64_t splat_gen = gsplat_sort_generation();
  mix(&splat_gen, 8);
  mix(&scene_->lighting.baked_gi, 1);
  mix(&scene_->lighting.shadowmask_mode, sizeof(int));  // (round 454: Distance Shadowmask redraws without a rebake)
  mix(&scene_->lighting.shadow_distance, sizeof(float));
  mix(&scene_->lighting.light_volumes_in_views, 1);  // (round 443)
  mix(&lv_bake_gen_, 8);
  mix(&probe_live_gen_, 8);  // live probes changed
  for (const VoxelGIState &st : vgi_) mix(&st.rtlm.generation, 8);  // realtime lightmaps published
  return h;
}

bool Editor::camera_for_render(Mat4 &view, Mat4 &proj, float aspect) {
  GameObject *owner = nullptr;
  Camera *cam = main_camera(*scene_, &owner);
  if (!cam) {
    view = cam_.view();
    proj = cam_.proj(aspect);
    return false;
  }
  Quat q = owner->world_rotation();
  Vec3 eye = owner->world_position();
  view = Mat4::look_at(eye, eye + q.rotate({0, 0, 1}), q.rotate({0, 1, 0}));
  proj = cam->projection(aspect);
  return true;
}

/* ===================================================================== */
/* Rasterized (EEVEE-like)                                                */
/* ===================================================================== */

/* A cached map for the views now: the Low tier's take the cheaper filter (renders keep 3 x 3), and so do the CPU
 * views while you interact (task 0104). */
const ShadowMap *Editor::shadow_for_view(ShadowMap &m, bool cpu_view) const {
  m.fast = (quality_tier_ == TierLow || (cpu_view && moving_cheap())) && !final_render_;
  return m.valid() ? &m : nullptr;
}

/* The light whose shadow map the views draw: the first sun that casts shadows (round 401: a sun with No Shadows casts none). */
static int shadow_sun(const LightingEnv &env) {
  for (size_t i = 0; i < env.lights.size(); i++)
    if (env.lights[i].type == RenderLight::Directional && env.lights[i].shadows) return (int)i;
  return -1;
}

static bool shadow_model_work(const AABB &local, const Mat4 &model, double (&work)[3]) {
  /* Bound the absolute terms in each affine world coordinate before cancellation. Using an extent of at least
   * one also bounds coefficients formed by multiplying the matrices before the rasterizer reads the vertex. */
  double extent[3];
  for (int axis = 0; axis < 3; axis++) {
    const float lo = local.min[axis], hi = local.max[axis];
    const float affine = model.at(3, axis);
    if (!finite_bits(affine) || affine != 0.0f || !finite_bits(lo) || !finite_bits(hi) || lo > hi) return false;
    extent[axis] = std::max({1.0, std::fabs((double)lo), std::fabs((double)hi)});
    if (extent[axis] > 1e18) return false;  // Do not amplify underflow in a composed coefficient with an extreme vertex.
  }
  if (!finite_bits(model.at(3, 3)) || model.at(3, 3) != 1.0f) return false;
  for (int row = 0; row < 3; row++) {
    const double magnitude = std::fabs((double)model.at(row, 3)) + std::fabs((double)model.at(row, 0)) * extent[0] +
                             std::fabs((double)model.at(row, 1)) * extent[1] + std::fabs((double)model.at(row, 2)) * extent[2];
    if (!finite_bits(magnitude) || magnitude > 1e30) return false;
    work[row] = std::max(work[row], magnitude);
  }
  return true;
}

static bool stable_shadow_frame(const AABB &bounds, const double (&model_work)[3], Vec3 snapped_center, float radius_bucket,
                                Vec3 light_dir, AABB &frame) {
  /* Each axis can move by half a step (radius / 32). Fit the whole bucket, with slack for float reconstruction. */
  const float sqrt_three = std::sqrt(3.0f);
  const Vec3 h(radius_bucket * (1.0f + sqrt_three / 32.0f + 0.001f) / sqrt_three);
  const AABB candidate{snapped_center - h, snapped_center + h};
  const Vec3 center = candidate.center();
  const float extent = length(candidate.extent());
  if (!finite_bits(extent)) return false;
  const double radius = std::max(0.5f, extent);  // render_shadow_map reconstructs its sphere from this AABB.
  double farthest_sq = 0.0;
  for (int axis = 0; axis < 3; axis++) {
    const float lo = bounds.min[axis], hi = bounds.max[axis];
    if (!finite_bits(lo) || !finite_bits(hi) || lo > hi || !finite_bits(center[axis])) return false;
    const double farthest = std::max(std::fabs((double)lo - center[axis]), std::fabs((double)hi - center[axis]));
    farthest_sq += farthest * farthest;
  }
  if (farthest_sq >= radius * radius) return false;

  /* Check the actual orthographic matrix too. Large offsets can lose precision in look-at or projection. The
   * extrema of each clip coordinate over the caster box are at its corners. Allow for cancellation both in the
   * world bounds and in the rasterizer's (view-projection * model) * local position transform. */
  const Mat4 vp = shadow_view_proj(light_dir, candidate);
  for (int row = 0; row < 3; row++) {
    if (!finite_bits(vp.at(row, 3))) return false;
    double lo = vp.at(row, 3), hi = lo;
    double magnitude = std::fabs(lo);
    for (int axis = 0; axis < 3; axis++) {
      const float coeff = vp.at(row, axis);
      if (!finite_bits(coeff)) return false;
      const double a = (double)coeff * bounds.min[axis], b = (double)coeff * bounds.max[axis];
      lo += std::min(a, b);
      hi += std::max(a, b);
      magnitude += std::max(std::fabs(a), std::fabs(b)) + std::fabs((double)coeff) * model_work[axis];
    }
    if (magnitude > (double)std::numeric_limits<float>::max() / 64.0) return false;
    const double margin = 64.0 * std::numeric_limits<float>::epsilon() * std::max(1.0, magnitude);
    const double clip_min = row == 2 ? 0.0 : -1.0;
    if (lo <= clip_min + margin || hi >= 1.0 - margin) return false;
  }
  frame = candidate;
  return true;
}

const ShadowMap *Editor::update_shadow_map(const std::vector<DrawItem> &items, const LightingEnv &env, bool frame_only) {
  const int li = shadow_sun(env);
  if (li < 0) return nullptr;
  std::vector<const DrawItem *> caster_ptrs;  // copied into `casters` only when the map is rendered
  std::vector<uint64_t> caster_keys, motion_keys;
  AABB bounds;
  double model_work[3]{};
  // The GPU draws its own depth, but must sample the same snapped projection as the CPU view.
  bool stable_frame = !final_render_;
  auto mixer = [](uint64_t &key, const void *p, size_t n) { key = mix_bytes(key, p, n); };
  /* What the map depends on: each caster's triangles (the render mesh's serial: a new one whenever it is rebuilt),
   * placement and materials' surface type and Cast Shadows (see-through surfaces cast none; a colour doesn't matter),
   * the light's direction and the resolution. */
  uint64_t key = kFnvBasis;
  bool cacheable = true;
  for (const DrawItem &it : items) {
    bool casts = it.cast_shadows;  // (round 415: the renderer's Shadows Off, as Unity's; then its materials')
    if (casts && it.materials && !it.materials->empty()) {
      casts = false;
      for (auto &m : *it.materials)
        if (!m || m->cast_shadows) casts = true;
    }
    if (!casts) continue;
    caster_ptrs.push_back(&it);
    bounds.add(draw_bounds(it).transformed(it.model));  // (round 519: a card-skinned mesh's box moved by its palette)
    if (stable_frame) stable_frame = !it.skin_box.valid() && shadow_model_work(it.mesh->bounds, it.model, model_work);
    if (it.mesh->serial == 0) cacheable = false;
    uint64_t ck = kFnvBasis ^ it.id;
    mixer(ck, it.model.m, sizeof(float) * 16);
    motion_keys.push_back(ck);  // what makes it "moving": its placement
    /* Its shape (task 0088): the Scene view's flat Edit Mode cache and the Game view's smooth one share it, so the two
     * views share one map instead of each rendering its own every frame of a drag. */
    const uint64_t shape = it.mesh->shape ? it.mesh->shape : it.mesh->serial;
    mixer(ck, &shape, 8);
    /* Only what the depth pass reads (its surface type, Cast Shadows), not the material's address: an undo restores
     * the scene's snapshot, whose materials are copies at other addresses, and the map would be drawn again (task 0185). */
    if (it.materials)
      for (const MaterialPtr &m : *it.materials) {
        const uint64_t mv[2] = {m ? (uint64_t)m->surface : 0, m ? (uint64_t)m->cast_shadows : 1};
        mixer(ck, mv, sizeof(mv));
      }
    caster_keys.push_back(ck);
    mixer(key, &ck, 8);
  }
  const int res = shadow_resolution_for_view(!frame_only);  // (the GPU's own map stays whole: it costs it little)
  if (!frame_only && res < shadow_resolution_for_view()) prof_.cheap_shadows++;
  const Vec3 dir = env.lights[li].direction;
  /* The frame, snapped (task 0050): its radius up to a step of a geometric series, its centre to a sixteenth of that,
   * so dragging one object about leaves the frame, and the casters that stayed still keep their map. */
  AABB frame;
  if (final_render_) frame = bounds;  // a render fits its casters exactly (as before the snapping)
  else if (bounds.valid()) {
    /* Steps of 10 % in the radius and 1/16 of it at the centre: shadow texels at most ~1.2 times larger than a tight fit. */
    const float r = std::max(0.5f, length(bounds.extent()));
    const float rs = std::pow(1.1f, std::ceil(std::log(r) / std::log(1.1f)));
    const float step = rs / 16.0f;
    const Vec3 c = bounds.center();
    const Vec3 cs(std::round(c.x / step) * step, std::round(c.y / step) * step, std::round(c.z / step) * step);
    if (!stable_frame || !stable_shadow_frame(bounds, model_work, cs, rs, dir, frame)) {
      const float rr = rs + length(cs - c);  // still holds every caster after the centre moved
      const Vec3 h(rr / std::sqrt(3.0f));
      frame.add(cs - h);
      frame.add(cs + h);
    }
  }
  if (frame_only) {
    /* The GPU views render the map themselves from its frame (task 0096): nothing drawn here, nothing cached. */
    gpu_shadow_.depth.clear();
    gpu_shadow_.size = frame.valid() && !caster_ptrs.empty() ? res : 0;
    if (gpu_shadow_.size) gpu_shadow_.view_proj = shadow_view_proj(dir, frame);
    // Match render_shadow_map's 1.5 texels before the shared slope adjustment.
    gpu_shadow_.bias = 1.5f / res;
    return shadow_for_view(gpu_shadow_);
  }
  mixer(key, &dir, sizeof(Vec3));
  mixer(key, &res, sizeof(int));
  mixer(key, &frame, sizeof(AABB));
  const uint64_t n = caster_ptrs.size();
  mixer(key, &n, 8);
  if (key == 0) key = 1;  // 0 marks an empty entry
  shadow_clock_++;
  if (cacheable)
    for (ShadowEntry &e : shadow_cache_)
      if (e.key == key) {
        e.used = shadow_clock_;
        return shadow_for_view(e.map, true);
      }
  /* Which casters are moving: changed within the last second. */
  const double now = now_seconds();
  std::vector<uint8_t> moving(caster_ptrs.size(), 0);
  size_t n_moving = 0;
  for (size_t i = 0; i < caster_ptrs.size(); i++) {
    CasterMotion &m = caster_motion_[caster_ptrs[i]->id];
    if (m.key != motion_keys[i]) {
      if (m.key != 0) m.changed = now;  // (a caster seen for the first time is still: nothing to compare)
      m.key = motion_keys[i];
    }
    moving[i] = now - m.changed < 1.0;
    n_moving += moving[i];
  }
  if (caster_motion_.size() > caster_ptrs.size() * 2 + 64) {  // forget objects that are gone
    std::unordered_set<uint64_t> live;
    for (const DrawItem *it : caster_ptrs) live.insert(it->id);
    for (auto it = caster_motion_.begin(); it != caster_motion_.end();) it = live.count(it->first) ? std::next(it) : caster_motion_.erase(it);
  }
  /* Render into the least recently used entry. */
  ShadowEntry &e = shadow_cache_[0].used <= shadow_cache_[1].used ? shadow_cache_[0] : shadow_cache_[1];
  ScopedTimer t;
  std::vector<DrawItem> casters;
  if (cacheable && n_moving > 0 && n_moving < caster_ptrs.size()) {
    /* The still casters' layer (drawn again only when they or the frame change), then the moving ones over it. */
    uint64_t skey = kFnvBasis;
    mixer(skey, &dir, sizeof(Vec3));
    mixer(skey, &res, sizeof(int));
    mixer(skey, &frame, sizeof(AABB));
    for (size_t i = 0; i < caster_ptrs.size(); i++)
      if (!moving[i]) mixer(skey, &caster_keys[i], 8);
    if (skey == 0) skey = 1;
    ShadowLayer *layer = shadow_static_[0].key == skey ? &shadow_static_[0] : shadow_static_[1].key == skey ? &shadow_static_[1] : nullptr;
    if (!layer) {
      layer = shadow_static_[0].used <= shadow_static_[1].used ? &shadow_static_[0] : &shadow_static_[1];
      for (size_t i = 0; i < caster_ptrs.size(); i++)
        if (!moving[i]) casters.push_back(*caster_ptrs[i]);
      render_shadow_map(layer->map, casters, dir, frame, res);
      layer->key = layer->map.valid() ? skey : 0;
      shadow_layer_renders_++;
      casters.clear();
    }
    layer->used = shadow_clock_;
    for (size_t i = 0; i < caster_ptrs.size(); i++)
      if (moving[i]) casters.push_back(*caster_ptrs[i]);
    render_shadow_map(e.map, casters, dir, frame, res, layer->key ? &layer->map : nullptr);
  }
  else {
    casters.reserve(caster_ptrs.size());
    for (const DrawItem *it : caster_ptrs) casters.push_back(*it);
    render_shadow_map(e.map, casters, dir, frame, res);
  }
  prof_.shadow_renders++;
  prof_.ms_shadow += t.ms();
  e.key = cacheable ? key : 0;
  e.used = shadow_clock_;
  return shadow_for_view(e.map, true);
}

namespace {
// ADR 0197. Pick the two most visible opaque planes from this view's actual ID buffer.
// Draw directly through Renderer3D: a reflected draw cannot dispatch another reflection.
struct MirrorView {
  uint32_t id;
  int edge;
  float strength;
  Vec3 center, normal;
  size_t visible = 0;
};

bool mirror_candidate(const DrawItem &it, const Mat4 &vp, const PlanarReflection &plane, MirrorView &out) {
  if (!it.mesh || it.skin || !it.id || !std::isfinite(plane.strength) || plane.strength <= 0) return false;
  if (it.materials) for (const auto &mat : *it.materials) if (mat && !mat->opaque()) return false;
  const AABB box = it.mesh->bounds;
  if (!box.valid() || box.max.y - box.min.y > 1e-5f) return false;
  const Vec3 n = normalize(cross(it.model.dir({0,0,1}), it.model.dir({1,0,0})));
  if (!(length_sq(n) > 0.99f)) return false;
  // Conservatively reject off-screen quads before deciding whether to switch to CPU capture.
  const Mat4 mvp = vp * it.model;
  unsigned outside = 63;
  for (int k = 0; k < 4; ++k) {
    const Vec4 a = mvp * Vec4(k & 1 ? box.max.x : box.min.x, box.center().y, k & 2 ? box.max.z : box.min.z, 1);
    outside &= (a.x < -a.w ? 1 : 0) | (a.x > a.w ? 2 : 0) | (a.y < -a.w ? 4 : 0) |
               (a.y > a.w ? 8 : 0) | (a.z < 0 ? 16 : 0) | (a.z > a.w ? 32 : 0);
  }
  if (outside) return false;
  out = {it.id, 96 << std::clamp(plane.quality, 0, 2), saturate(plane.strength), it.model.point(box.center()), n};
  return true;
}

void draw_mirrors(std::map<uint32_t, MirrorView> &planes, RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye,
                  const std::vector<DrawItem> &items, const LightingEnv &env, const RasterOptions &opt, Editor::PlanarStats &stats) {
  if (!rt.color || rt.width <= 0 || rt.height <= 0 || rt.ids.size() != (size_t)rt.width * rt.height) return;
  ScopedTimer timer;
  if (planes.size() == 1) {
    auto &only = *planes.begin();
    only.second.visible = (size_t)std::count(rt.ids.begin(), rt.ids.end(), only.first);
  }
  else {
    for (uint32_t id : rt.ids) {
      auto it = planes.find(id);
      if (it != planes.end()) ++it->second.visible;
    }
  }
  for (int pass = 0; pass < 2; ++pass) {
    MirrorView *best = nullptr;
    for (auto &entry : planes)
      if (entry.second.visible && (!best || entry.second.visible > best->visible)) best = &entry.second;
    if (!best) break;
    const MirrorView surface = *best;
    best->visible = 0;
    Vec3 n = surface.normal;
    const Vec3 center = surface.center;
    if (dot(n, eye - center) < 0) n = -n;
    if (!(dot(n, eye - center) > 0.001f)) continue;
    Mat4 reflect;
    for (int i = 0; i < 3; i++) {
      for (int j = 0; j < 3; j++) reflect.at(i, j) -= 2 * n[i] * n[j];
      reflect.at(i, 3) = 2 * n[i] * dot(n, center);
    }
    // Restore handedness for backface culling. Undo the horizontal flip when reading the capture.
    const Mat4 flip = Mat4::scale({-1,1,1});
    const Mat4 view = flip * v * reflect;
    Mat4 proj = flip * p * flip;
    // Oblique near plane for the rasterizer's 0..w depth convention. Map the furthest
    // retained clip corner to w, clipping triangles across the surface instead of whole objects.
    const Mat4 inv = (proj * view).inverse();
    const float d = dot(n, center) + 0.0005f;
    float far = 0;
    for (int k = 0; k < 4; ++k) {
      const Vec4 q = inv * Vec4(k & 1 ? 1 : -1, k & 2 ? 1 : -1, 1, 1);
      far = std::max(far, dot(n, q.xyz()) - d * q.w);
    }
    if (!(far > 1e-6f) || !std::isfinite(far)) continue;
    const Mat4 camera = view.inverse();
    for (int i = 0; i < 4; ++i)
      proj.at(2, i) = (dot(n, {camera.at(0,i), camera.at(1,i), camera.at(2,i)}) - d * camera.at(3,i)) / far;
    const float scale = std::min(1.f, (float)surface.edge / std::max(rt.width, rt.height));
    const int w = std::max(1, (int)std::lround(rt.width * scale)), h = std::max(1, (int)std::lround(rt.height * scale));
    Image image;
    image.resize(w, h);
    RenderTarget capture;
    capture.attach(image, {0,0,w,h});
    capture.want_hdr = true;
    Renderer3D renderer;
    LightingEnv reflected = env;
    reflected.camera_pos = reflect.point(eye);
    renderer.begin(&capture, view, proj, reflected, opt);
    if (env.environment) renderer.clear_environment(inv, *env.environment, env.view_transform, env.exposure);
    else renderer.clear(0xff000000u);
    for (const auto &it : items) if (!planes.count(it.id)) renderer.add(it);
    renderer.flush();
    ++stats.captures;
    stats.max_edge = std::max(stats.max_edge, std::max(w, h));
    stats.peak_target_bytes = std::max(stats.peak_target_bytes, capture.plane_bytes() + image.pixels.capacity() * sizeof(uint32_t));
    // At native resolution the pixel-center mapping is just a horizontal flip.
    for (int y = 0; y < rt.height; ++y) {
      const int t = h == rt.height ? y : (int)((2LL*y + 1) * h / (2LL*rt.height));
      for (int x = 0; x < rt.width; ++x) {
        const size_t index = (size_t)y * rt.width + x;
        if (rt.ids[index] != surface.id) continue;
        const int u = w - 1 - (w == rt.width ? x : (int)((2LL*x + 1) * w / (2LL*rt.width)));
        const size_t k = (size_t)t * w + u;
        uint32_t &dst = rt.color[(size_t)y * rt.stride + x];
        if (rt.hdr[index].x >= 0 && capture.hdr[k].x >= 0) {
          rt.hdr[index] = lerp(rt.hdr[index], capture.hdr[k], surface.strength);
          dst = to_display_pixel(rt.hdr[index], env.view_transform, env.exposure);
        }
        else if (rt.hdr[index].x >= 0) {
          const uint32_t src = image.pixels[k];
          uint32_t mixed = 0xff000000u;
          for (int shift : {0,8,16})
            mixed |= (uint32_t)std::lround(((dst >> shift) & 255) * (1 - surface.strength) + ((src >> shift) & 255) * surface.strength) << shift;
          dst = mixed;
          rt.hdr[index] = Vec3(-1,0,0);
        }
        ++stats.pixels;
      }
    }
  }
  stats.ms = timer.ms();
}
}  // namespace

// The environment mixer samples only the listener camera. Unrelated views
// must still use the authored world, including when the listener changes.
static const EnvironmentSettings *camera_volume_environment(const GameObject *owner) {
  if (!owner || !owner->scene) return nullptr;
  const auto &session = owner->scene->volume_runtime;
  if (!session || !session->eye || session->eye != owner->id) return nullptr;
  const auto &base = owner->scene->environment;
  const auto &s = session->environment_frame.settings;
  if (s.strength == base.strength && s.fog == base.fog && s.fog_mode == base.fog_mode &&
      s.fog_density == base.fog_density && s.fog_color.x == base.fog_color.x &&
      s.fog_color.y == base.fog_color.y && s.fog_color.z == base.fog_color.z) return nullptr;
  return &s;
}

static void apply_volume_environment(Environment &env, const EnvironmentSettings &s) {
  env.strength = s.strength;
  env.fog = s.fog;
  env.fog_mode = s.fog_mode;
  env.fog_density = s.fog_density;
  env.fog_color = s.fog_color;
}

// Keep the renderer's retained world pointer valid and restore on every
// exit, including a GPU draw that skips the CPU rasterizer.
struct CameraVolumeWorld {
  Environment &world;
  std::optional<Environment> saved;
  CameraVolumeWorld(Environment &env, const GameObject *owner) : world(env) {
    if (const auto *settings = camera_volume_environment(owner)) {
      saved = world;
      apply_volume_environment(world, *settings);
    }
  }
  ~CameraVolumeWorld() {
    if (saved) world = std::move(*saved);
  }
};

void Editor::render_deferred(Renderer3D &r3d, RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, bool game,
                             bool scene_lights, const Camera *cam, const FilterStack *filters) {
  BL_ZONE("render_deferred");
  TextureStreamScope stream(streaming_views());  // (round 447: a view frame, the gather, the card check and the draw alike; renders, bakes and exports are outside)
  LightingEnv env = make_lighting(eye, scene_lights, true, game);
  CameraVolumeWorld volume_world(env_, scene_lights && cam ? cam->owner : nullptr);
  if (cam) env.exposure += cam->exposure_stops();  // ISO, shutter and f-stop
  outline_view_ = {true, eye, 0.5f * (float)rt.height * p.m[5], p.m[15] == 1.0f};  // (task 0149: the outlines' width by distance; m[5] is the projection's focal term, m[15] 1 for an orthographic one)
  if (game && game_view_drawing_) lod_view_ = {true, eye, 0.5f * p.m[5], p.m[15] == 1.0f};  // (round 363: the LOD Groups' levels, the Game view's alone)
  const int list_variant = game ? (lod_view_.on ? 1 : 2) : 0;  // (as collect_items_ref picks its entry: the keeps below hold one slot a list)
  if (game) set_flatten_view(v, p, eye, 0, cam);  // (round 334: Camera Flatten in the Game view and renders, not the Scene view)
  /* Round 506 (keep 4): a kept list is used where it lies, not copied: `kept` is a reference into items_cache_ (collect_items_ref)
   * and holds until the next gather of this variant, so no nested collect_items(game, true) may run while it is held (debug builds
   * check it there). `owned` holds the list when it isn't the kept one - keeps off, or realtime GI's lightmaps written into the
   * items below. */
  std::vector<DrawItem> owned;
  const std::vector<DrawItem> *kept = nullptr;
  uint64_t items_gen = 0;
  items_card_skin_ = skin_on_card_wanted();  // (round 519: a skinned mesh the card poses stays its rest render mesh in these items)
  if (view_perf::keeps) kept = &collect_items_ref(game, true, &items_gen);
  else owned = collect_items(game, true);  // (the stress toggle with the keeps off: collect_items makes no card-skin items, so skins stay on the CPU)
  items_card_skin_ = false;
  /* Realtime GI traces only what the bake doesn't hold (task 0017): with a current bake of every light
   * that bounces, the views cost what Realtime GI off costs. Manual (task 0020): nothing traced, but the last realtime
   * lightmaps and live probes stay up. (Decided here, after the gather it reads, and before the items are used.) */
  const bool live_gi = scene_lights && live_gi_needed();
  const bool frozen = scene_lights && lighting_frozen();
  const bool lightmaps_written = (live_gi || frozen) && !vgi_[game ? 1 : 0].rtlm.shown.empty();
  if (kept && live_gi && skin_items_any(*kept)) owned = skin_items_to_cpu(*kept), kept = nullptr, items_gen = 0;  // (round 519: live GI voxelizes the posed vertices)
  /* (A copy where the items are changed below - and, when the stress section turns this keep off alone, as before; the kept list's
   * generation still names the copy, which is the same list.) */
  const bool copy = kept && (lightmaps_written || !view_perf::on(view_perf::ItemsCopy));
  if (copy) {
    view_perf::Timed copy_time(view_perf::counters.items_copy_ms);
    view_perf::counters.item_copies++;
    view_perf::miss(view_perf::ItemsCopy);
    owned = *kept;
  }
  else if (kept) view_perf::hit(view_perf::ItemsCopy);
  if (kept && lightmaps_written) kept = nullptr, items_gen = 0;
  const std::vector<DrawItem> &items = kept && !copy ? *kept : owned;
  /* What the keeps below may know of this list: it is the kept one, under this generation, until the frame is done with it. */
  view_keeps::CurrentList current(keeps_, kept ? &items : nullptr, kept ? items_gen : 0, list_variant * 2 + 1);
  outline_view_.on = false;
  lod_view_.on = false;
  flatten_view_.on = false;
  auto &mirror_stats = planar_stats_[game ? 1 : 0];
  mirror_stats = {};
  std::map<uint32_t, MirrorView> mirrors;
  if (!planar_ids_.empty() && !render_clear_override_on_) {
    std::set<uint64_t> ids(planar_ids_.begin(), planar_ids_.end());
    for (const auto &item : items) if (ids.count(item.id)) {
      auto *owner = scene_->find(item.id);
      auto *plane = owner ? owner->get<PlanarReflection>() : nullptr;
      MirrorView candidate{};
      if (plane && plane->enabled && mirror_candidate(item, p * v, *plane, candidate)) mirrors.emplace(item.id, candidate);
    }
  }
  if (mirrors.empty() && !light_cull_off_for_test_) prof_.lights_culled += cull_lights_to_view(env, p * v);  // (round 415, ADR 0109: lights that can't reach the view left out of its loops)
  /* Task 0096: a view the GPU will draw renders its own shadow map; the CPU only fits its frame. */
  const bool gpu_maybe = mirrors.empty() && gpu_view_may_draw(rt, env, items, filters);
  /* Round 519: what the CPU reads - its shadow map, voxel GI, its raster - needs the posed render meshes; the card's own gather
   * needs none of them. (A view the card won't draw, or that fails below, turns its card-skin items into the posed ones here.) */
  std::vector<DrawItem> cpu_items;
  const std::vector<DrawItem> *use = &items;
  auto skins_to_cpu = [&] {
    if (use != &items || !skin_items_any(items)) return;
    cpu_items = skin_items_to_cpu(items);
    use = &cpu_items;
  };
  if (!gpu_maybe) skins_to_cpu();
  const bool shadows = scene_lights && scene_->render.shadows;
  if (shadows) {
    if (const ShadowMap *sm = update_shadow_map(*use, env, gpu_maybe)) {
      env.shadow_light = shadow_sun(env);  // (round 401: a sun without shadows casts none)
      env.shadow = sm;
    }
  }
  if (live_gi) env.gi = update_voxel_gi(*use, env, game);
  bool bounce_not_baked = env.gi && env.gi->bounce_not_baked;
  if (frozen && !env.gi) {
    /* As update_voxel_gi decides it: the first directional light's bounce isn't in the shown bake. */
    bounce_not_baked = true;
    for (const RenderLight &l : env.lights)
      if (l.type == RenderLight::Directional) {
        if (!shown_lighting().empty() && scene_->lighting.baked_gi) bounce_not_baked = l.bake_mode == 0;
        break;
      }
    env.rt_bounce_not_baked = bounce_not_baked;
    const float so = scene_->lighting.gi_specular_occlusion;
    env.rt_specular_occlusion = finite_bits(so) ? std::max(0.0f, std::min(1.0f, so)) : 1.0f;
  }
  /* (Round 549: live GI that adds nothing - Sky Occlusion and Bounce both off - reads no published maps either: a pass made while
   * one was on would still darken or light them, so the picture was not GI off's until the next pass landed.) */
  const bool gi_adds = env.gi && (env.gi->params.sky_occlusion || env.gi->params.bounce);
  if (gi_adds || frozen) {
    /* Realtime lightmaps where a pass has been published: read, not traced, and not probe-lit (Receive GI =
     * Lightmaps, as Unity's realtime GI). */
    const RealtimeLightmaps &rl = vgi_[game ? 1 : 0].rtlm;
    if (!rl.shown.empty())
      for (DrawItem &it : owned) {  // (`lightmaps_written` made `owned` the items)
        if (!it.realtime_lm || !it.mesh) continue;
        auto e = rl.shown.entries.find(it.id);
        if (e == rl.shown.entries.end() || e->second.page < 0 || (size_t)e->second.page >= rl.shown.bounce.size()) continue;
        if (e->second.hash != scene_ident_) continue;  // published for the scene before this one (undo keeps the id)
        if (e->second.tri_uv.size() != it.mesh->tri_count() * 3) continue;  // a different mesh since: traced until the next pass
        it.rt_bounce = &rl.shown.bounce[(size_t)e->second.page];
        it.rt_sky = &rl.shown.sky[(size_t)e->second.page];
        it.rt_uv = &e->second.tri_uv;
        it.use_probes = false;
      }
  }
  const LightingSettings &pls = scene_->lighting;
  const bool baked_probes = !probes_.empty() && probes_.scene_key != 0 && pls.baked_gi;
  const bool live_probes = !probes_.empty() && (live_gi || frozen) && probe_live_ready_;
  if (scene_lights && (baked_probes || live_probes)) {
    const LightingSettings &ls = pls;
    update_probe_window();
    probe_frame_.data = &probes_;
    probe_frame_.sh_window = probe_window_;
    probe_frame_.normal_bias = finite_bits(ls.probe_normal_bias) ? std::max(0.0f, std::min(10.0f, ls.probe_normal_bias)) : 0.25f;
    probe_frame_.view_bias = finite_bits(ls.probe_view_bias) ? std::max(0.0f, std::min(10.0f, ls.probe_view_bias)) : 0.1f;
    probe_frame_.leak_reduction = ls.probe_leak_reduction;
    probe_frame_.quad_reuse = probe_quad_reuse_;
    /* The live copy where the bake doesn't cover it: no bake, a stale one, or a sun it doesn't hold. */
    probe_frame_.use_live = live_probes && (!baked_probes || lm_stale_live_ || bounce_not_baked);
    env.probes = &probe_frame_;
  }
  if (scene_lights && pls.baked_gi) env.light_volumes = light_volume_frame();  // (round 443, task 0419: dynamic objects take a baked Light Volume's light where it holds them)
  RasterOptions opt = raster_opt_;
  opt.shade = ShadeMode::Deferred;
  if (filters) filters->apply_raster(opt);
  const bool want_hdr = rt.want_hdr;
  if (!mirrors.empty()) rt.want_hdr = true;
  r3d.begin(&rt, v, p, env, opt);  // (also for the GPU: the overlays drawn next go through it)
  if (gpu_maybe && gpu_view_draw(rt, v, p, eye, env, *use, cam, scene_lights, filters, opt)) {
    size_t tris = 0;
    for (const DrawItem &it : *use) tris += it.mesh ? it.mesh->tri_count() : 0;
    r3d.note_submitted((int)use->size(), tris);
    return;
  }
  skins_to_cpu();  // (the CPU draws this view)
  if (gpu_maybe && env.shadow) {  // (the GPU couldn't after all: the CPU needs the map itself, not only its frame)
    env.shadow = update_shadow_map(*use, env);
    r3d.begin(&rt, v, p, env, opt);
  }
  Mat4 inv = (p * v).inverse();
  if (render_clear_override_on_) {  // a transparent F12's black / white pass (task 0035)
    r3d.clear(render_clear_override_);
    if (!rt.hdr.empty()) std::fill(rt.hdr.begin(), rt.hdr.end(), Vec3(0.0f));  // no light there for bloom in either pass
  }
  else if (cam && cam->clear_flags == 1) r3d.clear(to_display_pixel(cam->background, ViewTransform::Standard, 0.0f));
  else if (!scene_lights)  // the editor's own sky; with the scene's lighting the world's gradient, sky or HDRI
    r3d.clear_sky(inv, {0.33f, 0.47f, 0.68f}, {0.70f, 0.74f, 0.79f}, {0.27f, 0.26f, 0.25f});
  else r3d.clear_environment(inv, env_, env.view_transform, env.exposure);
  for (const DrawItem &it : *use) r3d.add(it);
  scene_splats_prepare(*scene_, r3d, rt, v, p, env.view_transform, env.exposure);  // (round 532: blended in by flush())
  r3d.flush();
  if (!mirrors.empty()) {
    draw_mirrors(mirrors, rt, v, p, eye, *use, env, opt, mirror_stats);
    rt.want_hdr = want_hdr;
  }
}

/* A picture drawn over black and over white -> straight colour and alpha, in place of the white one (task 0035):
 * alpha = 1 - (white - black), colour = black / alpha. Under 4 % alpha is clear: a pass that quantises colours
 * (15-bit, posterize) or adds grain leaves the background a few levels apart in the two, not a real veil. */
static void combine_black_white(const uint32_t *black, uint32_t *white_out, size_t n) {
  JobSystem::global().parallel_for((int64_t)n, 16384, [&](int64_t b, int64_t e) {
    for (int64_t i = b; i < e; i++) {
      const uint32_t bk = black[(size_t)i], wt = white_out[(size_t)i];
      const int rb = bk >> 16 & 255, gb = bk >> 8 & 255, bb = bk & 255, rw = wt >> 16 & 255, gw = wt >> 8 & 255, bw = wt & 255;
      const float a = clampf(1.0f - ((rw - rb) + (gw - gb) + (bw - bb)) / (3.0f * 255.0f), 0.0f, 1.0f);
      if (a < 0.04f) {
        white_out[(size_t)i] = 0;
        continue;
      }
      const int a8 = (int)std::lround(a * 255.0f);
      auto un = [&](int c) { return (uint32_t)std::min(255, (int)std::lround(c / a)); };
      white_out[(size_t)i] = (uint32_t)a8 << 24 | un(rb) << 16 | un(gb) << 8 | un(bb);
    }
  });
}

static bool save_render_color(const std::string &path, const std::vector<uint32_t> &pixels, int w, int h,
                              bool alpha, bool jpeg, int quality) {
  namespace codec = artist126::codec;
  codec::Settings settings;
  if (jpeg) {
    settings.format = codec::Format::Jpeg;
    settings.jpeg_quality = std::clamp(quality, 1, 100);
  }
  const auto copy = codec::convert_canvas(pixels, w, h, alpha, settings);
  if (!copy.error.empty()) {
    Log::error("%s", copy.error.c_str());
    return false;
  }
  return fs::write_file(path, copy.bytes);
}

/* A transparent render's pixels over black (a JPEG has no alpha; task 0035). */
static std::vector<uint32_t> over_black(const std::vector<uint32_t> &px) {
  std::vector<uint32_t> out(px.size());
  for (size_t i = 0; i < px.size(); i++) {
    const uint32_t c = px[i], a = c >> 24;
    auto m = [&](uint32_t v) { return (v * a + 127) / 255; };
    out[i] = 0xFF000000u | m(c >> 16 & 255) << 16 | m(c >> 8 & 255) << 8 | m(c & 255);
  }
  return out;
}

// Keep the picture key and the pass cache in sync, even for a stationary camera
// during a fade. Neutral frames share the authored key. Diagnostics never affect pixels.
static const vg124::PostFxFrame *camera_volume_frame(const GameObject &owner, uint64_t &hash) {
  if (!owner.scene || !owner.scene->volume_runtime) return nullptr;
  const auto *f = vg124::volume_postfx(*owner.scene, owner.id);
  if (!f || (!f->exposure && f->tint_r == 1 && f->tint_g == 1 && f->tint_b == 1 &&
             f->contrast == 1 && f->saturation == 1 && !f->bloom && !f->vignette)) return nullptr;
  const double values[] = {f->exposure, f->tint_r, f->tint_g, f->tint_b, f->contrast, f->saturation, f->bloom, f->vignette};
  hash = mix_bytes(hash, values, sizeof(values));
  return f;
}

/* A camera's filter stack, kept per camera object and rebuilt when its filters or volume settings change: building
 * one makes a std::function per pass, and every view asked for it on every render (task 0024). */
const FilterStack &Editor::camera_filters(const GameObject *owner) {
  static const FilterStack none;
  if (!owner) return none;
  uint64_t h = kFnvBasis;
  for (const auto &c : owner->components)
    if (c->render_role() == Component::RenderRole::CameraFilter) {
      const uint64_t fh = hash_component(*c) ^ (uint64_t)c->enabled;
      h = (h ^ fh) * kFnvPrime;
    }
  const auto *volume = camera_volume_frame(*owner, h);
  FilterCacheEntry &e = filter_cache_[owner->id];  // (trimmed between frames, never here: callers hold references)
  if (!e.valid || e.hash != h) {
    e.stack = FilterStack();
    for (const auto &c : owner->components)
      if (c->render_role() == Component::RenderRole::CameraFilter && c->enabled) static_cast<const CameraFilter *>(c.get())->contribute(e.stack);
    if (volume) e.stack = vg124::postfx_stack(e.stack, *volume);
    e.hash = h;
    e.valid = true;
    prof_.filter_stack_builds++;
  }
  return e.stack;
}

/* Nearest-neighbour copy of one plane (colour, depth or ids) into r of a w-wide destination. */
template<class T> static void upscale_plane(const std::vector<T> &src, int sw, int sh, std::vector<T> &dst, int dw, const Recti &r) {
  if (src.size() < (size_t)sw * sh || dst.empty() || r.w <= 0 || r.h <= 0) return;
  std::vector<int> col((size_t)r.w);  // (each view's planes every frame at a reduced Viewport Resolution: task 0050)
  for (int x = 0; x < r.w; x++) col[(size_t)x] = std::min(sw - 1, (int)((int64_t)x * sw / r.w));
  JobSystem::global().parallel_for(r.h, 32, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++) {
      const T *s = src.data() + (size_t)std::min<int64_t>(sh - 1, y * sh / r.h) * sw;
      T *d = dst.data() + (size_t)(r.y + y) * dw + r.x;
      for (int x = 0; x < r.w; x++) d[x] = s[col[(size_t)x]];
    }
  });
}

/* Viewport Resolution Scale (task 0050): on a 4-core machine the software rasterizer's cost is mostly per pixel, so the
 * views can draw their 3D at 50-100 % and scale it up. Depth and ids follow at full size (nearest), so picking, the
 * tools' visibility tests and the overlays (drawn after, at full size) work as before - unless `planes` is false: a
 * view nobody picks in (the Game view, the Camera Preview) keeps only the colour (task 0092). */
void Editor::render_scaled(Renderer3D &r3d, RenderTarget &rt, FilterTarget &vs, const Mat4 &v, const Mat4 &p,
                           const std::function<void(RenderTarget &)> &draw, const GameObject *filter_owner, bool fill, bool planes,
                           bool full_size) {
  const float s = full_size ? 1.0f : finite_bits(view_scale_) ? std::max(0.25f, std::min(1.0f, view_scale_)) : 1.0f;
  const int iw = std::max(1, (int)std::lround(rt.width * s)), ih = std::max(1, (int)std::lround(rt.height * s));
  bool own_size = false;  // a filter stack with its own internal resolution (a retro console's): its pixels stay crisp
  if (filter_owner) {
    const FilterStack &fs = camera_filters(filter_owner);
    if (!fs.empty()) {
      int fw, fh;
      Recti d;
      filter_layout(fs, fill ? (int)FilterStack::Fill : fs.fit, rt.width, rt.height, fw, fh, d);
      own_size = fw != rt.width || fh != rt.height;
    }
  }
  const bool was = planes_wanted_;
  planes_wanted_ = planes || planes_always_;
  if (own_size || s >= 0.999f || (iw >= rt.width && ih >= rt.height) || rt.width < 8 || rt.height < 8) {
    draw(rt);
    planes_wanted_ = was;
    return;
  }
  if (vs.img.width != iw || vs.img.height != ih) vs.img.resize(iw, ih);
  vs.rt.attach(vs.img, {0, 0, iw, ih});
  draw(vs.rt);
  planes_wanted_ = was;
  upscale_bilinear(vs.img.pixels.data(), iw, ih, iw, rt.color, rt.stride, {0, 0, rt.width, rt.height});
  /* Depth and ids at full size are for picking and the tools (the Scene view); a view nobody picks in (the Game view,
   * the Camera Preview) skips them (task 0092). */
  if (planes) {
    upscale_plane(vs.rt.depth, iw, ih, rt.depth, rt.width, {0, 0, rt.width, rt.height});
    upscale_plane(vs.rt.ids, iw, ih, rt.ids, rt.width, {0, 0, rt.width, rt.height});
  }
  r3d.rebind(&rt, v, p);
}

void Editor::set_view_scale(float s) {
  view_scale_ = finite_bits(s) ? std::max(0.5f, std::min(1.0f, s)) : 1.0f;
  ui_.redraw = true;
}

int Editor::shadow_resolution_for_view(bool cpu_view) const {
  const int res = std::max(256, scene_->render.shadow_resolution);
  const int capped = !final_render_ && tier_shadow_cap_ > 0 ? std::min(res, tier_shadow_cap_) : res;
  return cpu_view && moving_cheap() ? std::max(256, capped / 2) : capped;
}

/* The tiers (ADR 0026). Low is measured at 8 threads on the minimum machine's budget: the views at 67 %, a 1024 shadow
 * map, Realtime GI's rays and reflective shadow map halved, 60 fps. Custom keeps whatever was set by hand. */
void Editor::set_quality_tier(int tier) {
  quality_tier_ = std::max(0, std::min(3, tier));
  if (quality_tier_ == TierCustom) return;
  struct Tier { float scale; int shadow, rays, rsm, fps; };
  static const Tier kTiers[3] = {{0.67f, 1024, 4, 128, 60}, {0.85f, 2048, 8, 256, 120}, {1.0f, 0, 0, 0, 144}};
  const Tier &t = kTiers[quality_tier_];
  if (quality_tier_ == TierLow && (tier_shadow_cap_ == 0 || t.shadow < tier_shadow_cap_)) {
    const size_t max_depth = (size_t)t.shadow * t.shadow;
    auto trim = [&](auto &entry) {
      if (entry.map.size > t.shadow) {
        entry = {};
      } else if (entry.map.depth.capacity() > max_depth) {
        /* A smaller map may have inherited an oversized plane from the rasterizer. Keep its depth and cache key. */
        auto &depth = entry.map.depth;
        if (!entry.map.valid()) depth.clear();
        std::vector<float>(depth).swap(depth);
      }
    };
    for (ShadowEntry &e : shadow_cache_) trim(e);
    for (ShadowLayer &l : shadow_static_) trim(l);
    /* The viewport flushes before the editor can change tier. Interactive F12 has its own map and thread. */
    trim_shadow_map_scratch(max_depth);
  }
  view_scale_ = t.scale;
  tier_shadow_cap_ = t.shadow;
  tier_gi_rays_cap_ = t.rays;
  tier_rsm_cap_ = t.rsm;
  max_fps_ = t.fps;
  ui_.redraw = true;
}

int Editor::recommended_tier() {
  if (const char *e = std::getenv("BLENDITY_MIN_SPEC"); e && *e && *e != '0') return TierLow;  // (try the minimum machine's start)
  const uint64_t ram = sys::physical_memory_bytes();
  const bool small = sys::hardware_threads() <= 8 || (ram > 0 && ram <= (uint64_t)9 << 30);  // "8 GB" machines report a little under
  return small ? TierLow : TierHigh;
}

void Editor::set_cpu_threads(int n) {
  cpu_threads_ = std::max(0, std::min(1024, n));
  JobSystem::global().set_thread_limit(cpu_threads_);
}

void Editor::render_camera(Renderer3D &r3d, RenderTarget &rt, FilterTarget &ft, const Mat4 &v, const Mat4 &p, Vec3 eye, Vec3 forward, const GameObject *owner,
                           const Camera *cam, float aspect, bool game, bool scene_lights, bool animate) {
  if (cam && cam->panoramic_type > 0) return render_panoramic(r3d, rt, v, eye, owner, cam, game, scene_lights);  // (round 538)
  const FilterStack &fs = camera_filters(owner);
  /* The Scene view fills whatever the stack says: its overlays and picking use the full view's projection. */
  const int fit = cam ? fs.fit : (int)FilterStack::Fill;
  /* The camera whose exposure, clear colour and far clip the picture takes: the Scene view (cam == nullptr)
   * keeps the editor's projection but looks through the filters' camera (ADR 0016); no depth of field there
   * (the user is working in that view). */
  const Camera *look = cam ? cam : owner ? owner->camera() : nullptr;
  if (fs.empty()) {
    render_deferred(r3d, rt, v, p, eye, game, scene_lights, look);
    if (cam) camera_dof(rt, v, p, eye, forward, cam, aspect, cam->vertical_fov_deg(aspect));
    return;
  }
  int iw, ih;
  Recti dst;
  filter_layout(fs, fit, rt.width, rt.height, iw, ih, dst);
  const bool boxed = dst.x != 0 || dst.y != 0 || dst.w != rt.width || dst.h != rt.height;
  const bool scaled = iw != rt.width || ih != rt.height;
  /* Letterboxed: the picture has the console frame's shape, so the projection does too. */
  const float a2 = boxed ? dst.w / (float)std::max(1, dst.h) : aspect;
  const Mat4 pp = !boxed ? p : cam ? cam->projection(a2) : cam_.proj(a2);
  RenderTarget *t = &rt;
  if (scaled) {
    if (ft.img.width != iw || ft.img.height != ih) {
      ft.img.resize(iw, ih);
      prof_.filter_target_resizes++;
    }
    ft.rt.attach(ft.img, {0, 0, iw, ih});
    t = &ft.rt;
  }
  t->want_hdr = fs.needs_hdr;  // bloom reads linear light (only allocated when asked)
  /* Round 416 (ADR 0110): a stack the card can run whole - every pass has a card version, no raster stage, the view's
   * own size, no depth of field (the CPU's, before the passes) - runs on the card over its picture; the CPU's passes
   * are skipped then. */
  filters_card_ok_ = fs.card.size() == fs.passes.size() && !fs.card.empty() && !scaled && !boxed && !(cam && cam->dof) && fs.vertex_snap <= 0.0f && !fs.affine_uv &&
                     !fs.tex.active() && !fs.screen_door && !filters_off_card_for_test_;
  filters_time_ = play_time_, filters_animate_ = animate, filters_pixel_scale_ = t->height / 1080.0f;
  t->filters_on_card = false;
  render_deferred(r3d, *t, v, pp, eye, game, scene_lights, look, &fs);
  filters_card_ok_ = false;
  t->want_hdr = false;
  const bool on_card = t->filters_on_card;  // (the card ran the stack over its picture: the CPU's passes are skipped)
  t->filters_on_card = false;
  if (!on_card) {
    if (cam) camera_dof(*t, v, pp, eye, forward, cam, a2, cam->vertical_fov_deg(a2));
    FilterFrame frame;
    frame.inv_view_proj = (pp * v).inverse();
    frame.eye = eye;
    frame.forward = normalize(forward);
    frame.far_distance = look ? look->far_clip : 1000.0f;
    frame.pixel_scale = t->height / 1080.0f;
    frame.time = play_time_;
    frame.animate = animate;  // only the Game view while playing: F12, previews and piloting stay reproducible
    for (const FilterPass &pass : fs.passes) pass(*t, &frame);
  }
  if (!scaled) return;
  /* Scale up into the view; its depth and ids follow, so picking and overlays still work. */
  if (boxed)
    for (int y = 0; y < rt.height; y++) std::fill(rt.color + (size_t)y * rt.stride, rt.color + (size_t)y * rt.stride + rt.width, 0xFF000000u);
  upscale_nearest(ft.img.pixels.data(), iw, ih, iw, rt.color, rt.stride, dst);
  if (!planes_wanted_) return r3d.rebind(&rt, v, p);  // (a view nobody picks in: task 0092)
  if (boxed) {
    std::fill(rt.depth.begin(), rt.depth.end(), 1.0f);
    std::fill(rt.ids.begin(), rt.ids.end(), 0u);
  }
  upscale_plane(ft.rt.depth, iw, ih, rt.depth, rt.width, dst);
  upscale_plane(ft.rt.ids, iw, ih, rt.ids, rt.width, dst);
  r3d.rebind(&rt, v, p);  // overlays (grid, gizmos) draw on the full-size view; the stats stay
}

/* ===================================================================== */
/* Path traced (Cycles-like)                                              */
/* ===================================================================== */

std::vector<int> Editor::enabled_gpus() const {
  std::vector<int> out;
  for (const gpu::DeviceInfo &d : gpu::devices())
    if (!render_devices_off_.count(d.name)) out.push_back(d.index);
  return out;
}

PTSettings Editor::make_pt_settings(const RenderSettings &rs) const {
  PTSettings s;
  /* GPU Compute: the ticked GPUs (and the CPU too when asked). With no GPU
   * available it quietly stays on the CPU. */
  if (rs.device >= 1 && gpu::available()) {
    s.gpus = enabled_gpus();
    s.use_cpu = rs.gpu_with_cpu || rs.device == 2 || s.gpus.empty();  // Auto: both, by speed (task 0051)
    s.gpu_hardware_rt = rs.hardware_rt;
    s.gpu_backend = rs.gpu_backend;
  }
  s.max_bounces = rs.max_bounces;
  s.clamp_indirect = rs.clamp_indirect;
  s.denoise = rs.denoise;
  s.use_oidn = rs.denoiser == 0;
  s.denoise_device = rs.denoise_device;
  s.use_embree = rs.use_embree;
  s.use_guiding = rs.path_guiding;
  s.view_transform = view_transform_from_setting(rs.view_transform);
  s.exposure = rs.exposure;
  s.splats = scene_splat_views(*scene_);  // (round 533: the Gaussian splat objects, traced after the meshes)
  return s;
}

static void build_pt(PathTracer &pt, Editor &, const std::vector<DrawItem> &items, const LightingEnv &env,
                     const Environment &world) {
  std::vector<PTObject> objs;
  for (const DrawItem &it : items) objs.push_back({it.mesh, it.model, it.materials, it.id, it.flattened, it.shade_model, it.material_colors});
  pt.build(objs, env.lights, world);
}

/* A camera filter's rasterizer stages for a path-traced picture (task 0032, ADR 0008 amended): the settings, and
 * vertex snapping done to copies of the meshes (each vertex's screen position rounded to the filter's grid at
 * its internal size, depth and w kept, as the rasterizer's to_screen; then back into the object's own space,
 * so Box / Generated mapping still read object coordinates). `keep` holds the copies while the tracer uses them. */
static void retro_for_trace(const FilterStack &fs, const Mat4 &v, const Mat4 &p, int w, int h, PTSettings &ps, std::vector<DrawItem> &items,
                            std::unordered_map<uint64_t, std::shared_ptr<RenderMesh>> &keep) {
  /* The copies are kept by what made them (mesh, model, camera, size, grid): a rebuild with nothing of that
   * changed reuses the same copy, so the tracer's BVH caches (keyed by mesh) still hit. */
  std::unordered_map<uint64_t, std::shared_ptr<RenderMesh>> old;
  old.swap(keep);
  ps.retro = PTSettings::Retro{};
  if (fs.empty() || w <= 0 || h <= 0) return;
  const Mat4 vp = p * v;
  ps.retro.affine_uv = fs.affine_uv;
  ps.retro.screen_door = fs.screen_door;
  ps.retro.tex = fs.tex;
  ps.retro.view_proj = vp;
  ps.retro.width = w;
  ps.retro.height = h;
  const float snap = finite_bits(fs.vertex_snap) && fs.vertex_snap > 0.0f ? fs.vertex_snap : 0.0f;
  if (snap <= 0.0f) return;
  const Mat4 ivp = vp.inverse();
  for (DrawItem &it : items) {
    if (!it.mesh) continue;
    const Mat4 mvp = vp * it.model, to_local = it.model.inverse();
    /* Wholly off one side of the view: no vertex lands on the image, nothing to snap (the original mesh). */
    if (it.mesh->bounds.valid()) {
      int out[6] = {0, 0, 0, 0, 0, 0};
      for (int k = 0; k < 8; k++) {
        const Vec3 cb{k & 1 ? it.mesh->bounds.max.x : it.mesh->bounds.min.x, k & 2 ? it.mesh->bounds.max.y : it.mesh->bounds.min.y,
                      k & 4 ? it.mesh->bounds.max.z : it.mesh->bounds.min.z};
        const Vec4 c = mvp * Vec4(cb, 1.0f);
        out[0] += c.x < -c.w, out[1] += c.x > c.w, out[2] += c.y < -c.w, out[3] += c.y > c.w, out[4] += c.w <= 0.0f, out[5] += c.z > c.w;
      }
      bool outside = false;
      for (int k = 0; k < 6; k++) outside = outside || out[k] == 8;
      if (outside) continue;
    }
    uint64_t key = kFnvBasis;
    auto mix = [&](const void *d, size_t n) { key = fnv1a(d, n, key); };
    const void *src = it.mesh;
    mix(&src, sizeof(src));
    mix(&it.mesh->serial, sizeof(it.mesh->serial));
    const bool tangents = !it.mesh->tangents.empty();  // (round 337: added to the same mesh in place, the serial kept)
    mix(&tangents, sizeof(tangents));
    mix(it.model.m, sizeof(it.model.m));
    mix(vp.m, sizeof(vp.m));
    mix(&w, sizeof(w));
    mix(&h, sizeof(h));
    mix(&snap, sizeof(snap));
    if (auto f = old.find(key); f != old.end()) {
      it.mesh = f->second.get();
      keep[key] = f->second;
      continue;
    }
    auto m = std::make_shared<RenderMesh>(*it.mesh);
    m->serial = 0;
    m->shape = 0;  // (its positions are snapped: not the mesh's shape any more)
    for (Vec3 &pos : m->positions) {
      const Vec4 c = mvp * Vec4(pos, 1.0f);
      if (!(c.w > 1e-6f)) continue;  // behind the camera: as it is
      const float sx = std::floor(((c.x / c.w) * 0.5f + 0.5f) * w / snap + 0.5f) * snap, sy = std::floor((0.5f - (c.y / c.w) * 0.5f) * h / snap + 0.5f) * snap;
      const Vec4 q = ivp * Vec4((sx / w * 2.0f - 1.0f) * c.w, (1.0f - sy / h * 2.0f) * c.w, c.z, c.w);
      if (!(std::fabs(q.w) > 1e-12f)) continue;
      const Vec3 wp = q.xyz() / q.w;
      if (finite_bits(wp.x) && finite_bits(wp.y) && finite_bits(wp.z)) pos = to_local.point(wp);
    }
    it.mesh = m.get();
    keep[key] = std::move(m);
  }
}

/* A camera's Clear Flags: Solid Color for the path tracer (ADR 0016): the display colour taken as linear
 * light, so a Standard view transform shows it as set (Filmic tints it a little, as it tints everything). */
static void pt_solid_background(PTSettings &ps, const Camera *cam) {
  ps.solid_background = cam && cam->clear_flags == 1;
  if (ps.solid_background)  // divided by the exposure the resolve applies, so it shows as set, like the raster clear
    ps.background = Vec3(srgb_to_linear(cam->background.x), srgb_to_linear(cam->background.y), srgb_to_linear(cam->background.z)) /
                    std::exp2(std::max(-16.0f, std::min(16.0f, ps.exposure)));
}

/* ===================================================================== */
/* Final render (F12)                                                     */
/* ===================================================================== */

/* The camera's thin lens for the path tracer (Cycles: camera_sample_aperture). */
static PTLens camera_lens(const Camera *cam, float aspect);

/* F12 in MoonRay (task 0114): the scene exported as the path tracer would be given it, run in the background. False
 * when MoonRay can't render here (not installed): the path tracer renders instead. */
bool Editor::start_moonray(int w, int h, const Mat4 &v, const Mat4 &p, const Camera *cam, Vec3 eye) {
  if (!mr_located_) {  // (looked for in the background - WSL takes a moment to start - and started then)
    moonray_locate();
    mr_waiting_render_ = true;
    rendering_ = true;
    render_status_ = "MoonRay: looking for it...";
    return true;
  }
  if (!mr_.ready()) {
    Log::warn("MoonRay %s: rendering with the path tracer instead (Edit > Preferences > Renderers)",
              mr_.problem.empty() ? "isn't installed" : ("can't run here: " + mr_.problem).c_str());
    return false;
  }
  if (cam && cam->orthographic) {
    Log::warn("MoonRay: an orthographic camera isn't sent yet: rendering with the path tracer instead");
    return false;
  }
  if (cam && cam->panoramic_type > 0) {  // (round 538: the export has no panoramic lens)
    Log::warn("MoonRay: a panoramic camera isn't sent yet: rendering with the path tracer instead");
    return false;
  }
  const RenderSettings &rs = scene_->render;
  render_filtered_ = false;  // (camera filters are Blendity's: noted, not drawn)
  if (!render_filters_.empty()) Log::info("MoonRay: the camera's filters aren't applied to its render");
  moonray::ExportScene sc;
  for (const DrawItem &it : collect_items(true, true)) sc.objects.push_back({it.mesh, it.model, it.materials});
  sc.lights = make_lighting(eye, true, false, true).lights;
  sc.world = &env_;
  sc.view = v;
  sc.proj = p;
  sc.lens = camera_lens(cam, w / (float)h);
  sc.width = w;
  sc.height = h;
  sc.samples = rs.samples;
  sc.max_bounces = rs.max_bounces;
  const PTSettings ps = make_pt_settings(rs);
  sc.point_radius = ps.point_radius;
  sc.sun_angle_deg = ps.sun_angle_deg;
  MoonRayFrame fr;
  fr.width = w;
  fr.height = h;
  fr.transparent = rs.transparent;
  fr.solid = !rs.transparent && cam && cam->clear_flags == 1;
  fr.view_transform = ps.view_transform;
  fr.exposure = ps.exposure + (cam ? cam->exposure_stops() : 0.0f);
  if (fr.solid) fr.background = Vec3(srgb_to_linear(cam->background.x), srgb_to_linear(cam->background.y), srgb_to_linear(cam->background.z)) /
                                std::exp2(std::max(-16.0f, std::min(16.0f, fr.exposure)));
  sc.hide_background = fr.transparent || fr.solid;
  return begin_moonray_render(sc, fr);
}

static PTLens camera_lens(const Camera *cam, float aspect) {
  PTLens l;
  if (!cam) return l;
  l.radius = cam->aperture_radius(aspect);
  l.focus_distance = cam->focus_distance;
  l.blades = cam->blades >= 3 ? cam->blades : 0;
  l.rotation = cam->blade_rotation * kDeg2Rad;
  if (cam->panoramic_type > 0 && finite_bits(aspect) && aspect > 1e-3f && aspect < 1e3f) l.pano = panoramic_params_for(*cam, (int)(aspect * 1000.0f), 1000);  // (round 538)
  return l;
}

void Editor::camera_dof(RenderTarget &rt, const Mat4 &view, const Mat4 &proj, Vec3 eye, Vec3 forward, const Camera *cam, float aspect, float vfov_deg) {
  if (!cam || !cam->dof || cam->orthographic) return;
  DofParams d;
  d.inv_view_proj = (proj * view).inverse();
  d.eye = eye;
  d.forward = normalize(forward);
  d.aperture_radius = cam->aperture_radius(aspect);
  d.focus_distance = std::max(0.01f, cam->focus_distance);
  d.tan_half_vfov = std::tan(std::max(0.1f, vfov_deg) * 0.5f * kDeg2Rad);
  d.far_distance = cam->far_clip;
  d.max_radius_px = std::max(4.0f, rt.height * 0.05f);
  d.samples = rt.width * rt.height > 600000 ? 48 : 64;
  apply_depth_of_field(rt, d);
}

void Editor::update_camera_focus() {
  if (!walk_due(focus_walk_)) {  // (round 436: a component lookup on every object, every frame - 4 ms at 50,000)
    walks_skipped_++;
    return;
  }
  WalkScope scope{*this, focus_walk_};
  apply_camera_focus();
}

void Editor::apply_camera_focus() {
  scene_->for_each([&](GameObject &g) {
    Camera *c = g.get<Camera>();
    if (!c || !c->dof || !c->focus_track) return;
    const float d = dot(c->focus_point - g.world_position(), normalize(g.world_rotation().rotate({0, 0, 1})));
    if (d > 0.01f && std::fabs(d - c->focus_distance) > 1e-5f) c->focus_distance = d, edit_epoch::bump_moved();  // (round 469: it follows a moved subject - a view must draw, no structure changed)
  });
}

/* ---- Round 412 (ADR 0106): the picture is made on a worker. The main thread takes the snapshot in the frame the render
 * starts (render_snapshot), the worker draws or samples from it alone, and the main thread takes what it publishes each
 * frame (render_job_poll). Headless editors that didn't ask for workers run the same code in the starting frame. ---- */

/* A worker's FilterFrame and depth / id planes from the tracer's first hits (the member below, for the Camera Preview). */
static FilterFrame trace_frame(PathTracer &pt, RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, Vec3 forward, float far_distance, float time) {
  FilterFrame frame;
  const Mat4 vp = p * v;
  frame.inv_view_proj = vp.inverse();
  frame.eye = eye;
  frame.forward = normalize(forward);
  frame.far_distance = far_distance;
  frame.pixel_scale = rt.height / 1080.0f;
  frame.time = time;
  frame.animate = false;
  std::vector<float> dist;
  std::vector<uint32_t> ids;
  pt.first_hit_planes(dist, ids);
  const int W = rt.width, H = rt.height;
  if ((int)dist.size() < W * H) return frame;
  rt.depth.assign((size_t)W * H, 1.0f);
  rt.ids = std::move(ids);
  JobSystem::global().parallel_for(H, 16, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++)
      for (int x = 0; x < W; x++) {
        const size_t i = (size_t)y * W + x;
        const float t = dist[i];
        if (!(t < 1e5f)) continue;  // the sky stays at the far plane
        /* The hit point along this pixel's camera ray, then its z / w through the same projection the
         * rasterizer would have used. */
        const float nx = (x + 0.5f) / W * 2.0f - 1.0f, ny = 1.0f - (y + 0.5f) / H * 2.0f;
        const Vec4 nq = frame.inv_view_proj * Vec4(nx, ny, 0.0f, 1.0f), fq = frame.inv_view_proj * Vec4(nx, ny, 1.0f, 1.0f);
        if (nq.w == 0.0f || fq.w == 0.0f) continue;
        const Vec3 pa = nq.xyz() / nq.w, dir = normalize(fq.xyz() / fq.w - pa);  // as the tracer's ray: from the near plane
        const Vec4 q = vp * Vec4(pa + dir * t, 1.0f);
        if (q.w != 0.0f) rt.depth[i] = std::max(0.0f, std::min(1.0f, q.z / q.w));
      }
  });
  return frame;
}

FilterFrame Editor::trace_filter_frame(PathTracer &pt, RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, Vec3 forward, const Camera *cam) {
  return trace_frame(pt, rt, v, p, eye, forward, cam ? cam->far_clip : 1000.0f, play_time_);
}

/* A path tracer's linear output (w x h x 3, before exposure) as a target's HDR plane, for bloom. */
void Editor::fill_hdr_from_linear(RenderTarget &rt, const std::vector<float> &lin, ViewTransform vt, float exposure) {
  const size_t n = (size_t)rt.width * rt.height;
  if (lin.size() < n * 3) return;
  rt.hdr.resize(n);
  for (size_t i = 0; i < n; i++) rt.hdr[i] = Vec3(lin[i * 3], lin[i * 3 + 1], lin[i * 3 + 2]);
  rt.hdr_view_transform = vt;
  rt.hdr_exposure = exposure;
}

/* What a worker needs of the editor, taken on the main thread in the frame the render starts: the items as the views
 * gather them (through the camera's flatten and view shapes), their meshes held, their materials copied and resolved
 * here (shading never resolves on a worker), the lights and the world, the CPU's shadow map copied, the GI frame and
 * the realtime lightmaps, the probes; the rasterizer's or the tracer's own settings. */
std::unique_ptr<Editor::RenderJob> Editor::render_snapshot(bool preview, bool traced, int w, int h, const Mat4 &v, const Mat4 &p, Vec3 eye, GameObject *owner,
                                                         Camera *cam) {
  const RenderSettings &rs = scene_->render;
  auto j = std::make_unique<RenderJob>();
  j->w = w, j->h = h, j->preview = preview, j->traced = traced, j->transparent = rs.transparent, j->denoise = rs.denoise;
  j->view = v, j->proj = p, j->proj_filtered = p, j->eye = eye;
  j->forward = owner ? owner->world_rotation().rotate({0, 0, 1}) : cam_.forward();
  j->far_distance = cam ? cam->far_clip : 1000.0f;
  j->play_time = play_time_;
  j->filters = render_filters_;
  const bool pano_cam = cam && cam->panoramic_type > 0;  // (round 538: no filters or supersampling; its faces are drawn at the picture's size)
  if (pano_cam) j->filters = FilterStack();  // (a panorama takes none, traced or not: the retro stages would warp it)
  j->filtered = render_filtered_ && (traced || owner) && !pano_cam;
  if (pano_cam && !traced) j->pano = panoramic_params_for(*cam, w, h), j->near_clip = cam->near_clip;
  struct FinalRender {  // the quality tier's caps are for the editor's views, not for renders
    bool &flag;
    explicit FinalRender(bool &f) : flag(f) { flag = true; }
    ~FinalRender() { flag = false; }
  } final_render(final_render_);
  /* The target the items are gathered for: the outlines' width goes by its height. */
  j->aa = traced || preview || pano_cam ? 1 : std::max(1, std::min(4, rs.raster_aa));
  int target_h = h * j->aa;
  if (j->filtered && !traced) {
    filter_layout(j->filters, cam ? j->filters.fit : (int)FilterStack::Fill, w, h, j->iw, j->ih, j->dst);
    j->boxed = j->dst.x != 0 || j->dst.y != 0 || j->dst.w != w || j->dst.h != h;
    j->scaled = j->iw != w || j->ih != h;
    const float a2 = j->boxed ? j->dst.w / (float)std::max(1, j->dst.h) : w / (float)h;
    j->proj_filtered = !j->boxed ? p : cam ? cam->projection(a2) : cam_.proj(a2);
    target_h = j->ih;
  }
  LightingEnv env = make_lighting(eye, true, !traced, true);  // the path tracer takes every light: it computes true GI
  if (!traced && cam) env.exposure += cam->exposure_stops();  // ISO, shutter and f-stop
  if (traced) set_flatten_view(v, p, eye, 1);  // (round 334: Camera Flatten toward the render's camera; round 339: F12's own view-shaped meshes)
  else {
    outline_view_ = {true, eye, 0.5f * (float)target_h * j->proj_filtered.m[5], p.m[15] == 1.0f};
    set_flatten_view(v, j->proj_filtered, eye, 0, cam);  // (a filtered camera's own projection, as render_camera passed it)
  }
  collect_hold_ = &j->meshes;  // (the outline shells the items point at are held with the meshes)
  j->items = collect_items(true, true);
  j->splats = scene_splat_draws(*scene_);  // (round 532)
  collect_hold_ = nullptr;
  outline_view_.on = false;
  flatten_view_.on = false;
  /* The meshes held (an edit meanwhile writes through a copy); the materials copied, so a texture swapped in the
   * Inspector doesn't pull one from under the worker, and resolved here. */
  std::unordered_map<const std::vector<MaterialPtr> *, std::shared_ptr<std::vector<MaterialPtr>>> lists;
  std::unordered_map<const Material *, MaterialPtr> copies;
  std::set<uint64_t> ids, shaped_ids;
  {
    std::vector<MaterialPtr> used;  // (round 422: the items' image files decoded on every core before they're frozen)
    for (const DrawItem &it : j->items)
      if (it.materials) used.insert(used.end(), it.materials->begin(), it.materials->end());
    prefetch_material_textures(used);
  }
  for (DrawItem &it : j->items) {
    ids.insert(it.id);
    if (it.view_shaped) shaped_ids.insert(it.id);
    if (!it.materials) continue;
    std::shared_ptr<std::vector<MaterialPtr>> &l = lists[it.materials];
    if (!l) {
      l = std::make_shared<std::vector<MaterialPtr>>();
      for (const MaterialPtr &mp : *it.materials) {
        if (!mp) {
          l->push_back(nullptr);
          continue;
        }
        MaterialPtr &c = copies[mp.get()];
        if (!c) c = snapshot_material(mp);
        l->push_back(c);
      }
      j->material_lists.push_back(l);
    }
    it.materials = l.get();
  }
  const int shaped_kind = 4 + 2 * (traced ? 1 : 0);  // (round 339: the render's camera-view meshes)
  for (uint64_t id : ids) {
    const GameObject *g = scene_->find(id);
    const MeshFilter *mf = g ? g->mesh_filter() : nullptr;
    if (!mf || !mf->mesh) continue;
    j->meshes.push_back(mf->mesh);
    if (std::shared_ptr<const Mesh> m = g->evaluated_mesh_shared(1)) j->meshes.push_back(m);
    /* Round 422: the camera-view slot only for an item drawn view-shaped - asking for it evaluated it, so every
     * skinned object was skinned again into a slot nothing draws (Shinano's first F12: 393 ms). */
    if (!shaped_ids.count(id)) continue;
    if (std::shared_ptr<const Mesh> m = g->evaluated_mesh_shared(shaped_kind)) j->meshes.push_back(m);
  }
  if (!traced) {
    /* The sun's shadow map: its casters, frame and resolution decided here as update_shadow_map decides them for a
     * render (the frame fits the casters exactly), rendered by the worker (400 spheres at the render's resolution were a
     * 248 ms frame). The views keep their own cached maps. */
    const int li = rs.shadows ? shadow_sun(env) : -1;
    if (li >= 0) {
      AABB bounds;
      for (size_t i = 0; i < j->items.size(); i++) {
        const DrawItem &it = j->items[i];
        bool casts = it.cast_shadows;  // (round 415)
        if (casts && it.materials && !it.materials->empty()) {
          casts = false;
          for (const MaterialPtr &m : *it.materials)
            if (!m || m->cast_shadows) casts = true;
        }
        if (!casts) continue;
        j->shadow_casters.push_back((uint32_t)i);
        bounds.add(it.mesh->bounds.transformed(it.model));
      }
      if (!j->shadow_casters.empty() && bounds.valid()) {
        j->shadow_dir = env.lights[(size_t)li].direction;
        j->shadow_frame = bounds;
        j->shadow_res = shadow_resolution_for_view();
        env.shadow_light = li;  // (round 401: a sun without shadows casts none)
        env.shadow = &j->shadow;
      }
    }
    render_shadow_res_ = env.shadow ? j->shadow_res : 0;
    /* Realtime GI traces only what the bake doesn't hold (task 0017); Manual (task 0020) keeps the last realtime
     * lightmaps and live probes up. As render_deferred decides it, the grid and probes left alone while the job runs. */
    const bool live_gi = live_gi_needed();
    bool bounce_not_baked = false;
    if (live_gi) {  // (the grid, voxels and RSM built by the worker in the job's own state: 400 spheres' were a 300 ms frame)
      const LightingSettings &gls = scene_->lighting;
      j->want_gi = true;
      j->gi_n = gls.gi_resolution <= 0 ? 64 : gls.gi_resolution == 1 ? 128 : 256;
      j->gi_rsm_res = std::max(32, std::min(2048, gls.gi_rsm_resolution));  // (a render: the tier's cap doesn't apply)
      j->gi_bounce = gls.gi_bounce;
      j->gi_params = gi_params_for(gls, false);
      j->gi_lighting_shown = !shown_lighting().empty() && gls.baked_gi;
      const RenderLight *sun = nullptr;
      for (const RenderLight &l : env.lights)
        if (l.type == RenderLight::Directional) {
          sun = &l;
          break;
        }
      bounce_not_baked = !(sun && j->gi_lighting_shown) || sun->bake_mode == 0;  // (as the frame will say it)
    }
    const bool frozen = lighting_frozen();
    if (frozen && !live_gi) {
      bounce_not_baked = true;
      for (const RenderLight &l : env.lights)
        if (l.type == RenderLight::Directional) {
          if (!shown_lighting().empty() && scene_->lighting.baked_gi) bounce_not_baked = l.bake_mode == 0;
          break;
        }
      env.rt_bounce_not_baked = bounce_not_baked;
      const float so = scene_->lighting.gi_specular_occlusion;
      env.rt_specular_occlusion = finite_bits(so) ? std::max(0.0f, std::min(1.0f, so)) : 1.0f;
    }
    if (live_gi || frozen) {
      j->rtlm = vgi_[1].rtlm.shown;  // (copied: a pass may publish while the worker reads)
      const RealtimeLightmaps::Published &rl = j->rtlm;
      if (!rl.empty())
        for (DrawItem &it : j->items) {
          if (!it.realtime_lm || !it.mesh) continue;
          auto e = rl.entries.find(it.id);
          if (e == rl.entries.end() || e->second.page < 0 || (size_t)e->second.page >= rl.bounce.size()) continue;
          if (e->second.hash != scene_ident_) continue;
          if (e->second.tri_uv.size() != it.mesh->tri_count() * 3) continue;
          it.rt_bounce = &rl.bounce[(size_t)e->second.page];
          it.rt_sky = &rl.sky[(size_t)e->second.page];
          it.rt_uv = &e->second.tri_uv;
          it.use_probes = false;
        }
    }
    const LightingSettings &pls = scene_->lighting;
    const bool baked_probes = !probes_.empty() && probes_.scene_key != 0 && pls.baked_gi;
    const bool live_probes = !probes_.empty() && (live_gi || frozen) && probe_live_ready_;
    if (baked_probes || live_probes) {
      update_probe_window();
      j->probe_frame.data = &probes_;
      j->probe_frame.sh_window = probe_window_;
      j->probe_frame.normal_bias = finite_bits(pls.probe_normal_bias) ? std::max(0.0f, std::min(10.0f, pls.probe_normal_bias)) : 0.25f;
      j->probe_frame.view_bias = finite_bits(pls.probe_view_bias) ? std::max(0.0f, std::min(10.0f, pls.probe_view_bias)) : 0.1f;
      j->probe_frame.leak_reduction = pls.probe_leak_reduction;
      j->probe_frame.quad_reuse = probe_quad_reuse_;
      j->probe_frame.use_live = live_probes && (!baked_probes || lm_stale_live_ || bounce_not_baked);
      env.probes = &j->probe_frame;
      j->holds_lighting = true;
    }
    if (const LightVolumeFrame *lv = pls.baked_gi ? light_volume_frame() : nullptr) {  // (round 443: the render's own copy; the voxels are shared)
      j->light_volumes = *lv;
      env.light_volumes = &j->light_volumes;
      j->holds_lighting = true;
    }
    for (const DrawItem &it : j->items)
      if (it.lightmap) j->holds_lighting = true;
    j->opt = raster_opt_;
    j->opt.shade = ShadeMode::Deferred;
    if (j->filtered) j->filters.apply_raster(j->opt);
    const Camera *look = cam ? cam : owner ? owner->camera() : nullptr;
    if (look && look->clear_flags == 1) j->clear_mode = 1, j->clear_color = to_display_pixel(look->background, ViewTransform::Standard, 0.0f);
    if (cam && cam->dof && !cam->orthographic && !pano_cam) {
      const int th = j->filtered ? j->ih : h * j->aa, tw = j->filtered ? j->iw : w * j->aa;
      const float aspect = j->filtered && j->boxed ? j->dst.w / (float)std::max(1, j->dst.h) : w / (float)h;
      DofParams &d = j->dof_params;
      d.inv_view_proj = (j->proj_filtered * v).inverse();
      d.eye = eye;
      d.forward = normalize(j->forward);
      d.aperture_radius = cam->aperture_radius(aspect);
      d.focus_distance = std::max(0.01f, cam->focus_distance);
      d.tan_half_vfov = std::tan(std::max(0.1f, cam->vertical_fov_deg(aspect)) * 0.5f * kDeg2Rad);
      d.far_distance = cam->far_clip;
      d.max_radius_px = std::max(4.0f, th * 0.05f);
      d.samples = tw * th > 600000 ? 48 : 64;
      j->dof = true;
    }
  }
  else {
    PTSettings ps = make_pt_settings(rs);
    if (cam) ps.exposure += cam->exposure_stops();
    pt_solid_background(ps, cam);
    if (rs.transparent) {  // Film > Transparent: camera rays that miss add nothing (the world still lights the scene)
      ps.solid_background = true;
      ps.background = Vec3(0.0f);
      ps.transparent_film = true;
    }
    int tw = w, th = h;
    if (j->filtered) {
      /* Traced at the filters' resolution (fewer samples to wait for), scaled up when shown. */
      filter_layout(j->filters, w, h, tw, th, j->dst);
      j->small.resize(tw, th);
      if ((j->dst.w != w || j->dst.h != h) && cam) j->proj_filtered = cam->projection(j->dst.w / (float)j->dst.h);
    }
    retro_for_trace(j->filters, v, j->proj_filtered, tw, th, ps, j->items, render_snapped_);  // (no-op without a filter)
    j->snapped = render_snapped_;
    j->ps = ps;
    j->tw = tw, j->th = th;
    j->lens = camera_lens(cam, tw / (float)th);
    j->target = std::max(1, preview ? rs.preview_samples : rs.samples);
  }
  j->environment = env_;
  if (const auto *settings = camera_volume_environment(cam ? owner : nullptr)) apply_volume_environment(j->environment, *settings);
  j->world_texture = snapshot_world_texture();
  env.environment = &j->environment;
  const char *split = traced ? nullptr : std::getenv("BLENDITY_RENDER_COMPONENTS");  // (round 451: the Unity comparison's split by component)
  if (split && *split) {
    const std::string applied = apply_render_components(split, env, j->items);
    if (env.environment == &black_environment()) j->want_gi = false;  // (direct only: no realtime GI either; the background stays the sky)
    if (!applied.empty()) Log::info("Render components: %s", applied.c_str());
  }
  j->env = std::move(env);
  j->img.resize(w, h);
  j->back.resize(w, h);
  return j;
}

/* The rasterized picture, as render_deferred, camera_dof and the camera's filters drew it on the main thread before
 * round 412 (the same calls, in the same order: the pixels are the same). */
void Editor::raster_picture(RenderJob &j) {
  ScopedTimer t;
  if (j.want_gi && voxel_gi_build(j.gi_state, j.items, j.env, j.gi_n, j.gi_rsm_res, j.gi_bounce, j.gi_params, j.gi_lighting_shown)) j.env.gi = &j.gi_state.frame;
  if (j.env.shadow) {  // (the sun's map, from the casters the snapshot picked)
    std::vector<DrawItem> casters;
    casters.reserve(j.shadow_casters.size());
    for (uint32_t i : j.shadow_casters) casters.push_back(j.items[i]);
    render_shadow_map(j.shadow, casters, j.shadow_dir, j.shadow_frame, j.shadow_res);
    if (!j.shadow.valid()) j.env.shadow = nullptr, j.env.shadow_light = -1;
  }
  Renderer3D r3d;
  Mat4 view = j.view;  // (a panoramic render's cube faces look their own ways)
  auto draw = [&](RenderTarget &rt, const Mat4 &p, bool override_on, uint32_t override_color) {
    r3d.begin(&rt, view, p, j.env, j.opt);
    const Mat4 inv = (p * view).inverse();
    if (override_on) {  // a transparent render's black / white pass (task 0035)
      r3d.clear(override_color);
      if (!rt.hdr.empty()) std::fill(rt.hdr.begin(), rt.hdr.end(), Vec3(0.0f));  // no light there for bloom in either pass
    }
    else if (j.clear_mode == 1) r3d.clear(j.clear_color);
    else r3d.clear_environment(inv, j.environment, j.env.view_transform, j.env.exposure);
    for (const DrawItem &it : j.items) r3d.add(it);
    SplatPass splats;  // (round 532: sorted in the frame - a final picture waits for its order)
    if (!j.splats.empty()) {
      splats.prepare(j.splats, SplatView{view, p, rt.width, rt.height, j.env.view_transform, j.env.exposure}, false);  // (round 538: a cube face's own view)
      r3d.set_splats(&splats);
    }
    r3d.flush();
  };
  PanoramicState pano_state;
  auto once = [&](bool override_on, uint32_t override_color) {
    if (j.pano.type > 0) {  // (round 538: the cube faces a panoramic camera needs, each resampled into the picture)
      PanoramicCameraFrame fr;
      fr.eye = j.eye, fr.right = {j.view.m[0], j.view.m[4], j.view.m[8]}, fr.up = {j.view.m[1], j.view.m[5], j.view.m[9]};
      fr.forward = {j.view.m[2], j.view.m[6], j.view.m[10]}, fr.near_clip = j.near_clip, fr.far_clip = j.far_distance;
      panoramic_render(j.pano, j.w, j.h, fr, pano_state, j.img.pixels.data(), j.w, [&](int, const Mat4 &fv, const Mat4 &fp, RenderTarget &frt) {
        view = fv;
        draw(frt, fp, override_on, override_color);
      });
      return;
    }
    if (!j.filtered) {
      /* Rasterized: supersample then box-filter down (SSAA). */
      Image big;
      big.resize(j.w * j.aa, j.h * j.aa);
      RenderTarget rt;
      rt.attach(big, {0, 0, big.width, big.height});
      draw(rt, j.proj, override_on, override_color);
      if (j.dof) apply_depth_of_field(rt, j.dof_params);
      const int w = j.w, aa = j.aa;
      JobSystem::global().parallel_for(j.h, 8, [&](int64_t y0, int64_t y1) {
        for (int64_t y = y0; y < y1; y++)
          for (int x = 0; x < w; x++) {
            uint32_t r = 0, g = 0, b = 0;
            for (int sy = 0; sy < aa; sy++)
              for (int sx = 0; sx < aa; sx++) {
                uint32_t c = big.pixels[(size_t)(y * aa + sy) * big.width + x * aa + sx];
                r += (c >> 16) & 255;
                g += (c >> 8) & 255;
                b += c & 255;
              }
            int n = aa * aa;
            j.img.pixels[(size_t)y * w + x] = 0xFF000000u | ((r / n) << 16) | ((g / n) << 8) | (b / n);
          }
      });
      return;
    }
    /* A filtered camera: its own resolution and passes; no supersampling (it would soften the pixels the filter is
     * there to make). */
    RenderTarget rt;
    rt.attach(j.img, {0, 0, j.w, j.h});
    RenderTarget small_rt;
    RenderTarget *t = &rt;
    if (j.scaled) {
      if (j.small.width != j.iw || j.small.height != j.ih) j.small.resize(j.iw, j.ih);
      small_rt.attach(j.small, {0, 0, j.iw, j.ih});
      t = &small_rt;
    }
    t->want_hdr = j.filters.needs_hdr;  // bloom reads linear light (only allocated when asked)
    draw(*t, j.proj_filtered, override_on, override_color);
    t->want_hdr = false;
    if (j.dof) apply_depth_of_field(*t, j.dof_params);
    FilterFrame frame;
    frame.inv_view_proj = (j.proj_filtered * j.view).inverse();
    frame.eye = j.eye;
    frame.forward = normalize(j.forward);
    frame.far_distance = j.far_distance;
    frame.pixel_scale = t->height / 1080.0f;
    frame.time = j.play_time;
    frame.animate = false;
    for (const FilterPass &pass : j.filters.passes) pass(*t, &frame);
    if (!j.scaled) return;
    if (j.boxed)
      for (int y = 0; y < rt.height; y++) std::fill(rt.color + (size_t)y * rt.stride, rt.color + (size_t)y * rt.stride + rt.width, 0xFF000000u);
    upscale_nearest(j.small.pixels.data(), j.iw, j.ih, j.iw, rt.color, rt.stride, j.dst);
  };
  if (!j.transparent) once(false, 0);
  else {
    /* Drawn over black, then over white; where the two differ the background showed through (task 0035). */
    once(true, 0xFF000000u);
    const std::vector<uint32_t> black = j.img.pixels;
    once(true, 0xFFFFFFFFu);
    combine_black_white(black.data(), j.img.pixels.data(), j.img.pixels.size());
  }
  j.tris = r3d.stats().tris_submitted;
  j.ms = t.ms();
}

/* A transparent path-traced render (task 0035): alpha from the share of camera samples that hit something; the colour
 * (premultiplied: misses add nothing) divided by it before the view transform. */
void Editor::trace_alpha(RenderJob &j, PathTracer &pt, const std::vector<float> &lin, Image &out, bool keep) {
  const std::vector<float> cov = pt.coverage();
  const int w = out.width, h = out.height;
  if (cov.size() < (size_t)w * h || lin.size() < (size_t)w * h * 3) return;
  const ViewTransform vt = pt.settings().view_transform;
  const float ex = pt.settings().exposure;
  JobSystem::global().parallel_for(h, 16, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++)
      for (int x = 0; x < w; x++) {
        const size_t i = (size_t)y * w + x;
        const float a = cov[i];
        const int a8 = (int)std::lround(clampf(a, 0.0f, 1.0f) * 255.0f);
        if (a8 <= 0) {
          out.pixels[i] = 0;
          continue;
        }
        const float d = std::max(a, 0.05f);  // (a silhouette's few samples: don't amplify the denoised colour's bleed)
        const float straight[3] = {lin[i * 3] / d, lin[i * 3 + 1] / d, lin[i * 3 + 2] / d};
        uint32_t px;
        display::encode_span(straight, &px, 1, vt, ex);
        out.pixels[i] = (uint32_t)a8 << 24 | (px & 0xFFFFFF);
      }
  });
  if (keep) j.alpha = cov;
}

/* The traced picture from what the tracer holds (the worker, between its sample passes and at the end): plain, or
 * through the camera's filters at their resolution and scaled up, or transparent. `finished`: the denoise once, the
 * linear light kept for HDR / EXR. */
void Editor::trace_resolve(RenderJob &j, PathTracer &pt, bool finished, Image &out) {
  if (!j.filtered) {
    if (finished) {
      j.linear = pt.linear_rgb(j.denoise);
      pt.resolve_rgb(j.linear, out.pixels.data(), out.width);
      if (j.transparent) trace_alpha(j, pt, j.linear, out, true);
    }
    else if (j.transparent) trace_alpha(j, pt, pt.linear_rgb(false), out, false);
    else pt.resolve(out.pixels.data(), out.width, false);
    return;
  }
  /* Through camera filters: the small image, its passes (with the first hits' depth and ids, so outlines and fog
   * work), then scaled up. No float result: a retro image is an 8-bit one. */
  Image &s = j.small;
  RenderTarget rt;
  rt.attach(s, {0, 0, s.width, s.height});
  const std::vector<float> lin = pt.linear_rgb(finished && j.denoise);  // once: the resolve, bloom's plane and the alpha all read it
  pt.resolve_rgb(lin, s.pixels.data(), s.width);
  if (j.filters.needs_hdr) Editor::fill_hdr_from_linear(rt, lin, pt.settings().view_transform, pt.settings().exposure);  // (at every resolve: the glow doesn't grow with the samples)
  FilterFrame frame = trace_frame(pt, rt, j.view, j.proj_filtered, j.eye, j.forward, j.far_distance, j.play_time);
  std::fill(out.pixels.begin(), out.pixels.end(), 0xFF000000u);
  if (j.transparent) {
    /* The picture (straight colour by the coverage) over black and over white, each through the passes; alpha from the
     * difference, so what a pass draws or moves carries its alpha as in the rasterizer. */
    const std::vector<float> cov = pt.coverage();
    const size_t n = (size_t)s.width * s.height;
    if (cov.size() >= n && lin.size() >= n * 3) {
      std::vector<uint32_t> over_black(n), over_white(n);
      const ViewTransform vt = pt.settings().view_transform;
      const float ex = pt.settings().exposure;
      for (size_t i = 0; i < n; i++) {
        const float a = clampf(cov[i], 0.0f, 1.0f), d = std::max(a, 0.05f);
        const float st[3] = {lin[i * 3] / d, lin[i * 3 + 1] / d, lin[i * 3 + 2] / d};
        uint32_t px;
        display::encode_span(st, &px, 1, vt, ex);
        auto ch = [&](int sh, float bg) { return (uint32_t)std::lround(((px >> sh) & 255) * a + bg * (1.0f - a)); };
        over_black[i] = 0xFF000000u | ch(16, 0) << 16 | ch(8, 0) << 8 | ch(0, 0);
        over_white[i] = 0xFF000000u | ch(16, 255) << 16 | ch(8, 255) << 8 | ch(0, 255);
      }
      const std::vector<Vec3> hdr = rt.hdr;  // (bloom's light, the same for both: the background has none)
      s.pixels = over_black;
      for (const FilterPass &pass : j.filters.passes) pass(rt, &frame);
      const std::vector<uint32_t> black = s.pixels;
      s.pixels = over_white;
      rt.hdr = hdr;
      for (const FilterPass &pass : j.filters.passes) pass(rt, &frame);
      combine_black_white(black.data(), s.pixels.data(), n);
    }
    upscale_nearest(s.pixels.data(), s.width, s.height, s.width, out.pixels.data(), out.width, j.dst);
    return;
  }
  for (const FilterPass &pass : j.filters.passes) pass(rt, &frame);
  upscale_nearest(s.pixels.data(), s.width, s.height, s.width, out.pixels.data(), out.width, j.dst);
}

/* Task 0159: the card's busy share over the whole render ("" on the CPU or without timestamps). */
static std::string gpu_busy_text(const PTStats &s, double seconds) {
  if (s.gpu_busy_ms < 0.0 || seconds <= 0.0) return "";
  const double cards = (double)std::max<size_t>(1, s.gpu_samples.size());  // (the busy is every card's, summed: a share per card)
  return strprintf("; GPU busy %.0f %% of the render's wall time (%s)", 100.0 * s.gpu_busy_ms / (seconds * 1000.0 * cards), cards > 1 ? "a card's average" : "one card");
}

/* The worker's status line and numbers, as the Render window and the Profiler show them. */
void Editor::trace_publish(RenderJob &j, PathTracer &pt, int done, double seconds, bool finished, Image *picture) {
  std::string split;
  const PTStats &st = pt.stats();
  if (!st.gpu_samples.empty()) {
    split = strprintf("  (CPU %d", st.cpu_samples);
    for (size_t g = 0; g < st.gpu_samples.size(); g++) split += strprintf(", GPU%zu %d", g + 1, st.gpu_samples[g]);
    split += ")";
  }
  const std::string status = strprintf("%s: sample %d / %d%s  |  %.1f s  |  %.1f samples/s  |  %s%s", j.preview ? "Preview" : "Path tracing", done, j.target,
                                       split.c_str(), seconds, done / std::max(1e-3, seconds), pt.device_summary().c_str(),
                                       finished && j.denoise ? strprintf("  |  denoised (%s)", pt.denoise_backend()).c_str() : "");
  std::lock_guard<std::mutex> lock(j.mutex);
  j.status = status;
  j.samples = pt.samples();
  j.stats = st;
  j.gpu_error = pt.gpu_error();
  j.gpu_note = pt.gpu_note();
  j.device = pt.device_summary();
  if (picture) {
    std::swap(j.img.pixels, picture->pixels);
    j.img_serial++;
  }
}

/* The traced picture on the worker: the scene built (the BVH, the cards' upload), the samples until the target or a
 * stop, the picture resolved after every pass that merged samples, then paused and resolved once more, denoised. */
void Editor::trace_picture(RenderJob &j, PathTracer &pt) {
  pt.set_settings(j.ps);  // before build(): it picks the ray backend
  {
    std::vector<PTObject> objs;
    for (const DrawItem &it : j.items) objs.push_back({it.mesh, it.model, it.materials, it.id, it.flattened, it.shade_model, it.material_colors});
    pt.build(objs, j.env.lights, j.environment);
  }
  pt.set_camera(j.view, j.proj_filtered, j.tw, j.th, j.lens);
  j.build_ms = pt.stats().bvh_build_ms;
  {
    std::lock_guard<std::mutex> lock(j.mutex);
    j.status = strprintf("%s %dx%d: %s scene of %zu tris built in %.0f ms", j.preview ? "Preview" : "Path tracing", j.w, j.h, pt.device_summary().c_str(),
                         pt.stats().triangles, j.build_ms);
    j.device = pt.device_summary();
  }
  j.phase.store(1);
  ScopedTimer sampling;
  int done = 0, resolved = -1;
  while (!j.stop.load(std::memory_order_relaxed)) {
    if (pt.adopt_ready_gpus()) {  // its GPU opened (task 0037): the samples restart there
      sampling = ScopedTimer();
      resolved = -1;
      std::lock_guard<std::mutex> lock(j.mutex);
      j.gpu_adopted = true;
    }
    /* The CPU's pass, or with cards at work (task 0161, ADR 0052) a wait: they render between the calls. */
    done = pt.render(pt.gpu_async() ? 50.0 : 100.0, j.target);
    if (done >= j.target) break;
    if (pt.samples() != resolved) {  // (the picture can only change when samples were merged)
      trace_resolve(j, pt, false, j.back);
      resolved = pt.samples();
      trace_publish(j, pt, done, sampling.ms() / 1000.0, false, &j.back);
    }
    else trace_publish(j, pt, done, sampling.ms() / 1000.0, false, nullptr);
  }
  j.phase.store(2);
  pt.pause();  // (the cards stop too)
  trace_resolve(j, pt, true, j.back);
  j.ms = sampling.ms() / 1000.0;
  trace_publish(j, pt, pt.samples(), j.ms, true, &j.back);
  j.phase.store(3);
}

void Editor::start_final_render(bool preview, bool open_window) {
  blockout_jobs_wait();  // (round 477, ADR 0129: a render's snapshot holds the mesh the pieces make now)
  struct Timed {  // (round 437: the start's time in the frame's profile, whichever way it returns)
    double &into;
    ScopedTimer t;
    ~Timed() { into += t.ms(); }
  } timed{prof_.ms_render_start, {}};
  if (render_prefetch_) {  // (round 437: its textures still loading - the render that follows takes this one's flags)
    render_prefetch_->preview = preview, render_prefetch_->open_window = render_prefetch_->open_window || open_window;
    return;
  }
  if (scene_->render.engine != 2 && render_prefetch_start(preview, open_window)) return;  // (round 437: the textures first, on a worker)
  render_job_wait("a new render");  // (one render at a time: a job still working stops and lands first)
  /* F12 and the Render window's preview draw on the CPU, the reference (the GPU is the interactive views'). */
  struct KeepCpu {
    bool &off;
    bool was;
    ~KeepCpu() { off = was; }
  } keep_cpu{gpu_view_off_, gpu_view_off_};
  gpu_view_off_ = true;
  mr_job_.reset();  // (a MoonRay render under way stops: this render replaces it)
  mr_waiting_render_ = false;
  const RenderSettings &rs = scene_->render;
  render_preview_ = preview;
  live_preview_hash_ = live_preview_hash();
  live_preview_time_ = now_seconds();
  GameObject *owner = nullptr;
  Camera *cam = main_camera(*scene_, &owner);
  int w, h;
  render_size(rs, cam, preview, w, h);
  Mat4 v, p;
  camera_for_render(v, p, w / (float)h);
  Vec3 eye = owner ? owner->world_position() : cam_.position();
  completed_reference_.clear();
  render_img_.resize(w, h);
  render_linear_.clear();
  render_alpha_lin_.clear();
  render_transparent_ = rs.transparent;
  render_start_ = now_seconds();
  render_partial_ = true;
  render_has_result_ = false;  // An allocated buffer isn't a picture. Enable Save when pixels arrive.
  render_source_ = strprintf("%s %dx%d - ", preview ? "Preview" : "Render", w, h) + render_source_name(owner);
  if (open_window) dock_open(WindowKind::Render);
  render_filters_ = camera_filters(cam ? owner : nullptr);
  render_filtered_ = !render_filters_.empty();
  if (rs.engine == 2 && !preview && start_moonray(w, h, v, p, cam, eye)) return;  // (task 0114; else the path tracer)
  std::unique_ptr<RenderJob> job = render_snapshot(preview, rs.engine != 0, w, h, v, p, eye, owner, cam);
  if (headless_ && !preview && owner && cam && cam->panoramic_type == 0) snapshot_reference(*job, *owner, *cam);
  render_status_ = job->traced ? strprintf("%s %dx%d: building the scene...", preview ? "Preview" : "Path tracing", w, h)
                               : strprintf("%s %dx%d...", preview ? "Preview (rasterizing)" : "Rasterizing", w, h);
  render_job_start(std::move(job));
}

// Round 1336. Freeze the evaluated camera now. Neither completion nor a later
// saverender may consult the current scene to describe these pixels.
static void reference_array(std::ostream &out, const float *values, int count) {
  out << '[';
  for (int i = 0; i < count; ++i) {
    if (!finite_bits(values[i])) out.setstate(std::ios::failbit);
    if (i) out << ',';
    out << values[i];
  }
  out << ']';
}

void Editor::snapshot_reference(RenderJob &j, const GameObject &owner, const Camera &cam) {
  const char *run = mansion_reference_id_.empty() ? std::getenv("BLENDITY_REFERENCE_ID") : mansion_reference_id_.c_str();
  if (!run || std::strlen(run) != 32 || std::strspn(run, "0123456789abcdef") != 32) return;
  const float aspect = j.filtered && j.dst.h > 0 ? float(j.dst.w) / j.dst.h : float(j.w) / j.h;
  const bool physical = cam.physical && !cam.orthographic;
  const float fov = cam.orthographic ? 0 : cam.vertical_fov_deg(aspect);
  if (!finite_bits(j.play_time) || !finite_bits(anim_.frame) || !finite_bits(cam.near_clip) || !finite_bits(cam.far_clip) ||
      !finite_bits(fov) || (physical && (!finite_bits(cam.focal_length) || cam.focal_length < 0.1f || !finite_bits(cam.sensor_width) || !finite_bits(cam.sensor_height) ||
                                         !finite_bits(cam.shift_x) || !finite_bits(cam.shift_y)))) return;

  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::boolalpha << std::setprecision(17)
      << "{\"version\":1,\"run\":\"" << run << "\",\"job\":" << ++reference_serial_
      << ",\"profile\":\"Blendity\",\"width\":" << j.w << ",\"height\":" << j.h
      << ",\"eye\":\"Mono\",\"origin\":\"top-left\",\"transparent\":" << j.transparent
      << ",\"play_time_s\":" << j.play_time << ",\"playing\":" << playing_ << ",\"animation_frame\":" << anim_.frame
      << ",\"camera\":{\"id\":\"" << owner.id << "\",\"projection\":\"" << (cam.orthographic ? "Orthographic" : "Perspective")
      << "\",\"view_matrix\":";
  reference_array(out, j.view.m, 16);
  out << ",\"projection_matrix\":";
  reference_array(out, j.proj_filtered.m, 16);
  out << ",\"near_m\":" << cam.near_clip << ",\"far_m\":" << cam.far_clip << ",\"physical\":" << physical;
  if (cam.orthographic) out << ",\"vertical_fov_deg\":null";
  else out << ",\"vertical_fov_deg\":" << fov;
  if (physical) {
    out << ",\"lens_mm\":" << cam.focal_length << ",\"sensor_width_mm\":" << cam.sensor_width
        << ",\"sensor_height_mm\":" << cam.sensor_height << ",\"sensor_fit\":" << cam.sensor_fit;
  }
  else out << ",\"lens_mm\":null,\"sensor_width_mm\":null,\"sensor_height_mm\":null,\"sensor_fit\":null";
  out << ",\"shift_x\":" << (physical ? cam.shift_x : 0) << ",\"shift_y\":" << (physical ? cam.shift_y : 0)
      << "},\"filtered\":" << j.filtered << ",\"filters\":";
  // CPU passes are opaque closures. Only report the ordered descriptors
  // when every pass has one. A partially described stack is unknown.
  const FilterStack &stack = j.filters;
  const bool raster_filter = stack.vertex_snap > 0 || stack.affine_uv || stack.tex.active() || stack.screen_door || stack.height > 0;
  if (raster_filter || stack.card.size() != stack.passes.size() || stack.card.size() > 32) out << "null";
  else {
    out << '[';
    for (size_t i = 0; i < stack.card.size(); ++i) {
      const PostPass &pass = stack.card[i];
      if (i) out << ',';
      out << "{\"kind\":" << pass.kind << ",\"parameters\":";
      reference_array(out, pass.p, 20);
      out << '}';
    }
    out << ']';
  }
  if (!out) return;
  // Only opt in after validating the reference snapshot. Refuse incompatible
  // jobs without changing the scene or giving a fallback render a receipt.
  if (const char *mode = std::getenv("BLENDITY_REFERENCE_SAMPLING")) {
    const RenderSettings &rs = scene_->render;
    const PTSettings &ps = j.ps;
    if (std::strcmp(mode, "center-v1") != 0 || !j.traced || rs.engine != 1 || rs.device != 0 ||
        !ps.use_cpu || !ps.gpus.empty() || ps.use_guiding || j.denoise || ps.denoise || j.transparent ||
        rs.samples != 1 || j.target != 1 || rs.percent != 100 || j.tw != j.w || j.th != j.h ||
        j.aa != 1 || j.filtered || !j.filters.empty() || cam.dof || j.lens.radius != 0 ||
        !finite_bits(ps.exposure) || ps.exposure != 0 || ps.view_transform != ViewTransform::Standard) return;
    j.ps.centered_reference = true;
  }
  j.reference_snapshot = out.str();
}

std::string Editor::completed_reference(const RenderJob &j) const {
  if (j.reference_snapshot.empty() || !render_has_result_ || render_partial_) return {};
  if (j.traced && (j.samples != j.target || final_pt_.gpu_async() || !j.stats.gpu_samples.empty() || !j.gpu_error.empty())) return {};
  const PTSettings &ps = final_pt_.settings();
  const float ev = j.traced ? ps.exposure : j.env.exposure;
  const ViewTransform view = j.traced ? ps.view_transform : j.env.view_transform;
  if (!finite_bits(ev)) return {};
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(17) << j.reference_snapshot << ",\"exposure_ev\":" << ev << ",\"view\":";
  switch (view) {
    case ViewTransform::Standard: out << "\"Standard\""; break;
    case ViewTransform::Filmic: out << "\"Filmic\""; break;
    case ViewTransform::ACES: out << "\"ACES\""; break;
    case ViewTransform::AcesFull: out << "\"AcesFull\""; break;
    default: out << "null"; break;  // No observed OCIO view identity.
  }
  out << ",\"sampling\":{\"device\":\"CPU\",\"engine\":";
  if (j.traced) {
    // set_camera sanitizes invalid lens values internally. Do not report the input in that case.
    if (!finite_bits(ps.clamp_indirect) || !finite_bits(j.lens.radius) || j.lens.radius < 0 ||
        !finite_bits(j.lens.focus_distance) || j.lens.focus_distance < 1e-4f) return {};
    out << "\"Path\",\"backend\":\"" << final_pt_.ray_backend() << "\",\"width\":" << j.tw << ",\"height\":" << j.th
        << ",\"samples\":" << j.samples << ",\"target\":" << j.target << ",\"max_bounces\":" << ps.max_bounces
        << ",\"clamp_indirect\":" << ps.clamp_indirect << ",\"guiding_updates\":" << j.stats.guiding_updates
        << ",\"aperture_radius_m\":" << j.lens.radius << ",\"focus_distance_m\":" << j.lens.focus_distance
        << ",\"denoise\":" << (j.denoise ? "\"on\"" : "\"off\"");
    if (j.ps.centered_reference != ps.centered_reference) return {};
    if (ps.centered_reference) {
      if (j.samples != 1 || j.stats.guiding_updates != 0 || final_pt_.width() != j.tw || final_pt_.height() != j.th) return {};
      out << ",\"algorithm\":\"path-center\",\"seed\":" << PTSettings::path_seed;
    }
    else out << ",\"seed\":null";
    out << ",\"seed_rule\":\"pcg_hash(pixel*9781+sample*6271+" << PTSettings::path_seed
        << ")\",\"jitter\":\"" << (ps.centered_reference ? "center" : "pcg-xy") << "\"";
  }
  else {
    out << "\"Rasterized\",\"width\":" << (j.filtered ? j.iw : j.w * j.aa) << ",\"height\":" << (j.filtered ? j.ih : j.h * j.aa)
        << ",\"ssaa_axis\":" << (j.filtered ? 1 : j.aa) << ",\"dof_samples\":" << (j.dof ? j.dof_params.samples : 0);
  }
  out << '}';
  return out.str();
}

/* The job's worker started (or, for a rasterized render in a headless editor that didn't ask for workers, run here:
 * the render lands in this frame as it did before round 412). */
void Editor::render_job_start(std::unique_ptr<RenderJob> job) {
  RenderJob *j = job.get();
  PathTracer *pt = &final_pt_;
  render_job_ = std::move(job);
  render_img_serial_ = 0;
  rendering_ = true;
  auto run = [j, pt] {
    JobSystem::global().run_background([j, pt] {
      j->world_texture.finish(j->environment);
      if (j->traced) trace_picture(*j, *pt);
      else raster_picture(*j);
    });
    j->done.store(true, std::memory_order_release);
  };
  if (!jobs_async() && !j->traced) {  // (a traced render was always progressive across frames: it keeps its worker)
    run();
    render_job_poll();
    return;
  }
  j->thread = std::thread(run);
}

void Editor::step_final_render() {
  render_prefetch_poll();  // (round 437: a render's textures loaded: its snapshot now)
  if (render_prefetch_) return;
  if (render_job_ && !rendering_) {  // (a stopped render: its last picture lands once the worker has resolved it)
    if (render_job_->done.load(std::memory_order_acquire)) render_job_finish();
    return;
  }
  if (!rendering_) return;
  if (mr_job_ || mr_waiting_render_) return step_moonray_render();
  if (!render_job_) {
    rendering_ = false;
    return;
  }
  render_job_poll();
}

/* Each frame while a job runs: the published picture (swapped in whole by the worker) and status taken; a GPU it
 * adopted said; the end landed. */
void Editor::render_job_poll() {
  RenderJob *j = render_job_.get();
  if (!j) return;
  ProfileScope prof{prof_.ms_render_land, {}};  // (round 437)
  if (j->traced && headless_ && !async_jobs_ && !j->done.load(std::memory_order_acquire)) {
    /* A headless editor that didn't ask for workers (a test): a frame advances the render by about a slice, as before
     * round 412 - waited for here, so a test's frame count bounds the render's progress as it did. */
    const int before = render_samples();
    ScopedTimer wait;
    while (wait.ms() < 40.0 && !j->done.load(std::memory_order_acquire) && render_samples() == before) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  if (j->traced) {
    std::lock_guard<std::mutex> lock(j->mutex);
    if (j->img_serial != render_img_serial_) {
      render_img_.pixels = j->img.pixels;
      render_has_result_ = j->samples > 0;
      render_img_serial_ = j->img_serial;
      ui_.redraw = true;
    }
    if (!j->status.empty()) render_status_ = j->status;
    if (j->gpu_adopted) {
      j->gpu_adopted = false;
      render_start_ = now_seconds();
      Log::info("%s", render_status_.c_str());
    }
  }
  else render_status_ = strprintf("%s %dx%d...  %.1f s", j->preview ? "Preview (rasterizing)" : "Rasterizing", j->w, j->h, now_seconds() - render_start_);
  render_time_ = now_seconds() - render_start_;
  ui_.redraw = true;
  if (!j->done.load(std::memory_order_acquire)) return;
  render_job_finish();
}

/* The worker done (or stopped and done): its picture, light and alpha are the render's; said. */
void Editor::render_job_finish() {
  std::unique_ptr<RenderJob> j = std::move(render_job_);
  if (!j) return;
  if (j->thread.joinable()) j->thread.join();
  if (render_img_.width == j->img.width && render_img_.height == j->img.height) render_img_.pixels = j->img.pixels;
  else render_img_ = j->img;
  render_img_serial_ = j->img_serial;
  render_linear_ = std::move(j->linear);
  render_alpha_lin_ = std::move(j->alpha);
  // Waiting for a previous render requests Stop even when its final pass already resolved.
  // After join, count the merged samples rather than treating the request as the outcome.
  const bool stopped = j->stop.load() && j->samples < j->target;
  render_has_result_ = !render_img_.pixels.empty() && (!j->traced || j->samples > 0);
  // Raster jobs finish the whole image even when a synchronous save had to wait.
  render_partial_ = j->traced && stopped;
  completed_reference_ = completed_reference(*j);
  if (render_has_result_ && !render_partial_)
    last_completed_render_ = render_source_ + " - " + (j->traced ? j->device : "CPU raster");
  rendering_ = false;
  if (!j->traced) {
    render_time_ = j->ms / 1000.0;
    if (j->filtered)
      render_status_ = strprintf("%s %dx%d through camera filters (%dx%d), %.0f ms (%zu tris)", j->preview ? "Preview (rasterized)" : "Rasterized", j->w, j->h, j->iw, j->ih,
                                 j->ms, j->tris);
    else render_status_ = strprintf("%s %dx%d, %dx SSAA, %.0f ms (%zu tris)", j->preview ? "Preview (rasterized)" : "Rasterized", j->w, j->h, j->aa, j->ms, j->tris);
    if (!j->preview) Log::info("Render finished: %s", render_status_.c_str());
  }
  else {
    render_time_ = j->ms;
    render_status_ = j->status;
    if (stopped) render_status_ += "  (stopped)";
    else if (!j->preview) Log::info("Render finished: %d samples in %.1f s (%s)%s", j->samples, j->ms, j->device.c_str(), gpu_busy_text(j->stats, j->ms).c_str());
  }
  ui_.redraw = true;
}

/* A running job stopped and waited for - a new render, a scene going, the editor closing, a save that wants the
 * picture - and its picture landed (a stopped render shows what it had, as the Render window's Stop does). */
bool Editor::render_job_wait(const char *why) {
  if (!render_job_) return false;
  ScopedTimer t;
  render_job_->stop.store(true);
  if (render_job_->thread.joinable()) render_job_->thread.join();
  render_job_->done.store(true, std::memory_order_release);
  render_job_finish();
  if (t.ms() > 50.0) Log::info("Waited %.0f ms for the render to stop (%s)", t.ms(), why);
  return true;
}

/* The job told to stop: the tray's entry goes now; the picture lands at the next poll once the worker has resolved
 * what it had (a rasterized one finishes its picture; a traced one denoises its samples). */
void Editor::render_job_stop() {
  rendering_ = false;
  if (render_job_) render_job_->stop.store(true);
}

PTStats Editor::render_stats() {
  if (!render_job_) return final_pt_.stats();
  std::lock_guard<std::mutex> lock(render_job_->mutex);
  return render_job_->stats;
}

void Editor::render_size(const RenderSettings &rs, const Camera *cam, bool preview, int &w, int &h) {
  const int pct = preview ? std::max(1, rs.percent * rs.preview_percent / 100) : rs.percent;
  w = std::max(16, rs.width * pct / 100);
  h = std::max(16, rs.height * pct / 100);
  /* A camera with its own aspect ratio keeps the width and sets the height. */
  if (cam) h = std::max(16, (int)std::lround(w / cam->image_aspect(w / (float)h)));
}

std::string Editor::render_source_name(const GameObject *owner) {
  return owner ? owner->name + strprintf(" (#%llu)", (unsigned long long)owner->id) : "Scene view";
}

float Editor::render_progress() {
  if (render_prefetch_ || !rendering_) return -1.0f;
  if (mr_job_) {
    const float p = mr_job_->progress.load();
    return p > 0.0f ? std::min(1.0f, p) : -1.0f;
  }
  if (!render_job_ || !render_job_->traced) return -1.0f;
  return std::min(1.0f, (float)render_samples() / std::max(1, render_job_->target));
}

int Editor::render_samples() {
  if (!render_job_) return final_pt_.samples();
  std::lock_guard<std::mutex> lock(render_job_->mutex);
  return render_job_->samples;
}

std::string Editor::render_gpu_error() {
  if (!render_job_) return final_pt_.gpu_error();
  std::lock_guard<std::mutex> lock(render_job_->mutex);
  return render_job_->gpu_error;
}

std::string Editor::render_gpu_note() {
  if (!render_job_) return final_pt_.gpu_note();
  std::lock_guard<std::mutex> lock(render_job_->mutex);
  return render_job_->gpu_note;
}

/* saverender's path (review 367): a folder (a trailing slash, or one that's there) gets the render's own name in it; no
 * extension, the format's; an extension it can't write is refused rather than written with another type's bytes. */
static std::string typed_render_path(const std::string &to, const std::string &own_name) {
  const std::string abs = resolve_asset_path(to);
  if (to.back() == '/' || to.back() == '\\' || fs::is_dir(abs)) return fs::join(abs, own_name);
  const std::string ext = fs::extension(to);
  if (ext.empty()) return abs + fs::extension(own_name);
  if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".hdr" || (ext == ".exr" && exr_available())) return abs;
  Log::warn("saverender: Blendity doesn't write %s files - use .png, .jpg, .hdr%s", ext.c_str(), exr_available() ? " or .exr" : "");
  return "";
}

void Editor::save_render(const std::string &to, std::string *reference_digest) {
  if (reference_digest) reference_digest->clear();
  if (render_job_ && !render_job_->traced) render_job_wait("saverender");  // (round 412: a rasterized render still drawing is waited for - a script's `render` then `saverender`)
  if (!render_has_result_ || render_img_.width == 0) {
    Log::warn("Nothing rendered yet - press Render Image (F12) first");
    return;
  }
  if (render_preview_) Log::warn("Saving a preview (%d%% resolution) - press Render for the full image", scene_->render.preview_percent);
  std::string dir = fs::join(project_root_, "Renders");
  fs::make_dirs(dir);
  std::time_t t = std::time(nullptr);
  char buf[64];
  std::strftime(buf, sizeof(buf), "render_%Y%m%d_%H%M%S", std::localtime(&t));
  int fmt = scene_->render.file_format;  // 0 PNG, 1 JPEG, 2 Radiance HDR, 3 OpenEXR
  bool review_format = false;
  project_settings::Store defaults;
  if (to.empty() && artist_ready_[0] && defaults.load(artist_raw_[0])) {
    const auto type = defaults.get("render_format");
    if (type == "png") fmt = 0;
    if (type == "jpeg") fmt = 1;
    if (type == "hdr") fmt = 2;
    if (type == "exr") fmt = 3;
    if (!type.empty() && ((fmt == 3 && !exr_available()) || (fmt >= 2 && render_linear_.empty()) ||
                          (render_transparent_ && (fmt == 1 || fmt == 2)))) {
      review_format = true;
      fmt = !render_linear_.empty() && exr_available() ? 3 : 0;
      Log::warn("Project format unavailable or discards alpha. Choose the format for this render.");
    }
  }
  if (fmt == 3 && !exr_available()) {
    Log::warn("This build has no OpenEXR (needs Blender's libraries); saving Radiance HDR instead");
    fmt = 2;
  }
  if (fmt >= 2 && render_linear_.empty()) {
    Log::warn("Float formats need the path-traced engine (linear light); saving PNG instead");
    fmt = 0;
  }
  static const char *exts[] = {".png", ".jpg", ".hdr", ".exr"};
  std::string path = fs::join(dir, std::string(buf) + exts[fmt]);
  /* Ask where (Blender: Image > Save As); the file type follows the name or the filter. */
  std::vector<platform::FileFilter> filters = {{"PNG", {".png"}}, {"JPEG", {".jpg", ".jpeg"}}, {"Radiance HDR", {".hdr"}}};
  if (exr_available()) filters.push_back({"OpenEXR", {".exr"}});
  int filter = std::min(fmt, (int)filters.size() - 1);
  /* A path given (round 367: `saverender <path>`, project-relative or absolute): no question; the type by its name. */
  std::string chosen = to.empty() ? std::string() : typed_render_path(to, std::string(buf) + exts[fmt]);
  if (!to.empty() && chosen.empty()) return;  // (said why)
  const char *title = review_format ? "Choose a compatible render format (PNG or EXR for alpha)" :
                      render_transparent_ ? "Save Render (JPEG and HDR discard alpha)" : "Save Render";
  const PathPick pick = to.empty() ? pick_save_path(title, path, filters, chosen, &filter) : PathPick::Chosen;
  if (review_format && pick != PathPick::Chosen) return;
  if (!to.empty()) fs::make_dirs(fs::parent(chosen));
  switch (pick) {
    case PathPick::Cancelled: return;
    case PathPick::Unavailable: break;
    case PathPick::Chosen: {
      path = chosen;
      const std::string ext = fs::extension(path);
      int by_name = ext == ".png" ? 0 : (ext == ".jpg" || ext == ".jpeg") ? 1 : ext == ".hdr" ? 2 : ext == ".exr" && exr_available() ? 3 : -1;
      fmt = by_name >= 0 ? by_name : filter;
      if (to.empty() && fmt >= 2 && render_linear_.empty()) {
        Log::warn("Float formats need a path-traced render. Choose PNG or JPEG.");
        return;
      }
      if (fmt >= 2 && render_linear_.empty()) {
        Log::warn("Float formats need the path-traced engine (linear light); saving PNG instead");
        fmt = 0;
        path = fs::join(fs::parent(path), fs::stem(path) + ".png");
      }
      break;
    }
  }
  const int w = render_img_.width, h = render_img_.height;
  const std::vector<uint32_t> jpg = render_transparent_ && fmt == 1 ? over_black(render_img_.pixels) : std::vector<uint32_t>();
  const float *alpha = render_transparent_ && render_alpha_lin_.size() == (size_t)w * h ? render_alpha_lin_.data() : nullptr;
  if (render_transparent_ && (fmt == 1 || fmt == 2))
    Log::info("%s has no alpha: the transparent background is saved black (PNG or EXR keep it)", fmt == 1 ? "JPEG" : "Radiance HDR");
  bool ok = fmt <= 1   ? save_render_color(path, jpg.empty() ? render_img_.pixels : jpg, w, h,
                                           render_transparent_, fmt == 1, scene_->render.jpeg_quality)
            : fmt == 2 ? write_hdr(path, render_linear_.data(), w, h)
                       : write_exr(path, render_linear_.data(), w, h, true, alpha);
  if (ok) Log::info("Saved render: %s", path.c_str());
  else Log::error("Could not write %s", path.c_str());
  if (ok && !to.empty() && !completed_reference_.empty() && !render_prefetch_ && !render_job_ && !rendering_ &&
      path == chosen && ((fmt == 0 && fs::extension(path) == ".png") || (fmt == 3 && fs::extension(path) == ".exr"))) {
    const std::string digest = net::sha256_file(path);
    if (reference_digest) *reference_digest = digest;
    if (digest.size() == 64)
      Log::info("BLENDITY_REFERENCE_V1 %s,\"output\":\"%s\",\"format\":\"%s\",\"sha256\":\"%s\"}", completed_reference_.c_str(),
                fmt == 0 ? "Display" : "Linear", fmt == 0 ? "PNG8" : "EXR-half", digest.c_str());
  }
  project_listed_ = -100;
}

/* What a render through one camera depends on: geometry, lights, materials,
 * the camera and every render / world setting. */
uint64_t Editor::camera_render_hash(const GameObject *owner, Camera *cam) { return camera_render_hash(owner, cam, scene_render_hash()); }

/* The same, given the scene hash already computed for this frame (the Scene view computes it for its
 * own key and then once more for its filters' camera). */
uint64_t Editor::camera_render_hash(const GameObject *owner, Camera *cam, uint64_t scene_hash) {
  uint64_t h = scene_hash;
  if (owner && cam) {
    Mat4 w = owner->world_matrix();
    uint64_t c = hash_component(*cam);
    h ^= c + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    for (const auto &comp : owner->components)  // its camera filters too
      if (comp->render_role() == Component::RenderRole::CameraFilter) {
        const uint64_t fh = hash_component(*comp) ^ (uint64_t)comp->enabled;
        h ^= fh + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
      }
    camera_volume_frame(*owner, h);
    if (const auto *s = camera_volume_environment(owner)) {
      const float channels[] = {s->strength, float(s->fog), float(s->fog_mode), s->fog_density,
                                s->fog_color.x, s->fog_color.y, s->fog_color.z};
      h = mix_bytes(h, channels, sizeof(channels));
    }
    for (float f : w.m) {
      uint32_t b;
      std::memcpy(&b, &f, 4);
      h = (h ^ b) * kFnvPrime;
    }
  }
  h ^= hash_reflect([this](Reflector &r) { scene_->render.reflect_raster(r); }) * 31;  // the path tracer's settings don't redraw a view
  h ^= hash_reflect([this](Reflector &r) { scene_->environment.reflect(r); }) * 131;
  h ^= hash_reflect([this](Reflector &r) { scene_->lighting.reflect(r); }) * 1031;  // baked and realtime GI settings
  return h;
}

/* ------------------------------------------------------- voxel GI (task 0013) */

/* The voxel grid and the sun's reflective shadow map for these items, each rebuilt only when what it
 * is drawn from changed: an object's voxels when its mesh or place did (the paper's static / dynamic
 * split), the RSM when the casters, their materials or the sun did. */
/* The GI settings as a frame takes them; `views`: the tier's ray cap applies (a render takes the setting whole). */
GiParams Editor::gi_params_for(const LightingSettings &ls, bool views) const {
  GiParams p;
  p.rays = views && tier_gi_rays_cap_ > 0 ? std::min(ls.gi_rays, tier_gi_rays_cap_) : ls.gi_rays;
  p.radius = ls.gi_radius;
  p.intensity = ls.gi_intensity;
  p.sky_occlusion = ls.gi_sky_occlusion;
  p.bounce = ls.gi_bounce;
  p.downsample = ls.gi_downsample == 0 ? 2 : 4;
  p.specular_occlusion = ls.gi_specular_occlusion;
  return p;
}

/* Round 412 (ADR 0106): the grid, its voxels and the RSM built into `vgi` from the items alone - the views' states on
 * the main thread, a render job's own on its worker. False when nothing fits. */
bool Editor::voxel_gi_build(VoxelGIState &vgi, const std::vector<DrawItem> &items, const LightingEnv &env, int n, int rsm_res, bool gi_bounce, const GiParams &p,
                            bool lighting_shown) {
  auto mix = [](uint64_t &h, const void *p, size_t n) { h = mix_bytes(h, p, n); };
  /* Occluders: what casts a shadow (as the shadow map's casters), but not see-through surfaces. */
  std::vector<const DrawItem *> occ;
  AABB bounds;
  for (const DrawItem &it : items) {
    bool solid = !it.materials || it.materials->empty();
    if (it.materials)
      for (const MaterialPtr &m : *it.materials)
        if (!m || ((m->opaque() || m->surface == (int)MaterialSurface::Cutout) && m->cast_shadows)) solid = true;
    if (!solid || !it.mesh) continue;
    occ.push_back(&it);
    bounds.add(it.mesh->bounds.transformed(it.model));
  }
  VoxelGrid fit;
  voxel_grid_fit(fit, bounds, n, false);  // (its placement: the columns only if it's taken below)
  if (fit.n <= 0) return false;
  /* Keep the grid while the scene still fits it at the same voxel size (dragging the outermost object
   * would otherwise move the grid every 8 voxels and re-voxelize everything). */
  const bool keep = vgi.grid.valid() && vgi.grid.n == fit.n && vgi.grid.voxel == fit.voxel && bounds.min.x >= vgi.grid.origin.x &&
                    bounds.min.y >= vgi.grid.origin.y && bounds.min.z >= vgi.grid.origin.z &&
                    bounds.max.x <= vgi.grid.origin.x + fit.n * fit.voxel && bounds.max.y <= vgi.grid.origin.y + VoxelGrid::kDepth * fit.voxel &&
                    bounds.max.z <= vgi.grid.origin.z + fit.n * fit.voxel;
  if (!keep && fit.key != vgi.grid.key) {  // a new grid: every object's voxels are re-made
    voxel_grid_allocate(fit);
    vgi.grid = std::move(fit);
    vgi.objects.clear();
    vgi.assembled = 0;
  }
  uint64_t assembled = vgi.grid.key;
  std::vector<const std::vector<VoxelSpan> *> spans;
  for (const DrawItem *it : occ) {
    uint64_t key = vgi.grid.key;
    mix(key, &it->mesh->serial, 8);
    mix(key, it->model.m, sizeof(it->model.m));
    VoxelObject &o = vgi.objects[it->id];
    if (o.key != key || it->mesh->serial == 0) {
      voxelize_mesh(vgi.grid, *it->mesh, it->model, o.spans);
      o.key = key;
      vgi.voxelized++;
    }
    mix(assembled, &key, 8);
    spans.push_back(&o.spans);
  }
  if (vgi.objects.size() > occ.size() * 2 + 16) {  // forget objects that are gone
    std::unordered_set<uint64_t> live;
    for (const DrawItem *it : occ) live.insert(it->id);
    for (auto it = vgi.objects.begin(); it != vgi.objects.end();)
      it = live.count(it->first) ? std::next(it) : vgi.objects.erase(it);
  }
  if (assembled != vgi.assembled) {
    voxel_grid_build(vgi.grid, spans);
    vgi.assembled = assembled;
    vgi.assemblies++;
  }
  /* The RSM: the first directional light, as the shadow map. */
  const RenderLight *sun = nullptr;
  for (const RenderLight &l : env.lights)
    if (l.type == RenderLight::Directional) {
      sun = &l;
      break;
    }
  if (gi_bounce && sun) {
    uint64_t key = kFnvBasis;
    for (const DrawItem *it : occ) {
      mix(key, &it->mesh->serial, 8);
      mix(key, it->model.m, sizeof(it->model.m));
      if (it->materials)
        for (const MaterialPtr &m : *it->materials) {
          const uint64_t mv[2] = {(uint64_t)(uintptr_t)m.get(), m ? m->version : 0};
          mix(key, mv, sizeof(mv));
          if (m && m->axis_mode != 0)  // the bounce's colour comes from an axis material's parts too
            for (const MaterialPtr &part : m->textures().axis) {
              const uint64_t pv[2] = {(uint64_t)(uintptr_t)part.get(), part ? part->version : 0};
              mix(key, pv, sizeof(pv));
            }
        }
    }
    mix(key, &sun->direction, sizeof(Vec3));
    mix(key, &sun->color, sizeof(Vec3));
    mix(key, &sun->intensity, sizeof(float));
    mix(key, &rsm_res, sizeof(int));
    if (key != vgi.rsm_key) {
      std::vector<DrawItem> casters;
      for (const DrawItem *it : occ) casters.push_back(*it);
      AABB b;
      for (const DrawItem &c : casters) b.add(c.mesh->bounds.transformed(c.model));
      render_rsm(vgi.rsm, casters, *sun, b, rsm_res);
      vgi.rsm_key = key;
      vgi.rsm_renders++;
    }
  }
  else {
    vgi.rsm = Rsm{};
    vgi.rsm_key = 0;
  }
  vgi.frame.params = gi_params_sanitized(p);
  vgi.frame.grid = &vgi.grid;
  vgi.frame.rsm = vgi.rsm.valid() ? &vgi.rsm : nullptr;
  /* Lightmapped surfaces add the bounce of a sun the bake doesn't hold (Realtime, or added since). */
  vgi.frame.bounce_not_baked = true;
  if (sun && lighting_shown) vgi.frame.bounce_not_baked = sun->bake_mode == 0;
  return true;
}

const VoxelGIFrame *Editor::update_voxel_gi(const std::vector<DrawItem> &items, const LightingEnv &env, bool game) {
  const LightingSettings &ls = scene_->lighting;
  vgi_updates_++;
  vgi_last_ = game ? 1 : 0;
  VoxelGIState &vgi = vgi_[vgi_last_];
  const int n = ls.gi_resolution <= 0 ? 64 : ls.gi_resolution == 1 ? 128 : 256;
  const int rsm_res = std::max(32, std::min(tier_rsm_cap_ > 0 && !final_render_ ? tier_rsm_cap_ : 2048, ls.gi_rsm_resolution));
  if (!voxel_gi_build(vgi, items, env, n, rsm_res, ls.gi_bounce, gi_params_for(ls, !final_render_), !shown_lighting().empty() && ls.baked_gi)) return nullptr;
  auto mix = [](uint64_t &h, const void *p2, size_t n2) { h = mix_bytes(h, p2, n2); };
  /* Realtime lightmaps (task 0016): laid out again when a Contribute GI object's mesh or placement or the
   * resolution changes (unwrapped UVs are kept per object); update_realtime_lightmaps() fills them. */
  const float rres = finite_bits(ls.realtime_resolution) ? std::max(0.0f, std::min(100.0f, ls.realtime_resolution)) : 2.0f;
  if (rres > 0.0f) {
    uint64_t lkey = kFnvBasis;
    mix(lkey, &rres, sizeof(float));
    mix(lkey, &scene_ident_, 8);  // another scene's objects can share ids
    for (const DrawItem &it : items) {
      if (!it.realtime_lm || !it.mesh) continue;
      mix(lkey, &it.id, sizeof(it.id));
      mix(lkey, &it.mesh->serial, 8);
      const Mat4 &placed = it.flattened ? it.shade_model : it.model;  // (round 334: the true placement - the layout doesn't follow the camera)
      mix(lkey, placed.m, sizeof(placed.m));
    }
    if (lkey != vgi.rtlm.layout_key) {
      std::vector<BakeObject> objs;
      for (const DrawItem &it : items) {
        if (!it.realtime_lm || !it.mesh) continue;
        GameObject *g = scene_->find(it.id);
        const MeshRenderer *mr = g ? g->get<MeshRenderer>() : nullptr;
        const Mesh *m = g ? g->evaluated_mesh(game ? 1 : 0) : nullptr;
        if (!mr || !m || (!it.view_shaped && &m->render_mesh() != it.mesh && &m->render_mesh_tangents() != it.mesh)) continue;  // (a view-shaped item: laid out from the plain mesh, its UVs the same)
        BakeObject o;
        o.id = it.id;
        o.mesh = std::shared_ptr<const Mesh>(std::shared_ptr<const Mesh>(), m);  // not owned: laid out now
        o.model = it.flattened ? it.shade_model : it.model;
        o.scale = mr->scale_in_lightmap;
        o.generate_uvs = mr->generate_lightmap_uvs;
        o.hash = scene_ident_;  // Entry::hash: which scene the chart belongs to
        objs.push_back(std::move(o));
      }
      realtime_lightmap_layout(vgi.rtlm, objs, rres, lkey);
    }
  }
  else if (vgi.rtlm.layout_key != 0) {
    const uint64_t gen = vgi.rtlm.generation;
    vgi.rtlm = RealtimeLightmaps{};
    vgi.rtlm.generation = gen + 1;
  }
  return &vgi.frame;
}

/* ------------------------------------------------------- view render cache */

static std::atomic<uint64_t> g_cache_mismatches{0};
uint64_t Editor::render_cache_mismatches_all() { return g_cache_mismatches.load(); }
void Editor::note_render_cache_mismatch() { g_cache_mismatches++; }

/* Everything a rasterized view draws from the scene (ADR 0009): scene_render_hash() (geometry,
 * transforms, the hierarchy, MeshRenderer flags, materials, lights, the world) and the render and
 * world settings. Computed for each view that asks (not once per frame: a panel drawn
 * between two views can change the scene). */
uint64_t Editor::frame_scene_hash(uint64_t *scene_hash) {
  uint64_t h = scene_render_hash();
  if (scene_hash) *scene_hash = h;
  auto mix = [&](uint64_t v) { h = hash_mix(h, v); };
  mix(hash_reflect([this](Reflector &r) { scene_->render.reflect_raster(r); }));  // (not the path tracer's settings)
  mix(hash_reflect([this](Reflector &r) { scene_->environment.reflect(r); }));
  mix(hash_reflect([this](Reflector &r) { scene_->lighting.reflect(r); }));  // baked and realtime GI settings
  return h;
}

/* What the Scene view's 3D layer depends on besides the scene: its camera and size, the shading and
 * overlay toggles, the selection (outlines, Edit Mode highlights) and the UI scale (line widths). */
uint64_t Editor::scene_view_key(const Recti &view) {
  uint64_t scene_hash = 0;
  uint64_t h = frame_scene_hash(&scene_hash);
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };
  const float aspect = view.w / (float)std::max(1, view.h);
  const Mat4 v = cam_.view(), p = cam_.proj(aspect);
  mix(&view, sizeof(view));
  mix(v.m, sizeof(v.m));
  mix(p.m, sizeof(p.m));
  const uint64_t flags = (uint64_t)shading_ | (uint64_t)scene_lighting_ << 8 | (uint64_t)scene_filters_ << 9 | (uint64_t)show_grid_ << 10 |
                         (uint64_t)edit_mode_ << 11 | (uint64_t)ngon_mode_ << 12 | (uint64_t)elem_ << 16 |
                         (uint64_t)scene_full_size() << 24;  // (the card's frames draw at full size: task 0100)
  mix(&flags, 8);
  mix(&ui_.scale, sizeof(float));
  mix(&cam_.distance, sizeof(float));  // the grid's level follows the orbit distance and pivot
  mix(&cam_.pivot, sizeof(Vec3));
  const uint64_t ro = raster_opt_key();
  mix(&ro, 8);
  mix(&active_, 8);
  mix(&edit_obj_, 8);
  const uint64_t wp[4] = {(uint64_t)weight_paint_, wp_obj_, wp_version_, (uint64_t)wp_group_};  // the painted weights (task 0046)
  mix(wp, sizeof(wp));
  const uint64_t vp[3] = {(uint64_t)vertex_paint_, vp_obj_, vp_version_};  // the painted colours (task 0525)
  mix(vp, sizeof(vp));
  mix(selection_.data(), selection_.size() * sizeof(uint64_t));
  mix(vert_sel_.data(), vert_sel_.size());
  mix(face_sel_.data(), face_sel_.size());
  uint64_t es = edge_sel_.size();  // order-free: the set's iteration order isn't stable
  for (uint64_t e : edge_sel_) es += (e * 0x9E3779B97F4A7C15ull) ^ (e >> 31);
  mix(&es, 8);
  if (scene_filters_) {  // the main camera's filters are on the view
    GameObject *owner = nullptr;
    if (Camera *mc = main_camera(*scene_, &owner)) {
      const uint64_t ch = camera_render_hash(owner, mc, scene_hash);
      mix(&ch, 8);
    }
  }
  const uint64_t pk = puppet_overlay_key();  // (tasks 0281-0282: the handles, the trails and the onion skin drawn over it)
  mix(&pk, 8);
  return h ? h : 1;
}

/* Puts a cached picture back into the framebuffer (the frame cleared it), if it is the one for `key`. */
/* Task 0193: a cached picture the card holds can be shown only while it presents this window and the slot still has it;
 * shown, it goes in this frame's views. */
bool Editor::card_picture_kept(const ViewCache &c) const {
  return c.card_slot < 0 || (card_present_ && gpu_slot_gen_[c.card_slot] == c.card_gen);
}

bool Editor::view_cache_hit(ViewCache &c, uint64_t key, const Recti &r) {
  if (key == 0 || c.key != key || c.img.width != r.w || c.img.height != r.h || r.x < 0 || r.y < 0 || r.right() > fb_.width ||
      r.bottom() > fb_.height || !card_picture_kept(c))
    return false;
  if (c.card_slot >= 0 && !cache_verify_) card_views_.push_back({c.card_slot, r.x, r.y});
  JobSystem::global().parallel_for(r.h, 64, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++) std::memcpy(fb_.row((int)(r.y + y)) + r.x, c.img.row((int)y), sizeof(uint32_t) * r.w);
  });
  return true;
}

bool Editor::view_cache_show(ViewCache &c, const Recti &r) {
  if (c.key == 0 || c.img.width != r.w || c.img.height != r.h || r.x < 0 || r.y < 0 || r.right() > fb_.width || r.bottom() > fb_.height ||
      !card_picture_kept(c))
    return false;
  if (c.card_slot >= 0) card_views_.push_back({c.card_slot, r.x, r.y});
  JobSystem::global().parallel_for(r.h, 64, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++) std::memcpy(fb_.row((int)(r.y + y)) + r.x, c.img.row((int)y), sizeof(uint32_t) * r.w);
  });
  return true;
}

void Editor::view_cache_store(ViewCache &c, uint64_t key, const Recti &r) {
  c.key = 0;
  c.card_slot = -1;
  for (const gpu::Raster::PresentView &v : card_views_)  // (task 0193: its picture is the card's)
    if (v.x == r.x && v.y == r.y) c.card_slot = v.slot, c.card_gen = gpu_slot_gen_[v.slot];
  if (key == 0 || r.w <= 0 || r.h <= 0 || r.x < 0 || r.y < 0 || r.right() > fb_.width || r.bottom() > fb_.height) return;
  if (c.img.width != r.w || c.img.height != r.h) c.img.resize(r.w, r.h);
  JobSystem::global().parallel_for(r.h, 64, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++) std::memcpy(c.img.row((int)y), fb_.row((int)(r.y + y)) + r.x, sizeof(uint32_t) * r.w);
  });
  c.key = key;
}

/* Verify mode: the picture just rendered against the cached one it would have reused. */
bool Editor::view_cache_verify(const ViewCache &c, const Recti &r, const char *what) {
  if (c.img.width != r.w || c.img.height != r.h) return true;
  size_t diff = 0;
  for (int y = 0; y < r.h; y++)
    for (int x = 0; x < r.w; x++) diff += fb_.row(r.y + y)[r.x + x] != c.img.pixels[(size_t)y * c.img.width + x];
  if (diff) {
    prof_.cache_mismatches++;
    g_cache_mismatches++;
    Log::warn("Render cache: the %s would have shown a stale picture (%zu pixels differ)", what, diff);
  }
  return diff == 0;
}

/* The raster options (Profiler toggles: culling, threads, fast setup...), field by field. */
uint64_t Editor::raster_opt_key() const {
  const RasterOptions &o = raster_opt_;
  uint32_t vs;
  std::memcpy(&vs, &view_scale_, 4);  // Viewport Resolution Scale: a different picture in every view it applies to
  uint64_t k = (uint64_t)o.multithreaded | (uint64_t)o.backface_culling << 1 | (uint64_t)o.frustum_culling << 2 |
               (uint64_t)o.span_rows << 3 | (uint64_t)o.fast_setup << 4 | (uint64_t)o.affine_uv << 5 | (uint64_t)o.screen_door << 6 |
               (uint64_t)o.shade << 8 | (uint64_t)o.uniform_shading << 7 | (uint64_t)o.simd_shading << 11 | (uint64_t)(uint32_t)o.tile_size << 16;
  uint32_t snap;
  std::memcpy(&snap, &o.vertex_snap, 4);
  k ^= (uint64_t)snap << 32;
  k ^= (uint64_t)vs * 0xC2B2AE3D27D4EB4Full;
  /* The quality tier's caps (task 0050): the shadow map's size and Realtime GI's rays and reflective shadow map. */
  k ^= ((uint64_t)(uint32_t)tier_shadow_cap_ << 40 | (uint64_t)(uint32_t)tier_gi_rays_cap_ << 20 | (uint64_t)(uint32_t)tier_rsm_cap_) * 0x165667B19E3779F9ull;
  /* Task 0104: a picture drawn the cheaper way while moving is never reused once you stop (ADR 0039). */
  k ^= moving_cheap() ? 0xD6E8FEB86659FD93ull : 0;
  return k * 0x9E3779B97F4A7C15ull;
}

uint64_t Editor::live_preview_hash() {
  GameObject *owner = nullptr;
  Camera *cam = main_camera(*scene_, &owner);
  return camera_render_hash(owner, cam) ^ trace_settings_hash();
}

/* The path tracer's own settings (samples, bounces, denoiser, device...): a traced picture restarts when
 * they change, while the rasterized views' keys hash only the raster-relevant ones. */
uint64_t Editor::trace_settings_hash() { return hash_reflect([this](Reflector &r) { scene_->render.reflect(r); }) * 0x9E3779B97F4A7C15ull; }

/* Unity's Camera Preview: selecting a camera shows what it sees in a corner
 * of the Scene view. Shaded is the rasterizer (cheap); Rendered runs the
 * render engine at the inset's size, progressively, like a small render
 * preview (path traced with the camera's depth of field and exposure). */
void Editor::draw_camera_preview(const Recti &view) {
  /* Locked: the same camera stays up whatever is selected, in Edit Mode too,
   * so the shot can be watched while the mesh is changed. */
  GameObject *g = cam_preview_lock_ ? scene_->find(cam_preview_lock_) : active_object();
  if (cam_preview_lock_ && (!g || !g->get<Camera>())) {
    cam_preview_lock_ = 0;
    g = active_object();
  }
  Camera *cam = g ? g->get<Camera>() : nullptr;
  cam_preview_rect_ = Recti{};
  if (!cam || !cam->enabled || (edit_mode_ && !cam_preview_lock_) || (g && g->id == pilot_cam_)) {  // piloting: the view is the preview
    cam_preview_pt_hash_ = 0;
    cam_preview_key_ = 0;
    return;
  }
  auto &u = ui_;
  const RenderSettings &rs = scene_->render;
  const float aspect = cam->image_aspect(rs.width / (float)std::max(1, rs.height));
  int w = std::max(u.px(120), std::min(u.px(360), view.w / 4)), h = (int)(w / aspect);
  if (h > view.h / 3) {
    h = view.h / 3;
    w = (int)(h * aspect);
  }
  if (w < 32 || h < 24) return;
  Quat q = g->world_rotation();
  Vec3 eye = g->world_position();
  Mat4 v = Mat4::look_at(eye, eye + q.rotate({0, 0, 1}), q.rotate({0, 1, 0}));
  Mat4 p = cam->projection(aspect);
  const bool traced = cam_preview_rendered_;  // Rendered is always the path tracer, whatever the final engine
  std::string status;
  if (traced) {
    cam_preview_key_ = 0;  // the inset now holds the traced picture
    /* Rebuild when the scene, this camera or the inset size changes; then add
     * a few milliseconds of samples every frame until the preview count. */
    uint64_t hash = camera_render_hash(g, cam) ^ trace_settings_hash() ^ ((uint64_t)w << 40) ^ ((uint64_t)h << 20) ^ g->id;
    static const FilterStack kNoFilters;  // (round 538: a panorama takes no camera filters)
    const FilterStack &filters = cam->panoramic_type > 0 ? kNoFilters : camera_filters(g);
    int tw = w, th = h;
    Recti tdst{0, 0, w, h};
    if (!filters.empty()) filter_layout(filters, w, h, tw, th, tdst);
    Image &traced_img = filters.empty() ? cam_preview_img_ : cam_preview_small_;
    if (hash != cam_preview_pt_hash_) {
      cam_preview_pt_hash_ = hash;
      LightingEnv env = make_lighting(eye, true, false, true);  // every light: the path tracer computes true GI
      set_flatten_view(v, p, eye, 2, cam);  // (round 334: Camera Flatten toward this camera; round 339: the traced preview's own view-shaped meshes)
      std::vector<DrawItem> items = collect_items(true, true);
      flatten_view_.on = false;
      PTSettings ps = make_pt_settings(rs);
      ps.exposure += cam->exposure_stops();
      pt_solid_background(ps, cam);
      const float ta = tdst.w / (float)std::max(1, tdst.h);
      const Mat4 tp = tdst.w == w && tdst.h == h ? p : cam->projection(ta);
      retro_for_trace(filters, v, tp, tw, th, ps, items, cam_preview_snapped_);  // a filter's rasterizer stages (task 0032)
      cam_preview_pt_.set_settings(ps);
      CameraVolumeWorld volume_world(env_, g);
      build_pt(cam_preview_pt_, *this, items, env, env_);
      cam_preview_pt_.set_camera(v, tp, tw, th, camera_lens(cam, ta));
      cam_preview_done_ = false;
    }
    else if (cam_preview_pt_.adopt_ready_gpus()) cam_preview_done_ = false;  // its GPU opened: samples restart there (task 0037)
    if (cam_preview_img_.width != w || cam_preview_img_.height != h) cam_preview_img_.resize(w, h);  // keeps a finished preview
    if (traced_img.width != tw || traced_img.height != th) traced_img.resize(tw, th);
    const int target = std::max(1, rs.preview_samples);
    if (!cam_preview_done_) {
      int done = cam_preview_pt_.render(cam_preview_pt_.gpu_async() ? 2.0 : 12.0, target);  // (task 0161: the cards work between frames)
      if (done >= target) {
        std::vector<float> lin = cam_preview_pt_.linear_rgb(rs.denoise);
        cam_preview_pt_.resolve_rgb(lin, traced_img.pixels.data(), tw);
        if (filters.needs_hdr) cam_preview_lin_ = std::move(lin);  // the bloom pass below reads it
        cam_preview_done_ = true;
      }
      else {
        if (filters.needs_hdr) {  // the linear light once: the resolve and bloom's plane (not twice a frame)
          cam_preview_lin_ = cam_preview_pt_.linear_rgb(false);
          cam_preview_pt_.resolve_rgb(cam_preview_lin_, traced_img.pixels.data(), tw);
        }
        else cam_preview_pt_.resolve(traced_img.pixels.data(), tw, false);
        u.redraw = true;
      }
      if (!filters.empty()) {
        /* The filters' passes, with the first hits' depth and ids (outlines, fog), scaled up into the inset. */
        RenderTarget trt;
        trt.attach(traced_img, {0, 0, tw, th});
        if (filters.needs_hdr)  // the linear light at every resolve (kept above): the bloom doesn't grow as samples accumulate
          fill_hdr_from_linear(trt, cam_preview_lin_, cam_preview_pt_.settings().view_transform, cam_preview_pt_.settings().exposure);
        const float ta = tdst.w / (float)std::max(1, tdst.h);
        const FilterFrame tframe = trace_filter_frame(cam_preview_pt_, trt, v, tdst.w == w && tdst.h == h ? p : cam->projection(ta), eye, q.rotate({0, 0, 1}), cam);
        for (const FilterPass &pass : filters.passes) pass(trt, &tframe);
        std::fill(cam_preview_img_.pixels.begin(), cam_preview_img_.pixels.end(), 0xFF000000u);
        upscale_nearest(traced_img.pixels.data(), tw, th, tw, cam_preview_img_.pixels.data(), w, tdst);
      }
    }
    status = strprintf("  %d / %d", std::min(cam_preview_pt_.samples(), target), target);
    if (cam_preview_pt_.waiting_for_gpu()) status += "  (CPU: GPU starting)";
  }
  else {
    cam_preview_pt_hash_ = 0;
    /* Re-rendered only when the scene, this camera or the inset's size changes. */
    ScopedTimer rt;
    const uint64_t key = (camera_render_hash(g, cam) ^ raster_opt_key() ^ ((uint64_t)w << 40) ^ ((uint64_t)h << 20) ^ g->id) | 1;
    const bool hit = key == cam_preview_key_ && cam_preview_img_.width == w && cam_preview_img_.height == h;
    const bool held = !hit && hold_other_views() && cam_preview_key_ != 0 && cam_preview_of_ == g->id && cam_preview_img_.width == w &&
                      cam_preview_img_.height == h;
    if (hit && !cache_verify_) prof_.view_cache_hits++;
    else if (held) prof_.views_held++;  // (task 0103: the drag's last picture until it ends; the key still differs then)
    else {
      std::vector<uint32_t> before;
      if (hit) before = cam_preview_img_.pixels;
      cam_preview_img_.resize(w, h);
      cam_preview_rt_.attach(cam_preview_img_, {0, 0, w, h});
      render_scaled(cam_preview_r3d_, cam_preview_rt_, preview_vs_, v, p, [&](RenderTarget &t) {
        render_camera(cam_preview_r3d_, t, preview_ft_, v, p, eye, q.rotate({0, 0, 1}), g, cam, aspect);
      }, g, false, false);  // (nothing picks in the Camera Preview: no full-size depth and ids)
      prof_.view_renders++;
      if (hit && before != cam_preview_img_.pixels) {
        prof_.cache_mismatches++;
        g_cache_mismatches++;
        Log::warn("Render cache: the Camera Preview would have shown a stale picture");
      }
      cam_preview_key_ = key;
      cam_preview_of_ = g->id;
    }
    prof_.ms_preview += rt.ms();
  }
  Recti box{view.right() - w - u.px(12), view.bottom() - h - u.px(12) - u.row_h(), w, h};
  cam_preview_rect_ = {box.x - u.px(4), box.y - u.row_h() - u.px(4), w + u.px(8), h + u.row_h() + u.px(8)};  // clicks here stay off the scene
  u.canvas.fill_rect({box.x - u.px(4), box.y - u.row_h() - u.px(4), w + u.px(8), h + u.row_h() + u.px(8)}, Color::hex(0x222222, 230));
  /* Header: the camera's name, then a Shaded / Rendered switch. */
  const char *mode = cam_preview_rendered_ ? "Rendered" : "Shaded";
  int bw = u.font.text_width("Rendered") + u.px(12), lw = u.font.text_width("Locked") + u.px(12);
  Recti mb{box.right() - bw, box.y - u.row_h() - u.px(2), bw, u.row_h()};
  Recti lb{mb.x - lw - u.px(4), mb.y, lw, mb.h};
  u.label({box.x, box.y - u.row_h(), w - bw - lw - u.px(8), u.row_h()}, g->name + status, u.theme.text);
  if (u.button(lb, cam_preview_lock_ ? "Locked" : "Lock", cam_preview_lock_ != 0)) cam_preview_lock_ = cam_preview_lock_ ? 0 : g->id;
  u.tooltip("Lock: keep this camera's preview up while you select other objects and edit meshes\n"
            "(Edit Mode too), so you can see the shot change as you model. Click again to unlock.");
  if (u.button(mb, mode, cam_preview_rendered_)) {
    cam_preview_rendered_ = !cam_preview_rendered_;
    cam_preview_pt_hash_ = 0;
  }
  u.tooltip("Click to switch. Shaded: the fast rasterized view.\nRendered: a small path-traced render preview through this camera\n"
            "(depth of field, exposure, Preview Samples; denoised when done).");
  Image *fb = u.canvas.target();
  Recti dst = box.intersect(view);
  for (int y = dst.y; y < dst.bottom(); y++)
    std::memcpy(fb->row(y) + dst.x, cam_preview_img_.row(y - box.y) + (dst.x - box.x), sizeof(uint32_t) * dst.w);
  {
    /* Composition guides (task 0033) over the camera's frame in the inset (a filter's letterbox inside it). */
    Recti frame = box;
    const FilterStack &fs = camera_filters(g);
    if (!fs.empty()) {
      int iw, ih;
      Recti d;
      filter_layout(fs, box.w, box.h, iw, ih, d);
      frame = {box.x + d.x, box.y + d.y, d.w, d.h};
    }
    u.canvas.push_clip(view);
    draw_camera_guides(*cam, frame);
    u.canvas.pop_clip();
  }
  u.canvas.rect_outline(box, Color::hex(0x101010));
}

/* ---------------------------------------------------------- Camera sequence */

std::vector<GameObject *> Editor::sequence_cameras() {
  std::vector<std::pair<GameObject *, int>> list;
  int order = 0;
  scene_->for_each_ordered([&](GameObject &g, int) {
    Camera *c = g.get<Camera>();
    if (c && c->enabled && c->in_sequence && g.active_in_hierarchy()) list.push_back({&g, order});
    order++;
  });
  std::stable_sort(list.begin(), list.end(), [](const std::pair<GameObject *, int> &a, const std::pair<GameObject *, int> &b) {
    return a.first->get<Camera>()->sequence_order < b.first->get<Camera>()->sequence_order;
  });
  std::vector<GameObject *> out;
  for (auto &p : list) out.push_back(p.first);
  return out;
}

/* The finished render in the scene's File Format, without asking (PNG when a float
 * format has no float pixels, e.g. from the rasterizer). */
bool Editor::write_render_file(const std::string &base, std::string *written) {
  const int w = render_img_.width, h = render_img_.height;
  if (!w || !h) return false;
  int fmt = scene_->render.file_format;
  if (fmt == 3 && !exr_available()) fmt = 2;
  if (fmt >= 2 && render_linear_.empty()) fmt = 0;
  static const char *exts[] = {".png", ".jpg", ".hdr", ".exr"};
  const std::string path = base + exts[fmt];
  const std::vector<uint32_t> jpg = render_transparent_ && fmt == 1 ? over_black(render_img_.pixels) : std::vector<uint32_t>();
  const float *alpha = render_transparent_ && render_alpha_lin_.size() == (size_t)w * h ? render_alpha_lin_.data() : nullptr;
  const bool ok = fmt <= 1   ? save_render_color(path, jpg.empty() ? render_img_.pixels : jpg, w, h,
                                                 render_transparent_, fmt == 1, scene_->render.jpeg_quality)
                  : fmt == 2 ? write_hdr(path, render_linear_.data(), w, h)
                             : write_exr(path, render_linear_.data(), w, h, true, alpha);
  if (ok && written) *written = path;
  return ok;
}

bool Editor::start_render_sequence(const std::string &dir_in) {
  std::vector<GameObject *> cams = sequence_cameras();
  if (cams.empty()) {
    Log::warn("Render Camera Sequence: no camera has Render in Sequence on");
    return false;
  }
  stop_render_sequence();
  stop_render_animation();  // (one thing drives the F12 render at a time)
  seq_ = RenderSequence{};
  for (GameObject *g : cams) seq_.cams.push_back(g->id);
  if (dir_in.empty()) {
    std::time_t t = std::time(nullptr);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", std::localtime(&t));
    std::string scene = scene_->name.empty() ? std::string("Scene") : scene_->name;
    for (char &c : scene)
      if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    seq_.dir = fs::join(fs::join(project_root_, "Renders"), scene + "_sequence_" + buf);
  }
  else seq_.dir = dir_in;
  fs::make_dirs(seq_.dir);
  seq_.active = true;
  dock_open(WindowKind::Render);
  Log::info("Render Camera Sequence: %zu camera(s) into %s", seq_.cams.size(), seq_.dir.c_str());
  step_render_sequence();
  return true;
}

void Editor::stop_render_sequence() {
  if (seq_.active) {
    render_job_stop();  // (round 412: the worker stops; the cards with it)
    Log::info("Render Camera Sequence stopped after %zu of %zu", seq_.written.size(), seq_.cams.size());
  }
  seq_.active = false;
  seq_.started = false;
  render_camera_override_ = 0;
}

/* One camera at a time: start its render, and when it finishes (at once for the
 * rasterizer, after its samples for the path tracer) save it and go to the next. */
void Editor::step_render_sequence() {
  if (!seq_.active) return;
  for (int guard = 0; guard < 64 && seq_.active; guard++) {
    if (seq_.index >= seq_.cams.size()) {
      seq_.active = false;
      render_camera_override_ = 0;
      render_status_ = strprintf("Camera sequence: %zu image(s) in %s", seq_.written.size(), seq_.dir.c_str());
      Log::info("%s", render_status_.c_str());
      invalidate_project_listing();
      return;
    }
    GameObject *g = scene_->find(seq_.cams[seq_.index]);
    if (!g || !g->get<Camera>()) {  // deleted meanwhile: skip it
      seq_.index++;
      seq_.started = false;
      continue;
    }
    if (!seq_.started) {
      render_camera_override_ = g->id;
      start_final_render(false, false);
      seq_.started = true;
    }
    if (rendering_) {
      render_status_ = strprintf("Camera %zu / %zu: %s  |  %s", seq_.index + 1, seq_.cams.size(), g->name.c_str(), render_status_.c_str());
      return;  // the path tracer is still sampling: next frame
    }
    std::string name = g->name;
    for (char &c : name)
      if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') c = '_';
    std::string path;
    if (write_render_file(fs::join(seq_.dir, strprintf("%02zu_%s", seq_.index + 1, name.c_str())), &path)) {
      seq_.written.push_back(path);
      Log::info("Camera %zu / %zu: %s -> %s", seq_.index + 1, seq_.cams.size(), g->name.c_str(), fs::filename(path).c_str());
    }
    else Log::error("Render Camera Sequence: could not write the image for '%s'", g->name.c_str());
    seq_.index++;
    seq_.started = false;
  }
}

}  // namespace bl
