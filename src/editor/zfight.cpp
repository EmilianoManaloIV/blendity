// SPDX-License-Identifier: GPL-2.0-or-later
// Z-fighting check: faces lying in one plane and covering the same area flicker
// (the depth buffer can't tell which is in front). Scans the selection (or the
// whole scene, across objects, in world space), lists each pair with what can
// go - a duplicate's copy, both sides of an inner wall, a face hidden under
// another - outlines them in the Scene view, and removes the suggested faces.
#include "editor.h"
#include "../core/jobs.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <new>
#include <thread>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

namespace bl {

size_t Editor::zfight_scan(bool scene_wide) {
  zfight_.clear();
  zfight_scene_ = scene_wide;
  std::vector<GameObject *> objs;
  if (scene_wide) {
    scene_->for_each([&](GameObject &g) {
      if (g.active_in_hierarchy() && g.get<MeshFilter>() && g.get<MeshFilter>()->mesh) objs.push_back(&g);
    });
  }
  else if (edit_mode_ && edit_object()) objs.push_back(edit_object());
  else
    for (GameObject *g : selected_objects(false))
      if (g->get<MeshFilter>() && g->get<MeshFilter>()->mesh) objs.push_back(g);
  /* One mesh in world space; each face remembers its object and own index. */
  Mesh all;
  std::vector<std::pair<uint64_t, uint32_t>> owner;
  for (GameObject *g : objs) {
    const Mesh &m = *g->get<MeshFilter>()->mesh;
    const size_t f0 = all.face_count();
    meshops::append_mesh(all, m, g->world_matrix());
    for (size_t f = f0; f < all.face_count(); f++) owner.push_back({g->id, (uint32_t)(f - f0)});
  }
  if (!all.face_count()) {
    Log::info("Z-Fighting: nothing to check (select meshes, or check the scene)");
    return 0;
  }
  const std::vector<meshops::ZFightPair> pairs = meshops::zfight_pairs(all, 1e-4f * std::max(1.0f, length(all.bounds().extent())));
  for (const meshops::ZFightPair &p : pairs) {
    if (p.a >= owner.size() || p.b >= owner.size()) continue;
    /* Two objects touching back to back (a box standing on the ground) is contact, not z-fighting:
     * only the same polygon twice counts between objects then. */
    if (owner[p.a].first != owner[p.b].first && !p.same_direction && !p.identical) continue;
    ZFightIssue z;
    z.obj_a = owner[p.a].first;
    z.face_a = owner[p.a].second;
    z.obj_b = owner[p.b].first;
    z.face_b = owner[p.b].second;
    z.pair = p;
    if (GameObject *ga = scene_->find(z.obj_a)) z.version_a = ga->get<MeshFilter>()->mesh->version;
    if (GameObject *gb = scene_->find(z.obj_b)) z.version_b = gb->get<MeshFilter>()->mesh->version;
    /* World-space outlines, for drawing them. */
    for (int k = 0; k < 2; k++) {
      const uint32_t f = k ? p.b : p.a;
      for (uint32_t c = 0; c < all.face_size(f); c++) z.outline[k].push_back(all.positions[all.face_verts(f)[c]]);
    }
    zfight_.push_back(std::move(z));
  }
  size_t removable = 0;
  for (const ZFightIssue &z : zfight_) removable += z.pair.remove_a || z.pair.remove_b;
  Log::info("Z-Fighting: %zu pair(s) of faces on top of each other in %zu object(s); %zu can be fixed by removing faces", zfight_.size(), objs.size(),
            removable);
  return zfight_.size();
}

std::string Editor::zfight_describe(const ZFightIssue &z) const {
  const GameObject *ga = scene_->find(z.obj_a), *gb = scene_->find(z.obj_b);
  const std::string na = ga ? ga->name : "?", nb = gb ? gb->name : "?";
  const std::string where = z.obj_a == z.obj_b ? strprintf("%s: faces %u and %u", na.c_str(), z.face_a, z.face_b)
                                               : strprintf("%s face %u / %s face %u", na.c_str(), z.face_a, nb.c_str(), z.face_b);
  std::string what;
  if (z.pair.identical && !z.pair.same_direction) what = "back to back (an inner wall): remove both";
  else if (z.pair.identical) what = "a duplicate: remove one";
  else if (z.pair.remove_a || z.pair.remove_b) what = "one is hidden under the other: remove it";
  else what = strprintf("partly overlapping (%.0f%% / %.0f%%): move one of them", z.pair.covered_a * 100.0f, z.pair.covered_b * 100.0f);
  return where + " - " + what;
}

/* Remove the suggested faces of issue `index` (-1: every issue). */
size_t Editor::zfight_fix(int index) {
  std::unordered_map<uint64_t, std::vector<uint8_t>> drop;  // object -> faces to delete
  for (size_t i = 0; i < zfight_.size(); i++) {
    if (index >= 0 && (int)i != index) continue;
    const ZFightIssue &z = zfight_[i];
    for (int k = 0; k < 2; k++) {
      if (!(k ? z.pair.remove_b : z.pair.remove_a)) continue;
      const uint64_t id = k ? z.obj_b : z.obj_a;
      const uint32_t f = k ? z.face_b : z.face_a;
      GameObject *g = scene_->find(id);
      if (!g || !g->get<MeshFilter>() || !g->get<MeshFilter>()->mesh) continue;
      if (blockout_refuses_edit_mode(g)) continue;  // (round 477: a Blockout's faces come back at its next rebuild - move the piece)
      auto &d = drop[id];
      d.resize(g->get<MeshFilter>()->mesh->face_count(), 0);
      if (f < d.size()) d[f] = 1;
    }
  }
  size_t removed = 0;
  for (auto &kv : drop) {
    GameObject *g = scene_->find(kv.first);
    MeshPtr &mp = (edit_mode_ && edit_obj_ == kv.first) ? *edit_mesh_ptr() : g->get<MeshFilter>()->mesh;
    Mesh &m = *mesh_make_mutable(mp);
    removed += (size_t)std::count(kv.second.begin(), kv.second.end(), 1);
    meshops::delete_faces(m, kv.second);
    m.touch();
    if (edit_mode_ && edit_obj_ == kv.first) {
      face_sel_.assign(m.face_count(), 0);
      vert_sel_.assign(m.vert_count(), 0);
    }
  }
  if (removed) {
    mark_changed("Fix Z-Fighting");
    Log::info("Z-Fighting: removed %zu face(s)", removed);
  }
  zfight_scan(zfight_scene_);  // what is left
  return removed;
}

void Editor::zfight_select(int index) {
  if (index < 0 || index >= (int)zfight_.size()) return;
  const ZFightIssue &z = zfight_[(size_t)index];
  /* Edit the first object of the pair with both faces (of it) selected. */
  select(z.obj_a);
  if (!edit_mode_ || edit_obj_ != z.obj_a) {
    if (edit_mode_) exit_edit_mode();
    enter_edit_mode();
  }
  if (!edit_object()) return;
  const Mesh &m = **edit_mesh_ptr();
  set_edit_element(EditElement::Face);
  face_sel_.assign(m.face_count(), 0);
  if (z.face_a < face_sel_.size()) face_sel_[z.face_a] = 1;
  if (z.obj_b == z.obj_a && z.face_b < face_sel_.size()) face_sel_[z.face_b] = 1;
  sync_vert_face_selection(true);
}

/* An issue lasts while both objects exist with the meshes it was found on. */
void Editor::zfight_prune() {
  auto current = [&](uint64_t id, uint64_t version) {
    GameObject *g = scene_->find(id);
    const MeshFilter *mf = g ? g->get<MeshFilter>() : nullptr;
    if (!mf || !mf->mesh) return false;
    const Mesh *m = edit_mode_ && edit_obj_ == id ? edit_mesh_ptr()->get() : mf->mesh.get();
    return m && m->version == version;
  };
  zfight_.erase(std::remove_if(zfight_.begin(), zfight_.end(),
                               [&](const ZFightIssue &z) { return !current(z.obj_a, z.version_a) || !current(z.obj_b, z.version_b); }),
                zfight_.end());
}

/* Outlines only while they mean something: editing one of the objects involved, or with the
 * Z-Fighting panel open after checking from it - not in Object Mode left over from a selection. */
bool Editor::zfight_outlines_visible() const {
  if (zfight_.empty() || !zfight_show_) return false;
  if (zfight_from_panel_ && frames_ <= zfight_panel_frame_ + 1) return true;
  if (edit_mode_)
    for (const ZFightIssue &z : zfight_)
      if (z.obj_a == edit_obj_ || z.obj_b == edit_obj_) return true;
  return false;
}

/* The flagged faces outlined in the Scene view: orange, red for the ones that can go. */
void Editor::draw_zfight_overlay(const Recti &view) {
  zfight_prune();
  if (!zfight_outlines_visible()) return;
  auto &u = ui_;
  u.canvas.push_clip(view);
  for (size_t i = 0; i < zfight_.size() && i < 500; i++) {
    const ZFightIssue &z = zfight_[i];
    for (int k = 0; k < 2; k++) {
      const auto &loop = z.outline[k];
      const bool goes = k ? z.pair.remove_b : z.pair.remove_a;
      const uint32_t col = goes ? Color::hex(0xFF3030) : Color::hex(0xFFA020);
      for (size_t c = 0; c < loop.size(); c++) {
        Vec2 a, b;
        float za, zb;
        if (!scene_r3d_.project(loop[c], a, za) || !scene_r3d_.project(loop[(c + 1) % loop.size()], b, zb)) continue;
        u.canvas.line(view.x + a.x, view.y + a.y, view.x + b.x, view.y + b.y, col, goes ? 2.0f : 1.5f);
      }
    }
  }
  u.canvas.pop_clip();
}

/* The panel (Modeling Tools): scan, the list, fix. */
void Editor::draw_zfight_panel(ui::Layout &lay) {
  auto &u = ui_;
  zfight_panel_frame_ = frames_;
  zfight_prune();
  Recti r = lay.row(u.row_h() + u.px(2));
  const int bw = (r.w - u.px(12)) / 3;
  if (u.button({r.x + u.px(4), r.y, bw, r.h}, "Check Selection")) {
    zfight_scan(false);
    zfight_from_panel_ = true;
  }
  u.tooltip("Find faces on top of each other (they flicker: z-fighting) in the selected objects, or the mesh being edited.");
  if (u.button({r.x + u.px(6) + bw, r.y, bw, r.h}, "Check Scene")) {
    zfight_scan(true);
    zfight_from_panel_ = true;
  }
  u.tooltip("The whole scene, including faces of different objects lying on top of each other.");
  size_t removable = 0;
  for (const ZFightIssue &z : zfight_) removable += z.pair.remove_a || z.pair.remove_b;
  if (u.button({r.x + u.px(8) + 2 * bw, r.y, bw, r.h}, strprintf("Remove Suggested (%zu)", removable)) && removable) zfight_fix(-1);
  u.tooltip("Remove every face the check suggests: duplicates' copies, both sides of inner walls, faces hidden under others.");
  if (zfight_.empty()) {
    u.label(lay.row(), "No z-fighting found (or not checked yet).", u.theme.text_dim);
    return;
  }
  Recti tr = lay.row(u.row_h() + u.px(2));
  if (u.button({tr.x + u.px(4), tr.y, tr.w - u.px(8), tr.h}, zfight_show_ ? "Outlines in the Scene View (on)" : "Outlines in the Scene View (off)",
               zfight_show_))
    zfight_show_ = !zfight_show_;
  for (size_t i = 0; i < zfight_.size() && i < 30; i++) {
    const ZFightIssue &z = zfight_[i];
    Recti row = lay.row(u.row_h() + u.px(2));
    const bool fixable = z.pair.remove_a || z.pair.remove_b;
    u.label({row.x + u.px(4), row.y, row.w - u.px(150), row.h}, zfight_describe(z), fixable ? u.theme.text : u.theme.text_dim);
    if (u.button({row.right() - u.px(144), row.y, u.px(68), row.h}, "Select")) zfight_select((int)i);
    if (fixable && u.button({row.right() - u.px(72), row.y, u.px(68), row.h}, "Remove")) {
      zfight_fix((int)i);
      break;  // the list changed
    }
  }
  if (zfight_.size() > 30) u.label(lay.row(), strprintf("... and %zu more", zfight_.size() - 30), u.theme.text_dim);
}

/* ===================================================================== */
/* Overlapping vertices and edges                                         */
/* ===================================================================== */

/* Of two edges along each other, the shorter one is the trouble (a piece lying on a longer edge -
 * a T-junction - or one of two doubled edges); the longer edge is marked only through it. */
uint64_t Editor::overlap_shorter(const Mesh &m, const std::pair<uint64_t, uint64_t> &p) {
  auto len = [&](uint64_t k) {
    const uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xFFFFFFFF);
    return a < m.vert_count() && b < m.vert_count() ? length(m.positions[b] - m.positions[a]) : 0.0f;
  };
  return len(p.second) < len(p.first) ? p.second : p.first;
}

/* What a check's answer depends on: the topology, eps and every position (bit for bit). */
static uint64_t overlap_key(const Mesh &m, uint64_t topology, float eps) {
  uint64_t h = kFnvBasis ^ topology;
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };
  mix(&eps, sizeof(eps));
  const size_t n = m.positions.size();
  mix(&n, sizeof(n));
  if (n) mix(m.positions.data(), n * sizeof(Vec3));
  return h | 1;  // (0: nothing checked)
}

void Editor::overlap_keep(uint64_t key, const std::vector<std::pair<uint32_t, uint32_t>> &verts,
                          const std::vector<std::pair<uint64_t, uint64_t>> &edges) {
  overlap_known_.erase(std::remove_if(overlap_known_.begin(), overlap_known_.end(), [&](const OverlapKnown &k) { return k.key == key; }),
                       overlap_known_.end());
  overlap_known_.push_back({key, verts, edges});
  if (overlap_known_.size() > 4) overlap_known_.erase(overlap_known_.begin());
}

/* A worker's check: kept by what it checked either way (an undo may come back to it), shown only if it is of the mesh
 * as it is now. One worker at a time: if the mesh changed while it ran, the next refresh starts one for the new mesh. */
void Editor::overlap_take_job(bool wait) {
  if (!overlap_job_.valid()) return;
  if (!wait && overlap_job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  const uint64_t key = overlap_job_key_;
  overlap_job_key_ = 0;
  meshops::OverlapIndex idx;
  try {
    idx = overlap_job_.get();
  } catch (const std::exception &e) {  // (out of memory on a huge mesh: no rings until the mesh changes, no retry each frame)
    Log::warn("The overlap check stopped: %s", e.what());
    ui_.redraw = true;
    return;
  }
  overlap_keep(key, idx.verts, idx.edge_pairs);
  ui_.redraw = true;
  overlap_index_ = std::move(idx);  // (a base for a local check even when superseded: a drag since moved a few vertices)
  GameObject *g = edit_mode_ ? edit_object() : nullptr;
  const MeshFilter *filter = g ? g->get<MeshFilter>() : nullptr;
  const Mesh *m = filter ? filter->mesh.get() : nullptr;
  if (key != overlap_.key || !m || overlap_.mesh != m || overlap_.version != m->version ||
      overlap_.deform != m->deform_version || overlap_.obj != g->id) {
    overlap_.mesh = nullptr;
    overlap_.key = 0;
    overlap_.verts.clear();
    overlap_.edges.clear();
    return;
  }
  overlap_.verts = overlap_index_.verts;
  overlap_.edges = overlap_index_.edge_pairs;
  ++overlap_marker_result_;
}

void Editor::overlap_cancel_deferred() {
  if (!overlap_deferred_.key) return;
  overlap_deferred_ = {};
  overlap_.mesh = nullptr;
  overlap_.key = 0;
  ui_.redraw = true;
}

void Editor::overlap_reset_edit() {
  overlap_cancel_deferred();
  overlap_.topology = 0;
  overlap_marker_cache_ = {};
}

void Editor::overlap_wake(double at) {
  ui_.next_wakeup = ui_.next_wakeup > 0 ? std::min(ui_.next_wakeup, at) : at;
}

static constexpr double kOverlapPoll = 0.050;
static constexpr double kOverlapQuiet = 0.045;  // ADR 0162: less than one worker polling interval.

void Editor::overlap_poll() {
  overlap_take_job(false);
  if (overlap_job_.valid()) overlap_wake(ui_.time + kOverlapPoll);
  if (!overlap_show_ && !overlap_panel_drawn_) overlap_cancel_deferred();
  if (overlap_deferred_.key && !interacting() && !any_button_down()) overlap_refresh();
}

/* Task 0108 (ADR 0040), in order: the answer already known for this geometry; a local check after only positions moved;
 * a full check (fast and parallel); past overlap_background_from_ vertices the full check on a worker. */
void Editor::overlap_refresh(bool wait) {
  overlap_take_job(wait);
  GameObject *g = edit_mode_ ? edit_object() : nullptr;
  const MeshFilter *filter = g ? g->get<MeshFilter>() : nullptr;
  const Mesh *m = filter ? filter->mesh.get() : nullptr;
  if (!m) {
    overlap_reset_edit();
    overlap_.mesh = nullptr;
    overlap_.key = 0;
    overlap_.verts.clear(), overlap_.edges.clear();
    return;
  }
  const bool deferred = overlap_deferred_.key != 0;
  const bool worker = overlap_job_.valid();
  const bool observed = overlap_.obj == g->id && overlap_.topology != 0;
  const bool same_mesh = observed && overlap_.mesh == m && overlap_.version == m->version && overlap_.deform == m->deform_version;
  if (worker) overlap_wake(ui_.time + kOverlapPoll);  // The run loop sleeps between events.
  if (same_mesh && !deferred) return;
  const double now = clock_now();
  if (same_mesh && deferred && !wait && (now < overlap_deferred_.due || worker)) {
    if (now < overlap_deferred_.due) overlap_wake(overlap_deferred_.due);
    return;
  }
  ProfileScope prof{prof_.ms_overlap, {}};
  const uint64_t topology = m->topology_serial();
  const bool topology_changed = observed && topology != overlap_.topology;
  overlap_.mesh = m;
  overlap_.version = m->version;
  overlap_.deform = m->deform_version;
  overlap_.obj = g->id;
  overlap_.topology = topology;
  const float eps = meshops::overlap_eps(*m, overlap_eps_);
  const uint64_t key = overlap_key(*m, topology, eps);
  if (key == overlap_.key && !deferred) {  // (the same geometry in a new copy: a selection that copied the mesh)
    prof_.overlap_reused++;
    return;
  }
  overlap_.key = key;
  for (size_t i = 0; i < overlap_known_.size(); i++) {
    if (overlap_known_[i].key != key) continue;
    std::rotate(overlap_known_.begin() + (std::ptrdiff_t)i, overlap_known_.begin() + (std::ptrdiff_t)i + 1, overlap_known_.end());  // (used last: kept longest)
    overlap_.verts = overlap_known_.back().verts, overlap_.edges = overlap_known_.back().edges;
    ++overlap_marker_result_;
    overlap_deferred_ = {};
    prof_.overlap_reused++;
    return;
  }
  /* (Up to an eighth of the vertices moved; past the worker's threshold a few thousand, so a release stays quick.) */
  const size_t max_moved = m->vert_count() >= overlap_background_from_ ? 4096 : std::max<size_t>(64, m->vert_count() / 8);
  if (meshops::overlap_check_local(*m, eps, overlap_index_, max_moved)) {
    overlap_.verts = overlap_index_.verts, overlap_.edges = overlap_index_.edge_pairs;
    ++overlap_marker_result_;
    overlap_deferred_ = {};
    prof_.overlap_local++;
    overlap_keep(key, overlap_.verts, overlap_.edges);
    return;
  }
  overlap_.verts.clear(), overlap_.edges.clear();  // (until the new answer: never rings for the geometry before)
  if (!wait && overlap_on_worker(m->vert_count())) {
    if (worker && overlap_job_key_ == key) {
      overlap_deferred_ = {};
      return;
    }
    if ((topology_changed || deferred) && overlap_low_cpu_budget()) {
      if (overlap_deferred_.key != key) overlap_deferred_ = {key, now + kOverlapQuiet};
      if (now < overlap_deferred_.due) {
        overlap_wake(overlap_deferred_.due);
        return;
      }
      if (worker) return;  // Keep the latest request while the earlier snapshot finishes.
    }
    overlap_deferred_ = {};
    overlap_start_job(key, eps);
    return;
  }
  overlap_deferred_ = {};
  prof_.overlap_checks++;
  const auto t0 = std::chrono::steady_clock::now();
  meshops::overlap_check(*m, eps, overlap_index_);
  overlap_learn_rate(m->vert_count(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
  overlap_.verts = overlap_index_.verts, overlap_.edges = overlap_index_.edge_pairs;
  ++overlap_marker_result_;
  overlap_keep(key, overlap_.verts, overlap_.edges);
}

/* Task 0109: a full check goes to the worker past overlap_background_from_ vertices, or when it would take more than
 * about a frame at the rate this machine's checks have run (entering Edit Mode on a 50k-face mesh: ~25 ms). */
bool Editor::overlap_on_worker(size_t verts) const {
  return verts >= overlap_background_from_ || overlap_ms_per_vertex_ * (double)verts > overlap_budget_ms_;
}

bool Editor::overlap_low_cpu_budget() const {
  if (overlap_cpu_budget_override_ > 0) return overlap_cpu_budget_override_ <= 2;
#ifdef _WIN32
  // A process mask describes the whole budget only on single-group systems.
  DWORD_PTR mask = 0, system = 0;
  if (GetActiveProcessorGroupCount() == 1 && GetProcessAffinityMask(GetCurrentProcess(), &mask, &system) && mask) {
    mask &= mask - 1;
    return (mask & (mask - 1)) == 0;
  }
#endif
  return sys::hardware_threads() <= 2;
}

/* The rate from checks big enough that their fixed costs don't swamp it, eased so one slow check doesn't swing it.
 * Held under 2e-3 ms a vertex: a 5,000-vertex check then stays under the budget, on the main thread, and keeps
 * correcting the rate (a worker's checks don't feed it: one stalled check could otherwise send every later one there). */
void Editor::overlap_learn_rate(size_t verts, double ms) {
  if (verts < 5000) return;
  const double rate = 0.5 * overlap_ms_per_vertex_ + 0.5 * ms / (double)verts;
  overlap_ms_per_vertex_ = std::min(2e-3, std::max(1e-5, rate));
}

/* The full check of the edited mesh on a worker. While one runs on an older mesh, nothing starts and the main thread
 * doesn't wait: taking that one's answer looks again (overlap_take_job). */
void Editor::overlap_start_job(uint64_t key, float eps) {
  if (overlap_job_.valid()) return;
  MeshPtr held = *edit_mesh_ptr();  // (copy-on-write: never written while held)
  /* Its caches made here, so the worker only reads them while this thread may read them too. */
  (void)held->edge_cache();
  (void)held->topology_serial();
  overlap_job_key_ = key;
  overlap_job_ = std::async(std::launch::async, [held, eps, delay = overlap_worker_delay_ms_, gate = overlap_worker_gate_] {
    if (gate.valid()) gate.wait();  // (tests: hold the old snapshot until the replacement is pending)
    if (delay > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay));  // (tests)
    meshops::OverlapIndex idx;
    JobSystem::global().run_background([&] { meshops::overlap_check(*held, eps, idx); });
    return idx;
  });
  prof_.overlap_background++;
  overlap_wake(ui_.time + kOverlapPoll);
}

bool Editor::overlap_current() {
  if (!interacting() && !any_button_down()) {
    overlap_refresh();
    return true;
  }
  GameObject *g = edit_mode_ ? edit_object() : nullptr;
  const MeshFilter *filter = g ? g->get<MeshFilter>() : nullptr;
  const Mesh *m = filter ? filter->mesh.get() : nullptr;
  return m && overlap_.mesh == m && overlap_.version == m->version && overlap_.deform == m->deform_version && overlap_.obj == g->id;
}

namespace {

constexpr uint64_t overlap_marker_max_pixels = 1u << 20;

uint64_t marker_area(Recti box) {
  return (uint64_t)box.w * (uint64_t)box.h;
}

bool marker_rect_safe(Recti rect) {
  constexpr int limit = 1'000'000;
  return rect.x >= -limit && rect.y >= -limit && rect.w >= 0 && rect.h >= 0 &&
         (int64_t)rect.x + rect.w <= limit && (int64_t)rect.y + rect.h <= limit;
}

struct MarkerBounds {
  Recti clip, patch;
  uint64_t work = 0;
  bool valid = true;

  void add(Vec2 a, Vec2 b, float padding, bool line) {
    // Stay well within float precision and integer conversion limits. Pathological projections still use the ordinary draw.
    for (float n : {a.x, a.y, b.x, b.y, padding})
      if (!finite_bits(n) || std::fabs(n) > 1e6f) valid = false;
    if (!valid) return;
    // Include the complete AA loop envelope. Even a write equal to the old pixel must be inside this patch.
    const int left = (int)std::floor(std::min(a.x, b.x) - padding);
    const int top = (int)std::floor(std::min(a.y, b.y) - padding);
    const int right = (int)std::ceil(std::max(a.x, b.x) + padding) + 1;
    const int bottom = (int)std::ceil(std::max(a.y, b.y) + padding) + 1;
    const Recti box = clip.intersect({left, top, right - left, bottom - top});
    if (box.empty()) return;
    if (patch.empty()) patch = box;
    else {
      const int x = std::min(patch.x, box.x), y = std::min(patch.y, box.y);
      patch = {x, y, std::max(patch.right(), box.right()) - x, std::max(patch.bottom(), box.bottom()) - y};
    }
    const uint64_t stroke_work = line ? (uint64_t)std::max(box.w, box.h) * 7 : marker_area(box);
    work = std::min(overlap_marker_max_pixels, work + stroke_work);
  }
};

bool marker_patch_matches(Image &image, Recti rect, const uint32_t *before) {
  const size_t bytes = (size_t)rect.w * sizeof(uint32_t);
  for (int y = 0; y < rect.h; ++y)
    if (std::memcmp(image.row(rect.y + y) + rect.x, before + (size_t)y * rect.w, bytes) != 0) return false;
  return true;
}

void marker_patch_read(Image &image, Recti rect, uint32_t *pixels) {
  const size_t bytes = (size_t)rect.w * sizeof(uint32_t);
  for (int y = 0; y < rect.h; ++y)
    std::memcpy(pixels + (size_t)y * rect.w, image.row(rect.y + y) + rect.x, bytes);
}

void marker_patch_write(Image &image, Recti rect, const uint32_t *pixels) {
  const size_t bytes = (size_t)rect.w * sizeof(uint32_t);
  for (int y = 0; y < rect.h; ++y)
    std::memcpy(image.row(rect.y + y) + rect.x, pixels + (size_t)y * rect.w, bytes);
}

}  // namespace

bool Editor::OverlapMarkerKey::operator==(const OverlapMarkerKey &o) const {
  return scene == o.scene && mesh == o.mesh && target == o.target && object == o.object && result == o.result &&
         version == o.version && deform == o.deform && view == o.view && clip == o.clip && window == o.window &&
         width == o.width && height == o.height && project_width == o.project_width && project_height == o.project_height &&
         radius == o.radius && ui_scale == o.ui_scale && std::memcmp(world.m, o.world.m, sizeof(world.m)) == 0 &&
         std::memcmp(projection.m, o.projection.m, sizeof(projection.m)) == 0;
}

void Editor::set_overlap_show(bool show) {
  overlap_show_ = show;
  if (!show) overlap_marker_cache_ = {};
}

/* Yellow rings on vertices lying on top of each other, magenta lines on edges that do. */
void Editor::draw_overlap_overlay(const Recti &view, bool force_fresh) {
  auto &cache = overlap_marker_cache_;
  if (!overlap_show_ || !edit_mode_ || !overlap_current() || (overlap_.verts.empty() && overlap_.edges.empty())) {
    if (cache.key.target) cache = {};
    return;  // pending or stale results still draw nothing
  }
  GameObject *g = edit_object();
  if (!g) return;
  const Mesh &m = **edit_mesh_ptr();
  const Mat4 &w = g->world_matrix();
  Canvas &canvas = ui_.canvas;
  const int radius = ui_.px(5);
  auto paint = [&](MarkerBounds *bounds = nullptr) {
    ++prof_.overlap_marker_fallbacks;
    ProfileScope profile{prof_.ms_overlap_marker_draw, {}};
    canvas.push_clip(view);
    for (size_t i = 0; i < overlap_.edges.size() && i < 2000; i++) {
      const uint64_t k = overlap_shorter(m, overlap_.edges[i]);
      Vec2 a, b;
      float za, zb;
      const uint32_t v0 = (uint32_t)(k >> 32), v1 = (uint32_t)(k & 0xFFFFFFFF);
      if (v0 >= m.vert_count() || v1 >= m.vert_count()) continue;
      if (!scene_r3d_.project(w.point(m.positions[v0]), a, za) || !scene_r3d_.project(w.point(m.positions[v1]), b, zb)) continue;
      a = {view.x + a.x, view.y + a.y};
      b = {view.x + b.x, view.y + b.y};
      if (bounds) bounds->add(a, b, 8.0f, true);
      canvas.line(a.x, a.y, b.x, b.y, Color::hex(0xFF40FF), 2.5f);
    }
    for (size_t i = 0; i < overlap_.verts.size() && i < 4000; i++) {
      const uint32_t v = overlap_.verts[i].first;
      if (v >= m.vert_count()) continue;
      Vec2 s;
      float z;
      if (!scene_r3d_.project(w.point(m.positions[v]), s, z)) continue;
      s = {view.x + s.x, view.y + s.y};
      if (bounds) bounds->add(s, s, (float)radius + 8.0f, false);
      canvas.circle(s.x, s.y, (float)radius, Color::hex(0xFFE030), 2.0f);
    }
    canvas.pop_clip();
  };

  Image *image = canvas.target();
  const RenderTarget *projection = scene_r3d_.target();
  if (!image || !projection || image->width <= 0 || image->height <= 0 ||
      (size_t)image->width > image->pixels.size() / (size_t)image->height) return;
  if (force_fresh || !canvas.has_plain_stroke_state() || radius < 0 || !finite_bits(ui_.scale) ||
      !marker_rect_safe(view) || !marker_rect_safe(canvas.clip())) {
    paint();
    return;
  }
  const Recti clip = canvas.clip().intersect(view);
  if (!(clip == clip.intersect({0, 0, image->width, image->height}))) {
    paint();  // keep the ordinary effective clip, even for an unsupported Canvas
    return;
  }
  const OverlapMarkerKey key{scene_.get(), &m, image, g->id, overlap_marker_result_, m.version, m.deform_version,
                             w, scene_r3d_.view_proj(), view, clip, active_window_, image->width, image->height,
                             projection->width, projection->height, radius, ui_.scale};
  if (!(cache.key == key)) {
    cache = {};
    cache.key = key;
    cache.seen_frame = frames_;
    paint();
    return;
  }
  cache.seen_frame = frames_;
  auto compare = [&] {
    ProfileScope profile{prof_.ms_overlap_marker_compare, {}};
    return marker_patch_matches(*image, cache.patch, cache.before.get());
  };
  auto snapshot = [&](uint32_t *pixels) {
    ProfileScope profile{prof_.ms_overlap_marker_copy, {}};
    marker_patch_read(*image, cache.patch, pixels);
  };
  using State = OverlapMarkerCache::State;
  switch (cache.state) {
    case State::Observe: {
      // Only measure the coverage once the same geometry, projection and clip have drawn twice.
      MarkerBounds bounds{clip, {}};
      paint(&bounds);
      const uint64_t count = marker_area(bounds.patch);
      if (!bounds.valid || count > overlap_marker_max_pixels || count > 2 * bounds.work) cache.state = State::Bypass;
      else if (!count) cache.state = State::Ready;  // there was no possible write
      else {
        cache.patch = bounds.patch;
        cache.state = State::Snapshot;
      }
      return;
    }
    case State::Snapshot: {
      const size_t count = (size_t)marker_area(cache.patch);
      std::unique_ptr<uint32_t[]> before(new (std::nothrow) uint32_t[count]);
      std::unique_ptr<uint32_t[]> after(before ? new (std::nothrow) uint32_t[count] : nullptr);
      if (before && after) {
        cache.pixels = count;
        cache.before = std::move(before);
        cache.after = std::move(after);
        snapshot(cache.before.get());
        cache.state = State::Verify;
      }
      else cache.state = State::Bypass;
      paint();
      return;
    }
    case State::Verify:
      if (compare()) {
        paint();
        snapshot(cache.after.get());
        cache.state = State::Ready;
        return;
      }
      // Leave unstable inputs uncached for this identity, without another full capture on each frame.
      cache.state = State::Bypass;
      cache.before.reset();
      cache.after.reset();
      cache.pixels = 0;
      break;
    case State::Ready:
      if (!cache.pixels || compare()) {
        if (cache.pixels) {
          ProfileScope profile{prof_.ms_overlap_marker_copy, {}};
          marker_patch_write(*image, cache.patch, cache.after.get());
        }
        ++prof_.overlap_marker_hits;
        return;
      }
      // Earlier overlays may have changed. Draw on the current pixels and retain the one verified pair.
      break;
    case State::Bypass: break;
  }
  paint();
}

void Editor::draw_overlap_overlay_for_test(Canvas &canvas, const Recti &view, bool force_fresh) {
  std::swap(ui_.canvas, canvas);
  draw_overlap_overlay(view, force_fresh);
  std::swap(ui_.canvas, canvas);
}

size_t Editor::overlap_select() {
  overlap_refresh(true);  // (a worker's check waited for: the selection needs it)
  if (!edit_mode_ || !edit_object()) return 0;
  const Mesh &m = **edit_mesh_ptr();
  // Leaving Face Mode copies face selection to vertices. Do that before replacing the vertex selection.
  if (elem_ == EditElement::Face) set_edit_element(EditElement::Vertex);
  vert_sel_.assign(m.vert_count(), 0);
  size_t n = 0;
  auto pick = [&](uint32_t v) {
    if (v < vert_sel_.size() && !vert_sel_[v]) vert_sel_[v] = 1, n++;
  };
  for (auto &p : overlap_.verts) pick(p.first), pick(p.second);
  const Mesh &mm = **edit_mesh_ptr();
  for (auto &p : overlap_.edges) {
    const uint64_t k = overlap_shorter(mm, p);  // the piece lying on the other edge, not the edge it lies on
    pick((uint32_t)(k >> 32)), pick((uint32_t)(k & 0xFFFFFFFF));
  }
  face_sel_.assign(m.face_count(), 0);
  if (elem_ == EditElement::Edge) edges_from_verts();
  Log::info("Selected %zu vertices: %zu overlapping vertex pair(s) and the shorter edge of %zu overlapping pair(s)", n, overlap_.verts.size(),
            overlap_.edges.size());
  return n;
}

size_t Editor::overlap_merge() {
  overlap_refresh(true);
  if (!edit_mode_ || !edit_object() || overlap_.verts.empty()) {
    if (!overlap_.edges.empty()) Log::warn("The overlapping edges have no doubled vertices to weld: select them and use Dissolve or Merge");
    return 0;
  }
  MeshPtr &mp = *edit_mesh_ptr();
  Mesh &m = *mesh_make_mutable(mp);
  std::vector<uint8_t> sel(m.vert_count(), 0);
  for (auto &p : overlap_.verts) sel[p.first] = sel[p.second] = 1;
  const float eps = meshops::overlap_eps(m, overlap_eps_);  // (the check's own: of the finite points only)
  const size_t n = meshops::merge_by_distance_selected(m, eps * 1.01f, sel);
  m.touch();
  vert_sel_.assign(m.vert_count(), 0);
  face_sel_.assign(m.face_count(), 0);
  edge_sel_.clear();
  mark_changed("Merge Overlapping Vertices");
  Log::info("Merged %zu overlapping vertices", n);
  return n;
}

void Editor::draw_overlap_panel(ui::Layout &lay) {
  auto &u = ui_;
  overlap_panel_drawn_ = true;
  overlap_current();  // (during a drag the panel shows what was found before it)
  if (!edit_mode_ || !edit_object()) {
    u.label(lay.row(), "Edit a mesh (" + key("mode.edit_toggle") + ") to see overlapping vertices and edges.", u.theme.text_dim);
    return;
  }
  Recti r = lay.row();
  const std::string found = strprintf("%zu overlapping vertex pair(s), %zu overlapping edge pair(s)", overlap_.verts.size(), overlap_.edges.size());
  u.label({r.x + u.px(4), r.y, r.w - u.px(8), r.h}, overlap_pending() ? std::string("Checking...") : found,
          overlap_.verts.empty() && overlap_.edges.empty() ? u.theme.text_dim : u.theme.text);
  Recti b = lay.row(u.row_h() + u.px(2));
  const int bw = (b.w - u.px(12)) / 3;
  if (u.button({b.x + u.px(4), b.y, bw, b.h}, overlap_show_ ? "Show (on)" : "Show (off)", overlap_show_)) set_overlap_show(!overlap_show_);
  u.tooltip("Yellow rings on vertices lying on top of each other, magenta lines on edges that run along each other.");
  if (u.button({b.x + u.px(6) + bw, b.y, bw, b.h}, "Select")) overlap_select();
  u.tooltip("Select the vertices involved (vertex mode).");
  if (u.button({b.x + u.px(8) + 2 * bw, b.y, bw, b.h}, "Merge")) overlap_merge();
  u.tooltip("Weld the overlapping vertices (doubled edges on them become one). Blender: Merge by Distance on them.");
}

}  // namespace bl
