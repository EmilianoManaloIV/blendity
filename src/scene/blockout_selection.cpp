// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_sections.h"
#include "blockout_selection.h"
#include "blockout_object.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace bl {
namespace {
using Objects = std::vector<GameObject *>;
using Set = std::unordered_set<GameObject *>;

std::string path(const GameObject *g) {
  if (!g) return "Missing selection";
  std::string name = g->name + " (#" + std::to_string(g->id) + ")";
  for (auto *p = g->parent; p; p = p->parent) name = p->name + " / " + name;
  return name;
}

void conflict(BlockoutSelection &out, GameObject *g, const std::string &why) {
  out.conflicts.push_back(path(g) + " - " + why);
  out.conflict_ids.push_back(g ? g->id : 0);
}

bool valid_frame(GameObject *g) {
  for (float x : g->world_matrix().m)
    if (!finite_bits(x)) return false;
  for (; g; g = g->parent)
    for (int k = 0; k < 3; ++k)
      if (!finite_bits(g->local().scale[k]) || g->local().scale[k] == 0) return false;
  return true;
}

struct Request {
  GameObject *root = nullptr;
  bool all = false;
  Objects selected;
  Set seen;
};

// A group selects its first editable descendants. Explicitly selecting one Blockout
// never implies selecting another Blockout under it.
void collect(GameObject *g, bool explicit_pick, bool whole, std::vector<Request> &requests,
             std::unordered_map<GameObject *, size_t> &index, Objects &order, BlockoutSelection &out) {
  if (g->get<BlockoutLeaf>() && g->parent && g->parent->get<BlockoutPiece>()) g = g->parent;
  if (!g->get<Blockout>() && !g->get<BlockoutPiece>()) {
    if ((g->components.empty() || g->get<BlockoutSection>()) && !g->children.empty()) {
      for (auto *child : g->children) collect(child, false, whole, requests, index, order, out);
    } else if (explicit_pick) {
      conflict(out, g, g->get<BlockoutBaked>() ? "Unbake this object first." :
               "Exclude this object or convert it to a Blockout first.");
    } else out.details.push_back("Excluded " + path(g));
    return;
  }
  auto *owner = g->get<Blockout>() ? g : blockout_of_piece(*g);
  if (!owner || owner->get<BlockoutBaked>() || owner->blockout_peer) {
    conflict(out, g, owner && owner->blockout_peer ? "Already linked to an editable mesh." :
             "Select an editable Blockout or one of its pieces.");
    return;
  }
  const auto *p = g->get<BlockoutPiece>();
  if (!owner->get<Blockout>()->enabled || !g->active_in_hierarchy() || (p && !p->enabled)) {
    if (explicit_pick) conflict(out, g, "Enable this object and its parents first.");
    else out.details.push_back("Inactive " + path(g));
    return;
  }
  if (!valid_frame(g)) return conflict(out, g, "Correct the zero or invalid transform first.");
  if (!index.count(owner)) {
    index.emplace(owner, requests.size());
    requests.emplace_back().root = owner;
  }
  Request &q = requests[index.at(owner)];
  if (whole || g == owner) q.all = true;
  if (q.seen.insert(g).second) {
    q.selected.push_back(g);
    order.push_back(g);
  }
}

bool cutter(const GameObject &g) {
  const auto &p = *g.get<BlockoutPiece>();
  return p.opening || (!p.is_room() && p.operation != 0);
}

AABB bounds(const GameObject &owner, const GameObject &g) {
  const auto &p = *g.get<BlockoutPiece>();
  Vec3 lo, hi;
  blockout_piece_bounds(p, lo, hi);
  if (p.opening) lo.y = p.sill, hi.y = p.head;
  auto box = AABB{lo, hi}.transformed(g.world_matrix());
  const float margin = std::max({p.wall, p.floor, p.ceiling, 0.f});
  if (p.is_room()) {
    const auto pad = AABB{Vec3(-margin), Vec3(margin)}.transformed(owner.world_matrix()).extent();
    box.min -= pad;
    box.max += pad;
  }
  return box;
}

bool uncertain(const GameObject &g) {
  const auto *p = g.get<BlockoutPiece>();
  if (p->shape == 7 || p->operation == 2 || p->blend > 0) return true;
  for (const auto &c : g.components) if (c->enabled && c->is_modifier()) return true;
  return false;
}

bool touches(const AABB &a, const AABB &b) {
  for (int k = 0; k < 3; ++k)
    if (a.max[k] + 1.e-5f < b.min[k] || b.max[k] + 1.e-5f < a.min[k]) return false;
  return true;
}

struct Cluster {
  Objects pieces;
  Set copies;
};
struct Plan {
  GameObject *root = nullptr;
  std::vector<Cluster> groups;
  bool reuse = false;
};

// A cutter can affect several hosts. Never detach an included cutter from another
// potential host silently. Intersections and modifier stacks require conservative bounds.
Plan analyze(const Request &q, bool dependencies, bool preserve, BlockoutSelection &out) {
  Plan result;
  result.root = q.root;
  std::vector<const GameObject *> members;
  blockout_piece_objects(*q.root, members);
  Objects parts;
  for (auto *g : members) {
    auto *piece = const_cast<GameObject *>(g);
    if (!valid_frame(piece)) conflict(out, piece, "Invalid piece transform.");
    parts.push_back(piece);
  }
  if (parts.empty()) {
    conflict(out, q.root, "No active pieces.");
    return result;
  }
  if (q.all) {
    out.details.push_back("Whole Blockout " + path(q.root));
    result.groups.push_back({std::move(parts), {}});
    result.reuse = true;
    return result;
  }
  Objects hosts, cuts;
  std::unordered_map<GameObject *, AABB> boxes;
  Set unknown;
  for (auto *g : parts) {
    (cutter(*g) ? cuts : hosts).push_back(g);
    if (uncertain(*g)) unknown.insert(g);
    else boxes.emplace(g, bounds(*q.root, *g));
  }
  auto related = [&](GameObject *a, GameObject *b) {
    return unknown.count(a) || unknown.count(b) || touches(boxes.at(a), boxes.at(b));
  };
  // Editable joins split the selected hosts, never the opening. Give each
  // new host its own handle, keeping the original with any remaining hosts.
  if (preserve && !dependencies) {
    std::unordered_map<GameObject *, size_t> indices;
    for (auto *g : q.selected) {
      if (cutter(*g)) continue;
      indices.emplace(g, result.groups.size());
      result.groups.emplace_back();
    }
    size_t moved = indices.size();
    for (auto *part : parts) {
      if (!cutter(*part)) {
        if (q.seen.count(part)) result.groups[indices.at(part)].pieces.push_back(part);
        continue;
      }
      bool retained = false;
      std::vector<size_t> affected;
      for (auto *host : hosts) {
        if (!related(host, part)) continue;
        if (q.seen.count(host)) affected.push_back(indices.at(host));
        else retained = true;
      }
      if (affected.empty()) {
        if (q.seen.count(part)) conflict(out, part, "Select the host or include dependencies.");
        continue;
      }
      if (!retained) ++moved;
      out.details.push_back((retained ? "Keep a copy of " : "Include opening ") + path(part));
      for (size_t i : affected) {
        auto &group = result.groups[i];
        group.pieces.push_back(part);
        if (retained) group.copies.insert(part);
        retained = true;
      }
    }
    result.reuse = moved == parts.size();
    if (!result.reuse && indices.size() == hosts.size())
      conflict(out, q.root, "Only cutters would remain. Select the whole Blockout.");
    return result;
  }
  Set excluded_cuts;
  std::unordered_map<GameObject *, size_t> membership;
  for (auto *selected : q.selected) {
    if (membership.count(selected)) continue;
    const auto index = result.groups.size();
    result.groups.emplace_back();
    Objects todo{selected};
    membership.emplace(selected, index);
    bool positive = false;
    while (!todo.empty()) {
      auto *part = todo.back();
      todo.pop_back();
      const bool cut = cutter(*part);
      positive |= !cut;
      for (auto *other : cut ? hosts : cuts) {
        if (membership.count(other)) continue;
        if (!related(part, other)) continue;
        if (!q.seen.count(other) && !dependencies) {
          if (cut) conflict(out, other, "Include dependencies to keep the opening made by " + path(part));
          else excluded_cuts.insert(other);
          continue;
        }
        if (!q.seen.count(other)) out.details.push_back("Include dependency " + path(other));
        membership.emplace(other, index);
        todo.push_back(other);
      }
    }
    if (!positive) conflict(out, selected, "This cutter needs a host. Include dependencies or convert its individual shape.");
  }
  for (auto *part : parts) {
    auto where = membership.find(part);
    if (where != membership.end()) result.groups[where->second].pieces.push_back(part);
  }
  for (auto *cut : cuts) {
    if (!excluded_cuts.count(cut)) continue;
    bool retained = std::any_of(hosts.begin(), hosts.end(), [&](auto *host) {
      return !membership.count(host) && related(host, cut);
    });
    if (retained) out.details.push_back("Opening may close without " + path(cut));
    else conflict(out, cut, "This cut would lose its host. Include dependencies to preserve it.");
  }
  result.reuse = membership.size() == parts.size();
  if (!result.reuse && std::all_of(hosts.begin(), hosts.end(), [&](auto *g) { return membership.count(g); }))
    conflict(out, q.root, "Only cutters would remain. Include dependencies or select the whole Blockout.");
  if (!result.reuse || result.groups.size() > 1)
    out.details.push_back("Rebuild " + path(q.root) + " after separating pieces. Check contacts and rebake lighting.");
  return result;
}

// Copy local frames, never decompose a world transform. Rotated children below a
// nonuniformly scaled ancestor may have shear which no single Transform can hold.
using Frames = std::unordered_map<GameObject *, GameObject *>;

GameObject *frame(Scene &scene, GameObject *source, Frames &frames) {
  auto found = frames.find(source);
  if (found != frames.end()) return found->second;
  auto *parent = frame(scene, source->parent, frames);
  auto *copy = scene.create(source->name + " (Transform)", parent);
  copy->set_local(source->local());
  if (auto *section = source->get<BlockoutSection>()) copy->add_component(section->clone());
  copy->active = source->active;
  frames.emplace(source, copy);
  return copy;
}

void lift(Scene &scene, GameObject *root) {
  auto *outer = blockout_of_piece(*root);
  if (!outer) return;
  while (auto *parent = blockout_of_piece(*outer)) outer = parent;
  Frames frames{{outer->parent, outer->parent}};
  scene.set_parent(root, frame(scene, root->parent, frames), -1, false);
}

GameObject *new_owner(Scene &scene, GameObject *root, const Objects &pieces) {
  auto *copy = scene.create(root->name + " / " + pieces.front()->name, root->parent);
  copy->set_local(root->local());
  auto *settings = static_cast<Blockout *>(copy->add_component(root->get<Blockout>()->clone()));
  settings->state = BlockoutState{};
  copy->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  if (auto *renderer = root->mesh_renderer()) {
    auto *r = static_cast<MeshRenderer *>(copy->add_component(renderer->clone()));
    r->mesh_maps.clear();
    r->mesh_maps_key.clear();
  } else copy->add<MeshRenderer>();
  return copy;
}

// Route each piece to its new owner in original hierarchy order. A node used by
// two branches remains on one side, with a transform-only frame on the other.
struct Routing {
  Scene &scene;
  GameObject *root;
  GameObject *remaining;
  BlockoutSelection &out;
  std::unordered_map<GameObject *, GameObject *> destinations;
  std::unordered_map<GameObject *, Frames> frames;

  GameObject *route(GameObject *node, GameObject *parent_side) {
    const auto it = destinations.find(node);
    if (it != destinations.end()) return it->second;
    if (node->get<BlockoutLeaf>() && node->parent->get<BlockoutPiece>()) return parent_side;
    // Keep grouping transforms in their original order. Rebuilding them at the
    // end of a reused owner could move cuts ahead of their hosts.
    if (node->get<BlockoutPiece>() || node->components.empty() || node->get<BlockoutSection>()) return root;
    return remaining;
  }

  void visit(GameObject *node, GameObject *parent_side) {
    auto *side = route(node, parent_side);
    const bool boundary = node->get<Blockout>() || node->get<BlockoutBaked>();
    if (side && side == remaining && boundary && destinations.count(root)) side = nullptr;
    // Move children first, while the original chain is intact for frame().
    if (!boundary) {
      const auto children = node->children;
      for (auto *child : children) visit(child, side);
    }
    if (side == parent_side) return;
    if (!side || (side == remaining && parent_side != root))
      out.details.push_back("Preserve " + path(node));
    auto &map = frames[side];
    if (map.empty()) {
      if (side) map.emplace(root, side);
      else map.emplace(root->parent, root->parent);
    }
    scene.set_parent(node, frame(scene, node->parent, map), -1, false);
  }
};

void check_hidden(GameObject *parent, BlockoutSelection &out) {
  for (auto *g : parent->children) {
    if (g->get<Blockout>() || g->get<BlockoutBaked>()) continue;
    auto *p = g->get<BlockoutPiece>();
    if (p && g->blockout_peer && (!p->enabled || !g->active_in_hierarchy()))
      conflict(out, g, "This linked source would be hidden separately from its mesh.");
    check_hidden(g, out);
  }
}

void check_links(const Plan &plan, bool hide, BlockoutSelection &out) {
  // Proxies resolve their mesh by immediate parent. A copied frame cannot replace it.
  if (hide && plan.reuse) {
    check_hidden(plan.root, out);
    if (plan.root->get<Light>() || plan.root->get<Camera>())
      conflict(out, plan.root, "Move the attached light or camera to a separate object first.");
  }
  for (const auto &group : plan.groups) {
    for (auto *piece : group.pieces) {
      if (piece->blockout_peer || piece->get<BlockoutPiece>()->mesh_object == "<Linked cutter>")
        conflict(out, piece, "Linked piece. Restore or unlink the source before separating it.");
      if (hide && (piece->get<Light>() || piece->get<Camera>()))
        conflict(out, piece, "Move the attached light or camera to a separate object first.");
    }
  }
}

// A cutter can own unrelated children and scripts. Copy only its evaluation
// inputs, in the same place in the ordered list of operations.
GameObject *copy_cut(Scene &scene, GameObject &source) {
  auto *copy = scene.create(source.name, source.parent);
  copy->set_local(source.local());
  for (const auto &c : source.components)
    if (c.get() == source.get<BlockoutPiece>() || c->is_modifier()) copy->add_component(c->clone());
  const auto &siblings = source.parent->children;
  int next = int(std::find(siblings.begin(), siblings.end(), &source) - siblings.begin()) + 1;
  scene.set_parent(copy, source.parent, next, false);
  return copy;
}

void normalize(Scene &scene, Plan &plan, bool hide, BlockoutSelection &out) {
  auto *owner = plan.root;
  // A reused root that will be hidden cannot keep unrelated children below it.
  auto *remaining = plan.reuse && hide ? nullptr : owner;
  Routing routes{scene, owner, remaining, out, {}, {}};
  if (plan.reuse) routes.destinations.emplace(owner, owner);
  else out.remaining.push_back(owner->id);
  for (size_t i = 0; i < plan.groups.size(); ++i) {
    auto &parts = plan.groups[i].pieces;
    for (auto *&piece : parts)
      if (plan.groups[i].copies.count(piece)) piece = copy_cut(scene, *piece);
    GameObject *dest = plan.reuse && !i ? owner : new_owner(scene, owner, parts);
    out.owners.push_back(dest->id);
    for (auto *part : parts) routes.destinations.emplace(part, dest);
  }
  const auto children = owner->children;
  for (auto *child : children) routes.visit(child, owner);
  for (const auto &group : plan.groups) {
    const auto &expected = group.pieces;
    auto *dest = routes.destinations.at(expected.front());
    std::vector<const GameObject *> actual;
    blockout_piece_objects(*dest, actual);
    if (!std::equal(expected.begin(), expected.end(), actual.begin(), actual.end()))
      conflict(out, dest, "This hierarchy would reorder the cuts. Move unrelated components to a separate branch.");
  }
}

}  // namespace

BlockoutSelection prepare_blockout_selection(Scene &scene, const std::vector<uint64_t> &selected,
                                            bool whole, bool include_dependencies, bool hide_sources,
                                            bool preserve_openings) {
  BlockoutSelection result;
  std::vector<Request> requests;
  Objects order;
  std::unordered_map<GameObject *, size_t> index;
  for (const auto id : selected) {
    auto *object = scene.find(id);
    if (object) collect(object, true, whole, requests, index, order, result);
    else conflict(result, nullptr, "Object #" + std::to_string(id) + " no longer exists.");
  }
  if (requests.empty() && result.conflicts.empty())
    conflict(result, nullptr, "Select a Blockout or an editable piece.");
  std::vector<Plan> plans;
  for (const auto &request : requests) {
    if (!request.all)
      for (auto *part : request.selected) result.details.push_back("Selected " + path(part));
    plans.push_back(analyze(request, include_dependencies, preserve_openings, result));
  }
  for (const auto &plan : plans) check_links(plan, hide_sources, result);
  if (!result.conflicts.empty()) return result;
  for (const auto &plan : plans) lift(scene, plan.root);
  for (auto &plan : plans) normalize(scene, plan, hide_sources, result);
  // An interleaved A1, B1, A2 selection must not be reordered by owner.
  std::unordered_set<uint64_t> pending(result.owners.begin(), result.owners.end());
  result.owners.clear();
  for (auto *pick : order) {
    auto *root = pick->get<Blockout>() ? pick : blockout_of_piece(*pick);
    if (root && pending.erase(root->id)) result.owners.push_back(root->id);
  }
  if (!pending.empty()) conflict(result, scene.find(*pending.begin()), "Could not resolve the selected pieces.");
  return result;
}

}  // namespace bl
