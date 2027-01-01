// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_intersections.h"
#include "blockout_compound.h"
#include "blockout_object.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <map>

namespace bl {
namespace {

using Wall = BlockoutIntersection;
using Choice = BlockoutJoinChoice;

bool dimension(float x) {
  return finite_bits(x) && x >= kBlockoutMinSize && x <= kBlockoutMaxSize;
}

bool translated(const GameObject &g) {
  const Mat4 &m = g.world_matrix();
  for (int i = 0; i < 3; ++i) {
    if (!finite_bits(m.at(i, 3))) return false;
    for (int j = 0; j < 3; ++j)
      if (m.at(i, j) != (i == j ? 1.f : 0.f)) return false;
  }
  for (const auto &c : g.components)
    if (c->enabled && c->is_modifier()) return false;
  return true;
}

// Snapshot active parts once. No scene objects or component pointers cross threads.
struct Part {
  uint64_t owner, id;
  Vec3 lo, hi;
  AABB shell;
  float wall;
  bool room, supported, blocks_all;
  std::array<std::string, 6> paint;

  bool operator==(const Part &b) const {
    return owner == b.owner && id == b.id && lo == b.lo && hi == b.hi &&
           shell.min == b.shell.min && shell.max == b.shell.max && wall == b.wall &&
           room == b.room && supported == b.supported && blocks_all == b.blocks_all && paint == b.paint;
  }
};

bool overlaps(const AABB &a, const AABB &b) {
  for (int i = 0; i < 3; ++i)
    if (a.max[i] + 0.00001f < b.min[i] || b.max[i] + 0.00001f < a.min[i]) return false;
  return true;
}

Part capture(const GameObject &owner, const GameObject &g, bool aligned) {
  const auto &p = *g.get<BlockoutPiece>();
  Part part{};
  part.owner = owner.id;
  part.id = g.id;
  part.room = p.is_room();
  part.wall = part.room ? p.wall : 0;
  part.blocks_all = !translated(g) || p.shape != 0 || p.is_preset() || p.operation == 2;
  part.supported = aligned && !part.blocks_all && !p.operation && dimension(p.wall);
  if (!part.room && part.blocks_all) {
    part.shell = {Vec3(0), Vec3(0)};  // Opaque obstruction. Avoid reading an entire source mesh.
    return part;
  }
  Vec3 lo, hi;
  blockout_piece_bounds(p, lo, hi);
  if (p.opening) {
    lo.y = p.sill;
    hi.y = p.head;
  }
  const auto bounds = AABB{lo, hi}.transformed(g.world_matrix());
  part.lo = bounds.min;
  part.hi = bounds.max;
  part.shell = bounds;
  if (!part.room) return part;
  // Thickness is measured in owner space, independent of the piece scale.
  const float pad = std::max({p.wall, p.floor, p.ceiling, 0.f});
  const auto growth = AABB{Vec3(-pad), Vec3(pad)}.transformed(owner.world_matrix());
  part.shell.min -= growth.extent();
  part.shell.max += growth.extent();
  const auto &material = p.material[kClassWalls];
  for (int side : {0, 1, 4, 5}) {
    const auto *face = p.face_surface(side);
    part.paint[side] = material.empty() ? owner.get<Blockout>()->material[kClassWalls] : material;
    if (face && !face->material.empty()) part.paint[side] = face->material;
  }
  return part;
}

bool obstructed(const std::vector<Part> &parts, const Part &room, const Wall &w) {
  AABB cut;
  const int n = w.axis, t = 2 - n;
  const float reach = std::max(w.depth, room.wall);
  cut.min[n] = w.plane - reach;
  cut.max[n] = w.plane + reach;
  cut.min[t] = w.across - w.span * 0.5f;
  cut.max[t] = w.across + w.span * 0.5f;
  cut.min.y = w.bottom;
  cut.max.y = w.bottom + w.clearance;
  for (const auto &part : parts) {
    if (part.owner != room.owner || part.id == room.id) continue;
    if (part.blocks_all || overlaps(part.shell, cut)) return true;
  }
  return false;
}

void contact(const std::vector<Part> &parts, const Part &a, const Part &b, std::vector<Wall> &out) {
  Wall w;
  w.first = a.id;
  w.second = b.id;
  if (!a.supported || !b.supported) {
    w.warning = "Check the transformed or non-box rooms manually.";
    out.push_back(w);
    return;
  }
  w.bottom = std::max(a.lo.y, b.lo.y);
  w.clearance = std::min(a.hi.y, b.hi.y) - w.bottom;
  if (w.clearance <= 0) return;
  const float reach = a.wall + b.wall;
  for (int n : {0, 2}) {
    const int t = 2 - n;
    const float gap = b.lo[n] - a.hi[n];
    const float left = std::max(a.lo[t], b.lo[t]), right = std::min(a.hi[t], b.hi[t]);
    if (gap < -0.00001f || gap > reach + 0.00001f || right <= left) continue;
    w.axis = n;
    w.plane = a.hi[n] + gap * 0.5f;
    w.across = left + (right - left) * 0.5f;
    w.span = right - left;
    w.depth = std::max(gap, std::min(a.wall, b.wall));
    w.first_wall = a.wall;
    w.second_wall = b.wall;
    w.gap = gap;
    w.first_material = w.source_first = a.paint[2 * n + 1];
    w.second_material = w.source_second = b.paint[2 * n];
    if (!dimension(w.span) || !dimension(w.clearance) || !dimension(w.depth) ||
        obstructed(parts, a, w) || obstructed(parts, b, w))
      w.warning = "Another piece or a narrow contact needs manual review.";
    out.push_back(w);
    return;
  }
  if (a.hi.x > b.lo.x && b.hi.x > a.lo.x && a.hi.z > b.lo.z && b.hi.z > a.lo.z) {
    w.warning = "Room interiors overlap. Check the partition manually.";
    out.push_back(w);
  }
}

bool valid_choice(const Wall &w, const Wall &now) {
  if (w.first != now.first || w.second != now.second || w.axis != now.axis ||
      w.plane != now.plane || w.across != now.across || w.bottom != now.bottom ||
      w.span != now.span || w.clearance != now.clearance || w.depth != now.depth ||
      w.source_first != now.source_first || w.source_second != now.source_second ||
      w.first_wall != now.first_wall || w.second_wall != now.second_wall || w.gap != now.gap ||
      w.warning != now.warning) return false;
  if (w.choice == Choice::Keep) return true;
  if (!now.warning.empty()) return false;
  if (w.choice == Choice::Remove || w.choice == Choice::Consolidate) return true;
  if (w.choice != Choice::Doorway && w.choice != Choice::Arch) return false;
  return dimension(w.width) && dimension(w.head) && finite_bits(w.offset) &&
         w.width + 2 * std::fabs(w.offset) <= w.span && w.head <= w.clearance &&
         (w.choice != Choice::Arch || (dimension(w.rise) && w.rise < w.head));
}

Vec3 position(const Wall &w, float y, float offset) {
  Vec3 p(0, w.bottom + y, 0);
  p[w.axis] = w.plane;
  p[2 - w.axis] = w.across + offset;
  return p;
}

void cut(Scene &scene, const Wall &w, uint64_t id) {
  auto *room = scene.find(id);
  auto *owner = blockout_of_piece(*room);
  const bool door = w.choice == Choice::Doorway, arch = w.choice == Choice::Arch;
  auto *g = scene.create(door ? "Doorway" : arch ? "Archway" : "Open wall", owner);
  auto *p = g->add<BlockoutPiece>();
  p->operation = int(blockout::Op::Subtract);
  // Extend through the entire shell even when both rooms' air faces coincide.
  const auto *shell = room->get<BlockoutPiece>();
  const float depth = std::min(kBlockoutMaxSize, shell->wall + 0.002f);  // avoid coplanar slivers
  Vec3 center = position(w, door || arch ? 0 : w.clearance * 0.5f, door || arch ? w.offset : 0);
  center[w.axis] = room->world_position()[w.axis] +
                   (id == w.first ? 0.5f : -0.5f) * (shell->size[w.axis] + shell->wall);
  const Quat turn = Quat::euler({0, w.axis == 0 ? 90.f : 0.f, 0});
  g->set_world_position(center);
  g->set_local_rotation(turn);
  if (door) {
    p->opening = 1;
    p->width = w.width;
    p->head = w.head;
    p->depth = depth;
  } else if (arch) {
    // Same extrusion frame as the styled door hole, without a frame or leaf.
    g->set_local_rotation(turn * Quat::euler({90, 0, 0}));
    p->shape = int(blockout::Shape::Outline);
    p->height = depth;
    const float half = w.width * 0.5f;
    p->outline = {{-half, 0}, {half, 0}};
    for (int i = 0; i <= 16; ++i) {
      const float angle = 3.14159265f * i / 16;
      p->outline.emplace_back(half * std::cos(angle), -w.head + w.rise * (1 - std::sin(angle)));
    }
  } else {
    p->size = {w.span, w.clearance, depth};
  }
}

void partition(Scene &scene, GameObject *group, const Wall &w) {
  auto *root = scene.create("Partition", group);
  root->add<Blockout>();
  root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  root->add<MeshRenderer>()->contribute_gi = true;
  auto *g = scene.create("Shared wall", root);
  auto *p = g->add<BlockoutPiece>();
  g->set_world_position(position(w, w.clearance * 0.5f, 0));
  p->size[w.axis] = w.depth;
  p->size[2 - w.axis] = w.span;
  p->size.y = w.clearance;
  p->set_face_surface(2 * w.axis, w.first_material, 0);
  p->set_face_surface(2 * w.axis + 1, w.second_material, 0);
}

}  // namespace

struct BlockoutJoinInput {
  std::vector<Part> parts;
};

bool blockout_preview_capture(const Scene &scene, const std::vector<uint64_t> &selected,
                              BlockoutJoinPreview &preview, std::string &error) {
  if (selected.size() > 2048) {
    preview = {};
    error = "Select at most 2048 objects for Smart Combine.";
    return false;
  }
  const auto ids = selected;
  preview = {};
  std::vector<GameObject *> owners;
  if (!blockout_combine_selection(scene, ids, owners, error)) return false;
  BlockoutJoinPreview plan;
  plan.selected = ids;
  auto input = std::make_shared<BlockoutJoinInput>();
  for (auto *owner : owners) {
    plan.owners.push_back(owner->id);
    plan.parents.push_back(owner->parent ? owner->parent->id : 0);
    bool aligned = translated(*owner), found = false;
    for (auto *p = owner->parent; aligned && p; p = p->parent) aligned = translated(*p);
    std::vector<const GameObject *> parts;
    blockout_piece_objects(*owner, parts);
    if (input->parts.size() + parts.size() > 2048) {
      error = "Smart Combine supports up to 2048 active pieces. Select fewer rooms.";
      return false;
    }
    for (const auto *g : parts) {
      const auto &p = *g->get<BlockoutPiece>();
      if (p.is_room() && (!dimension(p.size.x) || !dimension(p.size.y) || !dimension(p.size.z))) {
        error = "Check room size before combining.";
        return false;
      }
      input->parts.push_back(capture(*owner, *g, aligned));
      const auto &part = input->parts.back();
      found |= part.room;
      for (int axis = 0; axis < 3; ++axis) {
        if (finite_bits(part.shell.min[axis]) && finite_bits(part.shell.max[axis]) &&
            part.shell.min[axis] <= part.shell.max[axis]) continue;
        error = "Check the position and size of each piece.";
        return false;
      }
    }
    if (!found || !owner->active_in_hierarchy() || !owner->get<Blockout>()->enabled) {
      error = "Smart Combine needs active rooms in every selected Blockout.";
      return false;
    }
  }
  plan.input = std::move(input);
  preview = std::move(plan);
  return true;
}

static void mark_conflicts(std::vector<Wall> &walls) {
  // Index before making any marks so chains of overlapping claims are all flagged.
  std::map<std::pair<uint64_t, int>, std::vector<Wall *>> sides;
  for (auto &w : walls) {
    if (!w.warning.empty()) continue;
    sides[{w.first, 2 * w.axis + 1}].push_back(&w);
    sides[{w.second, 2 * w.axis}].push_back(&w);
  }
  for (const auto &side : sides) {
    const auto &rows = side.second;
    for (size_t i = 0; i < rows.size(); ++i) {
      auto &a = *rows[i];
      for (size_t j = 0; j < i; ++j) {
        auto &b = *rows[j];
        if (std::fabs(a.across - b.across) * 2 >= a.span + b.span ||
            a.bottom >= b.bottom + b.clearance || b.bottom >= a.bottom + a.clearance) continue;
        a.warning = b.warning = "Multiple rooms claim the same wall.";
      }
    }
  }
}

bool blockout_preview_build(BlockoutJoinPreview &plan, std::string &error) {
  plan.original.reset();
  plan.walls.clear();
  if (!plan.input) {
    error = "Capture a Smart Combine selection first.";
    return false;
  }
  const auto &parts = plan.input->parts;
  for (size_t i = 0; i < parts.size(); ++i) {
    const auto &a = parts[i];
    if (!a.room) continue;
    for (size_t j = i + 1; j < parts.size(); ++j) {
      const auto &b = parts[j];
      if (!b.room || a.owner == b.owner || !overlaps(a.shell, b.shell)) continue;
      if (a.supported && b.supported && (b.hi.x <= a.lo.x + 0.00001f || b.hi.z <= a.lo.z + 0.00001f))
        contact(parts, b, a, plan.walls);
      else
        contact(parts, a, b, plan.walls);
      if (plan.walls.size() > 256) {
        plan.walls.clear();
        error = "More than 256 shared walls. Select fewer rooms to preview all contacts.";
        return false;
      }
    }
  }
  if (plan.walls.empty()) {
    error = "No shared room walls found. Use Compound to group separate rooms.";
    return false;
  }
  mark_conflicts(plan.walls);
  plan.original = std::make_shared<const std::vector<Wall>>(plan.walls);
  return true;
}

bool blockout_preview_intersections(const Scene &scene, const std::vector<uint64_t> &ids,
                                    BlockoutJoinPreview &plan, std::string &error) {
  return blockout_preview_capture(scene, ids, plan, error) && blockout_preview_build(plan, error);
}

bool blockout_preview_current(const Scene &scene, const BlockoutJoinPreview &preview, std::string &error) {
  BlockoutJoinPreview now;
  if (!blockout_preview_capture(scene, preview.selected, now, error)) return false;
  if (!preview.input || !preview.original || preview.owners != now.owners ||
      preview.parents != now.parents || preview.input->parts != now.input->parts ||
      preview.walls.size() != preview.original->size() ||
      !std::equal(preview.walls.begin(), preview.walls.end(), preview.original->begin(), valid_choice)) {
    error = "Check the current walls and opening dimensions in a fresh preview.";
    return false;
  }
  return true;
}

GameObject *blockout_smart_combine(Scene &scene, const BlockoutJoinPreview &preview, std::string &error) {
  if (!blockout_preview_current(scene, preview, error)) return nullptr;
  auto *group = blockout_compound(scene, preview.selected, "Smart Combine", error);
  if (!group) return nullptr;
  for (const auto &w : preview.walls) {
    if (w.choice == Choice::Keep) continue;
    cut(scene, w, w.first);
    cut(scene, w, w.second);
    if (w.choice == Choice::Consolidate) partition(scene, group, w);
  }
  return group;
}

}  // namespace bl
