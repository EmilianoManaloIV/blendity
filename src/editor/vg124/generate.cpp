// SPDX-License-Identifier: GPL-2.0-or-later
#include "generate.h"

#include "commands.h"
#include "regenerate.h"
#include "../editor.h"
#include "../ui.h"
#include "../../scene/blockout_object.h"
#include "../../scene/vg124/baked.h"
#include "../../scene/vg124/interior.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <thread>
#include <utility>

namespace bl::vg124 {

struct GenerateInput {
  struct Batch {
    SourceSnapshot snapshot;
    std::map<OwnerId, BakedRecovery> baked;
    std::set<Id> requested;
    std::set<Id> deleted_rooms;
    Id root = 0;
  };
  const std::shared_ptr<const void> token = std::make_shared<const int>(0);
  std::vector<Batch> batches;
  std::map<Id, std::string> labels;
};

namespace {

using Batch = GenerateInput::Batch;

bool stopped(const std::atomic<bool> *cancel) {
  return cancel && cancel->load();
}

std::string label(const GenerateInput &input, Id id) {
  auto found = input.labels.find(id);
  return found == input.labels.end() || found->second.empty() ?
      "Source " + std::to_string(id) : found->second;
}

Id capture_root(const GameObject &object) {
  if (object.get<BlockoutPiece>()) {
    for (auto *parent = object.parent; parent; parent = parent->parent)
      if (parent->get<Blockout>()) return parent->id;
  }
  return object.id;
}

bool requested(const Batch &batch, const std::vector<Id> &path) {
  return std::any_of(path.begin(), path.end(), [&](Id id) { return batch.requested.count(id); });
}

std::string prefix(OwnerId owner, Id source) {
  return "room/" + std::to_string(owner) + "/" + std::to_string(source) + "/";
}

GenerateRow make_row(OwnerId owner, Id source, std::string text, std::size_t batch) {
  GenerateRow row;
  row.owner = owner;
  row.source = source;
  row.label = std::move(text);
  row.batch = batch;
  return row;
}

void append_box(GenerateRow &row, const Mat4 &local, Vec3 half) {
  Member box;
  box.owner = row.owner;
  box.local = local;
  box.half_extents = half;
  box.label = row.label;
  box.source_revision = row.revision;
  box.provenance = prefix(row.owner, row.source) + std::to_string(row.members.size() + 1);
  row.members.push_back(std::move(box));
}

void append_box(GenerateRow &row, const AABB &bounds) {
  const Vec3 half = bounds.max * 0.5f - bounds.min * 0.5f;
  const Vec3 center = bounds.min * 0.5f + bounds.max * 0.5f;
  append_box(row, Mat4::translate(center), half);
}

void allow(GenerateRow &row) {
  row.state = GenerateRowState::Ready;
  row.checked = true;
}

GenerateRow live_row(const GenerateInput &input, std::size_t batch, const SourcePiece &piece,
                     const std::atomic<bool> *cancel) {
  GenerateRow row = make_row(piece.owner, piece.source, label(input, piece.source), batch);
  row.revision = piece.revision;
  auto fit = fit_room(input.batches[batch].snapshot.pieces, piece.source, cancel);
  if (fit.boxes.empty()) {
    row.diagnostic = fit.diagnostic.empty() ? "Room air could not be verified." : fit.diagnostic;
    return row;
  }
  for (const auto &box : fit.boxes) append_box(row, box);
  allow(row);
  if (fit.review) {
    row.conservative = true;
    row.checked = false;
    row.diagnostic = fit.diagnostic.empty() ? "Conservative fit omits some room air." : fit.diagnostic;
  }
  return row;
}

bool append_baked(std::vector<GenerateRow> &rows, const GenerateInput &input, std::size_t batch,
                  const SourceMesh &mesh) {
  const auto found = input.batches[batch].baked.find(mesh.owner);
  if (found == input.batches[batch].baked.end() || !found->second.error.empty()) return false;
  const BakedRecovery &bake = found->second;
  for (const BakedRoom &room : bake.rooms) {
    GenerateRow row = make_row(mesh.owner, room.source, room.label, batch);
    row.revision = mesh.revision;
    append_box(row, room.local, room.half_extents);
    allow(row);
    rows.push_back(std::move(row));
  }
  if (bake.skipped) {
    GenerateRow row = make_row(mesh.owner, 0, label(input, mesh.owner), batch);
    row.diagnostic = std::to_string(bake.skipped) + " unsupported retained rooms";
    rows.push_back(std::move(row));
  }
  return true;
}

GenerateRow mesh_row(const GenerateInput &input, std::size_t batch, const SourceMesh &mesh,
                     const std::vector<InferenceRequest> &seeds, const std::atomic<bool> *cancel) {
  GenerateRow row = make_row(mesh.owner, mesh.owner, label(input, mesh.owner), batch);
  row.revision = mesh.revision;
  const auto match = [&](const InferenceRequest &seed) { return seed.owner == mesh.owner; };
  const auto it = std::find_if(seeds.begin(), seeds.end(), match);
  if (it == seeds.end()) {
    row.diagnostic = "An explicit interior seed is needed.";
    const auto baked = input.batches[batch].baked.find(mesh.owner);
    if (baked != input.batches[batch].baked.end() && !baked->second.error.empty())
      row.diagnostic = baked->second.error + " " + row.diagnostic;
    return row;
  }
  if (!mesh.mesh || (it->revision && it->revision != mesh.revision) ||
      std::find_if(std::next(it), seeds.end(), match) != seeds.end()) {
    row.diagnostic = "The mesh or its interior seed needs review.";
    return row;
  }
  InferenceRequest request = *it;
  request.revision = mesh.revision;
  request.cancelled = [&] { return stopped(cancel) || (it->cancelled && it->cancelled()); };
  const auto fit = infer_region(*mesh.mesh, request);
  if (fit.state != InferenceState::Inferred || fit.boxes.empty()) {
    row.diagnostic = fit.reason.empty() ? "An enclosed interior could not be verified." : fit.reason;
    return row;
  }
  for (const auto &box : fit.boxes) append_box(row, AABB{box.lo, box.hi});
  allow(row);
  row.inferred = true;
  return row;
}

void capture_deleted_rooms(const Scene &scene, Batch &batch) {
  if (!batch.snapshot || !batch.requested.count(batch.root)) return;
  const auto *owner = scene.find(batch.root);
  const auto *blockout = owner ? owner->get<Blockout>() : nullptr;
  if (!blockout || !blockout->enabled || !owner->active_in_hierarchy()) return;
  const std::string start = "room/" + std::to_string(batch.root) + "/";
  for (const auto &member : scene.volume_groups.members) {
    if (member.owner != batch.root || member.provenance.compare(0, start.size(), start) != 0) continue;
    const std::string_view key(member.provenance);
    const auto end = key.find('/', start.size());
    Id source = 0;
    if (end != key.npos && parse_id(key.substr(start.size(), end - start.size()), source) &&
        source != batch.root && !scene.find(source)) batch.deleted_rooms.insert(source);
  }
}

bool same_bake(const BakedRecovery &a, const BakedRecovery &b) {
  return a.revision == b.revision && a.error == b.error && a.skipped == b.skipped &&
         a.rooms.size() == b.rooms.size() &&
         std::equal(a.rooms.begin(), a.rooms.end(), b.rooms.begin(), [](const auto &x, const auto &y) {
           return x.owner == y.owner && x.source == y.source && x.half_extents == y.half_extents &&
                  std::equal(x.local.m, x.local.m + 16, y.local.m);
         });
}

bool current(const Scene &scene, const Batch &batch) {
  if (!sources_current(scene, batch.snapshot)) return false;
  for (const auto &[id, before] : batch.baked) {
    const GameObject *owner = scene.find(id);
    if (!owner || !same_bake(before, recover_baked_rooms(*owner))) return false;
  }
  return true;
}

// Group proven live openings through the portal planner. Baked rooms can share a building
// or a floor, but retained room boxes alone cannot prove a doorway.
void assign_groups(GeneratePreview &preview, const GenerateInput &input, PortalMode mode,
                   bool combine_checked, const std::atomic<bool> *cancel) {
  if (combine_checked) {
    for (auto &row : preview.rows) row.group = 1;
    return;
  }
  std::size_t next = 0;
  std::map<Id, std::size_t> live_groups;
  std::map<Id, std::string> individual_rooms;
  if (mode != PortalMode::Room) {
    for (const auto &batch : input.batches) {
      if (stopped(cancel)) return;
      if (batch.snapshot.pieces.empty()) continue;
      PortalEdits edits;
      for (const auto &piece : batch.snapshot.pieces)
        if (piece.piece.room && !requested(batch, piece.path)) edits.exclude.push_back(piece.source);
      auto plan = group_source_rooms(batch.snapshot, mode, edits, cancel);
      if (!plan.diagnostic.empty()) {
        for (const auto &piece : batch.snapshot.pieces)
          if (piece.piece.room && requested(batch, piece.path))
            individual_rooms.emplace(piece.source, plan.diagnostic);
        continue;
      }
      for (const auto &group : plan.groups) {
        ++next;
        for (Id id : group) live_groups[id] = next;
      }
    }
  }

  std::map<OwnerId, std::vector<std::pair<float, std::size_t>>> floors;
  for (auto &row : preview.rows) {
    if (stopped(cancel)) return;
    if (row.state != GenerateRowState::Ready) continue;
    if (auto group = live_groups.find(row.source); group != live_groups.end()) {
      row.group = group->second;
      continue;
    }
    if (auto fallback = individual_rooms.find(row.source); fallback != individual_rooms.end()) {
      if (!row.diagnostic.empty()) row.diagnostic += " | ";
      row.diagnostic += "Individual room: " + fallback->second;
      row.group = ++next;
      continue;
    }
    const auto &batch = input.batches[row.batch];
    if ((mode != PortalMode::Building && mode != PortalMode::Floor) || !batch.baked.count(row.owner) ||
        row.source == row.owner) {
      row.group = ++next;
      continue;
    }
    const auto &meshes = batch.snapshot.meshes;
    auto mesh = std::find_if(meshes.begin(), meshes.end(),
                             [&](const SourceMesh &source) { return source.owner == row.owner; });
    if (mesh == meshes.end() || row.members.empty()) {
      row.group = ++next;
      continue;
    }
    const Member &box = row.members.front();
    const float floor = mode == PortalMode::Building ? 0.f :
        AABB{-box.half_extents, box.half_extents}.transformed(mesh->world * box.local).min.y;
    auto &levels = floors[row.owner];
    auto level = std::find_if(levels.begin(), levels.end(), [&](const auto &entry) {
      return std::fabs(entry.first - floor) <= 0.01f;
    });
    if (level == levels.end()) {
      row.group = ++next;
      levels.emplace_back(floor, row.group);
    } else {
      row.group = level->second;
    }
  }
}

} // namespace

std::shared_ptr<const GenerateInput> capture_generate(const Scene &scene, const std::vector<Id> &selection) {
  auto input = std::make_shared<GenerateInput>();
  std::map<Id, std::set<Id>> roots;
  std::set<Id> selected(selection.begin(), selection.end());
  for (Id id : selected) {
    const GameObject *object = scene.find(id);
    bool covered = false;
    if (object) {
      for (auto *parent = object->parent; parent; parent = parent->parent) {
        if (!selected.count(parent->id)) continue;
        covered = true;
        break;
      }
    }
    if (!covered) roots[object ? capture_root(*object) : id].insert(id);
  }
  for (auto &[root, wanted] : roots) {
    Batch batch;
    batch.root = root;
    batch.requested = std::move(wanted);
    batch.snapshot = capture_sources(scene, {root});
    for (const auto &piece : batch.snapshot.pieces)
      if (const auto *object = scene.find(piece.source)) input->labels[piece.source] = object->name;
    for (const auto &mesh : batch.snapshot.meshes) {
      const auto *object = scene.find(mesh.owner);
      if (!object || !requested(batch, mesh.path)) continue;
      input->labels[mesh.owner] = object->name;
      if (mesh.baked) batch.baked.emplace(mesh.owner, recover_baked_rooms(*object));
    }
    if (const auto *object = scene.find(root)) input->labels[root] = object->name;
    capture_deleted_rooms(scene, batch);
    input->batches.push_back(std::move(batch));
  }
  return input;
}

GeneratePreview plan_generate(const GenerateInput &input, PortalMode mode,
                              const std::vector<InferenceRequest> &seeds,
                              const std::atomic<bool> *cancel, bool combine_checked) {
  GeneratePreview preview;
  preview.capture_token = input.token;
  std::set<std::pair<Id, Id>> seen;
  for (std::size_t i = 0; i < input.batches.size(); ++i) {
    const Batch &batch = input.batches[i];
    const auto first = preview.rows.size();
    for (const auto &piece : batch.snapshot.pieces) {
      if (stopped(cancel)) return {{}, true, input.token};
      if (piece.piece.room && requested(batch, piece.path) && seen.emplace(piece.owner, piece.source).second)
        preview.rows.push_back(live_row(input, i, piece, cancel));
    }
    for (const auto &mesh : batch.snapshot.meshes) {
      if (stopped(cancel)) return {{}, true, input.token};
      if (!requested(batch, mesh.path) || !seen.emplace(mesh.owner, mesh.owner).second) continue;
      if (!mesh.baked || !append_baked(preview.rows, input, i, mesh))
        preview.rows.push_back(mesh_row(input, i, mesh, seeds, cancel));
    }
    for (Id id : batch.deleted_rooms) {
      auto row = make_row(batch.root, id, "Retire deleted room " + std::to_string(id), i);
      row.revision = batch.snapshot.revision;
      row.state = GenerateRowState::Ready;
      row.retire_deleted = true;
      preview.rows.push_back(std::move(row));
    }
    if (preview.rows.size() == first) {
      GenerateRow row = make_row(batch.root, 0, label(input, batch.root), i);
      row.diagnostic = batch.snapshot.error.empty() ? "No supported rooms in this selection." : batch.snapshot.error;
      preview.rows.push_back(std::move(row));
    }
  }
  assign_groups(preview, input, mode, combine_checked, cancel);
  return stopped(cancel) ? GeneratePreview{{}, true, input.token} : preview;
}

namespace {

const Purpose *purpose_for(const std::string &name) {
  const auto &purposes = profile_purposes();
  const auto it = std::find_if(purposes.begin(), purposes.end(),
                               [&](const Purpose &purpose) { return purpose.name == name; });
  return it == purposes.end() ? nullptr : &*it;
}

Id choose_profile(const Model &model, ProfileCatalog &catalog, const GenerateOptions &options) {
  const auto *purpose = purpose_for(options.purpose);
  if (!purpose) return 0;
  if (options.profile) {
    for (const auto &entry : catalog.profiles)
      if (entry.id == options.profile && entry.purpose == options.purpose && valid_profile(entry))
        return entry.id;
    return 0;
  }
  Profile profile;
  profile.label = purpose->name + " defaults";
  profile.purpose = purpose->name;
  for (const auto &[key, parameter] : purpose->parameters) profile.fields.emplace(key, parameter.initial);

  Id high = 0;
  for (const auto &entry : catalog.profiles) {
    if (entry.version == 1 && entry.purpose == profile.purpose && entry.label == profile.label &&
        entry.key.empty() && entry.fields == profile.fields) return entry.id;
    high = std::max(high, entry.id);
  }
  for (const auto &group : model.groups) {
    for (const auto &key : group.profile_keys) {
      Id id = 0;
      if (parse_id(key, id)) high = std::max(high, id);
    }
  }
  for (const auto &[group, bindings] : catalog.bindings)
    for (const auto &entry : bindings) high = std::max(high, entry.second.profile_id);
  if (high == std::numeric_limits<Id>::max()) return 0;
  profile.id = high + 1;
  catalog.profiles.push_back(std::move(profile));
  return high + 1;
}

struct ExistingRegion {
  GroupId group = 0;
  bool locked = false, ambiguous = false;
};

ExistingRegion existing_region(const Model &model, const GenerateRow &row, const std::string &key) {
  std::set<MemberId> members;
  for (const Member &member : model.members)
    if (member.owner == row.owner && member.provenance.compare(0, key.size(), key) == 0)
      members.insert(member.id);
  ExistingRegion existing;
  if (members.empty()) return existing;
  std::set<MemberId> linked;
  for (const Group &group : model.groups) {
    for (MemberId id : group.members) {
      if (!members.count(id)) continue;
      existing.locked |= group.locked;
      if (existing.group && existing.group != group.id) existing.ambiguous = true;
      existing.group = group.id;
      linked.insert(id);
    }
  }
  existing.ambiguous |= linked.size() != members.size();
  return existing;
}

bool unchanged_inferred_geometry(const Model &model, const GenerateRow &row, const std::string &key) {
  std::map<std::string_view, const Member *> boxes;
  for (const auto &member : model.members) {
    if (member.owner != row.owner || member.provenance.compare(0, key.size(), key) != 0) continue;
    if (member.shape != Shape::Box || !boxes.emplace(member.provenance, &member).second) return false;
  }
  if (boxes.size() != row.members.size()) return false;
  for (const auto &box : row.members) {
    const auto it = boxes.find(box.provenance);
    if (it == boxes.end() || !(it->second->half_extents == box.half_extents) ||
        !std::equal(box.local.m, box.local.m + 16, it->second->local.m)) return false;
    boxes.erase(it);
  }
  return true;
}

void set_target_defaults(Group &group, const std::string &purpose) {
  if (purpose == "post_processing" || purpose == "environment") {
    group.actors = false;
    group.listeners = false;
  } else if (purpose == "audio") {
    group.actors = false;
    group.cameras = false;
  } else if (purpose != "water" && purpose != "custom") {
    group.cameras = false;
    group.listeners = false;
  }
}

struct Stage {
  Model model;
  ProfileCatalog profiles;
  GenerateResult result;
};

void reject(GenerateRow &row, GenerateRowState state, const std::string &reason) {
  row.state = state;
  row.diagnostic = reason;
}

bool stage_row(Stage &out, GenerateRow &row, const GenerateOptions &options,
               std::map<std::size_t, GroupId> &new_groups, bool shared) {
  const auto key = prefix(row.owner, row.source);
  const auto existing = existing_region(out.model, row, key);
  if (existing.locked) {
    reject(row, GenerateRowState::Locked, "The existing volume group is locked.");
    return false;
  }
  if (existing.ambiguous || (!row.retire_deleted && row.members.empty()) || !row.revision ||
      (row.retire_deleted && (!existing.group || !row.members.empty()))) {
    reject(row, GenerateRowState::Failed, "Review existing room provenance or missing geometry.");
    return false;
  }
  if (row.inferred && existing.group && !unchanged_inferred_geometry(out.model, row, key)) {
    reject(row, GenerateRowState::Failed, "This seed finds different geometry from the existing inferred region.");
    return false;
  }
  GroupId group = existing.group;
  const auto pending = new_groups.find(row.group);
  if (!group && pending != new_groups.end()) group = pending->second;

  // Discard the tentative group and preset if regeneration refuses this row.
  Model staged = out.model;
  ProfileCatalog profiles = out.profiles;
  const bool created = !group;
  if (created) {
    Id profile = choose_profile(staged, profiles, options);
    if (!profile) {
      reject(row, GenerateRowState::Failed, "The selected purpose or preset is unavailable.");
      return false;
    }
    GroupCommand command;
    command.label = shared ? row.label + " room group" : row.label;
    const auto create = apply_group_command(staged, profiles, command);
    if (!create.changed) {
      reject(row, GenerateRowState::Failed, create.error);
      return false;
    }
    group = create.group;
    staged.groups.back().profile_keys.push_back(std::to_string(profile));
    set_target_defaults(staged.groups.back(), options.purpose);
  }
  auto regeneration = preview_regeneration(staged, group, key, row.members, row.revision);
  if (!regeneration.valid) {
    reject(row, GenerateRowState::Failed, regeneration.error);
    return false;
  }
  if (row.conservative && !regeneration.retired.empty()) {
    reject(row, GenerateRowState::Failed, "This conservative fit would remove existing room members.");
    return false;
  }
  if (regeneration.added.empty() && regeneration.updated.empty() && regeneration.retired.empty()) {
    row.diagnostic = "Already current.";
    return false;
  }
  if (created) new_groups.emplace(row.group, group);
  // The validated candidate was made from this edit-local model. The scene is
  // published only after all checked rows have been staged.
  out.model = std::move(regeneration.after);
  out.profiles = std::move(profiles);
  row.state = GenerateRowState::Applied;
  row.diagnostic.clear();
  return true;
}

Stage stage_generate(const Model &model, const ProfileCatalog &profiles, GeneratePreview &preview,
                     const GenerateOptions &options) {
  Stage out{model, profiles, {}};
  out.result.before = out.result.after = model.members.size();
  if (preview.cancelled) {
    out.result.diagnostic = "Preview cancelled.";
    return out;
  }
  if (!valid_model(model) || !valid_catalog(profiles)) {
    out.result.diagnostic = "Repair the volume model and presets before generating.";
    return out;
  }
  std::map<std::size_t, GroupId> new_groups;
  std::map<std::size_t, std::size_t> counts;
  std::set<std::pair<Id, Id>> seen;
  for (const auto &row : preview.rows)
    if (row.checked && row.state == GenerateRowState::Ready && !row.retire_deleted) ++counts[row.group];
  for (auto &row : preview.rows) {
    if (!row.checked || row.state != GenerateRowState::Ready) continue;
    if (!row.owner || !row.source || !seen.emplace(row.owner, row.source).second) {
      reject(row, GenerateRowState::Failed, "Missing or duplicate room identity.");
      continue;
    }
    if (stage_row(out, row, options, new_groups, counts[row.group] > 1)) {
      ++out.result.applied;
    } else if (out.result.diagnostic.empty()) {
      out.result.diagnostic = row.diagnostic;
    }
  }
  out.result.after = out.model.members.size();
  out.result.changed = out.result.applied != 0;
  if (out.result.changed) out.result.diagnostic.clear();
  else if (out.result.diagnostic.empty()) out.result.diagnostic = "No checked rooms can be applied.";
  return out;
}

void mark_stale(const Scene &scene, const GenerateInput &input, GeneratePreview &preview) {
  std::map<std::size_t, bool> freshness;
  for (auto &row : preview.rows) {
    if (row.state != GenerateRowState::Ready && row.state != GenerateRowState::Locked) continue;
    const auto [it, inserted] = freshness.try_emplace(row.batch, false);
    if (inserted && row.batch < input.batches.size()) it->second = current(scene, input.batches[row.batch]);
    if (!it->second || (row.retire_deleted &&
        (input.batches[row.batch].root != row.owner ||
         !input.batches[row.batch].deleted_rooms.count(row.source) || scene.find(row.source))))
      reject(row, GenerateRowState::Stale, "The source changed. Preview the selection again.");
  }
}

} // namespace

GenerateResult summarize_generate(const Model &model, const ProfileCatalog &profiles,
                                  const GeneratePreview &preview, const GenerateOptions &options) {
  GeneratePreview rows = preview;
  return stage_generate(model, profiles, rows, options).result;
}

GenerateResult apply_generate(Scene &scene, const GenerateInput &input, GeneratePreview &preview,
                              const GenerateOptions &options) {
  if (preview.capture_token != input.token) {
    for (auto &row : preview.rows)
      if (row.state == GenerateRowState::Ready || row.state == GenerateRowState::Locked)
        reject(row, GenerateRowState::Stale, "This preview belongs to another source capture.");
    const auto before = scene.volume_groups.members.size();
    return {false, before, before, 0, "Preview the current selection again."};
  }
  mark_stale(scene, input, preview);
  auto staged = stage_generate(scene.volume_groups, scene.volume_profiles, preview, options);
  if (staged.result.changed) {
    scene.volume_groups = std::move(staged.model);
    scene.volume_profiles = std::move(staged.profiles);
  }
  return staged.result;
}

namespace {

struct GenerateJob {
  std::atomic<bool> cancel{false}, done{false};
  GeneratePreview result;
  std::string error;
};

} // namespace

struct GenerateSession {
  ~GenerateSession() { if (job) job->cancel.store(true); }
  std::shared_ptr<GenerateJob> job;
  std::shared_ptr<const GenerateInput> input;
  std::vector<Id> selection;
  GeneratePreview preview;
  GenerateOptions options;
  GenerateResult summary;
  std::vector<std::string> row_feedback;
  Id editor_revision = 0;
  int grouping = 0;
  int plan_grouping = 0;
  bool explicit_seed = false, seed_dirty = false, dirty = true, reviewed = false;
  Vec3 seed{};
  std::string message;
};

namespace {

constexpr int generate_row_height = 23;

void begin_preview(Editor &editor, GenerateSession &session) {
  session.selection = editor.volume_selection();
  session.input = capture_generate(editor.scene(), session.selection);
  session.plan_grouping = session.grouping;
  session.preview = {};
  session.reviewed = false;
  session.dirty = true;
  session.seed_dirty = false;
  session.message.clear();

  std::vector<InferenceRequest> seeds;
  if (session.explicit_seed && session.selection.size() == 1) {
    InferenceRequest request;
    request.owner = session.selection.front();
    request.seed = session.seed;
    seeds.push_back(std::move(request));
  }

  auto job = std::make_shared<GenerateJob>();
  try {
    std::thread([job, input = session.input, grouping = session.grouping, seeds = std::move(seeds)] {
      try {
        auto mode = grouping == 4 ? PortalMode::Room : static_cast<PortalMode>(grouping);
        job->result = plan_generate(*input, mode, seeds, &job->cancel, grouping == 4);
      } catch (...) {
        job->error = "Room preview failed.";
      }
      job->done.store(true);
    }).detach();
    session.job = std::move(job);
  } catch (...) {
    session.message = "Unable to start the room preview.";
  }
}

void poll_preview(const Scene &scene, GenerateSession &session) {
  if (!session.job || !session.job->done.load()) return;
  auto job = std::move(session.job);
  if (job->cancel.load()) {
    session.message = "Preview cancelled.";
    return;
  }
  session.preview = std::move(job->result);
  mark_stale(scene, *session.input, session.preview);
  session.message = std::move(job->error);
  session.dirty = true;
}

Recti setting(ui::Context &u, Recti row, const char *name) {
  u.label(row.cut_left(72), name);
  row.x += 74;
  row.w -= 74;
  return row;
}

void draw_options(ui::Context &u, Recti &r, const ProfileCatalog &catalog, GenerateSession &session) {
  const auto &purposes = profile_purposes();
  std::vector<const char *> names;
  int selected = 0;
  for (const auto &purpose : purposes) {
    if (purpose.name == session.options.purpose) selected = static_cast<int>(names.size());
    names.push_back(purpose.name.c_str());
  }
  r.h = generate_row_height;
  if (u.combo(u.id("purpose"), setting(u, r, "Purpose"), selected, names.data(), static_cast<int>(names.size()))) {
    session.options = {purposes[selected].name, 0};
    session.dirty = true;
    session.reviewed = false;
  }
  r.y += r.h;

  selected = 0;
  names.assign(1, "Purpose defaults");
  std::vector<Id> ids{0};
  for (const auto &profile : catalog.profiles) {
    if (profile.purpose != session.options.purpose || !valid_profile(profile)) continue;
    if (profile.id == session.options.profile) selected = static_cast<int>(names.size());
    names.push_back(profile.label.c_str());
    ids.push_back(profile.id);
  }
  if (ids[selected] != session.options.profile) {
    selected = static_cast<int>(names.size());
    names.push_back("Missing preset");
    ids.push_back(session.options.profile);
  }
  if (u.combo(u.id("preset"), setting(u, r, "Preset"), selected, names.data(), static_cast<int>(names.size()))) {
    session.options.profile = ids[selected];
    session.dirty = true;
    session.reviewed = false;
  }
  r.y += r.h;

  static const char *const groups[] = {"One per room", "Connected suites", "One per floor",
                                      "One per building", "Combine checked rooms"};
  u.combo(u.id("grouping"), setting(u, r, "Grouping"), session.grouping, groups, 5);
  r.y += r.h;
}

void refresh_summary(const Model &model, const ProfileCatalog &catalog, GenerateSession &session) {
  GeneratePreview staged = session.preview;
  session.summary = stage_generate(model, catalog, staged, session.options).result;
  session.row_feedback.assign(staged.rows.size(), {});
  for (std::size_t i = 0; i < staged.rows.size(); ++i) {
    const auto &row = staged.rows[i];
    if (row.state == GenerateRowState::Failed && session.preview.rows[i].state == GenerateRowState::Ready)
      session.row_feedback[i] = row.diagnostic;
  }
  session.dirty = false;
}

void draw_rows(ui::Context &u, Recti r, const Model &model, GenerateSession &session) {
  const int height = static_cast<int>(session.preview.rows.size()) * generate_row_height;
  if (r.empty() || !height) return;
  const int offset = u.begin_scroll(u.id("preview_rows"), r, height);
  const std::size_t first = offset / generate_row_height;
  const auto last = std::min(session.preview.rows.size(),
                              first + static_cast<std::size_t>(r.h / generate_row_height + 2));
  const int width = r.w - (height > r.h ? 14 : 0);
  for (auto index = first; index < last; ++index) {
    auto &row = session.preview.rows[index];
    const Recti cell{r.x, r.y + static_cast<int>(index) * generate_row_height - offset,
                     width, generate_row_height};
    u.push_id(index);
    const bool locked = row.state == GenerateRowState::Ready &&
                        existing_region(model, row, prefix(row.owner, row.source)).locked;
    if (row.state == GenerateRowState::Ready && !locked) {
      std::string text = row.retire_deleted ? row.label :
          row.label + " (" + std::to_string(row.members.size()) + ")";
      std::string diagnostic = row.diagnostic;
      if (index < session.row_feedback.size() && !session.row_feedback[index].empty())
        diagnostic = session.row_feedback[index] + (diagnostic.empty() ? "" : " | " + diagnostic);
      if (!diagnostic.empty()) text += " | " + diagnostic;
      if (u.toggle_row(cell, text, row.checked)) {
        session.dirty = true;
        session.reviewed = false;
      }
      if (!diagnostic.empty()) u.tooltip(diagnostic);
    } else {
      std::string status;
      switch (row.state) {
        case GenerateRowState::Applied: status = "Applied"; break;
        case GenerateRowState::Stale: status = "Stale"; break;
        case GenerateRowState::Ready:
        case GenerateRowState::Locked: status = "Locked"; break;
        case GenerateRowState::Failed: status = "Review"; break;
      }
      u.label(cell, status + " | " + row.label +
                    (row.diagnostic.empty() ? "" : " | " + row.diagnostic));
      if (!row.diagnostic.empty()) {
        u.note_widget(cell);
        u.tooltip(row.diagnostic);
      }
    }
    u.pop_id();
  }
  u.end_scroll();
}

} // namespace

void cancel_generate(GenerateState &state) {
  state.session.reset();
}

void draw_generate(Editor &editor, ui::Context &u, Recti area, GenerateState &state) {
  if (!state.session) state.session = std::make_shared<GenerateSession>();
  auto &session = *state.session;
  poll_preview(editor.scene(), session);
  const auto &model = editor.scene().volume_groups;
  const auto &catalog = editor.scene().volume_profiles;
  const Id revision = editor.volume_revision();
  if (session.editor_revision != revision) {
    session.editor_revision = revision;
    if (session.input && !session.job) mark_stale(editor.scene(), *session.input, session.preview);
    session.dirty = true;
    session.reviewed = false;
  }

  u.push_id("generate_volumes");
  Recti row = area;
  draw_options(u, row, catalog, session);
  if (editor.volume_selection().size() == 1) {
    if (u.toggle_row(row, "Use an explicit interior seed", session.explicit_seed)) session.seed_dirty = true;
    row.y += row.h;
    if (session.explicit_seed) {
      u.label(row.cut_left(94), "Owner-local XYZ");
      if (u.vec3_field(u.id("local_seed"), {row.x + 96, row.y, row.w - 96, row.h}, session.seed))
        session.seed_dirty = true;
      row.y += row.h;
    }
  }

  if (session.job) {
    if (u.button(row, "Cancel preview")) session.job->cancel.store(true);
  } else if (u.button_enabled(row, "Preview Selection", editor.volume_editable() && !editor.volume_selection().empty(),
                              "Select rooms or meshes in a writable scene.")) {
    begin_preview(editor, session);
    u.scroll_to(u.id("preview_rows"), 0);
  }
  row.y += row.h;
  const bool different = session.input && (session.selection != editor.volume_selection() ||
                                           session.plan_grouping != session.grouping || session.seed_dirty);
  const Recti list{row.x, row.y, row.w, std::max(0, area.bottom() - row.y - 3 * row.h)};
  if (session.dirty && !session.job) refresh_summary(model, catalog, session);
  draw_rows(u, list, model, session);
  row.y = list.bottom();
  if (session.dirty && !session.job) {
    refresh_summary(model, catalog, session);
    u.redraw = true;
  }
  std::string counts = "Members  " + std::to_string(session.summary.before) + " → " +
                       std::to_string(session.summary.after);
  if (session.reviewed) counts += "  |  Applied " + std::to_string(session.summary.applied);
  u.label(row, counts);
  row.y += row.h;

  const bool can_apply = editor.volume_editable() && session.input && !session.job && !different &&
                         !session.reviewed && session.summary.changed;
  if (u.button_enabled(row, "Apply Checked", can_apply, "Preview and check available rooms first.")) {
    session.summary = apply_generate(editor.scene(), *session.input, session.preview, session.options);
    if (session.summary.changed) editor.volume_commit("Generate Volumes From Rooms");
    session.editor_revision = editor.volume_revision();
    session.message = session.summary.diagnostic;
    session.reviewed = true;
  }
  row.y += row.h;
  if (session.job) {
    const double wake = u.time + 0.05;
    u.next_wakeup = u.next_wakeup > 0 ? std::min(u.next_wakeup, wake) : wake;
    u.label(row, session.job->cancel.load() ? "Cancelling preview…" : "Finding room interiors…");
  } else if (different) {
    u.label(row, "Selection or fit settings changed. Preview again.");
  } else if (!session.message.empty()) {
    u.label(row, session.message);
  } else if (!session.summary.changed && !session.preview.rows.empty()) {
    u.label(row, session.summary.diagnostic);
  }
  u.pop_id();
}

} // namespace bl::vg124
