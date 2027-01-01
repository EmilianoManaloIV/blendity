// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_compound.h"
#include "blockout_object.h"

#include <unordered_map>
#include <unordered_set>

namespace bl {
namespace {

bool valid_frame(const Mat4 &frame) {
  for (float v : frame.m) if (!finite_bits(v)) return false;
  const Vec3 x = frame.column(0), y = frame.column(1), z = frame.column(2);
  const float det = dot(x, cross(y, z));
  if (!finite_bits(det) || det == 0) return false;
  const Mat4 inverse = frame.inverse();
  for (float v : inverse.m) if (!finite_bits(v)) return false;
  // Mat4::inverse returns identity for a singular matrix.
  const Mat4 check = inverse * frame;
  for (int i = 0; i < 3; ++i)
    if (!(length(check.column(i) - Mat4::identity().column(i)) < .001f)) return false;
  return true;
}

// Include inactive pieces too. Moving a partly selected owner would move them silently.
bool whole_parts(GameObject &owner, const std::unordered_set<uint64_t> &ids) {
  std::vector<GameObject *> pending = owner.children;
  while (!pending.empty()) {
    GameObject *part = pending.back();
    pending.pop_back();
    if (part->get<Blockout>() || part->get<BlockoutBaked>()) return false;
    if (!ids.count(owner.id) && part->get<BlockoutPiece>() && !ids.count(part->id)) return false;
    pending.insert(pending.end(), part->children.begin(), part->children.end());
  }
  return true;
}

}  // namespace

bool blockout_combine_selection(const Scene &scene, const std::vector<uint64_t> &selected,
                                std::vector<GameObject *> &owners, std::string &error) {
  owners.clear();
  error.clear();
  std::unordered_set<uint64_t> ids(selected.begin(), selected.end());
  std::unordered_set<GameObject *> seen;
  std::vector<GameObject *> roots;
  for (uint64_t id : selected) {
    GameObject *g = scene.find(id);
    GameObject *root = g && g->get<BlockoutPiece>() ? blockout_of_piece(*g) : g;
    if (!root || !root->get<Blockout>() || root->get<BlockoutBaked>() || blockout_of_piece(*root)) {
      error = "Select editable, unnested Blockouts.";
      return false;
    }
    if (!seen.insert(root).second) continue;
    if (!whole_parts(*root, ids)) {
      error = "Select whole Blockouts without nested Blockouts.";
      return false;
    }
    roots.push_back(root);
  }
  if (roots.size() < 2) {
    error = "Select at least two different Blockouts.";
    return false;
  }
  owners.swap(roots);
  return true;
}

GameObject *blockout_compound(Scene &scene, const std::vector<uint64_t> &selected,
                              const std::string &name, std::string &error) {
  std::vector<GameObject *> roots;
  if (!blockout_combine_selection(scene, selected, roots, error)) return nullptr;

  GameObject *common = roots.front()->parent;
  for (GameObject *root : roots) {
    if (!valid_frame(root->world_matrix())) {
      error = root->name + " has an invalid transform. Fix its scale and position before joining.";
      return nullptr;
    }
    std::unordered_set<GameObject *> ancestors;
    for (GameObject *p = root->parent; p; p = p->parent) ancestors.insert(p);
    while (common && !ancestors.count(common)) common = common->parent;
  }
  if (common && !valid_frame(common->world_matrix())) {
    error = "The common parent has an invalid transform.";
    return nullptr;
  }

  // Keep the original local transforms. Decomposing a world matrix can lose shear when
  // a rotated room sits below an unevenly scaled floor. Share each missing frame once.
  GameObject *group = scene.create(name, common);
  std::unordered_map<GameObject *, GameObject *> frames{{common, group}};
  for (GameObject *root : roots) {
    std::vector<GameObject *> path;
    GameObject *p = root->parent;
    for (; !frames.count(p); p = p->parent) path.push_back(p);
    GameObject *at = frames.at(p);
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
      GameObject *source = *it;
      at = scene.create(source->name + " (Transform)", at);
      at->set_local(source->local());
      at->active = source->active;
      frames.emplace(source, at);
    }
    scene.set_parent(root, at, -1, false);
  }
  return group;
}

}  // namespace bl
