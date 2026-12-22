// SPDX-License-Identifier: GPL-2.0-or-later
#include "controller.h"
#include "../editor.h"
#include "../../scene/ac123/budget.h"
#include "../../scene/ac123/fit.h"
#include "../../scene/ac123/profiles.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace bl::ac123 {
namespace {
bool eligible(GameObject &g) {
  auto *body = g.get<Rigidbody>();
  auto *saved = g.get<CompoundColliderComponent>();
  return !g.get<ColliderComponent>() && (!body || !body->enabled) && (!saved || saved->enabled);
}

bool same_settings(const InspectorOptions &a, const InspectorOptions &b) {
  return a.limit == b.limit && a.padding == b.padding && a.preset == b.preset &&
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

bool Controller::refuse(const std::string &why) {
  status = why;
  redraw_ = true;
  return false;
}

void Controller::cancel() {
  jobs_.cancel();
  batch.cancel();
  batch = {};
  owners_.clear();
  sources_.clear();
  next_ = 0;
  watch_ = watched_uid_ = watched_version_ = retained_ = 0;
  cache_.reset();
  result_ = {};
  overlay.refresh(result_);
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
  cancel();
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
  if (!g || !eligible(*g)) return refuse("Select a static mesh without a single Collider.");
  auto *mesh = g->evaluated_mesh();
  if (!mesh || g->evaluation_pending(0)) return refuse("Wait for modifiers or select a mesh.");
  auto input = std::make_shared<FitInput>();
  auto &in = *input;
  in.token = {scene_, id, scene_, generation_, mesh->uid.v, mesh->version, revision_, 0};
  in.world = g->world_matrix();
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
  in.moving = profile.moving;
  in.options = encode_profile(profile);
  Source source;
  if (auto *saved = g->get<CompoundColliderComponent>()) {
    source.saved = saved->data;
    source.had_component = true;
    if (!source.saved.empty()) {
      in.previous.emplace();
      if (!decode_compound(source.saved, id, *in.previous, &source.exclusions))
        return refuse("Cannot safely refit this saved set. Use its original tools.");
      in.allocation_floor = in.previous->high_water;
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
      result.status = Status::Invalid;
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
  auto run = [faces = source.faces, previous = source.exclusions.provenance, cache = cache_](
                 const FitInput &input, const Cancellation &stop, const JobProgress &progress) {
    FitOptions settings;
    settings.cache = cache.get();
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
  auto *g = ed.scene().find(in.token.owner);
  if (!g || !eligible(*g)) return false;
  const auto *saved = g->get<CompoundColliderComponent>();
  if (source.had_component != bool(saved) || (saved && saved->data != source.saved)) return false;
  auto *m = g->evaluated_mesh();
  if (!m || g->evaluation_pending(0) || m->uid.v != in.token.mesh_uid || m->version != in.token.mesh_version ||
      std::memcmp(in.world.m, g->world_matrix().m, sizeof(in.world.m))) return false;
  return !deep || (m->corner_verts == in.corner_verts && m->face_offsets == in.face_offsets &&
                   m->positions.size() == in.positions.size() &&
                   !std::memcmp(m->positions.data(), in.positions.data(), in.positions.size() * sizeof(Vec3)));
}

void Controller::tick(Editor &ed) {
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
    if (!auto_refit || !g || !eligible(*g)) return cancel();
    if (ed.pending_change_ || ed.interacting() || g->evaluation_pending(0)) return;
    auto *mesh = g->evaluated_mesh();
    if (!mesh) return cancel();
    if (!watched_uid_ || mesh->uid.v != watched_uid_ || mesh->version != watched_version_)
      preview(ed, watch_);
    return;
  }
  for (const auto &entry : sources_) {
    if (current(ed, entry.second, false)) continue;
    const auto retry = auto_refit && !multiple_ ? entry.first : 0;
    cancel();
    watch_ = retry;
    status = retry ? "Waiting to refit." : "Inputs changed. Preview again.";
    return;
  }
  if (!busy()) return;
  ed.ui_.redraw = true;
  const auto &source = sources_.at(owners_[next_]);
  if (jobs_.busy()) return;
  auto ready = jobs_.poll(source.input->token);
  if (!ready) return cancel();
  ++next_;
  if (multiple_) {
    batch.add(source.input, std::move(*ready));
    submit_next(ed);
    return;
  }
  if (check_apply(*source.input, *ready, source.input->token) != Status::Ready) {
    refuse(ready->diagnostics.empty() ? "No safe fit. Review geometry and limits." : ready->diagnostics.front().repair);
    return;
  }
  result_ = std::move(*ready);
  refresh();
}

const Compound *Controller::pending(uint64_t owner) const {
  return result_.status == Status::Ready && result_.token.owner == owner ? &result_.compound : nullptr;
}

void Controller::refresh() {
  redraw_ = true;
  overlay.refresh(result_);
  for (const auto &part : result_.compound.parts)
    overlay.samples.push_back({OverlayMode::Cost, Observation::Unknown, part.center, part.id});
  for (const auto &d : result_.diagnostics)
    if (d.position && !d.world_space)
      overlay.samples.push_back({OverlayMode::Coverage, result_.observation, *d.position, d.part});
  status = std::to_string(result_.compound.parts.size()) + " parts, cost " + std::to_string(result_.cost);
}

bool Controller::replace(FitResult candidate) {
  const auto &input = *sources_.at(result_.token.owner).input;
  auto checked = check_edited_fit(input, std::move(candidate));
  if (check_apply(input, checked, input.token) != Status::Ready)
    return refuse("Edit rejected. Check dimensions, coverage and protected openings.");
  result_ = std::move(checked);
  refresh();
  return true;
}

bool Controller::edit(const Part &part) {
  if (result_.status != Status::Ready || !valid_part(part)) return false;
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
  if (result_.status != Status::Ready) return false;
  // The closed-solid fitter cannot measure a partial surface. Keep the
  // reviewed preview intact instead of replacing it with a doomed request.
  if (edit.action == PartAction::ToggleFace)
    return refuse("Split excluded faces into a separate mesh before fitting.");
  auto &source = sources_.at(result_.token.owner);
  FitInput input = *source.input;
  input.previous = result_.compound;
  PartTools tools(input);
  if ((id && !tools.select(id)) || !tools.preview(edit)) return false;
  return tools.commit(input.token, [&](const PartState &state) {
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
    }
    return true;
  });
}

WalkResult Controller::route(Editor &ed, const WalkGraph &graph, uint32_t start, uint32_t goal) {
  if (result_.status != Status::Ready) return {};
  const auto &source = sources_.at(result_.token.owner);
  if (!current(ed, source, true)) return {};
  std::vector<Part> obstacles;
  for (const auto &p : result_.compound.parts) {
    Part world;
    if (!world_part(source.input->world, p, world)) return {};
    obstacles.push_back(std::move(world));
  }
  auto answer = walk_route(obstacles, graph, start, goal, {options.radius, options.height});
  const auto local = source.input->world.inverse();
  refresh();
  const auto state = answer.state == SweepState::Clear ? Observation::Pass :
                     answer.state == SweepState::Caution ? Observation::Caution :
                     answer.state == SweepState::Blocked ? Observation::Blocked : Observation::Unknown;
  for (const auto &foot : answer.path)
    overlay.samples.push_back({OverlayMode::Clearance, state, local.point(foot)});
  if (answer.sweep.blocker)
    overlay.samples.push_back({OverlayMode::Clearance, state, local.point(answer.sweep.snag), answer.sweep.blocker});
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
    for (const auto &p : set.parts) {
      Part world;
      if (!world_part(source.input->world, p, world)) return refuse("Check scale and orientation.");
    }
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
  }
  ed.mark_changed("Apply Auto Colliders");
  ed.commit_undo();
  return true;
}

bool Controller::apply(Editor &ed) {
  if (result_.status != Status::Ready) return false;
  const auto &source = sources_.at(result_.token.owner);
  BatchRow row{source.input, result_, Status::Ready, true};
  if (!install(ed, {&row})) return false;
  const auto token = result_.token;
  cancel();
  if (auto_refit) {
    watch_ = token.owner;
    watched_uid_ = token.mesh_uid;
    watched_version_ = token.mesh_version;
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
}  // namespace bl::ac123
