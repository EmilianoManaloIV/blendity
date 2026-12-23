// SPDX-License-Identifier: GPL-2.0-or-later

#include "trace.h"

#include "../editor.h"
#include "../ui.h"
#include "../../scene/ac123/save.h"
#include "../../scene/vg124/blend.h"
#include "../../scene/vg124/runtime.h"

#include <algorithm>
#include <cstdio>
#include <map>

namespace bl::vg124 {
namespace {

using Occupant = std::pair<ActorId, Target>;
using Visit = std::tuple<GroupId, ActorId, Target>;
using EventKey = std::tuple<Id, GroupId, ActorId, Target, EventKind>;

struct Winner {
  GroupId id = 0;
  int priority = 0;
};

struct BatchWeights {
  std::map<Visit, double> weights;
  std::map<Occupant, Winner> winners;
};

EventKey event_key(const Event &event) {
  return {event.step, event.group, event.actor, event.target, event.kind};
}

BatchWeights collect_weights(const Model &model, const std::vector<VolumeWeight> &weights) {
  std::map<GroupId, const Group *> groups;
  for (const Group &group : model.groups) {
    if (!groups.emplace(group.id, &group).second) groups[group.id] = nullptr;
  }
  BatchWeights result;
  for (const VolumeWeight &row : weights) {
    auto found = groups.find(row.group);
    if (found == groups.end() || !found->second || !found->second->enabled ||
        !row.group || !row.actor || !finite_bits(row.weight)) continue;
    result.weights[{row.group, row.actor, row.target}] = row.weight;
    if (row.weight <= 0) continue;
    const int priority = found->second->priority;
    Winner &winner = result.winners[{row.actor, row.target}];
    if (!winner.id || priority > winner.priority || (priority == winner.priority && row.group < winner.id)) {
      winner = {row.group, priority};
    }
  }
  return result;
}

TraceEntry describe_event(const Event &event, const BatchWeights &batch) {
  TraceEntry entry;
  entry.event = event;
  auto weight = batch.weights.find({event.group, event.actor, event.target});
  if (weight != batch.weights.end()) entry.weight = weight->second;
  auto winner = batch.winners.find({event.actor, event.target});
  if (winner != batch.winners.end()) {
    entry.winner = winner->second.id;
    entry.winning_priority = winner->second.priority;
  }
  return entry;
}

bool analytic(const Member &member) {
  return member.shape == Shape::Box || member.shape == Shape::Convex;
}

bool finite_point(Vec3 p) {
  return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z);
}

const char *member_problem(const Scene &scene, const Member &member) {
  if (!member.enabled) return "Disabled member";
  const GameObject *owner = scene.find(member.owner);
  if (!owner) return "Stale member: missing owner";
  if (!owner->active_in_hierarchy()) return "Disabled owner";
  return nullptr;
}

bool update_probe_region(ProbeState &state, const Member &member, const Mat4 &world) {
  const auto it = state.indexed.find(member.id);
  if (it != state.indexed.end()) {
    const auto &[old, previous_world] = it->second;
    if (old.shape == member.shape && old.half_extents == member.half_extents &&
        old.vertices == member.vertices && std::equal(old.local.m, old.local.m + 16, member.local.m) &&
        std::equal(previous_world.m, previous_world.m + 16, world.m)) return true;
    state.indexed.erase(it);
  }
  if (!state.index.upsert(member, world)) return false;
  state.indexed.emplace(member.id, std::make_pair(member, world));
  return true;
}

const TraceNativeOwner &validate_native_owner(const GameObject &owner, TraceState &state) {
  static const TraceNativeOwner missing{"Stale member: missing native trigger set"};
  static const TraceNativeOwner disabled{"Native triggers disabled"};
  static const TraceNativeOwner unavailable{"Stale or unavailable native trigger set"};

  const auto *component = owner.get<CompoundColliderComponent>();
  const TraceNativeOwner *ineligible = nullptr;
  if (!component) ineligible = &missing;
  else if (!component->enabled || !component->triggers_enabled) ineligible = &disabled;
  else if (owner.get<ColliderComponent>()) ineligible = &unavailable;

  if (!ineligible) {
    for (const auto &entry : owner.components) {
      if (entry.get() != component && dynamic_cast<const CompoundColliderComponent *>(entry.get())) {
        ineligible = &unavailable;
        break;
      }
    }
  }
  const auto *mesh = ineligible ? nullptr : owner.evaluated_mesh();
  if (ineligible || !mesh || owner.evaluation_pending(0)) {
    state.native_owners.erase(owner.id);
    return ineligible ? *ineligible : unavailable;
  }

  TraceNativeOwner &cached = state.native_owners[owner.id];
  if (cached.mesh == mesh->uid.v && cached.version == mesh->version &&
      cached.deform == mesh->deform_version && cached.solids == component->solids_enabled &&
      cached.triggers == component->triggers_enabled && cached.data == component->data) return cached;

  cached = {};
  cached.mesh = mesh->uid.v;
  cached.version = mesh->version;
  cached.deform = mesh->deform_version;
  cached.solids = component->solids_enabled;
  cached.triggers = component->triggers_enabled;
  cached.data = component->data;
  ac123::Compound compound;
  if (!ac123::installed_compound(owner, compound)) {
    cached.problem = unavailable.problem;
    return cached;
  }
  cached.source = compound.source;
  for (const auto &part : compound.parts) {
    if (part.trigger) cached.parts.insert(part.id);
  }
  return cached;
}

const char *native_member_status(const TraceNativeOwner &owner, const Member &member) {
  if (owner.problem) return owner.problem;
  if (member.source_revision && member.source_revision != owner.source) {
    return "Stale member: native trigger source changed";
  }
  if (!owner.parts.empty() && (member.shape == Shape::AllTriggers || owner.parts.count(member.part))) {
    return "Native trigger: Play physics only";
  }
  return "Stale member: missing native trigger part";
}

const char *target_name(Target target) {
  switch (target) {
    case Target::Actor: return "Actor";
    case Target::Camera: return "Camera";
    case Target::Listener: return "Listener";
  }
  return "Invalid target";
}

const char *event_name(EventKind kind) {
  switch (kind) {
    case EventKind::Enter: return "Enter";
    case EventKind::Stay: return "Stay";
    case EventKind::Exit: return "Exit";
    case EventKind::Cancel: return "Cancel";
  }
  return "Invalid event";
}

const char *action_status(ActionStatus status) {
  switch (status) {
    case ActionStatus::Invoked: return "Invoked";
    case ActionStatus::Disabled: return "Disabled";
    case ActionStatus::Missing: return "Missing";
    case ActionStatus::Invalid: return "Invalid";
    case ActionStatus::Unsupported: return "Unsupported in Blendity";
    case ActionStatus::Unbound: return "No matching local binding";
    case ActionStatus::Suppressed: return "Suppressed by event or local policy";
    case ActionStatus::Restoring: return "Restoring occupancy";
  }
  return "Unknown dispatch status";
}

const char *binding_status(BindingStatus status) {
  switch (status) {
    case BindingStatus::Ready: return "Profile available";
    case BindingStatus::Disabled: return "Disabled";
    case BindingStatus::Missing: return "Missing";
    case BindingStatus::Invalid: return "Invalid";
    case BindingStatus::Unsupported: return "Unsupported in Blendity";
    case BindingStatus::Unbound: return "Requires a local handler or asset";
  }
  return "Unknown profile status";
}

std::string group_name(const Group &group) {
  std::string id = "#" + std::to_string(group.id);
  return group.label.empty() ? id : group.label + " (" + id + ")";
}

std::string weight_line(const TraceEntry &entry) {
  char weight[32];
  std::snprintf(weight, sizeof(weight), "%.3f", entry.weight);
  std::string line = std::string("Spatial weight ") + weight + " | ";
  if (!entry.winner) return line + "No weighted winner";
  return line + "Winning priority " + std::to_string(entry.winning_priority) +
         " (group #" + std::to_string(entry.winner) + ")";
}

std::string occupant_line(const Event &event) {
  return "Group #" + std::to_string(event.group) + " | " + target_name(event.target) +
         " #" + std::to_string(event.actor);
}

void append_current(const Scene &scene, GroupId active, TraceState &state, std::vector<std::string> &lines) {
  const Group *group = find_group(scene.volume_groups, active);
  lines.push_back("Current Play diagnostics");
  std::map<OwnerId, const TraceNativeOwner *> checked;
  if (group) {
    lines.push_back(group_name(*group) + (group->enabled ? "" : " | Disabled"));
    if (group->members.empty()) lines.push_back("Group has no members");
    for (MemberId id : group->members) {
      const Member *member = find_member(scene.volume_groups, id);
      const char *status = member ? member_problem(scene, *member) : "Stale member: missing record";
      if (!status && !analytic(*member)) {
        auto [it, inserted] = checked.try_emplace(member->owner, nullptr);
        if (inserted) it->second = &validate_native_owner(*scene.find(member->owner), state);
        status = native_member_status(*it->second, *member);
      }
      if (status) lines.push_back("Member #" + std::to_string(id) + " | " + status);
    }
    if (!group->profile_keys.empty()) lines.push_back("Profile catalog status");
    for (const std::string &key : group->profile_keys) {
      const auto resolved = resolve_binding(scene.volume_profiles, active, key, ProfileTarget::Blendity);
      lines.push_back("Profile " + key + " | " + binding_status(resolved.status));
    }
    if (group->profile_keys.empty()) lines.push_back("Group has no profiles");
  } else if (active) {
    lines.push_back("Selected group is missing");
  }

  for (auto it = state.native_owners.begin(); it != state.native_owners.end();) {
    if (checked.count(it->first)) ++it;
    else it = state.native_owners.erase(it);
  }

  const Runtime *runtime = scene.volume_runtime.get();
  if (!runtime) {
    lines.push_back("Start Play to see live occupancy");
    return;
  }
  if (!runtime->physics_available) lines.push_back("Native trigger contacts unavailable");
  const BatchWeights batch = collect_weights(scene.volume_groups, runtime->weights);
  bool occupied = false;
  for (const auto &item : batch.weights) {
    const auto &[group_id, actor, target] = item.first;
    if (active && group_id != active) continue;
    const TraceEntry entry = describe_event({group_id, actor, EventKind::Stay, runtime->step, target}, batch);
    lines.push_back(occupant_line(entry.event));
    lines.push_back(weight_line(entry));
    occupied = true;
  }
  if (!occupied) lines.push_back("No occupied groups in the current selection");
}

void append_history(const TraceState &state, Id scene_serial, GroupId active,
                    std::vector<std::string> &lines) {
  const bool previous_scene = !state.history.empty() && state.scene_serial != scene_serial;
  lines.push_back(previous_scene ? "Previous Play scene history (newest first)"
                                 : "Play event history (newest first)");
  if (previous_scene) active = 0;
  if (!state.history.empty()) lines.push_back("Reports cover local callback dispatch");
  bool found = false;
  for (auto it = state.history.rbegin(); it != state.history.rend(); ++it) {
    if (active && it->event.group != active) continue;
    const TraceEntry &entry = *it;
    lines.push_back("Step " + std::to_string(entry.event.step) + " | " + event_name(entry.event.kind) +
                    " | " + occupant_line(entry.event));
    lines.push_back(weight_line(entry));
    for (const ActionReport &report : entry.reports) {
      const std::string prefix = report.profile_key.empty() ? "Callback" : "Callback profile " + report.profile_key;
      const char *status = report.event.kind == EventKind::Cancel && report.status == ActionStatus::Suppressed
                            ? "Cancellation clears the visit" : action_status(report.status);
      lines.push_back(prefix + " | " + status);
    }
    if (entry.reports_truncated) lines.push_back("Additional dispatch reports omitted");
    if (entry.reports.empty()) lines.push_back("No local callback report for this event");
    if (entry.gameplay) {
      char totals[128];
      std::snprintf(totals, sizeof(totals), "Gameplay actor totals | Damage %.6g | Healing %.6g",
                    entry.gameplay->damage, entry.gameplay->healing);
      lines.emplace_back(totals);
      std::string checkpoint = "Gameplay actor total checkpoints " + std::to_string(entry.gameplay->checkpoints);
      if (entry.gameplay->checkpoint) checkpoint += " | Last group #" + std::to_string(entry.gameplay->checkpoint);
      lines.push_back(std::move(checkpoint));
    }
    found = true;
  }
  if (!found) lines.push_back("No Play events captured for the current selection");
}

bool draw_point(ui::Context &ui, ui::Layout &layout, const char *title, Vec3 &point, bool stacked) {
  const Recti r = layout.row();
  const int width = stacked ? r.w : r.w / 4;
  ui.label({r.x, r.y, width, r.h}, title);
  ui.tooltip(title);
  bool changed = false;
  ui.push_id(title);
  const char *axes[] = {"X", "Y", "Z"};
  float *coords[] = {&point.x, &point.y, &point.z};
  for (int axis = 0; axis < 3; ++axis) {
    Recti field = stacked ? layout.row() :
        Recti{r.x + (axis + 1) * width, r.y, width - ui.px(2), r.h};
    const int label_width = std::min(field.w / 2, ui.px(18));
    ui.label({field.x, field.y, label_width, field.h}, axes[axis]);
    field.x += label_width;
    field.w -= label_width;
    if (field.w > 0) {
      changed |= ui.float_field(ui.id(axes[axis]), field, *coords[axis],
                                0.05f, -1e30f, 1e30f, "%.6g");
    }
  }
  ui.pop_id();
  return changed;
}

void draw_probe_controls(const Scene &scene, ui::Context &ui, ui::Layout &layout,
                         TraceState &state, bool stacked) {
  bool reset = draw_point(ui, layout, "Start (m)", state.start, stacked);
  reset |= draw_point(ui, layout, "End (m)", state.end, stacked);

  int target = static_cast<int>(state.target);
  const char *targets[] = {"Actor", "Camera", "Listener"};
  reset |= ui.combo(ui.id("probe target"), layout.row(), target, targets, 3);
  state.target = static_cast<Target>(target);

  Recti layer = layout.row();
  const int layer_label = layer.w / 2;
  ui.label({layer.x, layer.y, layer_label, layer.h}, "Layer (0-31)");
  ui.tooltip("Layer (0-31)");
  layer.x += layer_label;
  layer.w -= layer_label;
  reset |= ui.int_field(ui.id("probe layer"), layer, state.layer, 0, 31);
  if (reset) state.probe_state = {};

  Recti slider = layout.row();
  const int label_width = slider.w / 3;
  ui.label({slider.x, slider.y, label_width, slider.h}, "Path position");
  ui.tooltip("Path position");
  slider.x += label_width;
  slider.w -= label_width;
  const bool moved = ui.slider(ui.id("probe cursor"), slider, state.cursor, 0, 1);
  const bool refreshed = ui.button(layout.row(), "Resample scene");
  if (moved || reset || refreshed || state.probe_state.scene_serial != scene.serial) {
    state.probe_result = scrub_probe(scene, state.probe_state, state.start, state.end,
                                     state.cursor, state.target, static_cast<std::uint32_t>(state.layer));
  }
}

void append_probe(const ProbeResult &probe, std::vector<std::string> &lines) {
  lines.push_back("Analytic point probe | Native triggers and actions excluded");
  if (!probe.valid) {
    lines.push_back("Check path coordinates, target layer and volume data");
    return;
  }
  char position[128];
  std::snprintf(position, sizeof(position), "World point (%.3f, %.3f, %.3f) m",
                probe.position.x, probe.position.y, probe.position.z);
  lines.emplace_back(position);
  if (probe.groups.empty()) lines.push_back("Outside eligible analytic volumes");
  for (const TraceEntry &group : probe.groups) {
    lines.push_back("Probe group #" + std::to_string(group.event.group) + " | " + weight_line(group));
  }
  for (const Event &event : probe.events) {
    lines.push_back(std::string("Probe ") + event_name(event.kind) + " | Group #" + std::to_string(event.group));
  }
}

struct Depth {
  double maximum = 0;
  std::vector<BlendBox> boxes;
};

} // namespace

ProbeResult scrub_probe(const Scene &scene, ProbeState &state, Vec3 start, Vec3 end, float cursor,
                        Target target, std::uint32_t layer) {
  ProbeResult result;
  if (!finite_point(start) || !finite_point(end) || !finite_bits(cursor) || layer >= 32 ||
      (target != Target::Actor && target != Target::Camera && target != Target::Listener)) return result;
  const float t = saturate(cursor);
  result.position = start * (1.0f - t) + end * t;
  if (!finite_point(result.position)) return result;
  result.valid = true;
  if (state.scene_serial != scene.serial) {
    state = {};
    state.scene_serial = scene.serial;
  }

  const Point point{1, result.position, target, layer};
  const auto &model = scene.volume_groups;
  if (!valid_model(model)) {
    result.valid = false;
    return result;
  }

  std::map<GroupId, const Group *> groups;
  std::set<MemberId> referenced;
  for (const Group &group : model.groups) {
    if (!accepts_target(group, point)) continue;
    groups.emplace(group.id, &group);
    referenced.insert(group.members.begin(), group.members.end());
  }
  std::set<MemberId> live;
  for (const Member &member : model.members) {
    if (!referenced.count(member.id) || !analytic(member) || member_problem(scene, member)) continue;
    if (update_probe_region(state, member, scene.find(member.owner)->world_matrix_uncached())) {
      live.insert(member.id);
    }
  }
  for (auto it = state.indexed.begin(); it != state.indexed.end();) {
    if (live.count(it->first)) {
      ++it;
    } else {
      state.index.erase(it->first);
      it = state.indexed.erase(it);
    }
  }
  std::map<MemberId, float> hit_depth;
  for (const QueryHit &hit : state.index.sample(point)) hit_depth.emplace(hit.member, hit.depth);

  std::vector<OccupancyContact> contacts;
  std::vector<VolumeWeight> weights;
  for (const auto &[id, group] : groups) {
    Depth depth;
    bool occupied = false;
    for (MemberId member : group->members) {
      BlendBox box;
      if (state.index.axis_box(member, box.min, box.max)) depth.boxes.push_back(box);
      const auto hit = hit_depth.find(member);
      if (hit == hit_depth.end()) continue;
      occupied = true;
      depth.maximum = std::max(depth.maximum, static_cast<double>(hit->second));
      contacts.push_back({id, point.actor, member, target});
    }
    if (!occupied) continue;
    double distance = depth.maximum;
    if (depth.boxes.size() > 1) distance = std::max(distance, union_depth(point.position, depth.boxes));
    weights.push_back({id, point.actor, target, distance, blend_weight(*group, distance)});
  }

  result.events = state.reducer.advance(++state.step, contacts);
  const BatchWeights batch = collect_weights(model, weights);
  for (const VolumeWeight &weight : weights) {
    result.groups.push_back(describe_event(
        {weight.group, weight.actor, EventKind::Stay, state.step, weight.target}, batch));
  }
  return result;
}

void capture_trace(const Scene &scene, TraceState &state) {
  if (state.scene_serial != scene.serial) {
    state.history.clear();
    state.seen.clear();
    state.latest_step = 0;
    state.scene_serial = scene.serial;
  }
  const Runtime *runtime = scene.volume_runtime.get();
  if (!runtime || runtime->events.empty()) return;

  struct Reports {
    std::vector<ActionReport> values;
    bool truncated = false;
  };
  constexpr std::size_t report_limit = 16;
  std::map<EventKey, Reports> reports;
  for (const ActionReport &report : runtime->reports) {
    Reports &grouped = reports[event_key(report.event)];
    if (grouped.values.size() < report_limit) grouped.values.push_back(report);
    else grouped.truncated = true;
  }
  const BatchWeights batch = collect_weights(scene.volume_groups, runtime->weights);
  for (const Event &event : runtime->events) {
    if (event.step < state.latest_step) continue;
    if (event.step > state.latest_step) {
      state.latest_step = event.step;
      state.seen.clear();
    }
    if (!state.seen.emplace(event.group, event.actor, event.target, event.kind).second) continue;
    TraceEntry entry = describe_event(event, batch);
    if (event.target == Target::Actor && runtime->gameplay.active()) {
      const auto &actors = runtime->gameplay.samples().actors;
      const auto actor = actors.find(event.actor);
      if (actor != actors.end()) {
        const auto &sample = actor->second;
        entry.gameplay = TraceGameplayTotals{sample.damage, sample.healing, sample.checkpoints, sample.checkpoint};
      }
    }
    auto found = reports.find(event_key(event));
    if (found != reports.end()) {
      entry.reports = std::move(found->second.values);
      entry.reports_truncated = found->second.truncated;
    }
    state.history.push_back(std::move(entry));
    if (state.history.size() > trace_history_limit) state.history.pop_front();
  }
}

void draw_trace(Editor &editor, ui::Context &ui, Recti bounds, TraceState &state, GroupId active) {
  const Scene &scene = editor.scene();
  if (state.native_scene_serial != scene.serial) {
    state.native_owners.clear();
    state.native_scene_serial = scene.serial;
  }
  if (state.probe_state.scene_serial != scene.serial) {
    state.probe_state = {};
    state.probe_result = {};
  }

  bounds = bounds.shrink(ui.px(6));
  if (bounds.empty()) return;

  ui.push_id("volume trace");
  const int row_h = ui.row_h();
  const int spacing = ui.px(2);
  const int line_height = row_h + spacing;
  Recti toggle{bounds.x, bounds.y, bounds.w, row_h};
  if (ui.button(toggle, "Probe path", state.probe)) {
    state.probe = !state.probe;
    state.probe_state = {};
    state.probe_result = {};
  }
  bounds.y += line_height;
  bounds.h -= line_height;
  if (!bounds.empty()) {
    std::vector<std::string> lines;
    if (state.probe) append_probe(state.probe_result, lines);
    append_current(scene, active, state, lines);
    append_history(state, scene.serial, active, lines);

    const int content_width = std::max(1, bounds.w - ui.px(14));
    const bool stacked = content_width < ui.px(240);
    const int probe_controls = stacked ? 12 : 6;
    const int controls = state.probe ? probe_controls : 0;
    const int content_h = (static_cast<int>(lines.size()) + controls) * line_height;
    const int offset = ui.begin_scroll(ui.id("contents"), bounds, content_h);
    ui::Layout layout{bounds, bounds.y - offset, 0, row_h, spacing};
    layout.area.w = content_width;
    if (state.probe) draw_probe_controls(scene, ui, layout, state, stacked);
    for (const auto &line : lines) {
      Recti row = layout.row();
      if (row.bottom() <= bounds.y || row.y >= bounds.bottom()) continue;
      ui.label(row, line);
      if (ui.font.text_width(line) > row.w) ui.tooltip(line);
    }
    ui.end_scroll();
  }
  ui.pop_id();
}

} // namespace bl::vg124
