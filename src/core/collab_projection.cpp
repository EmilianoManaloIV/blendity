// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_projection.h"
#include "collab_project.h"
#include "collab_wire.h"
#include "net.h"
#include "../scene/collab_scene.h"
#include "../scene/scene.h"
#include "../../extern/fast_float/fast_float.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace bl::collab {
namespace {
bool starts(const std::string &key, const std::string &prefix) { return key.compare(0, prefix.size(), prefix) == 0; }

bool finite_vector(Vec3 p) { return finite_bits(p.x) && finite_bits(p.y) && finite_bits(p.z); }

bool displays_base_surface(const GameObject &object, const MeshFilter &filter) {
  const auto *renderer = object.get<MeshRenderer>();
  if (!renderer || !renderer->enabled || !filter.enabled || !filter.mesh ||
      object.get<MeshFilter>() != &filter || !object.active_in_hierarchy() ||
      !renderer->show_in_renders || renderer->display_as != 0 || renderer->show_wireframe) return false;
  // evaluated_mesh applies shapes and modifiers before drawing. The restricted
  // projection only regenerates static surfaces with the default opaque material.
  if (!filter.mesh->shape_keys.empty() || !filter.mesh->edit_basis.empty() || !filter.mesh->edit_shape.empty() ||
      !renderer->shape_weights.empty() || !renderer->view_weights.empty() ||
      !renderer->edit_shape.empty()) return false;
  for (const auto &component : object.components)
    if (component->is_modifier()) return false;
  return std::none_of(renderer->materials.begin(), renderer->materials.end(),
                      [](const MaterialPtr &material) { return static_cast<bool>(material); });
}

MeshPtr display_mesh(const Mesh &source) {
  if (source.face_offsets.empty() || source.face_offsets.front() != 0 ||
      source.face_offsets.back() != source.corner_verts.size() ||
      (!source.face_group.empty() && source.face_group.size() != source.face_count())) return {};
  auto mesh = std::make_shared<Mesh>();
  // Only copy vertices actually used by visible polygons. Loose vertices,
  // hidden sculpt faces, original mesh names and all authoring layers stay local.
  const auto unset = std::numeric_limits<uint32_t>::max();
  std::vector<uint32_t> indices(source.positions.size(), unset);
  for (size_t face = 0; face < source.face_count(); ++face) {
    uint32_t a = source.face_offsets[face], b = source.face_offsets[face + 1];
    if (b < a || b - a < 3 || b > source.corner_verts.size()) return {};
    if (!source.face_group.empty() && source.face_group[face] < 0) continue;
    for (uint32_t i = a; i < b; ++i) {
      uint32_t vertex = source.corner_verts[i];
      if (vertex >= indices.size() || !finite_vector(source.positions[vertex])) return {};
      if (indices[vertex] == unset) indices[vertex] = mesh->add_vert(source.positions[vertex]);
      mesh->corner_verts.push_back(indices[vertex]);
    }
    mesh->face_offsets.push_back(static_cast<uint32_t>(mesh->corner_verts.size()));
  }
  return mesh->face_count() ? mesh : MeshPtr{};
}

using ObjectParents = std::map<std::string, std::string>;

ObjectParents object_parents(const Scene &scene, const collab_scene::Ids &ids) {
  std::map<uint64_t, std::string> reverse;
  for (const auto &entry : ids) reverse.emplace(entry.second, entry.first);
  ObjectParents parents;
  scene.for_each([&](GameObject &object) {
    parents.emplace(reverse.at(object.id), object.parent ? reverse.at(object.parent->id) : std::string{});
  });
  return parents;
}

const std::string transform_prefix = "scene/transform/";

// Walk the hierarchy once in each direction. A transform changes the world
// pose of every descendant, even when that descendant has no displayed mesh.
struct ObjectAccess {
  std::map<uint64_t, AccessLevel> levels;
  std::set<std::string> writable_subtrees;
};

ObjectAccess object_access(const Scene &source, const collab_scene::Ids &ids, const AccessPolicy &policy,
                           const AccessSession &session, const std::string &id) {
  ObjectAccess access;
  std::map<uint64_t, std::string> uuids;
  for (const auto &item : ids) uuids.emplace(item.second, item.first);
  const AccessPath root = scene_access_path(id);
  AccessPath path = root;
  std::vector<GameObject *> ordered;
  std::set<uint64_t> blocked;
  source.for_each_ordered([&](GameObject &object, int depth) {
    path.resize(root.size() + static_cast<size_t>(depth));
    path.push_back("scenes/" + id + "/objects/" + uuids.at(object.id));
    const AccessLevel level = policy.effective(session, path);
    access.levels.emplace(object.id, level);
    if (level != AccessLevel::Write) blocked.insert(object.id);
    ordered.push_back(&object);
  });
  for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
    const auto *object = *it;
    if (!blocked.count(object->id)) access.writable_subtrees.insert(uuids.at(object->id));
    else if (object->parent) blocked.insert(object->parent->id);
  }
  return access;
}

bool writable_transform(const AccessPolicy &policy, const AccessSession &session, const std::string &scene,
                        const std::string &object, const ObjectParents &source, const ObjectParents &display,
                        const RecordMap &source_records, const RecordMap &display_records, const ObjectAccess &access) {
  if (!access.writable_subtrees.count(object) ||
      policy.effective(session, scene_access_path(scene)) == AccessLevel::Hidden) return false;
  const std::string key = transform_prefix + object;
  auto a = source_records.find(key), b = display_records.find(key);
  if (a == source_records.end() || b == display_records.end() || a->second != b->second) return false;
  for (std::string current = object; !current.empty();) {
    auto actual = source.find(current), shown = display.find(current);
    if (actual == source.end() || shown == display.end() || actual->second != shown->second) return false;
    current = actual->second;
  }
  return true;
}

bool project_scene(const std::string &id, const std::string &name, const RecordMap &records, const AccessPolicy &policy,
                   const AccessSession &session, RecordMap &safe, std::vector<std::string> &writable) {
  if (records.count("scene/opaque")) return false;
  Scene source;
  collab_scene::Ids ids;
  std::string error;
  if (!collab_scene::apply_remote(records, ids, source, error)) return false;

  std::map<uint64_t, std::string> uuids;
  for (const auto &item : ids) uuids.emplace(item.second, item.first);
  const auto access = object_access(source, ids, policy, session, id);
  std::map<const Mesh *, AccessLevel> shared;
  const AccessPath root = scene_access_path(id);
  source.for_each([&](GameObject &object) {
    const AccessLevel level = access.levels.at(object.id);
    for (const auto &component : object.components) {
      auto *filter = dynamic_cast<MeshFilter *>(component.get());
      if (!filter || !filter->mesh) continue;
      const AccessLevel display = level != AccessLevel::Hidden && displays_base_surface(object, *filter)
                                    ? level : AccessLevel::Hidden;
      auto entry = shared.emplace(filter->mesh.get(), display);
      entry.first->second = std::min(entry.first->second, display);
    }
  });

  auto result = std::make_unique<Scene>();
  result->name = name;
  std::map<uint64_t, GameObject *> displayed;
  std::map<const Mesh *, MeshPtr> meshes;
  collab_scene::Ids projected_ids;
  source.for_each_ordered([&](GameObject &object, int) {
    if (access.levels.at(object.id) == AccessLevel::Hidden) return;
    auto parent = object.parent ? displayed.find(object.parent->id) : displayed.end();
    GameObject *copy = result->create(object.name, parent == displayed.end() ? nullptr : parent->second);
    // A child with a hidden parent is projected as a root. Its local flag alone
    // could reactivate it if an omitted ancestor had disabled the subtree.
    copy->active = parent == displayed.end() ? object.active_in_hierarchy() : object.active;
    copy->set_local(object.local());
    displayed.emplace(object.id, copy);
    projected_ids.emplace(uuids.at(object.id), copy->id);
    auto *filter = object.get<MeshFilter>();
    if (!filter || !filter->mesh || shared.at(filter->mesh.get()) == AccessLevel::Hidden) return;
    auto mesh = meshes.emplace(filter->mesh.get(), MeshPtr{});
    if (mesh.second) mesh.first->second = display_mesh(*filter->mesh);
    if (!mesh.first->second) return;
    copy->add<MeshFilter>()->mesh = mesh.first->second;
    copy->add<MeshRenderer>();
  });
  if (displayed.empty() && policy.effective(session, root) == AccessLevel::Hidden) return false;
  const auto seen_parents = object_parents(*result, projected_ids);
  if (!collab_scene::encode(std::move(result), {}, projected_ids, safe, error) || safe.count("scene/opaque")) return false;
  const auto actual_parents = object_parents(source, ids);
  for (const auto &item : projected_ids) {
    if (writable_transform(policy, session, id, item.first, actual_parents, seen_parents, records, safe, access))
      writable.push_back(item.first);
  }
  return true;
}

bool add_scenes(const RecordMap &source, const AccessPolicy &policy, const AccessSession &session,
                const std::string &alias_secret, bool offer_transforms, RecordMap &out) {
  auto it = source.lower_bound("scenes/");
  while (it != source.end() && starts(it->first, "scenes/")) {
    const auto end = it->first.find('/', 7);
    if (end == std::string::npos) { ++it; continue; }
    const std::string prefix = it->first.substr(0, end + 1), id = it->first.substr(7, end - 7);
    RecordMap scene;
    std::string name;
    do {
      const std::string field = it->first.substr(prefix.size());
      if (field == "name") name = it->second;
      else scene.emplace(field, it->second);
      ++it;
    } while (it != source.end() && starts(it->first, prefix));
    if (!collaboration_id(id)) continue;
    const bool hidden = policy.effective(session, scene_access_path(id)) == AccessLevel::Hidden;
    if (hidden || name.empty()) name = "Shared scene";
    RecordMap safe;
    std::vector<std::string> writable;
    if (!project_scene(id, name, scene, policy, session, safe, writable)) continue;
    std::string target = prefix;
    if (hidden) {
      // The scene's canonical ID and name belong to its hidden container. The
      // visible child's detached display container has a connection-local ID.
      const auto alias = net::sha256(alias_secret + id).substr(0, 32);
      if (!collaboration_id(alias)) return false;
      target = "scenes/" + alias + "/";
      const auto collision = source.lower_bound(target);
      if (collision != source.end() && starts(collision->first, target)) return false;
    }
    if (!out.emplace(target + "name", std::move(name)).second) return false;
    for (auto &item : safe) out.emplace(target + item.first, std::move(item.second));
    if (offer_transforms)
      for (const auto &uuid : writable) out.emplace("access/transform/" + id + "/" + uuid, "1");
  }
  return true;
}

bool readable_asset(const AccessPath &path, const AccessPolicy &policy, const AccessSession &session) {
  if (path.size() < 3 || policy.effective(session, path) < AccessLevel::Read) return false;
  // The record key discloses the names of actual containing folders.
  AccessPath ancestor{"project", "assets"};
  for (size_t i = 2; i + 1 < path.size(); ++i) {
    ancestor.push_back(path[i]);
    if (policy.effective(session, ancestor) == AccessLevel::Hidden) return false;
  }
  return true;
}

bool make_snapshot(const RecordMap &source, const AccessPolicy &policy, const AccessSession &session,
                   const ProjectionCodecs &codecs, const std::string &project, const std::string &alias_secret,
                   RecordMap &out) {
  out.emplace("project/id", project);
  out.emplace("project/view-only", "1");
  auto name = source.find("project/name");
  if (policy.effective(session, {"project"}) != AccessLevel::Hidden && name != source.end())
    out.emplace(*name);
  if (!add_scenes(source, policy, session, alias_secret, codecs.offer_transforms, out)) return false;
  if (codecs.asset) {
    const std::string prefix = "assets/files/";
    for (auto it = source.lower_bound(prefix); it != source.end() && starts(it->first, prefix); ++it) {
      std::string relative = it->first.substr(prefix.size()), replacement;
      if (readable_asset(folder_access_path(relative), policy, session) &&
          codecs.asset(relative, source, policy, session, replacement)) out.emplace(it->first, std::move(replacement));
    }
  }
  if (codecs.board) {
    RecordMap board;
    if (codecs.board(source, policy, session, board)) {
      for (auto &entry : board) {
        if (!starts(entry.first, "board/") || !valid_record_key(entry.first)) return false;
        out.emplace(entry.first, std::move(entry.second));
      }
    }
  }
  return true;
}

bool native_transform(const std::string &line) {
  if (line.size() > 512 || !starts(line, "transform ")) return false;
  const char *p = line.data() + sizeof("transform ") - 1, *end = line.data() + line.size();
  std::string normalized = "transform";
  float rotation_length = 0;
  for (int i = 0; i < 13; ++i) {
    float value = 0;
    auto parsed = fast_float::from_chars(p, end, value);
    if (parsed.ec != std::errc() || parsed.ptr == end || !finite_bits(value) ||
        std::fabs(value) > 1e9f || *parsed.ptr != (i == 12 ? '\n' : ' ')) return false;
    if (i >= 3 && i <= 6) rotation_length += value * value;
    normalized += ' ';
    append_float(normalized, value);
    p = parsed.ptr + 1;
  }
  // Reject quaternions the loader would silently repair and require the exact
  // single line the native writer emits. No other native command is accepted.
  return p == end && std::fabs(rotation_length - 1.f) <= 1e-3f && normalized + "\n" == line;
}

RecordMap scene_fields(const RecordMap &records, const std::string &prefix) {
  RecordMap scene;
  for (auto it = records.lower_bound(prefix); it != records.end() && starts(it->first, prefix); ++it) {
    auto field = it->first.substr(prefix.size());
    if (field != "name") scene.emplace(std::move(field), it->second);
  }
  return scene;
}

bool validate_scene_writes(const std::string &id, const std::vector<const Change *> &changes,
                           const RecordMap &canonical, const RecordMap &next, const RecordMap &displayed,
                           const AccessPolicy &policy, const AccessSession &session) {
  const std::string prefix = "scenes/" + id + "/";
  auto records = scene_fields(next, prefix);
  auto shown = scene_fields(displayed, prefix);
  if (records.count("scene/opaque") || shown.count("scene/opaque")) return false;
  // The only mutations admitted by the caller replace 13 numeric tokens in
  // one existing transform. The candidate therefore retains the source graph.
  collab_scene::Ids ids, shown_ids;
  Scene candidate, view;
  std::string diagnostic;
  if (!collab_scene::apply_remote(records, ids, candidate, diagnostic) ||
      !collab_scene::apply_remote(shown, shown_ids, view, diagnostic)) return false;
  const auto source_parents = object_parents(candidate, ids), display_parents = object_parents(view, shown_ids);
  const auto access = object_access(candidate, ids, policy, session, id);
  for (const auto *change : changes) {
    const auto key = change->key.substr(prefix.size());
    records.at(key) = canonical.at(change->key);
    if (!writable_transform(policy, session, id, key.substr(transform_prefix.size()), source_parents,
                            display_parents, records, shown, access)) return false;
  }
  bool finite = true;
  candidate.for_each_ordered([&](GameObject &object, int) {
    for (float v : object.world_matrix().m) finite &= finite_bits(v);
  });
  return finite;
}
}  // namespace

std::string ReplicaProjection::head(const AccessPolicy &policy, const AccessSession &session) const {
  if (!available_ || !policy.current(session) || session.epoch != owner_.epoch || session.principal != owner_.principal ||
      session.role != owner_.role) return {};
  return head_;
}

const Revision *ReplicaProjection::find(const AccessPolicy &policy, const AccessSession &session,
                                        const std::string &id) const {
  if (head(policy, session).empty()) return nullptr;
  auto entry = revisions_.find(id);
  return entry == revisions_.end() ? nullptr : &entry->second;
}

bool ReplicaProjection::authorize_transforms(const AccessPolicy &policy, const AccessSession &session,
                                             const RecordMap &canonical, const std::string &expected_revision,
                                             const Edit &proposal, Edit &authorized, std::string &error) const {
  error = "Transform edit unavailable";
  if (expected_revision.empty() || expected_revision != head(policy, session) || canonical_snapshot_.empty() ||
      proposal.changes.empty() || proposal.changes.size() > 128) return false;
  const auto &served = revisions_.at(expected_revision).records;
  std::map<std::string, std::vector<const Change *>> by_scene;
  std::set<std::string> seen;
  for (const auto &change : proposal.changes) {
    const std::string &key = change.key;
    if (!change.before || !change.after || change.before->size() > 512 || change.after->size() > 512 ||
        change.before == change.after || !valid_record_key(key) || !starts(key, "scenes/")) return false;
    const auto end = key.find('/', 7);
    if (end == key.npos) return false;
    const auto scene = key.substr(7, end - 7), field = key.substr(end + 1);
    if (!collaboration_id(scene) || !starts(field, transform_prefix)) return false;
    const auto uuid = field.substr(transform_prefix.size());
    if (scene_access_path(scene, {uuid}).empty() || !seen.insert(key).second ||
        !served.count("access/transform/" + scene + "/" + uuid) || !native_transform(*change.after)) return false;
    auto actual = canonical.find(key), display = served.find(key);
    if (actual == canonical.end() || display == served.end() ||
        actual->second != *change.before || display->second != *change.before) return false;
    by_scene[scene].push_back(&change);
  }
  if (revision_id({}, canonical) != canonical_snapshot_) return false;
  RecordMap next = canonical;
  for (const auto &change : proposal.changes) next.at(change.key) = *change.after;
  if (!revision_fits(1, next)) return false;
  for (const auto &entry : by_scene)
    if (!validate_scene_writes(entry.first, entry.second, canonical, next, served, policy, session)) return false;
  if (!policy.current(session)) return false;
  authorized = proposal;
  error.clear();
  return true;
}

bool ReplicaProjection::update(const AccessPolicy &policy, const AccessSession &session, const RecordMap &canonical,
                               const ProjectionCodecs &codecs, std::string &error) {
  error = "Replica projection unavailable";
  const auto project = canonical.find("project/id");
  if (!policy.current(session)) return false;
  if (!project_.empty() && (owner_.principal != session.principal || owner_.role != session.role ||
                            owner_.epoch != session.epoch)) return false;
  // Failed refreshes must also close access to the previously served history.
  bool rebase = !available_ && !head_.empty();
  available_ = false;
  if (project == canonical.end() || !collaboration_id(project->second) ||
      (!project_.empty() && canonical_project_ != project->second)) return false;
  auto replica_id = project_.empty() ? new_collaboration_id() : project_;
  if (alias_secret_.empty()) alias_secret_ = new_collaboration_id();
  Revision next;
  if (!make_snapshot(canonical, policy, session, codecs, replica_id, alias_secret_, next.records) ||
      !policy.current(session)) return false;
  size_t bytes = 0;
  if (!revision_fits(1, next.records)) return false;
  for (const auto &entry : next.records) bytes += 128 + entry.first.size() + entry.second.size();
  const auto marker = next.records.lower_bound("access/transform/");
  canonical_snapshot_.clear();
  if (marker != next.records.end() && starts(marker->first, "access/transform/")) {
    canonical_snapshot_ = revision_id({}, canonical);
    if (canonical_snapshot_.empty()) return false;
  }

  if (!rebase && !head_.empty()) {
    const auto &previous = revisions_.at(head_).records;
    if (previous == next.records) { available_ = true; error.clear(); return true; }
    rebase = std::any_of(previous.begin(), previous.end(), [&](const auto &entry) {
      auto fresh = next.records.find(entry.first);
      if (fresh == next.records.end()) return true;
      if (fresh->second == entry.second) return false;
      // Only the native codec emits scenes/<32-hex-ID>/scene/transform/<UUID>.
      // Its value contains 13 finite numbers and no dependency or source ID.
      return !starts(entry.first, "scenes/") || entry.first.find("/scene/transform/") == std::string::npos;
    });
    if (!rebase) next.parents.push_back(head_);
  }
  if (rebase) {
    replica_id = new_collaboration_id();
    next.records["project/id"] = replica_id;
  }
  // Fresh identity also prevents a later snapshot from restoring a retired ID.
  // At the session history limit, the host must open a fresh connection.
  if (!rebase && (bytes_ + bytes > (256u << 20) || revisions_.size() >= 1024)) {
    error = "Reconnect to start a fresh filtered history";
    return false;
  }
  next.id = revision_id(next.parents, next.records);
  if (next.id.empty()) return false;
  if (rebase) { revisions_.clear(); bytes_ = 0; }
  const std::string tip = next.id;
  revisions_.emplace(tip, std::move(next));
  bytes_ += bytes;
  head_ = tip;
  project_ = replica_id;
  canonical_project_ = project->second;
  owner_ = session;
  available_ = true;
  error.clear();
  return true;
}
}  // namespace bl::collab
