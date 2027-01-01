// SPDX-License-Identifier: GPL-2.0-or-later
#include "git_dependencies.h"

#include "colliders.h"
#include "scene.h"

#include <map>
#include <set>
#include <utility>

namespace bl::git_dependencies {
namespace {
using scene_git_diff::Kind;
using Key = std::pair<uint64_t, std::string>;
using Row = const Change *;

// Record both sides. A split loses the shared pointer in the saved scene, and a
// join has no shared pointer in the index. Serialized datablock numbers are local.
struct Resources : Reflector {
  Row owner = nullptr;
  std::map<Row, std::vector<const void *>> bindings;
  std::map<const void *, std::vector<Row>> users;
  std::set<const void *> materials;

  bool all_fields() const override { return true; }
  bool serializing() const override { return true; }
  void field(const char *, float &, float, float, float) override {}
  void field(const char *, int &, int, int) override {}
  void field(const char *, bool &) override {}
  void field(const char *, Vec3 &) override {}
  void color(const char *, Vec3 &) override {}
  void enumeration(const char *, int &, const char *const *, int) override {}
  void text(const char *, std::string &) override {}

  void bind(const void *resource) {
    if (!resource) return;
    bindings[owner].push_back(resource);
    users[resource].push_back(owner);
  }
  void mesh(const char *, MeshPtr &m) override { bind(m.get()); }
  void point_cloud(const char *, PointCloudPtr &p) override { bind(p.get()); }
  void material_list(const char *, std::vector<MaterialPtr> &list) override {
    for (auto &m : list) {
      if (m) materials.insert(m.get());
      bind(m.get());
    }
  }
};

struct Selection {
  std::map<Key, Row> changes;
  std::set<Row> seen;
  std::vector<Row> queue;
  std::set<uint64_t> ancestors;
  Resources resources;
  Review result;

  Row lookup(uint64_t id, const std::string &part) const {
    auto it = changes.find({id, part});
    return it == changes.end() ? nullptr : it->second;
  }

  void collect(Scene &scene) {
    scene.for_each([&](GameObject &go) {
      Row header = lookup(go.id, "");
      for (auto &component : go.components) {
        resources.owner = header && header->kind != Kind::Modified ? header : lookup(go.id, component->type_name());
        if (resources.owner) component->reflect(resources);
      }
    });
  }

  void require(Row row, const char *reason) {
    if (!row || !seen.insert(row).second) return;
    queue.push_back(row);
    result.required.push_back({*row, reason});
  }

  void shared(Row row) {
    for (auto resource : resources.bindings[row]) {
      auto &users = resources.users.at(resource);
      const char *reason = resources.materials.count(resource)
          ? "These components share a material." : "These components share geometry.";
      for (Row user : users) require(user, reason);
      users.clear();  // Visit each group once, even for thousands of instances.
    }
  }

  void hierarchy(GameObject &go) {
    require(lookup(go.id, ""), "Object metadata sets the name, active state and parent.");
    for (auto *p = go.parent; p && ancestors.insert(p->id).second; p = p->parent) {
      require(lookup(p->id, ""), "This parent defines the selected object's hierarchy.");
      require(lookup(p->id, "$transform"), "The parent transform affects world placement.");
    }
  }

  void geometry(GameObject &go, const std::string &part) {
    auto *filter = go.get<MeshFilter>();
    auto *collider = go.get<ColliderComponent>();
    if (part == MeshFilter::kName)
      require(lookup(go.id, MeshRenderer::kName), "Mesh faces use the renderer's material slots.");
    if (part == MeshRenderer::kName)
      require(lookup(go.id, MeshFilter::kName), "The mesh defines which material slots are used.");
    if (part == MeshFilter::kName && (!filter || !filter->mesh))
      require(lookup(go.id, ColliderComponent::kName), "Review the collider when removing its geometry.");
    if (!collider || (!part.empty() && part != ColliderComponent::kName && part != MeshFilter::kName)) return;
    if (collider->shape != int(ColliderShape::Mesh) && collider->shape != int(ColliderShape::Convex)) return;
    if (!filter || !filter->mesh) {
      result.error = "The collider on " + go.name + " needs a mesh.";
      return;
    }
    require(lookup(go.id, MeshFilter::kName), "The collider uses this object's geometry.");
  }

  void visit(Row row, Scene &before, Scene &after) {
    const auto id = row->object_id;
    const auto &part = row->component;
    if (row->kind == Kind::Removed && before.active_camera == id && (part.empty() || part == Camera::kName)) {
      result.error = "Removing the active camera requires whole-file staging.";
      return;
    }
    if (auto *go = after.find(id)) {
      hierarchy(*go);
      geometry(*go, part);
    } else {
      // A removed parent's children must also be removed or explicitly reparented.
      for (auto *child : before.find(id)->children)
        require(lookup(child->id, ""), "This child loses its parent and must move or be removed.");
    }
    shared(row);
  }
};
}  // namespace

Review review(const std::string &index, const std::string &saved, const std::vector<Change> &selected) {
  if (selected.empty()) return {"Select at least one scene change.", {}};
  const auto diff = scene_git_diff::compare(index, index, saved);
  if (!diff.error.empty()) return {diff.error, {}};
  Selection state;
  for (const auto &row : diff.unstaged) state.changes.emplace(Key{row.object_id, row.component}, &row);
  for (const auto &item : selected) {
    if (!item.object_id) return {"Stage scene settings and order as a whole file.", {}};
    Row row = state.lookup(item.object_id, item.component);
    if (!row || row->kind != item.kind || row->before_name != item.before_name || row->after_name != item.after_name)
      return {"The scene selection has changed. Refresh and select again.", {}};
    if (!state.seen.insert(row).second) return {"Select each change only once.", {}};
    state.queue.push_back(row);
  }

  Scene before, after;
  std::string error;
  if (!load_scene_text(index, before, error) || !load_scene_text(saved, after, error))
    return {error.empty() ? "Cannot read scene dependencies." : error, {}};
  state.collect(before);
  state.collect(after);
  for (size_t i = 0; i < state.queue.size(); ++i) {
    state.visit(state.queue[i], before, after);
    if (!state.result.error.empty()) return {state.result.error, {}};
  }
  return std::move(state.result);
}

}  // namespace bl::git_dependencies
