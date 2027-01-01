// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_sections.h"
#include "blockout_compound.h"
#include "blockout_extract.h"
#include "colliders.h"
#include "material.h"
#include "../core/hash.h"
#include <sstream>
#include "blockout_piece_stack.h"
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace bl {

void BlockoutSection::reflect(Reflector &r) {
  // The scene resource collector walks mesh and material fields before writing
  // the component table. It does not request UI-hidden scalar fields.
  if (!r.inspector()) {
    r.mesh("Evaluated Surface", original);
    r.material_list("Surface Slots", materials);
  }
  if (r.all_fields()) {
    r.text("Section Key", key);
    r.text("Surface Inputs", input_key);
    r.text("Surface Origins", origins);
  }
  r.field("Cell", cell, 0.01f, 0.01f, 10.f);
  r.enumeration("Method", method, kBlockoutMethodNames, 3);
  r.enumeration("Detail", detail, kBlockoutBlendDetailNames, 3);
}

blockout::Settings BlockoutSection::settings() const {
  blockout::Settings st;
  st.cell = finite_bits(cell) ? std::clamp(cell, 0.01f, 10.f) : 0.1f;
  st.path = blockout::Path(std::clamp(method, 0, 2));
  st.blend_detail = std::clamp(detail, 0, 2);
  return st;
}

namespace {
const GameObject *anchor(const GameObject &g) {
  for (auto *p = g.parent; p && !p->get<Blockout>(); p = p->parent)
    if (p->get<BlockoutSection>()) return p;
  return nullptr;
}

AABB bounds_of(const GameObject &g) {
  const auto &bp = *g.get<BlockoutPiece>();
  Vec3 lo, hi;
  blockout_piece_bounds(bp, lo, hi);
  if (bp.opening) lo.y = bp.sill, hi.y = bp.head;
  AABB box = AABB{lo, hi}.transformed(g.world_matrix());
  if (bp.is_room()) {
    const auto *a = anchor(g);
    if (!a) a = blockout_of_piece(g);
    const float pad = std::max({bp.wall, bp.floor, bp.ceiling, 0.f});
    auto margin = AABB{Vec3(-pad), Vec3(pad)}.transformed(a->world_matrix()).extent();
    box.min -= margin;
    box.max += margin;
  }
  return box;
}

bool intersects(const AABB &a, const AABB &b) {
  for (int i = 0; i < 3; ++i)
    if (a.max[i] + 1e-5f < b.min[i] || b.max[i] + 1e-5f < a.min[i]) return false;
  return true;
}

bool scoped_cut(const BlockoutPiece &p) {
  return p.opening || (!p.is_room() && !p.is_preset() && p.operation != 0);
}

// Freeze inherited surface slots before their original owner becomes a section.
// The piece's own settings still take precedence, including per-face overrides.
void preserve_inheritance(GameObject &g, const Blockout &owner) {
  if (auto *piece = g.get<BlockoutPiece>()) {
    for (int k = 0; k < kBlockoutClasses; ++k) {
      if (piece->material[k].empty()) piece->material[k] = owner.material[k];
      if (piece->texture_scale <= 0 && piece->class_scale[k] <= 0)
        piece->class_scale[k] = owner.class_scale[k];
    }
    if (piece->texture_scale <= 0 && owner.safe_texture_scale() != 1.f)
      piece->texture_scale = owner.safe_texture_scale();
  }
  for (auto *child : g.children)
    if (!child->get<Blockout>()) preserve_inheritance(*child, owner);
}

}  // namespace

Mat4 blockout_section_matrix(const GameObject &piece, const GameObject &owner) {
  auto *section = anchor(piece);
  return blockout_piece_matrix(piece, section ? *section : owner);
}

std::vector<CutTarget> blockout_cut_targets(const GameObject &piece) {
  std::vector<CutTarget> targets;
  auto *root = blockout_of_piece(piece);
  auto *bp = piece.get<BlockoutPiece>();
  if (!root || !bp || !scoped_cut(*bp)) return targets;
  std::vector<const GameObject *> parts;
  blockout_piece_objects(*root, parts);
  std::unordered_map<const GameObject *, size_t> visited;
  auto *current = anchor(piece);
  std::vector<AABB> cutters;
  if (bp->opening) {
    Vec3 lo, hi;
    blockout_piece_bounds(*bp, lo, hi);
    lo.y = bp->sill;
    hi.y = bp->head;
    // Test each placement separately. An array must not select a wall in
    // the empty space between the first and last door.
    for (const auto &frame : blockout_opening_frames(piece, piece.world_matrix()))
      cutters.push_back(AABB{lo, hi}.transformed(frame));
  } else cutters.push_back(bounds_of(piece));
  bool any = false;
  for (auto *part : parts) {
    if (scoped_cut(*part->get<BlockoutPiece>())) continue;
    auto *a = anchor(*part);
    any |= a != nullptr;
    auto where = visited.emplace(a, targets.size());
    if (where.second) {
      auto key = a ? a->get<BlockoutSection>()->key : "0";
      targets.push_back({key, a ? a->name : root->name, false, current == a});
    }
    auto &target = targets[where.first->second];
    if (target.touching) continue;
    const AABB host = bounds_of(*part);
    target.touching = std::any_of(cutters.begin(), cutters.end(), [&](const AABB &box) {
      return intersects(box, host);
    });
  }
  if (!any) targets.clear();
  return targets;
}

bool blockout_scope_contains(const std::string &scope, const std::string &key) {
  return scope == "*" || ("," + scope + ",").find("," + key + ",") != std::string::npos;
}

// A copied building may contain the same local section keys as its original.
// Rebase those keys before bringing the two into the same owner. Freeze existing
// cuts to the sections they affected before the new neighbours were introduced.
static bool remap_sections(GameObject &owner, std::string &error) {
  std::unordered_map<std::string, std::string> keys{{"0", std::to_string(owner.id)}};
  std::vector<GameObject *> todo = owner.children, anchors, cuts;
  while (!todo.empty()) {
    auto *g = todo.back();
    todo.pop_back();
    if (g->get<Blockout>() || g->get<BlockoutBaked>()) continue;
    if (auto *marker = g->get<BlockoutSection>()) {
      if (marker->key.empty() || !keys.emplace(marker->key, std::to_string(g->id)).second) {
        error = "Ambiguous section in " + g->name + ". Use Compound to preserve its existing cuts.";
        return false;
      }
      anchors.push_back(g);
    }
    if (auto *p = g->get<BlockoutPiece>(); p && scoped_cut(*p)) cuts.push_back(g);
    todo.insert(todo.end(), g->children.begin(), g->children.end());
  }
  if (anchors.empty()) return true;
  for (auto *cut : cuts) {
    auto &scope = cut->get<BlockoutPiece>()->cut_sections;
    if (scope.empty() && anchor(*cut)) continue;
    std::string next;
    for (const auto &target : blockout_cut_targets(*cut)) {
      const bool selected = scope.empty() || scope == "auto" ? target.touching : blockout_scope_contains(scope, target.key);
      if (selected) next += (next.empty() ? "" : ",") + keys.at(target.key);
    }
    scope = next.empty() ? "-" : next;
  }
  for (auto *g : anchors) g->get<BlockoutSection>()->key = std::to_string(g->id);
  return true;
}

// Run lengths retain picking information without serializing an object per face.
static std::string encode_origins(const blockout::Faces &faces, size_t count) {
  if (faces.piece.size() != count || faces.side.size() != count || faces.flat.size() != count) return {};
  std::ostringstream out;
  for (size_t i = 0; i < count;) {
    size_t end = i+1;
    while (end < count && faces.piece[end] == faces.piece[i] && faces.side[end] == faces.side[i] &&
           faces.flat[end] == faces.flat[i]) ++end;
    out << end-i << ' ' << faces.piece[i] << ' ' << faces.side[i] << ' ' << int(faces.flat[i]) << ' ';
    i = end;
  }
  return out.str();
}

static bool local_modifier(const Component &c) {
  if (dynamic_cast<const CurveModifier *>(&c)) return false;
  if (auto *array = dynamic_cast<const ArrayModifier *>(&c); array && array->fit_type == 2) return false;
  return blockout_piece_modifier_refusal(c.type_name()).empty();
}

static bool bind_originals(GameObject &joined, std::string &error) {
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(joined, pieces, settings, &notes);
  blockout_piece_stacks_apply(pieces, notes.surface, &error);
  if (!error.empty()) return false;
  Mesh unused;
  blockout::Report report;
  if (blockout::build_sections(pieces, settings, unused, nullptr, &report, nullptr, &notes.surface, nullptr, joined.scene)) return true;
  error = report.why;
  return false;
}

static bool has_sections_for_join(const GameObject &owner) {
  for (auto *g : owner.children)
    if (g->get<BlockoutSection>() || (!g->get<Blockout>() && has_sections_for_join(*g))) return true;
  return false;
}

static bool needs_mesh_collider(const GameObject &g) {
  const auto *collider = g.get<ColliderComponent>();
  return collider && (collider->shape == int(ColliderShape::Mesh) ||
                      collider->shape == int(ColliderShape::Convex));
}

GameObject *join_editable_sections(Scene &scene, const std::vector<uint64_t> &owners,
                                   const std::string &name, std::string &error) {
  for (auto id : owners) {
    const auto *g = scene.find(id);
    if (g && needs_mesh_collider(*g) && has_sections_for_join(*g)) {
      error = g->name + " has a mesh or convex collider on the whole join. Use Compound to keep its collider, "
                        "or move the collider to the individual sections before joining again.";
      return nullptr;
    }
  }
  // All changes run on the review's disposable scene. Keep the source transforms
  // (including mirrored and sheared hierarchies) and retire only their outputs.
  auto *joined = blockout_compound(scene, owners, name, error);
  if (!joined) return nullptr;
  auto *settings = joined->add<Blockout>();
  joined->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  joined->add<MeshRenderer>();
  for (auto id : owners) {
    auto *g = scene.find(id);
    auto *b = g->get<Blockout>();
    const bool nested = has_sections_for_join(*g);
    for (const auto &component : g->components) {
      if (!component->enabled || !component->is_modifier()) continue;
      if (nested || !local_modifier(*component)) {
        error = g->name + ": cannot preserve " + component->type_name() + " on an editable section. Use Compound.";
        return nullptr;
      }
    }
    auto *renderer = g->mesh_renderer();
    auto *filter = g->mesh_filter();
    if (!g->active_in_hierarchy() || !b->enabled || (filter && !filter->enabled) || (renderer && !renderer->enabled)) {
      error = g->name + " is hidden or disabled. Enable it or remove it from the selection.";
      return nullptr;
    }
    // A separated subset is a new owner. Never capture its former owner's entire
    // output. For a current whole owner retain the evaluated output verbatim.
    if (!nested) {
      std::vector<blockout::Piece> pieces;
      blockout::Settings st;
      BlockoutSnapshotNotes notes;
      blockout_snapshot(*g, pieces, st, &notes);
      const auto &state = b->state;
      if ((!filter || !filter->mesh || !filter->mesh->face_count() || !state.hash_valid ||
           blockout_snapshot_hash(pieces, st, &notes) != state.hash) && !rebuild_blockout_preview(*g, error))
        return nullptr;
      if (!b->state.status.refusal.empty() || !b->state.status.skipped.empty() || !b->state.status.stack_failures.empty()) {
        error = g->name + " has incomplete geometry. Resolve the build errors before joining.";
        return nullptr;
      }
    }
    if (id == owners.front()) {
      settings->cell = b->cell;
      settings->method = b->method;
      settings->blend_detail = b->blend_detail;
      settings->default_wall = b->default_wall;
    }
    if (!remap_sections(*g, error)) return nullptr;
    auto *section = g->add<BlockoutSection>();
    section->key = std::to_string(id);
    section->cell = b->cell;
    section->method = b->method;
    section->detail = b->blend_detail;
    if (!nested) {
      GameObject::EvaluateNowScope evaluate;
      const auto mesh = g->evaluated_mesh_shared();
      if (!mesh || !mesh->face_count() || g->evaluation_pending(0)) {
        error = g->name + " has no complete evaluated surface.";
        return nullptr;
      }
      section->original = std::make_shared<Mesh>(*mesh);
      section->origins = encode_origins(b->state.faces, mesh->face_count());
      if (g->mesh_renderer()) section->materials = g->mesh_renderer()->materials;
    }
    preserve_inheritance(*g, *b);
    // Physics evaluates the collider's own MeshFilter in the section frame.
    // Keep that input on its original object and retire only its renderer.
    if (!needs_mesh_collider(*g) && g->mesh_filter()) g->remove_component(g->mesh_filter());
    if (auto *renderer = g->mesh_renderer()) g->remove_component(renderer);
    g->remove_component(b);
  }
  return bind_originals(*joined, error) ? joined : nullptr;
}

namespace {

bool finite_position(Vec3 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z);
}

// A section is a finished solid, including its cuts. Its cache owns the same
// surface the section builder appended, before the section's frame was applied.
struct JoinSolid {
  AABB bounds;
  double volume = 0;
  Vec3 center;
  bool box = false;
};

bool measure_solid(const Mesh &mesh, const Mat4 &frame, JoinSolid &solid) {
  if (!mesh.face_count()) return false;
  std::unordered_map<uint64_t, int> edges;
  const Vec3 origin = mesh.positions[mesh.corner_verts.front()];
  double six_volume = 0, moment[3]{};
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    const auto *v = mesh.face_verts(f);
    const size_t n = mesh.face_size(f);
    const Vec3 a = mesh.positions[v[0]] - origin;
    for (size_t i = 0; i < n; ++i) {
      const auto first = v[i], last = v[(i+1)%n];
      if (first == last) return false;
      auto edge = edges.emplace(Mesh::edge_key(first, last), first < last ? 1 : -1);
      if (!edge.second) {
        if (edge.first->second != (first < last ? -1 : 1)) return false;
        edge.first->second = 0;
      }
      solid.bounds.add(frame.point(mesh.positions[first]));
      if (i && i+1 < n) {
        const Vec3 b = mesh.positions[first] - origin, c = mesh.positions[last] - origin;
        const double weight = dot(a, cross(b, c));
        six_volume += weight;
        for (int k = 0; k < 3; ++k) moment[k] += weight * (double(a[k]) + b[k] + c[k]) * .25;
      }
    }
  }
  for (const auto &edge : edges) if (edge.second) return false;
  const double det = dot(frame.column(0), cross(frame.column(1), frame.column(2)));
  solid.volume = std::fabs(six_volume * det) / 6;
  const Vec3 size = solid.bounds.max - solid.bounds.min;
  const double box = double(size.x) * size.y * size.z;
  if (!finite_bits(solid.volume) || !(solid.volume > box * 1e-6) || solid.volume > box * 1.00001) return false;
  solid.box = std::fabs(solid.volume - box) <= box * 1e-6;
  Vec3 local = origin;
  for (int k = 0; k < 3; ++k) local[k] = float(double(origin[k]) + moment[k] / six_volume);
  solid.center = frame.point(local);
  return finite_position(solid.center);
}

// Split overlapping boxes at their faces. Each occupied cell contributes once,
// even when several sections cover it. Bound the work in the interactive preview.
bool box_union_center(const std::vector<JoinSolid> &solids, Vec3 &center) {
  if (solids.size() > 32) return false;
  std::vector<float> cuts[3];
  for (const auto &solid : solids) {
    if (!solid.box) return false;
    for (int axis = 0; axis < 3; ++axis) {
      cuts[axis].push_back(solid.bounds.min[axis]);
      cuts[axis].push_back(solid.bounds.max[axis]);
    }
  }
  for (auto &axis : cuts) {
    std::sort(axis.begin(), axis.end());
    axis.erase(std::unique(axis.begin(), axis.end()), axis.end());
  }
  double weight = 0, moment[3]{};
  for (size_t x = 1; x < cuts[0].size(); ++x)
    for (size_t y = 1; y < cuts[1].size(); ++y)
      for (size_t z = 1; z < cuts[2].size(); ++z) {
        const Vec3 lo{cuts[0][x-1], cuts[1][y-1], cuts[2][z-1]};
        const Vec3 hi{cuts[0][x], cuts[1][y], cuts[2][z]};
        for (const auto &solid : solids) {
          const auto &b = solid.bounds;
          if (lo.x < b.min.x || lo.y < b.min.y || lo.z < b.min.z ||
              hi.x > b.max.x || hi.y > b.max.y || hi.z > b.max.z) continue;
          const Vec3 size = hi - lo;
          const double cell = double(size.x) * size.y * size.z;
          weight += cell;
          for (int k = 0; k < 3; ++k) moment[k] += (double(lo[k]) + hi[k]) * .5 * cell;
          break;
        }
      }
  if (!(weight > 0)) return false;
  for (int k = 0; k < 3; ++k) center[k] = float(moment[k] / weight);
  return finite_position(center);
}

bool join_volume(const GameObject &joined, const Mesh &mesh, Vec3 &center, std::string &notice,
                 BlockoutJoinVolume *job) {
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  blockout_snapshot(joined, pieces, settings);
  std::unordered_set<const blockout::Section *> seen;
  std::vector<JoinSolid> solids;
  std::vector<std::pair<MeshPtr, Mat4>> inputs;
  size_t faces = 0;
  bool overlap = false;
  for (const auto &piece : pieces) {
    const auto *s = piece.section.get();
    if (!s || !seen.insert(s).second) continue;
    const auto surface = std::atomic_load(&s->cache->last);
    if (!surface || !surface->mesh || !measure_solid(*surface->mesh, s->frame, solids.emplace_back())) {
      notice = "Open or incomplete geometry has no reliable volume. Using Bounding Box Center.";
      return false;
    }
    faces += surface->mesh->face_count();
    inputs.emplace_back(surface->mesh, s->frame);
    const auto &a = solids.back().bounds;
    for (size_t i = 0; i+1 < solids.size(); ++i) {
      const auto &b = solids[i].bounds;
      if (a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y &&
          a.min.z < b.max.z && b.min.z < a.max.z) overlap = true;
    }
  }
  if (faces != mesh.face_count()) {
    notice = "Incomplete section surfaces. Using Bounding Box Center.";
    return false;
  }
  if (overlap) {
    if (box_union_center(solids, center)) return true;
    if (job && meshops::boolean_available()) {
      job->inputs = std::move(inputs);
      return false;
    }
    notice = "Overlapping sections have an ambiguous volume. Using Bounding Box Center.";
    return false;
  }
  // The distance between disjoint sections can dwarf their occupied volume.
  // Weight their verified local centroids independently of that empty space.
  double total = 0, moment[3]{};
  for (const auto &solid : solids) {
    total += solid.volume;
    for (int k = 0; k < 3; ++k) moment[k] += solid.volume * solid.center[k];
  }
  for (int k = 0; k < 3; ++k) center[k] = float(moment[k] / total);
  if (finite_position(center)) return true;
  notice = "Cannot measure the occupied volume. Using Bounding Box Center.";
  return false;
}

}  // namespace

bool BlockoutJoinVolume::build() {
  MeshCopyBare bare;
  Mesh combined;
  for (const auto &input : inputs) {
    Mesh next;
    meshops::append_mesh(next, *input.first, input.second);
    if (!combined.face_count()) combined = std::move(next);
    else if (!meshops::boolean_op(combined, next, Mat4::identity(), meshops::BooleanOp::Union)) return false;
  }
  JoinSolid solid;
  if (!measure_solid(combined, Mat4::identity(), solid)) return false;
  center = solid.center;
  return true;
}

bool center_blockout_join(GameObject &joined, bool volume, std::string &notice, std::string &error,
                          BlockoutJoinVolume *job, const Vec3 *computed) {
  auto *filter = joined.mesh_filter();
  auto *owner = joined.get<Blockout>();
  if (!owner || !filter || !filter->mesh || !filter->mesh->face_count()) {
    error = "The join has no visible surface.";
    return false;
  }
  const auto &mesh = *filter->mesh;
  const Mat4 frame = joined.world_matrix();
  AABB bounds;
  // Use only rendered corners. A loose vertex or a cutter's handle has no surface.
  for (auto index : mesh.corner_verts) {
    const auto p = frame.dir(mesh.positions[index]);
    if (!finite_position(p)) {
      error = "Invalid joined surface coordinates.";
      return false;
    }
    bounds.add(p);
  }
  Vec3 shift = frame.inverse().dir(bounds.min * .5f + bounds.max * .5f);
  Vec3 centroid;
  if (computed) shift = *computed;
  else if (volume && join_volume(joined, mesh, centroid, notice, job)) shift = centroid;
  if (job && !job->inputs.empty()) return true;
  if (!finite_position(shift) || !finite_position(frame.point(shift))) {
    error = "Invalid join center.";
    return false;
  }
  for (auto *child : joined.children) {
    if (!finite_position(child->local().position - shift)) {
      error = "Invalid section position after centering.";
      return false;
    }
  }
  // A new join has identity rotation and scale. Offset only the direct children
  // to preserve the original section frames, including shear and mirrored axes.
  joined.set_local_position(shift);
  for (auto *child : joined.children) child->set_local_position(child->local().position - shift);
  meshops::translate(*mesh_make_mutable(filter->mesh), shift * -1.f);
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(joined, pieces, settings, &notes);
  auto &state = owner->state;
  state.hash = state.faces_hash = blockout_snapshot_hash(pieces, settings, &notes);
  state.faces_mesh = filter->mesh.get();
  state.faces_version = filter->mesh->version;
  return true;
}

namespace blockout {

// Embedded materials may have an empty or identical asset path. Resolve these
// tokens only on the main thread, against this specific scene and section.
static std::string slot_token(uint64_t id, size_t index) {
  return "#section/" + std::to_string(id) + "/" + std::to_string(index);
}

MaterialPtr section_material(const GameObject &owner, const std::string &slot) {
  if (!owner.scene || slot.compare(0, 9, "#section/") != 0) return {};
  uint64_t id;
  size_t index;
  char slash;
  std::istringstream in(slot.substr(9));
  if (!(in >> id >> slash >> index) || slash != '/') return {};
  auto *g = owner.scene->find(id);
  auto *marker = g && blockout_of_piece(*g) == &owner ? g->get<BlockoutSection>() : nullptr;
  return marker && index < marker->materials.size() ? marker->materials[index] : nullptr;
}

std::shared_ptr<const Section> section_snapshot(const GameObject &g, const BlockoutSection &marker, const Mat4 &frame) {
  auto s = std::make_shared<Section>();
  s->key = marker.key;
  s->settings = marker.settings();
  s->frame = frame;
  s->owner = g.id;
  s->original = marker.original;
  s->origins = marker.origins;
  s->input_key = marker.input_key;
  s->cache = marker.cache;
  for (size_t i = 0; i < marker.materials.size(); ++i)
    s->slots.push_back(marker.materials[i] ? slot_token(g.id, i) : std::string());
  for (const auto &component : g.components) {
    if (!component->is_modifier() || !component->enabled) continue;
    s->modifiers_hash = hash_mix(s->modifiers_hash, hash_component(*component));
    auto c = component->clone();
    c->owner = nullptr;
    s->modifiers.emplace_back(std::move(c));
  }
  s->needs_collider_input = !s->modifiers.empty() && needs_mesh_collider(g);
  return s;
}

void assign_section(const GameObject &piece, const std::shared_ptr<const Section> &section,
                    std::vector<Piece> &out, size_t first) {
  if (first == out.size()) return;
  const auto *bp = piece.get<BlockoutPiece>();
  if (!bp) return;
  auto scope = bp->cut_sections;
  // An existing cut stays with its section. New cutters created directly under
  // the common owner target touching sections. Intersection stays local by default.
  if (scoped_cut(*bp) && (scope == "auto" || (scope.empty() && !section))) {
    scope.clear();
    const auto targets = blockout_cut_targets(piece);
    if (!targets.empty()) {
      scope = "-";
      for (const auto &target : targets)
        if (target.touching) scope += "," + target.key;
    }
  }
  for (size_t i = first; i < out.size(); ++i) {
    out[i].section = section;
    if (out[i].op != Op::Add && scoped_cut(*bp)) out[i].cut_sections = scope;
  }
}

void land_section_colliders(GameObject &owner, const std::vector<Piece> &pieces) {
  std::unordered_map<uint64_t, MeshPtr> surfaces;
  for (const auto &piece : pieces) {
    if (piece.section && piece.section->evaluated)
      surfaces.emplace(piece.section->owner, piece.section->evaluated);
  }
  // A section that lost its last solid has no batch. Clear its old collision
  // surface too, without touching unrelated meshes or nested Blockouts.
  std::vector<GameObject *> pending = owner.children;
  while (!pending.empty()) {
    auto *g = pending.back();
    pending.pop_back();
    if (g->get<Blockout>()) continue;
    pending.insert(pending.end(), g->children.begin(), g->children.end());
    if (!g->get<BlockoutSection>() || g->mesh_renderer()) continue;
    if (!needs_mesh_collider(*g)) continue;
    auto *filter = g->mesh_filter();
    if (!filter) continue;
    const auto found = surfaces.find(g->id);
    if (found != surfaces.end()) filter->mesh = found->second;
    else if (!has_sections_for_join(*g)) filter->mesh.reset();
  }
}

bool build_surface(const std::vector<Piece> &pieces, const Settings &settings, const BlockoutSurface &surface,
                   Mesh &out, Faces &faces, Report &report, std::vector<std::string> &slots,
                   Cache *cache, const std::atomic<bool> *cancel) {
  if (std::any_of(pieces.begin(), pieces.end(), [](const Piece &p) { return bool(p.section); }))
    return build_sections(pieces, settings, out, &faces, &report, cancel, &surface, &slots);
  if (!build(pieces, settings, out, &faces, &report, cache, cancel)) return false;
  slots = blockout_finish_mesh(out, faces, pieces, surface);
  return true;
}

static void decode_origins(Faces &faces, const std::string &origins, size_t count, uint64_t fallback) {
  std::istringstream in(origins);
  size_t n;
  uint64_t piece;
  uint32_t side, flat;
  while (in >> n >> piece >> side >> flat && n && n <= count - faces.piece.size()) {
    faces.piece.insert(faces.piece.end(), n, piece);
    faces.side.insert(faces.side.end(), n, side);
    faces.flat.insert(faces.flat.end(), n, (uint8_t)flat);
  }
  // A topology-changing modifier has no stable face-to-side relation.
  if (faces.piece.size() != count) {
    faces.piece.assign(count, fallback);
    faces.side.assign(count, kSideBlend);
    faces.flat.assign(count, 0);
  }
}

static void gather_surface(const BlockoutSurface &surface, const std::vector<size_t> &indices,
                           BlockoutSurface &part) {
  part.scale = surface.scale;
  for (int i = 0; i < kBlockoutClasses; ++i) {
    part.class_scale[i] = surface.class_scale[i];
    part.materials[i] = surface.materials[i];
  }
  for (size_t i : indices)
    if (i < surface.pieces.size()) part.pieces.push_back(surface.pieces[i]);
  for (const auto &stack : surface.stacks) {
    const auto it = std::lower_bound(indices.begin(), indices.end(), stack.index);
    if (it == indices.end() || *it != stack.index) continue;
    part.stacks.push_back(stack);
    part.stacks.back().index = size_t(it - indices.begin());
  }
}

static bool valid_section(const Mesh &m) {
  if (m.face_offsets.empty() || m.face_offsets.front() || m.face_offsets.back() != m.corner_count() ||
      (!m.uvs.empty() && !m.has_uvs()) || (!m.custom_normals.empty() && !m.custom_normals_fit())) return false;
  for (auto index : m.corner_verts) if (index >= m.vert_count()) return false;
  for (size_t f = 0; f < m.face_count(); ++f)
    if (m.face_offsets[f+1] < m.face_offsets[f] + 3 || m.material_of(f) < 0) return false;
  for (const auto &uv : m.uvs)
    if (!finite_bits(uv.x) || !finite_bits(uv.y)) return false;
  for (const auto &layer : m.color_attributes)
    if (!m.color_fits(layer)) return false;
  return true;
}

static bool append_surface(Mesh &mesh, const Mesh &result, const Mat4 &frame, const std::vector<std::string> &paths,
                           std::vector<std::string> &slots, std::unordered_map<std::string,int> &slot_ids) {
  if (!valid_section(result) || mesh.corner_count()+result.corner_count() > UINT32_MAX ||
      mesh.vert_count()+result.vert_count() > UINT32_MAX) return false;
  const size_t first = mesh.face_count();
  if (first && (mesh.custom_normals_fit() != result.custom_normals_fit() ||
                mesh.smooth_angle != result.smooth_angle || mesh.seams_sharp != result.seams_sharp)) return false;
  const auto *a = mesh.render_colors();
  const auto *b = result.render_colors();
  if (a && b && (a->name != b->name || a->domain != b->domain)) return false;
  if (!first) {
    mesh.smooth = result.smooth;
    mesh.smooth_angle = result.smooth_angle;
    mesh.seams_sharp = result.seams_sharp;
  }
  std::vector<int> remap;
  for (const auto &path : paths) {
    auto slot = slot_ids.emplace(path, (int)slots.size());
    if (slot.second) slots.push_back(path);
    remap.push_back(slot.first->second);
  }
  if (remap.empty()) {
    auto slot = slot_ids.emplace("", (int)slots.size());
    if (slot.second) slots.emplace_back();
    remap.push_back(slot.first->second);
  }
  meshops::append_mesh(mesh, result, frame);
  if (mesh.face_count() != first + result.face_count() || !mesh.dropped_colors.empty()) return false;
  mesh.face_material.resize(mesh.face_count());
  mesh.face_smooth.resize(mesh.face_count());
  for (size_t i = 0; i < result.face_count(); ++i) {
    const auto index = std::min((size_t)result.material_of(i), remap.size()-1);
    mesh.face_material[first+i] = remap[index];
    mesh.face_smooth[first+i] = result.smooth_of(i) ? 1 : 0;
  }
  if (result.custom_normals_fit()) {
    const auto inverse = frame.inverse();
    for (auto n : result.custom_normals)
      mesh.custom_normals.push_back(normalize(Vec3(dot(n,inverse.dir({1,0,0})),dot(n,inverse.dir({0,1,0})),dot(n,inverse.dir({0,0,1})))));
  }
  return true;
}

// Compare wall slabs in the opening's frame. The outline of an arched or
// round opening lies in XZ, while a rectangular opening lies in XY. Only
// change the extrusion interval, never the profile or the artist's handle.
struct WallSlab {
  float lo, hi;
  const Section *section;
  bool ambiguous, full_width;
};

static void opening_walls(const Piece &host, const Mat4 &inverse, int axis, const AABB &profile,
                          std::vector<WallSlab> &walls) {
  if (host.shape != Shape::Box || host.room_stack || (!host.room && host.op != Op::Add)) return;
  const Mat4 m = inverse * host.to_blockout;
  // Reject skewed contacts and perpendicular returns. A world bounding
  // box alone can report an opening even across a corner of another room.
  bool skew = false;
  for (int i = 0; i < 3; ++i) {
    Vec3 v;
    v[i] = 1;
    const auto d = m.dir(v);
    if (std::max({std::fabs(d.x),std::fabs(d.y),std::fabs(d.z)}) < .999999f * length(d)) skew = true;
    if (i == 1 && std::fabs(d[axis]) > .001f * length(d)) return;
  }
  const auto box = AABB{host.size * -.5f, host.size * .5f}.transformed(m);
  const int up = axis == 2 ? 1 : 2;
  constexpr float eps = .0001f;
  if (profile.max.x <= box.min.x + eps || profile.min.x >= box.max.x - eps ||
      profile.max[up] <= box.min[up] + eps || profile.min[up] >= box.max[up] - eps) return;
  const bool full = profile.min.x >= box.min.x - eps && profile.max.x <= box.max.x + eps;
  const float lo = box.min[axis], hi = box.max[axis];
  const auto *section = host.section.get();
  if (!host.room) {
    // A partial panel naturally clips the opening at its edge. An angled
    // return instead needs an explicit choice, never a projected cut.
    if (skew || box.extent()[axis] < std::min(box.extent().x, box.extent()[up]))
      walls.push_back({lo, hi, section, skew, full});
    return;
  }
  // Room thickness is measured in the section's coordinates, independent
  // of the room handle's scale.
  if (!(host.wall > 0)) return;
  const auto frame = section ? inverse * section->frame : inverse;
  const float t = host.wall * length(Vec3(frame.m[axis],frame.m[axis+4],frame.m[axis+8]));
  // Clipping across a room corner could also remove the return wall.
  walls.push_back({lo-t, lo, section, skew || !full, full});
  walls.push_back({hi, hi+t, section, skew || !full, full});
}

struct SharedCut {
  size_t source;
  float lo, hi;
  int axis;
};

static bool shared_openings(const std::vector<Piece> &pieces, uint64_t &conflict,
                            std::unordered_map<const Section *, std::vector<SharedCut>> &extensions) {
  constexpr float eps = .0001f;
  std::vector<WallSlab> walls;
  for (size_t i = 0; i < pieces.size(); ++i) {
    const auto &cut = pieces[i];
    if (!cut.section || !cut.cut_sections.empty() || cut.op != Op::Subtract || cut.room) continue;
    const bool outline = cut.shape == Shape::Outline;
    if (!outline && cut.shape != Shape::Box) continue;
    const int axis = outline ? 1 : 2;
    const float depth = .5f * (outline ? cut.height : cut.size.z);
    AABB profile;
    if (outline) {
      for (auto pt : cut.outline) profile.add(Vec3(pt.x,0,pt.y));
      if (!profile.valid()) continue;
    } else profile = {cut.size * -.5f, cut.size * .5f};
    const Mat4 inverse = cut.to_blockout.inverse();
    walls.clear();
    for (const auto &host : pieces) opening_walls(host, inverse, axis, profile, walls);
    conflict = blockout_piece_owner(cut.id);
    for (const auto &wall : walls) {
      if (wall.section == cut.section.get()) continue;
      bool shared = false;
      for (const auto &own : walls) {
        if (own.section != cut.section.get() || own.lo < -depth-eps || own.hi > depth+eps ||
            own.lo > wall.hi+eps || own.hi < wall.lo-eps) continue;
        if (own.ambiguous || !own.full_width || wall.ambiguous) return false;
        shared = true;
      }
      if (!shared) continue;
      auto &list = extensions[wall.section];
      if (list.empty() || list.back().source != i) list.push_back({i,wall.lo,wall.hi,axis});
      else {
        auto &prior = list.back();
        if (prior.hi < wall.lo-eps || prior.lo > wall.hi+eps) return false;
        prior.lo = std::min(prior.lo, wall.lo);
        prior.hi = std::max(prior.hi, wall.hi);
      }
    }
  }
  return true;
}

// Keep each original coordinate system, grid and CSG ordering. Appending the
// independently closed shells preserves partitions even when rooms touch.
bool build_sections(const std::vector<Piece> &pieces, const Settings &settings, Mesh &out,
                    Faces *faces, Report *report, const std::atomic<bool> *cancel,
                    const BlockoutSurface *surface, std::vector<std::string> *slots, Scene *bind) {
  struct Batch {
    const Section *section;
    std::vector<size_t> indices;
  };
  std::vector<Batch> batches;
  std::unordered_map<const Section *, size_t> index;
  for (const auto &piece : pieces) {
    if (piece.op != Op::Add && !piece.room) continue;
    auto *s = piece.section.get();
    if (index.emplace(s, batches.size()).second) batches.push_back({s, {}});
  }
  for (size_t i = 0; i < pieces.size(); ++i) {
    const auto &p = pieces[i];
    if (!p.cut_sections.empty() && p.op != Op::Add && !p.room) {
      for (auto &batch : batches)
        if (blockout_scope_contains(p.cut_sections, batch.section ? batch.section->key : "0"))
          batch.indices.push_back(i);
      continue;
    }
    auto dest = index.find(p.section.get());
    if (dest != index.end()) batches[dest->second].indices.push_back(i);
  }
  Mesh mesh;
  std::unordered_map<std::string,int> slot_ids;
  if (slots) slots->clear();
  Faces named;
  Report rep;
  auto fail = [&](const std::string &message) {
    rep.why = message;
    if (report) *report = std::move(rep);
    return false;
  };
  // Bind snapshots against their original inputs. Only a section receiving
  // an extension must miss its cache, including after a move or a reload.
  std::unordered_map<const Section *, std::vector<SharedCut>> extensions;
  uint64_t conflict = 0;
  if (!bind && batches.size() > 1 && !shared_openings(pieces, conflict, extensions))
    return fail("Ambiguous wall at opening #" + std::to_string(conflict) +
                ". Align the wall or use Compound to keep the sections separate.");
  for (auto &batch : batches) {
    if (cancel && cancel->load()) return fail("cancelled");
    const auto *s = batch.section;
    const Mat4 frame = s ? s->frame : Mat4::identity();
    const float determinant = dot(frame.dir({1,0,0}), cross(frame.dir({0,1,0}), frame.dir({0,0,1})));
    if (!finite_bits(determinant) || determinant == 0) return fail("Invalid section transform");
    const Mat4 inverse = frame.inverse();
    std::vector<Piece> local;
    local.reserve(batch.indices.size());
    for (auto i : batch.indices) {
      local.push_back(pieces[i]);
      auto &p = local.back();
      p.to_blockout = inverse * p.to_blockout;
      p.section.reset();
      p.cut_sections.clear();
    }
    const auto &st = s ? s->settings : settings;
    BlockoutSnapshotNotes notes;
    if (surface) gather_surface(*surface, batch.indices, notes.surface);
    auto found = extensions.find(s);
    if (found != extensions.end()) for (const auto &extra : found->second) {
      batch.indices.push_back(extra.source);  // field operand labels use the local piece order
      local.push_back(pieces[extra.source]);
      auto &p = local.back();
      Vec3 shift;
      shift[extra.axis] = (extra.lo + extra.hi) * .5f;
      p.to_blockout = inverse * p.to_blockout * Mat4::translate(shift);
      p.section.reset();
      const float depth = extra.hi - extra.lo + .0002f;
      if (extra.axis == 2) p.size.z = depth;
      else p.height = depth;
      if (surface && extra.source < surface->pieces.size())
        notes.surface.pieces.push_back(surface->pieces[extra.source]);
    }
    const uint64_t key = hash_mix(blockout_snapshot_hash(local, st, &notes), s ? s->modifiers_hash : 0);
    if (bind) {
      if (s && s->original && s->input_key.empty()) {
        auto *g = bind->find(s->owner);
        if (!g || !g->get<BlockoutSection>()) return fail("Section no longer exists");
        g->get<BlockoutSection>()->input_key = std::to_string(key);
      }
      continue;
    }
    Report part;
    auto saved = s && s->cache && surface ? std::atomic_load(&s->cache->last) : nullptr;
    const bool needs_input = s && s->needs_collider_input;
    if (!saved || saved->hash != key || (needs_input && !saved->collider_input)) {
      auto next = std::make_shared<FinishedSection>();
      next->hash = key;
      const bool original = surface && s && s->original && s->input_key == std::to_string(key);
      if (needs_input || !original) {
        next->mesh = std::make_shared<Mesh>();
        if (!build(local, st, *next->mesh, &next->faces, &part, nullptr, cancel)) return fail(part.why);
        if (surface) next->slots = blockout_finish_mesh(*next->mesh, next->faces, local, notes.surface);
        // The section object's own modifier stack still runs for physics.
        // Keep its base even when the visible surface comes from the original.
        if (needs_input) next->collider_input = next->mesh;
      }
      if (original) {
        next->mesh = s->original;
        next->slots = s->slots;
        next->faces = {};
        part = {};
        decode_origins(next->faces, s->origins, next->mesh->face_count(), local.front().id);
      } else {
        if (surface) {
          if (needs_input) mesh_make_mutable(next->mesh);
          if (s && next->slots.size() == 1 && next->slots.front().empty() && !s->slots.empty())
            next->slots[0] = s->slots[0];
          if (s) for (const auto &modifier : s->modifiers) {
            if (!local_modifier(*modifier)) return fail("Unsupported section modifier");
            run_modifier(*modifier, *next->mesh);
          }
          if (next->faces.piece.size() != next->mesh->face_count()) {
            next->faces = {};
            decode_origins(next->faces, "", next->mesh->face_count(), local.front().id);
          }
        }
      }
      saved = std::move(next);
      if (s && s->cache && surface && part.skipped.empty() && !(cancel && cancel->load()))
        std::atomic_store(&s->cache->last, saved);
    }
    const Mesh &result = *saved->mesh;
    if (s && surface) s->evaluated = needs_input ? saved->collider_input : saved->mesh;
    const auto &labels = saved->faces;
    if (part.clusters.empty() && result.face_count()) {
      part.faces_out = result.face_count();
      part.built = local.size();
      part.clusters.emplace_back();
      part.clusters.back().cached = true;
      part.clusters.back().path = st.path;
    }
    for (const auto &v : result.positions) {
      const Vec3 world = frame.point(v);
      if (!finite_bits(world.x) || !finite_bits(world.y) || !finite_bits(world.z))
        return fail("Invalid section coordinates");
    }
    for (auto item : labels.field_operands) {
      item.piece = batch.indices.at(item.piece);
      item.first += named.piece.size();
      named.field_operands.push_back(item);
    }
    if (result.face_count()) {
      if (!slots) meshops::append_mesh(mesh, result, frame);
      else if (!append_surface(mesh, result, frame, saved->slots, *slots, slot_ids))
        return fail("Cannot preserve surface attributes on section " + (s ? s->key : "0"));
    }
    named.piece.insert(named.piece.end(), labels.piece.begin(), labels.piece.end());
    named.side.insert(named.side.end(), labels.side.begin(), labels.side.end());
    named.flat.insert(named.flat.end(), labels.flat.begin(), labels.flat.end());
    rep.clusters.insert(rep.clusters.end(), part.clusters.begin(), part.clusters.end());
    rep.skipped.insert(rep.skipped.end(), part.skipped.begin(), part.skipped.end());
    rep.notes.insert(rep.notes.end(), part.notes.begin(), part.notes.end());
    rep.built += part.built;
    rep.faces_in += part.faces_in;
    rep.faces_out += part.faces_out;
    rep.cells += part.cells;
    rep.filled += part.filled;
    rep.unresolved += part.unresolved;
    rep.cell = std::max(rep.cell, part.cell);
    rep.ms_solids += part.ms_solids;
    rep.ms_faces += part.ms_faces;
    rep.ms_boolean += part.ms_boolean;
    rep.ms_grid += part.ms_grid;
    rep.ms_total += part.ms_total;
  }
  if (cancel && cancel->load()) return fail("cancelled");
  mesh.touch();
  out = std::move(mesh);
  if (faces) *faces = std::move(named);
  if (report) *report = std::move(rep);
  return true;
}

}  // namespace blockout
}  // namespace bl
