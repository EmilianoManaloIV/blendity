// SPDX-License-Identifier: GPL-2.0-or-later
#include "controller.h"
#include "../../scene/reference_exclusion.h"
#include "../editor.h"
#include "../../core/edit_epoch.h"
#include "../../scene/ac123/budget.h"
#include "../../scene/ac123/fit.h"
#include "../../scene/ac123/input.h"
#include "../../scene/ac123/physics.h"
#include "../../scene/blockout_object.h"
#include "../../scene/ac123/profiles.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace bl::ac123 {
namespace {
RouteCheck verifier(const InspectorOptions &options) {
  return [profile = SweepProfile{options.radius, options.height}](const FitInput &in, const Compound &set,
                                                               size_t index, const Cancellation &stop) {
    std::vector<Part> obstacles;
    for (const auto &p : set.parts) {
      Part world;
      if (stop.cancelled() || !world_part(in.world, p, world)) return Observation::Unknown;
      obstacles.push_back(std::move(world));
    }
    switch (sweep_route(obstacles, in.routes.at(index), profile).state) {
      case SweepState::Clear: return Observation::Pass;
      case SweepState::Blocked: return Observation::Blocked;
      case SweepState::Caution: return Observation::Caution;
      default: return Observation::Unknown;
    }
  };
}

// Local evidence only. Unknown locations remain unmarked. Probe strict
// interiors for overlap so two touching boxes are never counted twice.
bool inside(const Part &p, Vec3 point, float margin) {
  Vec3 q = normalize(p.rotation).conjugate().rotate(point - p.center);
  if (p.shape == Shape::Box) {
    for (int axis = 0; axis < 3; ++axis)
      if (std::abs(q[axis]) > p.size[axis] * .5f - margin) return false;
    return true;
  }
  if (p.shape == Shape::Hull) return false;
  if (p.shape == Shape::Capsule) {
    const float half = std::max(0.f, p.height * .5f - p.radius);
    q.y -= std::clamp(q.y, -half, half);
  }
  return length(q) <= p.radius - margin;
}

void location_samples(const FitInput &in, const Compound &set, OverlayData &overlay) {
  AABB bounds;
  const std::set<uint64_t> omitted(in.excluded_faces.begin(), in.excluded_faces.end());
  const auto stride = std::max<size_t>(1, (in.face_ids.size() + 63) / 64);
  for (size_t f = 0; f < in.face_ids.size(); ++f) {
    if (omitted.count(in.face_ids[f])) continue;
    for (auto i = in.face_offsets[f]; i < in.face_offsets[f+1]; ++i)
      bounds.add(in.positions[in.corner_verts[i]]);
    if (f % stride) continue;
    const auto point = in.positions[in.corner_verts[in.face_offsets[f]]];
    auto verdict = Observation::Caution;
    for (const auto &p : set.parts) {
      if (p.trigger) continue;
      if (p.shape == Shape::Hull) verdict = Observation::Unknown;
      if (inside(p, point, -1e-6f)) {
        verdict = Observation::Pass;
        break;
      }
    }
    overlay.samples.push_back({OverlayMode::Coverage, verdict, point});
  }
  for (const auto &p : set.parts) {
    if (p.trigger || p.shape == Shape::Hull) continue;
    for (const auto &other : set.parts) {
      if (p.id == other.id || other.trigger) continue;
      Vec3 point = (p.center + other.center) * .5f;
      if (!inside(p, point, 1e-6f) || !inside(other, point, 1e-6f)) continue;
      overlay.samples.push_back({OverlayMode::Overlap, Observation::Caution, point, p.id});
      break;
    }
    for (int axis = 0; axis < 3; ++axis) {
      float extent = p.shape == Shape::Box ? p.size[axis] * .5f : p.radius;
      if (p.shape == Shape::Capsule && axis == 1) extent = p.height * .5f;
      for (float sign : {-1.f, 1.f}) {
        Vec3 delta{};
        delta[axis] = sign * extent;
        Vec3 point = p.center + normalize(p.rotation).rotate(delta);
        for (int i = 0; i < 3; ++i) {
          if (point[i] >= bounds.min[i] - 1e-6f && point[i] <= bounds.max[i] + 1e-6f) continue;
          overlay.samples.push_back({OverlayMode::Excess, Observation::Caution, point, p.id});
          break;
        }
      }
    }
  }
}

// Match bind_compound in physics_jolt.cpp. The body supplies the rigid
// pose. Shape conversion handles scale in that frame, exactly once.
Mat4 body_frame(const GameObject &owner) {
  Mat4 linear = owner.world_matrix();
  linear.m[12] = linear.m[13] = linear.m[14] = 0;
  return Mat4::rotate(owner.world_rotation().conjugate()) * linear;
}

constexpr const char *unresolved = "Play cannot resolve named physics materials. Clear Material to inherit.";

const char *plan_problem(const Compound &set, const Mat4 &frame, bool moving, float bounce) {
  PhysicsDefaults defaults;
  if (moving) defaults.surface.restitution = std::clamp(bounce, 0.f, 1.f);
  const auto plan = physics_plan(set, frame, moving, defaults);
  if (plan.status == Status::Ready) return nullptr;
  for (const auto &p : set.parts) {
    if (!p.material.empty()) return unresolved;
    if (moving && p.trigger) return "Moving colliders need solid parts. Use a separate trigger body.";
  }
  return plan.reason;
}

void fail_row(FitResult &result, const std::string &why) {
  result.status = Status::Unsupported;
  Diagnostic d;
  d.owner = result.token.owner;
  d.code = "eligibility";
  d.stage = "editor";
  d.repair = why;
  result.diagnostics.insert(result.diagnostics.begin(), std::move(d));
}

bool same_settings(const InspectorOptions &a, const InspectorOptions &b) {
  return a.limit == b.limit && a.padding == b.padding && a.preset == b.preset && a.stair_choice == b.stair_choice &&
         a.max_missed == b.max_missed && a.max_excess == b.max_excess &&
         !b.tools.invalid_missed && !b.tools.invalid_excess &&
         a.radius == b.radius && a.height == b.height;
}

// Position-only edits retain face identity. A changed corner loop cannot inherit
// an override by merely occupying the same face slot.
bool identify_faces(FitInput &input) {
  std::set<uint64_t> seen;
  for (size_t f = 1; f < input.face_offsets.size(); ++f) {
    uint64_t key = 14695981039346656037ull;
    const auto end = input.face_offsets[f];
    if (end > input.corner_verts.size()) return false;
    for (auto i = input.face_offsets[f - 1]; i < end; ++i)
      key = (key ^ input.corner_verts[i]) * 1099511628211ull;
    if (!key || !seen.insert(key).second) return false;
    input.face_ids.push_back(key);
  }
  return true;
}
}  // namespace

const char *body_problem(const GameObject &owner, int preset) {
  if (reference_exclusion::excluded(owner)) return "Engine references cannot generate automatic colliders.";
  const auto profile = profile_defaults(static_cast<ProfileId>(preset));
  if (!profile.limit) return "Choose a valid preset.";
  if (owner.get<ColliderComponent>()) return "Remove the single Collider before fitting.";
  const auto *saved = owner.get<CompoundColliderComponent>();
  if (saved && !saved->enabled) return "Enable the saved compound before fitting.";
  if (saved && std::count_if(owner.components.begin(), owner.components.end(), [](const auto &entry) {
        return dynamic_cast<const CompoundColliderComponent *>(entry.get()) != nullptr;
      }) != 1) return "Remove duplicate compound components.";
  if (blockout_uses_as_piece(owner)) return "Fit the Blockout result instead of a source piece.";
  const auto *rb = owner.get<Rigidbody>();
  const bool enabled = rb && rb->enabled;
  if (enabled != profile.moving)
    return enabled ? "Choose Moving Objects for an enabled Rigidbody." :
                     "Moving Objects requires an enabled Rigidbody.";
  if (enabled && (!finite_bits(rb->mass) || rb->mass <= 0 || !finite_bits(rb->bounciness) ||
                  !finite_bits(rb->drag) || !finite_bits(rb->velocity.x) ||
                  !finite_bits(rb->velocity.y) || !finite_bits(rb->velocity.z)))
    return "Check Rigidbody mass, bounce, drag and velocity. Mass must be positive.";
  return nullptr;
}

Controller::BodyState::BodyState(const GameObject &owner) {
  const auto *rb = owner.get<Rigidbody>();
  present = rb != nullptr;
  enabled = rb && rb->enabled;
  if (!enabled) return;
  kinematic = rb->is_kinematic;
  gravity = rb->use_gravity;
  mass = rb->mass;
  bounce = rb->bounciness;
  drag = rb->drag;
  velocity = rb->velocity;
}

bool Controller::BodyState::matches(const GameObject &owner) const {
  const BodyState now(owner);
  return present == now.present && enabled == now.enabled && kinematic == now.kinematic &&
         gravity == now.gravity && mass == now.mass && bounce == now.bounce && drag == now.drag &&
         velocity == now.velocity;
}

bool Controller::refuse(const std::string &why) {
  status = why;
  redraw_ = true;
  return false;
}

void Controller::reset_document() {
  cancel();
  committed_floors_.clear();
  options.choice_owner = 0;
  tracked_.clear();
  tracked_scene_ = tracked_epoch_ = 0;
}

void Controller::remember_replaced(const GameObject &old_owner, const GameObject *replacement) {
  // Imported and duplicated components can disappear without a controller
  // Apply. Only decode a record when the history transition replaces it.
  if (!replacement || !replacement->get<CompoundColliderComponent>()) tracked_.erase(old_owner.id);
  const auto *old = old_owner.get<CompoundColliderComponent>();
  if (!old || old->data.empty()) return;
  const auto *next = replacement ? replacement->get<CompoundColliderComponent>() : nullptr;
  if (next && old->data == next->data) return;
  Compound set;
  if (!decode_compound(old->data, old_owner.id, set)) return;
  auto &floor = committed_floors_[old_owner.id];
  floor = std::max(floor, set.high_water);
}

void Controller::cancel() {
  jobs_.cancel();
  edges_.clear();
  required_.clear();
  before_exclusion_.reset();
  batch.cancel();
  batch = {};
  owners_.clear();
  sources_.clear();
  next_ = 0;
  watch_ = watched_uid_ = watched_version_ = watched_deform_ = retained_ = 0;
  watch_saved_ = false;
  cache_.reset();
  result_ = {};
  overlay.refresh(result_);
  overlay.visible = true;
  status.clear();
  redraw_ = true;
}

bool Controller::preview(Editor &ed, uint64_t owner) {
  return begin(ed, {owner}, false);
}

bool Controller::preview_batch(Editor &ed, const std::vector<uint64_t> &owners) {
  return begin(ed, owners, true);
}

bool Controller::begin(Editor &ed, std::vector<uint64_t> owners, bool multiple) {
  auto retained_route = !multiple && owners.size() == 1 && owners.front() == watch_ ?
                        std::move(required_) : std::vector<Vec3>{};
  cancel();
  required_ = std::move(retained_route);
  if (!ed.scene_ || ed.playing_ || owners.empty()) return refuse("Select a mesh outside Play.");
  const auto problem = inspector_problem(options);
  if (!problem.empty()) return refuse(problem);
  std::sort(owners.begin(), owners.end());
  owners.erase(std::unique(owners.begin(), owners.end()), owners.end());
  owners_ = std::move(owners);
  multiple_ = multiple;
  requested_ = options;
  scene_ = ed.scene().serial;
  project_ = ed.project_root_;
  if (multiple_) cache_ = std::make_shared<FitCache>(8);
  revision_ = ed.notice_revision_;
  ++generation_;
  submit_next(ed);
  return busy() || (multiple && !batch.rows().empty());
}

bool Controller::snapshot(Editor &ed, uint64_t id) {
  auto *g = ed.scene().find(id);
  if (!g) return refuse("Select a mesh.");
  if (const auto *problem = body_problem(*g, options.preset)) return refuse(problem);
  if (!collider_source_current(*g)) return refuse("Wait for the Blockout rebuild or resolve the failed edit.");
  auto *mesh = g->evaluated_mesh();
  if (!mesh || g->evaluation_pending(0)) return refuse("Wait for modifiers or select a mesh.");
  auto input = std::make_shared<FitInput>();
  auto &in = *input;
  in.token = {scene_, id, scene_, generation_, mesh->uid.v, mesh->version, revision_, 0};
  in.world = g->world_matrix();
  const auto history = committed_floors_.find(id);
  if (history != committed_floors_.end()) in.allocation_floor = history->second;
  if (!required_.empty()) in.routes.push_back(required_);
  in.work_limit = 10000000;
  in.byte_limit = 128ull << 20;
  if (mesh->positions.size() > 1000000 || mesh->face_count() > 65536 || mesh->corner_count() > 4000000)
    return refuse("Simplify this mesh before fitting.");
  const uint64_t bytes = mesh->positions.size() * sizeof(Vec3) + mesh->corner_count() * sizeof(uint32_t) +
                         mesh->face_count() * (sizeof(uint32_t) + sizeof(uint64_t));
  if (retained_ + bytes > (256ull << 20)) return refuse("Preview fewer meshes together.");
  in.positions = mesh->positions;
  in.face_offsets = mesh->face_offsets;
  in.corner_verts = mesh->corner_verts;
  if (!identify_faces(in)) return refuse("Resolve duplicate or invalid faces first.");
  in.token.source = geometry_source(in);
  auto profile = profile_defaults(static_cast<ProfileId>(options.preset));
  profile.limit = in.limit = options.limit;
  profile.padding = in.padding = options.padding;
  profile.max_missed = options.max_missed;
  profile.max_excess = options.max_excess;
  in.moving = profile.moving;
  in.options = encode_profile(profile);
  Source source;
  source.deform = mesh->deform_version;
  source.body = BodyState(*g);
  source.body_frame = body_frame(*g);
  if (auto *saved = g->get<CompoundColliderComponent>()) {
    source.saved = saved->data;
    source.saved_choice = saved->stair_choice;
    source.timing = saved->collision_timing;
    source.had_component = true;
    if (!source.saved.empty()) {
      in.previous.emplace();
      if (!decode_compound(source.saved, id, *in.previous, &source.exclusions))
        return refuse("Cannot safely refit this saved set. Use its original tools.");
      in.allocation_floor = std::max(in.allocation_floor, in.previous->high_water);
      in.excluded_faces = source.exclusions.faces;
      for (const auto &box : source.exclusions.boxes) {
        Part p;
        p.id = in.protected_volumes.size() + 1;
        p.center = box.center;
        p.rotation = box.rotation;
        p.size = box.size;
        in.protected_volumes.push_back(p);
      }
    }
  }
  if (in.options.empty() || validate_input(in) != Status::Ready)
    return refuse("Check evaluated geometry, exclusions and preset limits.");
  if (profile.id == ProfileId::Stairs)
    source.stair_choice = multiple_ ? source.saved_choice : requested_.stair_choice;
  source.input = input;
  source.faces = std::make_shared<PartFaces>();
  retained_ += bytes;
  sources_[id] = std::move(source);
  return true;
}

void Controller::submit_next(Editor &ed) {
  while (busy()) {
    const auto id = owners_[next_];
    if (!snapshot(ed, id)) {
      ++next_;
      if (!multiple_) return;
      auto failed = std::make_shared<FitInput>();
      failed->token = {scene_, id, scene_, generation_};
      FitResult result;
      result.token = failed->token;
      fail_row(result, status);
      batch.add(failed, std::move(result));
      continue;
    }
    const auto &source = sources_.at(id);
    submit(source);
    return;
  }
  if (multiple_) status = batch.summary();
}

void Controller::submit(const Source &source) {
  auto run = [faces = source.faces, previous = source.exclusions.provenance, cache = cache_,
              choice = source.stair_choice, check = verifier(requested_)](
                 const FitInput &input, const Cancellation &stop, const JobProgress &progress) {
    FitOptions settings;
    settings.cache = cache.get();
    settings.stair_choice = choice;
    settings.check_route = check;
    settings.result_faces = faces.get();
    settings.previous_faces = previous;
    progress(5);
    return fit(input, stop, settings);
  };
  jobs_.submit(*source.input, std::move(run));
  status = "Fitting " + std::to_string(next_ + 1) + " of " + std::to_string(owners_.size());
}

bool Controller::current(Editor &ed, const Source &source, bool deep) const {
  if (!ed.scene_ || ed.playing_ || ed.project_root_ != project_ || ed.scene().serial != scene_ || revision_ != ed.notice_revision_ ||
      !same_settings(requested_, options)) return false;
  const auto &in = *source.input;
  // A pending component removal may settle after preview was requested.
  const auto history = committed_floors_.find(in.token.owner);
  if (history != committed_floors_.end() && history->second > in.allocation_floor) return false;
  auto *g = ed.scene().find(in.token.owner);
  if (!g || body_problem(*g, options.preset) || !source.body.matches(*g)) return false;
  if (deep && !collider_source_current(*g)) return false;
  const auto *saved = g->get<CompoundColliderComponent>();
  if (source.had_component != bool(saved) || (saved && (saved->data != source.saved ||
      saved->stair_choice != source.saved_choice || saved->collision_timing != source.timing))) return false;
  auto *m = g->evaluated_mesh();
  if (!m || g->evaluation_pending(0) || m->uid.v != in.token.mesh_uid || m->version != in.token.mesh_version ||
      m->deform_version != source.deform ||
      std::memcmp(in.world.m, g->world_matrix().m, sizeof(in.world.m))) return false;
  return !deep || (m->corner_verts == in.corner_verts && m->face_offsets == in.face_offsets &&
                   m->positions.size() == in.positions.size() &&
                   !std::memcmp(m->positions.data(), in.positions.data(), in.positions.size() * sizeof(Vec3)));
}

namespace {
Vec3 dimensions(const ColliderComponent &c) {
  return c.shape == 0 ? c.size : Vec3{c.radius, c.shape == 2 ? c.height : 0.f, 0.f};
}

void remember_dimensions(ColliderComponent &c) {
  c.fitted_shape = c.shape;
  c.fitted_center = c.center;
  c.fitted_dimensions = dimensions(c);
}
}  // namespace

void Controller::primitive_fitted(GameObject &owner) {
  auto *single = owner.get<ColliderComponent>();
  if (!single || single->shape < 0 || single->shape > 2) return;
  remember_dimensions(*single);
  tracked_.erase(owner.id);
  tracked_epoch_ = 0;
}

bool Controller::set_timing(Editor &ed, uint64_t owner, int timing) {
  if (!ed.scene_ || ed.playing_ || ed.collaboration_view_only() || timing < 0 || timing > 2) return false;
  auto *g = ed.scene().find(owner);
  auto *saved = g ? g->get<CompoundColliderComponent>() : nullptr;
  if (!saved || saved->collision_timing == timing) return false;
  cancel();
  saved->collision_timing = timing;
  ed.mark_changed("Change collision updates");
  ed.commit_undo();
  return true;
}

bool Controller::collision_stale(uint64_t owner) const {
  const auto found = tracked_.find(owner);
  return found != tracked_.end() && found->second.schedule.stale();
}

// Pose changes already propagate through the owner's transform. Only inspect
// local geometry here. Display proxies never enter evaluated_mesh().
void Controller::observe(Editor &ed) {
  using namespace artist126::physics;
  if (!ed.scene_ || ed.playing_ || ed.collaboration_view_only()) return;
  const uint64_t epoch = edit_epoch::now();
  if (tracked_scene_ != ed.scene().serial) {
    tracked_.clear();
    tracked_scene_ = ed.scene().serial;
    tracked_epoch_ = 0;
  }
  const auto *active = ed.active_object();
  const uint64_t selected = active ? active->id : 0;
  const bool editing = ed.pending_change_ || ed.interacting();
  if (tracked_epoch_ == epoch && was_editing_ == editing && active_owner_ == selected) return;
  const bool switched = active_owner_ != selected;
  was_editing_ = editing;
  active_owner_ = selected;
  tracked_epoch_ = epoch;
  std::set<uint64_t> alive;
  ed.scene().for_each([&](GameObject &g) {
    auto *single = g.get<ColliderComponent>();
    const auto *compound = g.get<CompoundColliderComponent>();
    if (single && (!single->enabled || single->shape < 0 || single->shape > 2)) return;
    if (!single && (!compound || !compound->enabled || compound->data.empty() ||
                    (!compound->solids_enabled && !compound->triggers_enabled))) return;
    alive.insert(g.id);
    if (g.evaluation_pending(0) || !collider_source_current(g)) {
      // The evaluation completion bumps the structure epoch.
      return;
    }
    const auto *mesh = g.evaluated_mesh();
    if (!mesh || g.evaluation_pending(0)) return;
    auto &record = tracked_[g.id];
    const int shape = single ? single->shape : 3;
    const int mode = single ? single->collision_timing : compound->collision_timing;
    if (mode < 0 || mode > 2) return;
    if (record.shape != shape || record.component != (single ? static_cast<const void *>(single) : compound)) record = {};
    record.component = single ? static_cast<const void *>(single) : compound;
    bool changed = record.uid && (record.uid != mesh->uid.v || record.version != mesh->version ||
                                  record.deform != mesh->deform_version);
    // Reopen, Undo and cancelled deformations can restore the exact saved
    // source with a different transient mesh ID. Check only the selected fit.
    if (!single && active == &g && (switched || !record.uid || (changed && !editing)) &&
        mesh->positions.size() <= 1000000 && mesh->corner_count() <= 4000000) {
      Compound saved;
      if (decode_compound(compound->data, g.id, saved)) {
        FitInput check;
        check.positions = mesh->positions;
        check.face_offsets = mesh->face_offsets;
        check.corner_verts = mesh->corner_verts;
        changed = geometry_source(check) != saved.source;
        if (!changed) {
          record.schedule = {};
          record.queued = false;
          record.revision = 0;
        }
      }
    }
    if (single) {
      // Never take ownership of a hand-sized primitive on a later mesh edit.
      if (!record.uid || single->fit || single->center != record.center || single->size != record.size ||
          single->radius != record.radius || single->height != record.height) {
        ColliderComponent expected;
        expected.shape = single->shape;
        fit_collider(expected, *mesh);
        const bool matches = single->center == expected.center && dimensions(*single) == dimensions(expected);
        const bool retained = single->fitted_shape == shape && single->center == single->fitted_center &&
                              dimensions(*single) == single->fitted_dimensions;
        record.fitted = single->fit || retained || (single->fitted_shape == -1 && matches);
        if (!record.uid && retained && !matches) changed = true;
      }
      // Legacy fitted dimensions are still available before the first
      // Manual geometry change. Persist that baseline with the edit.
      if (changed && record.fitted && single->fitted_shape == -1 && !single->fit) {
        remember_dimensions(*single);
        ed.scene_dirty_ = true;
      }
    }
    if (!record.revision || changed || record.mode != mode || record.editing != editing ||
        (single && single->fit)) ++record.revision;
    record.mode = mode;
    record.editing = editing;
    record.shape = shape;
    record.uid = mesh->uid.v;
    record.version = mesh->version;
    record.deform = mesh->deform_version;
    if (mode == 2) record.queued = false;
    const auto kind = !single ? CollisionShape::Complex :
                      record.fitted ? CollisionShape::Primitive : CollisionShape::AuthoredPrimitive;
    const auto source = editing ? CollisionSource::AccurateDrag : CollisionSource::AccurateFinal;
    auto action = record.schedule.update({record.revision, static_cast<CollisionTiming>(mode),
                                          kind, source, false, changed});
    if (!single) {
      if (record.schedule.stale() && ed.active_object() == &g)
        status = "Collision is outdated. Choose Regenerate.";
      // Compound fitting runs through the normal detached job and Apply gate.
      if (action.fit && watch_ != g.id && !sources_.count(g.id)) record.queued = true;
      if (record.queued && owners_.empty() && !watch_ && active == &g && (!editing || mode == 1)) {
        record.queued = false;
        Compound set;
        ProfileSettings settings;
        if (decode_compound(compound->data, g.id, set) && decode_profile(set.options, settings)) {
          options.preset = int(settings.id);
          options.limit = settings.limit;
          options.padding = settings.padding;
          options.max_missed = settings.max_missed;
          options.max_excess = settings.max_excess;
          options.stair_choice = compound->stair_choice;
          scene_ = ed.scene().serial;
          project_ = ed.project_root_;
          watch_ = g.id;
          watch_saved_ = true;
          watched_uid_ = watched_version_ = 0;
        }
      }
      // Remain dirty until install() commits the replacement or the saved source matches.
      return;
    }
    if (single->fit) record.schedule = {};
    if (action.fit && !single->fit) {
      fit_collider(*single, *mesh);
      remember_dimensions(*single);
      record.schedule.finish(*action.fit, true);
      ed.scene_dirty_ = true;
    }
    record.center = single->center;
    record.size = single->size;
    record.radius = single->radius;
    record.height = single->height;
  });
  for (auto it = tracked_.begin(); it != tracked_.end();) {
    if (!alive.count(it->first)) it = tracked_.erase(it);
    else ++it;
  }
}

void Controller::tick(Editor &ed) {
  observe(ed);
  if (redraw_) {
    ed.overlay_keep_.valid = false;
    ed.scene_cache_.key = 0;
    for (auto &entry : ed.window_caches_) entry.second.scene.key = 0;
    ed.ui_.redraw = true;
    redraw_ = false;
  }
  if (owners_.empty() && !watch_) return;
  if (!ed.scene_ || ed.playing_ || ed.project_root_ != project_ || ed.scene().serial != scene_) return cancel();
  if (watch_) {
    auto *g = ed.scene().find(watch_);
    if (!g || body_problem(*g, options.preset)) return cancel();
    const auto *saved = g->get<CompoundColliderComponent>();
    if ((!saved && (watch_saved_ || !auto_refit)) || (saved && !saved->solids_enabled && !saved->triggers_enabled))
      return cancel();
    const int timing = saved ? saved->collision_timing : 0;
    if (timing == 2) return cancel();
    if (g->evaluation_pending(0) || !collider_source_current(*g)) return;
    if (timing != 1 && (ed.pending_change_ || ed.interacting())) return;
    auto *mesh = g->evaluated_mesh();
    if (!mesh) return cancel();
    if (g->evaluation_pending(0)) return;
    if (!watched_uid_ || mesh->uid.v != watched_uid_ || mesh->version != watched_version_ ||
        mesh->deform_version != watched_deform_)
      preview(ed, watch_);
    return;
  }
  for (const auto &entry : sources_) {
    if (current(ed, entry.second, false)) continue;
    auto *g = ed.scene().find(entry.first);
    const auto *saved = g ? g->get<CompoundColliderComponent>() : nullptr;
    const bool refit = entry.second.had_component ? (saved && saved->enabled && saved->collision_timing != 2) : auto_refit;
    const auto retry = refit && !multiple_ ? entry.first : 0;
    auto route = std::move(required_);
    cancel();
    if (retry) required_ = std::move(route);
    watch_ = retry;
    watch_saved_ = saved != nullptr;
    status = retry ? "Waiting to refit." : "Inputs changed. Preview again.";
    return;
  }
  if (!busy()) return;
  ed.ui_.redraw = true;
  const auto &source = sources_.at(owners_[next_]);
  if (jobs_.busy()) return;
  auto ready = jobs_.poll(source.input->token);
  if (!ready && !before_exclusion_) return cancel();
  if (!ready) ready.emplace();
  ++next_;
  // A single static preview can repair an unresolved material. Batch rows
  // cannot edit individual properties and must show the refusal up front.
  if (ready->status == Status::Ready && (multiple_ || source.body.enabled)) {
    if (const auto *why = plan_problem(ready->compound, source.body_frame, source.body.enabled, source.body.bounce)) {
      // A refused row has no editable Material field. Keep the saved owner
      // intact and point to a repair that is available without a preview.
      if (why == unresolved)
        why = source.body.enabled ?
            "Play cannot resolve saved materials. Keep the original. On a duplicate, return to Basic, remove the compound and refit." :
            "Play cannot resolve saved materials. Preview this object individually and clear Material to inherit.";
      fail_row(*ready, why);
    }
  }
  if (multiple_) {
    batch.add(source.input, std::move(*ready));
    submit_next(ed);
    return;
  }
  if (check_apply(*source.input, *ready, source.input->token) != Status::Ready) {
    if (before_exclusion_) {
      sources_.at(owners_.front()) = std::move(*before_exclusion_);
      before_exclusion_.reset();
      refresh();
    }
    refuse(ready->diagnostics.empty() ? "No safe fit. Review geometry and limits." : fit_advice(ready->diagnostics.front()));
    return;
  }
  before_exclusion_.reset();
  result_ = std::move(*ready);
  if (!sources_.at(result_.token.owner).exclusions.faces.empty()) overlay.mode = OverlayMode::Clearance;
  refresh();
}

const Compound *Controller::pending(uint64_t owner) const {
  return !busy() && result_.status == Status::Ready && result_.token.owner == owner ? &result_.compound : nullptr;
}

void Controller::refresh() {
  redraw_ = true;
  overlay.refresh(result_);
  const auto &in = *sources_.at(result_.token.owner).input;
  edges_.clear();
  for (const auto &route : in.routes)
    for (const auto &foot : route)
      overlay.samples.push_back({OverlayMode::Clearance, Observation::Pass, in.world.inverse().point(foot)});
  if (!in.protected_volumes.empty() || !in.excluded_faces.empty()) {
    PartState state{result_.compound, in.protected_volumes, in.excluded_faces, 0};
    draw_part_constraints(in, state, [&](ConstraintKind kind, uint64_t, Vec3 a, Vec3 b) {
      if (edges_.size() < 4096) edges_.push_back({a, b, kind});
    });
  }
  location_samples(in, result_.compound, overlay);
  for (const auto &part : result_.compound.parts)
    overlay.samples.push_back({OverlayMode::Cost, Observation::Unknown, part.center, part.id});
  for (const auto &d : result_.diagnostics)
    if (d.position && !d.world_space)
      overlay.samples.push_back({OverlayMode::Coverage, result_.observation, *d.position, d.part});
  status = std::to_string(result_.compound.parts.size()) + " parts, cost " + std::to_string(result_.cost);
  if (std::any_of(result_.compound.parts.begin(), result_.compound.parts.end(),
                  [](const Part &part) { return !part.material.empty(); })) {
    status = unresolved;
    return;
  }
  for (const auto &d : result_.diagnostics)
    if (d.code == "stairs.hybrid_shared") status += ". " + d.repair;
  const auto &faces = *sources_.at(result_.token.owner).faces;
  for (const auto &part : result_.compound.parts) {
    const auto it = faces.find(part.id);
    if (it != faces.end() && !it->second.empty()) continue;
    status = "Missing face associations. Applying prevents later refit.";
    break;
  }
}

bool Controller::replace(FitResult candidate) {
  const auto &source = sources_.at(result_.token.owner);
  const auto &input = *source.input;
  if (source.body.enabled) {
    if (const auto *why = plan_problem(candidate.compound, source.body_frame, true, source.body.bounce))
      return refuse(why);
  }
  auto checked = check_edited_fit(input, std::move(candidate), {}, verifier(requested_));
  if (check_apply(input, checked, input.token) != Status::Ready) {
    if (!checked.diagnostics.empty() && checked.diagnostics.front().code == "error")
      return refuse(fit_advice(checked.diagnostics.front()));
    return refuse("Edit rejected. Check dimensions, coverage and protected openings.");
  }
  result_ = std::move(checked);
  refresh();
  return true;
}

bool Controller::edit(const Part &part) {
  if (busy() || result_.status != Status::Ready || !valid_part(part)) return false;
  if (!same_settings(requested_, options)) return refuse("Settings changed. Preview again.");
  auto candidate = result_;
  for (auto &p : candidate.compound.parts) {
    if (p.id != part.id) continue;
    if (p.locked) return refuse("Unlock this part first.");
    p = part;
    p.manual = true;
    return replace(std::move(candidate));
  }
  return false;
}

bool Controller::gesture(uint64_t id, const PartEdit &edit) {
  if (busy() || result_.status != Status::Ready) return false;
  if (!same_settings(requested_, options)) return refuse("Settings changed. Preview again.");
  auto &source = sources_.at(result_.token.owner);
  FitInput input = *source.input;
  input.previous = result_.compound;
  PartTools tools(input);
  if ((id && !tools.select(id)) || !tools.preview(edit))
    return refuse("Check the selected part, lock, dimensions and limits.");
  return tools.commit(input.token, [&](const PartState &state) {
    if (edit.action == PartAction::ToggleFace) {
      // A selected face identifies its entire independent closed shell.
      const auto analysis = analyze_input(input);
      if (!analysis.solid()) return refuse("Select a closed shell.");
      for (const auto &shell : analysis.shells) {
        if (std::none_of(shell.faces.begin(), shell.faces.end(),
                         [&](uint32_t f) { return input.face_ids[f] == edit.other; })) continue;
        if (shell.depth) return refuse("Cannot exclude a cavity.");
        std::set<uint64_t> omitted(state.excluded_faces.begin(), state.excluded_faces.end());
        const bool exclude = omitted.count(edit.other) != 0;
        for (auto f : shell.faces) {
          if (exclude) omitted.insert(input.face_ids[f]);
          else omitted.erase(input.face_ids[f]);
        }
        if (omitted.size() == input.face_ids.size()) return refuse("Keep at least one closed shell.");
        input.excluded_faces.assign(omitted.begin(), omitted.end());
        input.token.request = ++generation_;
        if (validate_input(input) != Status::Ready) return refuse("Check shell and face identifiers.");
        before_exclusion_ = source;
        source.exclusions.faces = input.excluded_faces;
        source.exclusions.provenance = *source.faces;
        source.input = std::make_shared<FitInput>(std::move(input));
        source.faces = std::make_shared<PartFaces>();
        overlay.refresh({});
        redraw_ = true;
        next_ = 0;
        submit(source);
        return true;
      }
      return refuse("Select an evaluated face.");
    }
    auto candidate = result_;
    candidate.compound = state.compound;
    if (edit.action == PartAction::Protect) {
      candidate.protected_volumes = result_.protected_volumes;
      candidate.protected_volumes.push_back(state.protected_volumes.back());
    }
    if (!replace(std::move(candidate))) return false;
    if (edit.action == PartAction::Protect) {
      const auto &box = state.protected_volumes.back();
      source.exclusions.boxes.push_back({box.center, box.size, box.rotation});
      input.previous = source.input->previous;
      input.protected_volumes = state.protected_volumes;
      source.input = std::make_shared<FitInput>(std::move(input));
      overlay.mode = OverlayMode::Clearance;
      refresh();
    }
    return true;
  });
}

WalkResult Controller::route(Editor &ed, const WalkGraph &graph, uint32_t start, uint32_t goal) {
  if (busy() || result_.status != Status::Ready) return {};
  const auto &source = sources_.at(result_.token.owner);
  if (!current(ed, source, true)) return {};
  std::vector<Part> obstacles;
  for (const auto &p : result_.compound.parts) {
    Part world;
    if (!world_part(source.input->world, p, world)) return {};
    obstacles.push_back(std::move(world));
  }
  const SweepProfile avatar{options.radius, options.height};
  auto answer = walk_route(obstacles, graph, start, goal, avatar);
  // A graph cut has no unique snag. For a single supported segment locate
  // its actual obstruction instead of marking a clear starting point.
  if (answer.state == SweepState::Blocked && !answer.sweep.blocker && graph.links.size() == 1 &&
      !graph.links.front().step && start < graph.feet.size() && goal < graph.feet.size())
    answer.sweep = sweep_route(obstacles, {graph.feet[start], graph.feet[goal]}, avatar);
  const auto local = source.input->world.inverse();
  refresh();
  const auto state = answer.state == SweepState::Clear ? Observation::Pass :
                     answer.state == SweepState::Caution ? Observation::Caution :
                     answer.state == SweepState::Blocked ? Observation::Blocked : Observation::Unknown;
  for (const auto &foot : answer.path)
    overlay.samples.push_back({OverlayMode::Clearance, state, local.point(foot)});
  if (answer.sweep.blocker)
    overlay.samples.push_back({OverlayMode::Clearance, state, local.point(answer.sweep.snag), answer.sweep.blocker});
  overlay.mode = OverlayMode::Clearance;
  status = std::string("Preview segment: ") + overlay_label(state).name + " (geometry only)";

  return answer;
}

bool Controller::install(Editor &ed, const BatchPreview::Rows &rows) {
  if (ed.collaboration_view_only() || ed.pending_change_ || ed.playing_ || rows.empty())
    return refuse("Finish the current edit and check write access first.");
  std::map<uint64_t, std::string> staged;
  std::vector<Compound> proposal;
  for (const auto *row : rows) {
    const auto id = row->input->token.owner;
    const auto &source = sources_.at(id);
    if (!current(ed, source, true) || check_apply(*source.input, row->result, source.input->token) != Status::Ready)
      return refuse("Stale preview. Generate again.");
    const auto &set = row->result.compound;
    const auto &owner = *ed.scene().find(id);
    const BodyState live(owner);
    if (const auto *why = plan_problem(set, body_frame(owner), live.enabled, live.bounce))
      return refuse(why);
    auto exclusions = source.exclusions;
    exclusions.provenance.clear();
    for (const auto &p : set.parts) {
      const auto it = source.faces->find(p.id);
      if (it != source.faces->end()) exclusions.provenance.emplace(*it);
    }
    if (!encode_compound(set, staged[id], exclusions)) return refuse("Cannot save these parts safely.");
    proposal.push_back(set);
  }
  bool valid = true;
  ed.scene().for_each([&](GameObject &g) {
    const auto *saved = g.get<CompoundColliderComponent>();
    if (!saved || !saved->enabled || saved->data.empty() || staged.count(g.id)) return;
    Compound set;
    if (!decode_compound(saved->data, g.id, set)) {
      ColliderFit old;
      if (!decode_legacy_fit(saved->data, old) || !migrate_legacy(old, g.id, old.source, set)) {
        valid = false;
        return;
      }
    }
    proposal.push_back(std::move(set));
  });
  const auto budget = allocate_scene_budget(proposal, {scene_limit, simulation_limit});
  if (!valid || !budget.valid || !budget.fits) return refuse("Check saved compounds and scene budget.");
  for (auto &entry : staged) {
    auto *g = ed.scene().find(entry.first);
    auto *component = g->get<CompoundColliderComponent>();
    if (!component) component = g->add<CompoundColliderComponent>();
    component->data = std::move(entry.second);
    if (requested_.preset == static_cast<int>(ProfileId::Stairs))
      component->stair_choice = sources_.at(entry.first).stair_choice;
  }
  ed.mark_changed("Apply Auto Colliders");
  ed.commit_undo();
  for (const auto *row : rows) {
    const auto &installed = row->result.compound;
    tracked_.erase(installed.owner);
    tracked_epoch_ = 0;
    auto &floor = committed_floors_[installed.owner];
    floor = std::max(floor, installed.high_water);
  }
  return true;
}

bool Controller::apply(Editor &ed) {
  if (busy() || result_.status != Status::Ready) return false;
  const auto &source = sources_.at(result_.token.owner);
  BatchRow row{source.input, result_, Status::Ready, true};
  if (!install(ed, {&row})) return false;
  const auto token = result_.token;
  const int source_timing = source.timing;
  const auto source_deform = source.deform;
  cancel();
  if (auto_refit && source_timing != 2) {
    watch_saved_ = true;
    watch_ = token.owner;
    watched_uid_ = token.mesh_uid;
    watched_version_ = token.mesh_version;
    watched_deform_ = source_deform;
  }
  status = "Applied Auto Colliders.";
  return true;
}

bool Controller::apply_batch(Editor &ed) {
  if (!multiple_ || busy()) return false;
  auto token = [&](uint64_t id) {
    const auto it = sources_.find(id);
    return it != sources_.end() && current(ed, it->second, true) ? it->second.input->token : RequestToken{};
  };
  auto commit = [&](const BatchPreview::Rows &rows) { return install(ed, rows); };
  if (batch.apply(token, commit) != Status::Ready) return false;
  cancel();
  status = "Applied selected colliders.";
  return true;
}
bool Controller::require_segment(Editor &ed, Vec3 start, Vec3 end) {
  if (busy() || result_.status != Status::Ready) return false;
  auto &source = sources_.at(result_.token.owner);
  if (!current(ed, source, true)) return refuse("Preview again before checking clearance.");
  auto input = std::make_shared<FitInput>(*source.input);
  input->routes = {{start, end}};
  input->token.request = ++generation_;
  auto candidate = result_;
  candidate.token = input->token;
  auto checked = check_edited_fit(*input, std::move(candidate), {}, verifier(requested_));
  if (check_apply(*input, checked, input->token) != Status::Ready)
    return refuse("Clearance unconfirmed. Required segment unchanged.");
  required_ = {start, end};
  source.input = input;
  result_ = std::move(checked);
  overlay.mode = OverlayMode::Clearance;
  refresh();
  status = "Segment required until Apply or Cancel.";
  return true;
}

void Controller::draw_constraints(Editor &ed) const {
  if (!overlay.visible || edges_.empty() || overlay.mode != OverlayMode::Clearance || ed.piloted_camera()) return;
  auto *owner = ed.active_object();
  if (!owner || !pending(owner->id)) return;
  const auto &view = ed.scene_rect_;
  const auto &world = owner->world_matrix();
  auto &canvas = ed.ui_.canvas;
  canvas.push_clip(view);
  for (const auto &edge : edges_) {
    Vec2 a, b;
    float z;
    if (!ed.scene_r3d_.project(world.point(edge.a), a, z) ||
        !ed.scene_r3d_.project(world.point(edge.b), b, z)) continue;
    const auto color = edge.kind == ConstraintKind::ProtectedBox ? 0xFFE065 : 0x89D7FF;
    canvas.line(view.x + a.x, view.y + a.y, view.x + b.x, view.y + b.y, Color::hex(color), 1.5f);
  }
  canvas.pop_clip();
}

bool Controller::toggle_shell(size_t face) {
  if (busy() || result_.status != Status::Ready) return false;
  const auto &ids = sources_.at(result_.token.owner).input->face_ids;
  if (face >= ids.size()) return refuse("Choose an evaluated face.");
  PartEdit action;
  action.action = PartAction::ToggleFace;
  action.other = ids[face];
  return gesture(0, action);
}
}  // namespace bl::ac123
