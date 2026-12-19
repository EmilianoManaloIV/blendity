// SPDX-License-Identifier: GPL-2.0-or-later
// Modifiers on a Blockout piece (round 514, task 0496, ADR 0138): which modifiers a piece takes, which pieces take a stack, the
// stack's key, and running it over the piece's own shape. The stack is ordinary modifier components on the piece's object; a piece
// with a live stack enters the kernel as a mesh piece - its shape made from its numbers, then the stack, in the piece's own space.
#include "blockout_piece_stack.h"

#include "blockout_object.h"
#include "curve.h"
#include "scene.h"

#include "../core/core.h"
#include "../core/hash.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bl {

namespace {

/* Local modifiers and detached Curve inputs (ADR 0138, ADR 0177). */
const char *const kPieceTakes[] = {"BevelModifier",       "ArrayModifier",      "MirrorModifier",     "SolidifyModifier", "SubdivisionSurface",
                                   "DisplaceModifier",    "DecimateModifier",   "TriangulateModifier", "WeldModifier",     "WireframeModifier",
                                   "ScrewModifier",       "CastModifier",       "SimpleDeformModifier", "SmoothModifier", "CurveModifier"};

bool taken(const char *type) {
  for (const char *t : kPieceTakes)
    if (std::strcmp(t, type) == 0) return true;
  return false;
}

/* Opening repeats take a separate placement path. Mesh stacks can snapshot Fit Curve. */
std::string instance_refusal(const Component &c) {
  const auto *array = dynamic_cast<const ArrayModifier *>(&c);
  const auto *piece = array && array->owner ? array->owner->get<BlockoutPiece>() : nullptr;
  if (array && array->fit_type == 2 && piece && piece->opening != 0)
    return "its Array fits a curve, which opening repeats cannot read - use Fixed Count or Fit Length";
  return "";
}

const ArrayModifier *fit_curve_array(const Component &c) {
  const auto *array = dynamic_cast<const ArrayModifier *>(&c);
  return array && array->mode == 0 && array->fit_type == 2 ? array : nullptr;
}

const GameObject *fit_curve_target(const ArrayModifier &a) {
  return a.owner && a.owner->scene && !a.curve.empty() ? a.owner->scene->find_by_name(a.curve) : nullptr;
}

bool finite_fit_matrix(const Mat4 &m) {
  return std::all_of(std::begin(m.m), std::end(m.m), [](float value) { return finite_bits(value); });
}

const char *curve_input(const Component &c, const GameObject *target, const Curve *&curve, Mat4 &relative) {
  if (!target) return " target is missing";
  if (target == c.owner) return " cannot reference the piece itself";
  curve = target->get<Curve>();
  if (!curve) return " target has no Curve";
  const Mat4 owner = c.owner->world_matrix(), source = target->world_matrix();
  const float determinant = dot(cross(owner.column(0), owner.column(1)), owner.column(2));
  if (!finite_fit_matrix(owner) || !finite_fit_matrix(source) || !finite_bits(determinant) ||
      std::fabs(determinant) < 1e-30f)
    return " has an invalid relative transform";
  relative = owner.inverse() * source;
  if (!std::all_of(relative.m, relative.m + 12, [](float value) { return finite_bits(value); }))
    return " has an invalid relative transform";
  return nullptr;
}

std::string snapshot_fit_length(const ArrayModifier &a, float &length) {
  const Curve *curve = nullptr;
  Mat4 relative;
  if (const char *why = curve_input(a, fit_curve_target(a), curve, relative)) return std::string("its Array Fit Curve") + why;
  length = sample_curve_length(*curve, relative);
  if (!finite_bits(length) || !(length > 0.0f)) return "its Array Fit Curve target has no usable length";
  return "";
}

const GameObject *deform_target(const CurveModifier &c) {
  return c.owner && c.owner->scene && !c.object.empty() ? c.owner->scene->find_by_name(c.object) : nullptr;
}

/* Keep run_modifier's vertex-group handling, but never query the scene on a worker. */
struct PieceCurve final : CurveModifier {
  Curve curve;
  Mat4 relative = Mat4::identity();
  bool cutter = false;
  Mat4 to_opening = Mat4::identity();
  explicit PieceCurve(const CurveModifier &c) : CurveModifier(c) { owner = nullptr; }
  std::unique_ptr<Component> clone() const override { return std::make_unique<PieceCurve>(*this); }
};

struct SampledBend final : CurveModifier {
  CurvePath path;
  bool cutter;
  Mat4 to_opening;
  explicit SampledBend(const PieceCurve &c)
      : CurveModifier(c), path(curve_deform_path(c.curve, c.relative, c.deform_axis)), cutter(c.cutter), to_opening(c.to_opening) {}
  std::unique_ptr<Component> clone() const override { return std::make_unique<SampledBend>(*this); }
  void modify(Mesh &mesh) const override {
    // Only Curve changes frames. Other opening modifiers still act around the cutter's own centre.
    if (cutter)
      for (Vec3 &v : mesh.positions) v = to_opening.point(v);
    deform_along_curve(mesh, path, deform_axis);
    if (cutter) {
      const Mat4 back = to_opening.inverse();
      for (Vec3 &v : mesh.positions) v = back.point(v);
    }
  }
};

std::string capture_path(const CurveModifier &c, PieceCurve &snapshot) {
  const Curve *curve = nullptr;
  Mat4 relative;
  if (const char *why = curve_input(c, deform_target(c), curve, relative)) return std::string("its Curve modifier") + why;
  if (!finite_fit_matrix(relative)) return "its Curve modifier has an invalid relative transform";
  snapshot.curve = *curve;
  snapshot.curve.owner = nullptr;
  snapshot.relative = relative;
  return {};
}

/* Worker-local. Preset operands share their modifier pointers. Release potentially large samples
 * when the next stack starts, without mutating the snapshot or retaining paths in the mesh cache. */
std::atomic<uint64_t> g_curve_samples{0};
struct WorkerStack {
  const BlockoutSurface::Stack *source = nullptr;
  std::vector<const Component *> stack;
  std::vector<std::unique_ptr<SampledBend>> bends;
  std::string failure;

  const std::string &prepare(const BlockoutSurface::Stack &st) {
    if (source && st.modifiers == source->modifiers) return failure;
    source = &st;
    stack.clear();
    bends.clear();
    failure = st.reference_refusal;
    if (!failure.empty()) return failure;
    for (const auto &modifier : st.modifiers) {
      if (const auto *bend = dynamic_cast<const PieceCurve *>(modifier.get())) {
        auto sampled = std::make_unique<SampledBend>(*bend);
        g_curve_samples.fetch_add(1, std::memory_order_relaxed);
        if (!sampled->path.valid()) {
          failure = "its Curve modifier target has no usable length";
          break;
        }
        stack.push_back(sampled.get());
        bends.push_back(std::move(sampled));
      } else {
        stack.push_back(modifier.get());
      }
    }
    return failure;
  }
};

uint64_t mix_f(uint64_t h, float f) {
  uint32_t bits = 0;
  std::memcpy(&bits, &f, sizeof(bits));
  return (h ^ bits) * kFnvPrime;
}

/* The numbers the piece's shape is made from (not its place, operation, Blend or room): with the stack, the evaluated mesh's key. */
uint64_t numbers_key(const blockout::Piece &p) {
  uint64_t h = (kFnvBasis ^ (uint64_t)p.shape) * kFnvPrime;
  for (int a = 0; a < 3; a++) h = mix_f(h, p.size[a]);
  h = mix_f(mix_f(mix_f(mix_f(h, p.radius), p.height), p.inner_radius), p.angle);
  h = (h ^ ((uint64_t)(uint32_t)p.segments | (uint64_t)(uint32_t)p.rings << 20 | (uint64_t)(uint32_t)p.steps << 40 | (uint64_t)p.fill_under << 63)) * kFnvPrime;
  for (const Vec2 &q : p.outline) h = mix_f(mix_f(h, q.x), q.y);
  for (const Vec3 &q : p.points) h = mix_f(mix_f(mix_f(h, q.x), q.y), q.z);  // (a convex piece's corners, round 500)
  if (p.room) {
    h = hash_mix(h, 1u | (p.open_top ? 2u : 0u) | (p.keep_walls ? 4u : 0u));
    h = mix_f(mix_f(mix_f(h, p.wall), p.floor), p.ceiling);
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < 3; ++r) h = mix_f(h, p.to_blockout.m[c * 4 + r]);
  }
  return (h ^ p.mesh_key) * kFnvPrime;
}

/* The evaluated stacks, by key, for every Blockout - shared by the builds on their workers. A moved piece keeps its key, so a drag
 * takes its mesh from here; an edited stack or number makes a new key. A stack that gives no shape to build is kept too, as its
 * reason, so it is not run again at every build. Bounded by entries and by bytes (the meshes' points and corners): past either limit
 * the least recently used half goes, so a long session of edits never grows it without end; a new or opened scene empties it.
 * Guarded by one mutex: the build workers fill and read it, the main thread reads it for the status and the picking and clears it;
 * the meshes are shared and never written once kept (a build holds its own pointer, so dropping an entry frees nothing in use). */
struct Entry {
  uint64_t used = 0;
  std::shared_ptr<const Mesh> mesh;  // (nullptr: refused, `why` says why)
  std::shared_ptr<const blockout::RoomStack> room;
  std::string why;
};
struct StackCache {
  std::mutex lock;
  std::unordered_map<uint64_t, Entry> entries;
  uint64_t clock = 0;
  size_t bytes = 0;
};

size_t mesh_bytes(const Mesh &m) {
  size_t out = m.positions.size() * sizeof(Vec3) + (m.corner_verts.size() + m.face_offsets.size() + m.face_material.size()) * sizeof(uint32_t);
  out += m.uvs.size() * sizeof(Vec2);
  for (const ColorAttribute &c : m.color_attributes) out += c.rgba.size() * sizeof(Vec4) + c.corners.size() * sizeof(uint32_t);
  return out;
}
size_t entry_bytes(const Entry &e) {
  size_t out = e.mesh ? mesh_bytes(*e.mesh) : 0;
  if (e.room)
    for (const auto &part : e.room->parts) out += mesh_bytes(*part.mesh);
  return out;
}
StackCache &cache() {
  static StackCache c;
  return c;
}
std::atomic<uint64_t> g_evaluations{0};
constexpr size_t kCacheLimit = 512;                     // entries
constexpr size_t kCacheBytes = (size_t)64 * 1024 * 1024;  // 64 MB of points and corners

/* (The caller holds the lock.) The older half goes when one more entry of `add` bytes would pass a cap. */
void make_room(StackCache &c, size_t add) {
  if (c.entries.empty() || (c.entries.size() < kCacheLimit && c.bytes + add <= kCacheBytes)) return;
  std::vector<uint64_t> ages;
  for (const auto &e : c.entries) ages.push_back(e.second.used);
  std::nth_element(ages.begin(), ages.begin() + (std::ptrdiff_t)(ages.size() / 2), ages.end());
  const uint64_t cut = ages[ages.size() / 2];
  for (auto it = c.entries.begin(); it != c.entries.end();) {
    if (it->second.used > cut) {
      ++it;
      continue;
    }
    c.bytes -= entry_bytes(it->second);
    it = c.entries.erase(it);
  }
}

/* The cached entry for `key`; false when there is none. */
bool cached(uint64_t key, Entry &out) {
  StackCache &c = cache();
  std::lock_guard<std::mutex> hold(c.lock);
  auto it = c.entries.find(key);
  if (it == c.entries.end()) return false;
  it->second.used = ++c.clock;
  out = it->second;
  return true;
}

void keep(uint64_t key, const Entry &e) {
  StackCache &c = cache();
  std::lock_guard<std::mutex> hold(c.lock);
  const size_t add = entry_bytes(e);
  if (add > kCacheBytes) return;  // (one mesh larger than the whole cache is used, not kept)
  auto it = c.entries.find(key);
  if (it != c.entries.end()) c.bytes -= entry_bytes(it->second), c.entries.erase(it);
  make_room(c, add);
  Entry &slot = c.entries[key];
  slot = e;
  slot.used = ++c.clock;
  c.bytes += add;
}

/* Points at the same place made one, and pairs of faces that lie exactly on each other the opposite way round dropped (an Array's
 * copies that touch, a Mirror of a piece centred on its own plane): what the kernel needs to meet one closed surface. */
struct PointBits {
  uint32_t b[3];
  bool operator==(const PointBits &o) const { return b[0] == o.b[0] && b[1] == o.b[1] && b[2] == o.b[2]; }
};
struct PointHash {
  size_t operator()(const PointBits &p) const { return (size_t)(((uint64_t)p.b[0] * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)p.b[1] * 0xC2B2AE3D27D4EB4Full) ^ p.b[2]); }
};

void tidy(Mesh &m) {
  std::vector<size_t> valid_colors;
  for (size_t i = 0; i < m.color_attributes.size(); ++i)
    if (m.color_fits(m.color_attributes[i])) valid_colors.push_back(i);
  std::unordered_map<PointBits, uint32_t, PointHash> at;
  at.reserve(m.positions.size());
  std::vector<uint32_t> remap(m.positions.size());
  std::vector<Vec3> kept;
  std::vector<uint32_t> point_sources;
  for (size_t i = 0; i < m.positions.size(); i++) {
    /* -0 and 0 are one point (a Mirror through a point at 0): the sign of a zero is cleared on its bits, which no float mode
     * can fold away as it may `x + 0.0f` under /fp:fast. */
    PointBits key;
    std::memcpy(key.b, &m.positions[i], sizeof(key.b));
    for (uint32_t &b : key.b)
      if ((b & 0x7FFFFFFFu) == 0) b = 0;
    Vec3 v;
    std::memcpy(&v, key.b, sizeof(key.b));
    const auto found = at.find(key);
    if (found != at.end()) {
      remap[i] = found->second;
      continue;
    }
    remap[i] = (uint32_t)kept.size();
    at.emplace(key, remap[i]);
    kept.push_back(v);
    point_sources.push_back((uint32_t)i);
  }
  std::vector<std::vector<uint32_t>> faces;
  std::vector<std::vector<uint32_t>> corner_sources;
  std::vector<size_t> face_sources;
  for (size_t f = 0; f + 1 < m.face_offsets.size(); f++) {
    std::vector<uint32_t> face;
    std::vector<uint32_t> corners;
    for (uint32_t c = m.face_offsets[f]; c < m.face_offsets[f + 1]; c++) {
      const uint32_t v = remap[m.corner_verts[c]];
      if (face.empty() || face.back() != v) {
        face.push_back(v);
        corners.push_back(c);
      }
    }
    if (face.size() > 1 && face.front() == face.back()) {
      face.pop_back();
      corners.pop_back();
    }
    if (face.size() >= 3) {
      faces.push_back(std::move(face));
      corner_sources.push_back(std::move(corners));
      face_sources.push_back(f);
    }
  }
  /* A face and the same corners the other way round: both go. Keyed by the corners from the smallest, read forward. */
  auto canonical = [](std::vector<uint32_t> f) {
    std::rotate(f.begin(), std::min_element(f.begin(), f.end()), f.end());
    return f;
  };
  std::map<std::vector<uint32_t>, std::vector<size_t>> by;
  for (size_t i = 0; i < faces.size(); i++) by[canonical(faces[i])].push_back(i);
  std::vector<char> drop(faces.size(), 0);
  for (const auto &same : by)  // (the same face twice the same way round - a Mirror of a piece centred on its plane: one stays)
    for (size_t k = 1; k < same.second.size(); k++) drop[same.second[k]] = 1;
  for (size_t i = 0; i < faces.size(); i++) {
    if (drop[i]) continue;
    std::vector<uint32_t> rev(faces[i].rbegin(), faces[i].rend());
    const auto other = by.find(canonical(rev));
    if (other == by.end()) continue;
    for (size_t j : other->second)
      if (!drop[j] && j != i) {
        drop[i] = drop[j] = 1;
        break;
      }
  }
  /* Only the points a kept face uses, in their first order (a dropped pair's points go with it: they would widen the bounds `unusable` reads;
   * the order is kept so a mesh with nothing to tidy comes out as the modifiers made it). */
  Mesh out;
  out.active_color = m.active_color;
  out.render_color = m.render_color;
  for (const ColorAttribute &c : m.color_attributes) out.color_attributes.push_back({c.name, c.domain, {}, {}});
  std::vector<uint32_t> renum(kept.size(), UINT32_MAX);
  for (size_t i = 0; i < faces.size(); i++)
    if (!drop[i])
      for (uint32_t v : faces[i]) renum[v] = 0;
  for (size_t v = 0; v < kept.size(); v++)
    if (renum[v] == 0) {
      renum[v] = (uint32_t)out.positions.size();
      out.positions.push_back(kept[v]);
      for (size_t a : valid_colors) {
        const auto &src = m.color_attributes[a];
        if (src.domain == ColorAttribute::Domain::Point)
          out.color_attributes[a].rgba.push_back(src.rgba[point_sources[v]]);
      }
    }
  for (size_t i = 0; i < faces.size(); i++) {
    if (drop[i]) continue;
    for (uint32_t v : faces[i]) out.corner_verts.push_back(renum[v]);
    out.face_offsets.push_back((uint32_t)out.corner_verts.size());
    if (!m.face_material.empty()) out.face_material.push_back(m.material_of(face_sources[i]));
    if (m.has_uvs())
      for (uint32_t c : corner_sources[i]) out.uvs.push_back(m.uvs[c]);
    for (size_t a : valid_colors) {
      const auto &src = m.color_attributes[a];
      if (src.domain != ColorAttribute::Domain::Corner) continue;
      auto &dst = out.color_attributes[a];
      for (uint32_t c : corner_sources[i]) dst.rgba.push_back(src.rgba[c]);
    }
  }
  for (auto &c : out.color_attributes)
    if (c.domain == ColorAttribute::Domain::Corner && c.rgba.size() == out.corner_verts.size()) c.corners = out.corner_verts;
  out.prune_colors();
  out.touch();
  m = std::move(out);
}

/* Whether every edge has one face on each side, the opposite way round (what the kernel's exact path takes). */
bool closed(const Mesh &m) {
  std::vector<uint64_t> edges;  // (from << 32 | to, sorted: each once, and its reverse once)
  edges.reserve(m.corner_verts.size());
  for (size_t f = 0; f + 1 < m.face_offsets.size(); f++) {
    const uint32_t a = m.face_offsets[f], b = m.face_offsets[f + 1];
    for (uint32_t c = a; c < b; c++) edges.push_back((uint64_t)m.corner_verts[c] << 32 | m.corner_verts[c + 1 < b ? c + 1 : a]);
  }
  std::sort(edges.begin(), edges.end());
  for (size_t i = 0; i < edges.size(); i++) {
    if (i + 1 < edges.size() && edges[i + 1] == edges[i]) return false;
    const uint64_t back = (edges[i] & 0xFFFFFFFFull) << 32 | edges[i] >> 32;
    if (!std::binary_search(edges.begin(), edges.end(), back)) return false;
  }
  return true;
}

/* Why a stack's result is no shape to build ("" when it is one): too few faces, flat (Decimate to a sliver), a point that is not a
 * number, or a surface left open (a Screw part way round, a Wireframe whose wires do not meet). */
std::string unusable(const Mesh &m) {
  if (m.face_count() < 4) return strprintf("its modifiers leave %zu face%s - no solid", m.face_count(), m.face_count() == 1 ? "" : "s");
  AABB b;
  for (const Vec3 &v : m.positions) {
    if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return "a modifier's number is not finite";
    b.add(v);
  }
  const Vec3 e = b.max - b.min;
  const float big = std::max(e.x, std::max(e.y, e.z));
  if (!(std::min(e.x, std::min(e.y, e.z)) > 1e-6f * std::max(1.0f, big))) return "its modifiers flatten it - no solid";
  if (!closed(m)) return "its modifiers leave the surface open";
  return "";
}

std::string run_compound_modifier(const Component &component, std::vector<Mesh> &meshes);

/* A noted piece's stack: from the cache (its mesh or why it gave none), else its shape and its stack, kept either way. The piece's
 * refusal note follows what this build used, so the status never says what an earlier stack did (round 514's review). */
Entry evaluate(const blockout::Piece &numbers, const BlockoutSurface::Stack &st, WorkerStack &worker) {
  Entry e;
  if (cached(st.key, e)) return e;
  e.why = worker.prepare(st);
  if (!e.why.empty()) {
    keep(st.key, e);
    return e;
  }
  const auto &stack = worker.stack;
  if (numbers.room) {
    auto room = std::make_shared<blockout::RoomStack>();
    std::vector<Mesh> parts;
    std::vector<bool> air;
    if (!blockout::room_stack_shapes(numbers, parts, air, room->bare)) {
      e.why = "its room shell or air could not be made from its numbers";
    } else {
      for (const Component *modifier : stack) {
        e.why = run_compound_modifier(*modifier, parts);
        if (!e.why.empty()) break;
      }
      for (size_t i = 0; i < parts.size(); ++i) {
        if (!e.why.empty()) break;
        tidy(parts[i]);
        e.why = unusable(parts[i]);
        if (!e.why.empty()) break;
        room->parts.push_back({std::make_shared<Mesh>(std::move(parts[i])), air[i]});
      }
      if (e.why.empty()) e.room = std::move(room);
    }
    g_evaluations.fetch_add(1, std::memory_order_relaxed);
    keep(st.key, e);
    return e;
  }
  auto m = std::make_shared<Mesh>();
  if (!blockout::piece_shape_mesh(numbers, *m)) {
    e.why = "its shape could not be made from its numbers";
    keep(st.key, e);
    return e;
  }
  if (st.reframe) {
    for (Vec3 &v : m->positions) v = st.operand_to_piece.point(v);
    m->face_material.resize(m->face_count());
    for (size_t f = 0; f < m->face_count(); ++f) m->face_material[f] = blockout_preset_face_class(numbers, (uint32_t)f);
  }
  blockout_piece_stack_run(stack, *m);
  if (st.reframe) {
    const Mat4 inverse = st.operand_to_piece.inverse();
    for (Vec3 &v : m->positions) v = inverse.point(v);
  }
  g_evaluations.fetch_add(1, std::memory_order_relaxed);
  tidy(*m);
  e.why = unusable(*m);
  if (e.why.empty()) e.mesh = m;
  keep(st.key, e);
  return e;
}

bool preset_offset_stack(const BlockoutSurface::Stack &st) {
  if (!st.reframe) return false;
  return std::any_of(st.modifiers.begin(), st.modifiers.end(), [](const auto &modifier) {
    const auto *array = dynamic_cast<const ArrayModifier *>(modifier.get());
    return array && array->mode != 1;
  });
}

/* Shell, air and architectural parts use the same step, measured in the logical piece's current coordinates. */
std::string run_compound_modifier(const Component &component, std::vector<Mesh> &meshes) {
  const auto *array = dynamic_cast<const ArrayModifier *>(&component);
  if (!array || array->mode == 1) {
    for (Mesh &mesh : meshes) run_modifier(component, mesh);
    return {};
  }
  if (array->merge && meshes.size() > 1) return "its Offset Array cannot merge vertices across Blockout operands";
  AABB bounds;
  for (const Mesh &mesh : meshes)
    for (const Vec3 &v : mesh.positions) {
      if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return "its Offset Array input is not finite";
      bounds.add(v);
    }
  if (!bounds.valid()) return "its Offset Array has no input bounds";
  const Vec3 extent = bounds.max - bounds.min;
  ArrayModifier absolute = *array;
  absolute.relative_offset = Vec3(0);
  for (int axis = 0; axis < 3; ++axis) {
    absolute.constant_offset[axis] += array->relative_offset[axis] * extent[axis];
    if (!finite_bits(absolute.constant_offset[axis])) return "its Offset Array has no finite placement step";
  }
  for (Mesh &mesh : meshes) run_modifier(absolute, mesh);
  return {};
}

bool evaluate_preset(const std::vector<blockout::Piece> &pieces, const BlockoutSurface &surface,
                     size_t first, size_t end, std::vector<Entry> &out, WorkerStack &worker) {
  out.resize(end - first);
  bool complete = true;
  for (size_t i = first; i < end; ++i) complete = cached(surface.stacks[i].key, out[i - first]) && complete;
  if (complete) return false;

  std::vector<Mesh> meshes;
  meshes.reserve(out.size());
  std::string failure = worker.prepare(surface.stacks[first]);
  for (size_t i = first; i < end && failure.empty(); ++i) {
    const auto &st = surface.stacks[i];
    const auto &piece = pieces[st.index];
    Mesh &mesh = meshes.emplace_back();
    if (!blockout::piece_shape_mesh(piece, mesh)) {
      failure = "an architectural operand could not be made from its numbers";
      break;
    }
    for (Vec3 &v : mesh.positions) v = st.operand_to_piece.point(v);
    mesh.touch();
    mesh.face_material.resize(mesh.face_count());
    for (size_t f = 0; f < mesh.face_count(); ++f) mesh.face_material[f] = blockout_preset_face_class(piece, (uint32_t)f);
  }
  if (failure.empty())
    for (const auto *modifier : worker.stack) {
      failure = run_compound_modifier(*modifier, meshes);
      if (!failure.empty()) break;
    }
  if (failure.empty())
    for (size_t i = first; i < end; ++i) {
      Mesh &mesh = meshes[i - first];
      const Mat4 inverse = surface.stacks[i].operand_to_piece.inverse();
      for (Vec3 &v : mesh.positions) v = inverse.point(v);
      tidy(mesh);
      failure = unusable(mesh);
      if (!failure.empty()) break;
    }
  for (size_t i = first; i < end; ++i) {
    Entry e;
    e.why = failure;
    if (failure.empty()) e.mesh = std::make_shared<Mesh>(std::move(meshes[i - first]));
    out[i - first] = e;
    keep(surface.stacks[i].key, e);
  }
  g_evaluations.fetch_add(end - first, std::memory_order_relaxed);
  return true;
}

std::string short_name(const char *type) {
  std::string n = type;
  const size_t cut = n.rfind("Modifier");
  if (cut != std::string::npos && cut + 8 == n.size()) n.erase(cut);
  if (n == "SubdivisionSurface") n = "Subdivision";
  return n;
}

std::string modifier_names(const GameObject &piece) {
  std::vector<const Component *> stack;
  blockout_piece_stack(piece, stack);
  std::string names;
  for (const Component *c : stack) names += (names.empty() ? "" : ", ") + short_name(c->type_name());
  return names;
}

/* The piece made a mesh piece from its stack's mesh (ADR 0138): the same id, place and operation; its numbers' work is in the mesh. */
void as_mesh_piece(blockout::Piece &p, const BlockoutSurface::Stack &st, std::shared_ptr<const Mesh> m) {
  p.shape = blockout::Shape::Mesh;
  p.mesh = std::move(m);
  p.mesh_key = st.key;
  p.stacked_intersect = p.op == blockout::Op::Intersect;
  p.stacked_material = st.reframe;
  p.blend = 0.0f;
}

}  // namespace

/* Why a piece does not take this kind of modifier ("" when it does): it reads another object, or it only changes shading. */
std::string blockout_piece_modifier_refusal(const char *type) {
  if (!type || taken(type)) return "";
  if (std::strcmp(type, "BooleanModifier") == 0) return "a Boolean reads another object - on a Blockout, use a Subtract or Intersect piece instead";
  if (std::strcmp(type, "SmoothNormalsModifier") == 0) return "it only changes shading, and the Blockout makes the shading of its result";
  return "it reads another object, which a piece's own shape cannot follow";
}

std::string blockout_piece_stack_refusal(const BlockoutPiece &) { return ""; }

/* ---- Round 546: an opening's repeats (ADR 0150) ---- */

uint64_t blockout_modifiers_hash(const GameObject &g) {
  uint64_t h = kFnvBasis;
  for (const auto &c : g.components)
    if (c->is_modifier()) h = (h ^ hash_component(*c) ^ (c->enabled ? 0x9E3779B97F4A7C15ull : 0)) * kFnvPrime;
  return h;
}

bool blockout_opening_repeat(const Component &c) {
  if (const auto *a = dynamic_cast<const ArrayModifier *>(&c)) return a->fit_type != 2;  // Fit Curve cannot place opening repeats.
  return dynamic_cast<const MirrorModifier *>(&c) != nullptr;
}

namespace {

/* The box of the hole at every placement, in the opening's space: what an Array's relative offset is a multiple of. */
AABB copies_bounds(const BlockoutPiece &bp, const std::vector<Mat4> &at) {
  const Vec3 half(0.5f * bp.width, 0.5f * std::max(0.0f, bp.head - bp.sill), 0.5f * bp.depth), mid(0.0f, 0.5f * (bp.head + bp.sill), 0.0f);
  AABB b;
  for (const Mat4 &m : at)
    for (int k = 0; k < 8; k++) b.add(m.point(mid + Vec3(k & 1 ? half.x : -half.x, k & 2 ? half.y : -half.y, k & 4 ? half.z : -half.z)));
  return b;
}

/* The hole a placement cuts, as what tells two apart: where its middle lands (within `tol` metres) and its axes. The hole and its
 * parts are symmetric across X and across Z through its middle (a box, an arch's sides, a drum; checked for every style), so a copy
 * mirrored onto itself across those cuts the same hole - but not across Y: an arch's head is on top, a sill board below. Axes are
 * compared without units (1e-4), whatever the opening's size. */
bool same_hole(const BlockoutPiece &bp, const Mat4 &a, const Mat4 &b, float tol) {
  const Vec3 mid(0.0f, 0.5f * (bp.head + bp.sill), 0.0f);
  if (length(a.point(mid) - b.point(mid)) > tol) return false;
  for (int c = 0; c < 3; c++) {
    const Vec3 u = normalize(a.column(c)), v = normalize(b.column(c));
    const bool same = length(u - v) <= 1e-4f, flipped = c != 1 && length(u + v) <= 1e-4f;
    if (!same && !flipped) return false;
  }
  return true;
}

bool finite_mat(const Mat4 &m) {
  for (float f : m.m)
    if (!std::isfinite(f)) return false;
  return true;
}

/* One Array's copies of everything placed so far. */
std::vector<Mat4> array_copies(const BlockoutPiece &bp, const ArrayModifier &a, const std::vector<Mat4> &at) {
  std::vector<Mat4> out;
  if (a.mode == 1) {  // (Radial: turned about the opening's own axis, as radial_array turns a mesh about its origin)
    const int n = std::max(1, std::min(a.count, 1000));
    Vec3 ax(0.0f);
    ax[std::max(0, std::min(a.radial_axis, 2))] = 1.0f;
    const bool full = std::fabs(std::fabs(a.radial_angle) - 360.0f) < 1e-3f;
    const float step = n == 1 ? 0.0f : a.radial_angle / (float)(full ? n : n - 1);
    for (int c = 0; c < n; c++)
      for (const Mat4 &m : at) out.push_back(Mat4::rotate(Quat::axis_angle(ax, step * (float)c * kDeg2Rad)) * m);
    return out;
  }
  const AABB b = copies_bounds(bp, at);
  const Vec3 size = b.max - b.min;
  const Vec3 step = Vec3(a.relative_offset.x * size.x, a.relative_offset.y * size.y, a.relative_offset.z * size.z) + a.constant_offset;
  int n = std::max(1, std::min(a.count, 1000));
  if (a.fit_type == 1) {  // (Fit Length: as many steps as fit, as ArrayModifier::modify counts them)
    const float L = a.fit_length, s = length(step);
    n = 1;
    if (std::isfinite(L) && std::isfinite(s) && s > 1e-6f && L > 0.0f) n = (int)std::max(1.0, std::min(1000.0, std::floor(L / s + 1e-4)));
  }
  for (int c = 0; c < n; c++)
    for (const Mat4 &m : at) out.push_back(Mat4::translate(step * (float)c) * m);
  return out;
}

/* A Mirror's: what is placed, and its image across each ticked plane of the opening, axis by axis (as meshops::mirror does). */
std::vector<Mat4> mirror_copies(const MirrorModifier &mm, std::vector<Mat4> at) {
  const bool axes[3] = {mm.x, mm.y, mm.z};
  for (int ax = 0; ax < 3; ax++) {
    if (!axes[ax]) continue;
    Vec3 s(1.0f);
    s[ax] = -1.0f;
    const size_t n = at.size();
    for (size_t i = 0; i < n; i++) at.push_back(Mat4::scale(s) * at[i]);
  }
  return at;
}

}  // namespace

std::vector<Mat4> blockout_opening_placements(const GameObject &opening, std::string *why) {
  std::vector<Mat4> at{Mat4::identity()};
  const BlockoutPiece *bp = opening.get<BlockoutPiece>();
  if (!bp || bp->opening == 0) return at;
  const std::string too_many = strprintf("its Array and Mirror make more than %zu copies: it is built as one opening", kBlockoutOpeningCopies);
  if (opening.id > 0xFFFFFFFFull) {  // (a copy's id keeps the opening's in 32 bits, as a styled window's parts do)
    for (const auto &c : opening.components)
      if (c->is_modifier() && c->enabled && blockout_opening_repeat(*c)) {
        if (why) *why = "its id is too large to number its copies: it is built as one opening";
        break;
      }
    return at;
  }
  for (const auto &c : opening.components) {
    if (!c->is_modifier() || !c->enabled || !blockout_opening_repeat(*c)) continue;
    /* The cap before the copies are made: an Array of 1000 under an Array of 1000 would make a million placements first. */
    size_t times = 1;
    if (const auto *a = dynamic_cast<const ArrayModifier *>(c.get())) times = (size_t)std::max(1, std::min(a->count, 1000));
    else if (const auto *m = dynamic_cast<const MirrorModifier *>(c.get())) times = (size_t)1 << ((m->x ? 1 : 0) + (m->y ? 1 : 0) + (m->z ? 1 : 0));
    if (at.size() * times > 4 * kBlockoutOpeningCopies) {
      if (why) *why = too_many;
      return {Mat4::identity()};
    }
    if (const auto *a = dynamic_cast<const ArrayModifier *>(c.get())) at = array_copies(*bp, *a, at);
    else at = mirror_copies(*static_cast<const MirrorModifier *>(c.get()), std::move(at));
  }
  /* Copies on another copy's hole go (a Mirror of a lone opening lands on itself): the kernel would cut the same hole twice. */
  const float tol = 1e-4f * std::max(1.0f, std::max(bp->width, std::max(bp->head, bp->depth)));
  std::vector<Mat4> kept;
  size_t tipped = 0;
  for (const Mat4 &m : at) {
    if (bp->is_styled_opening() && finite_mat(m) && !(normalize(m.column(1)).y > 1.0f - 1e-6f)) {  // (a Mirror Y, a turn about X or Z: a styled copy's parts would stand on their head or side - its door could not open; a plain hole may)
      tipped++;
      continue;
    }
    if (!finite_mat(m)) {
      if (why) *why = "a number of its Array or Mirror is not finite: it is built as one opening";
      return {Mat4::identity()};
    }
    bool dup = false;
    for (size_t i = 0; i < kept.size() && !dup; i++) dup = same_hole(*bp, kept[i], m, tol);
    if (!dup) kept.push_back(m);
    if (kept.size() > kBlockoutOpeningCopies) {
      if (why) *why = too_many;
      return {Mat4::identity()};
    }
  }
  if (tipped && why) *why = strprintf("%zu of its copies would not stand upright (a Mirror Y, a turn about X or Z) and are left out - its frame and leaf cannot", tipped);
  return kept;
}

namespace {

/* A placement as the copy is made: a mirrored one as its turn (the hole and its parts are symmetric across the opening's local X through
 * its middle, so the turned copy cuts what the mirrored one would), never a negative scale (ADR 0135). */
Mat4 proper(Mat4 p) {
  if (dot(cross(p.column(0), p.column(1)), p.column(2)) < 0.0f) p = p * Mat4::scale(Vec3(-1.0f, 1.0f, 1.0f));
  return p;
}

}  // namespace

std::vector<Mat4> blockout_opening_frames(const GameObject &opening, const Mat4 &world) {
  std::vector<Mat4> out;
  for (const Mat4 &p : blockout_opening_placements(opening)) out.push_back(world * proper(p));
  return out;
}

size_t blockout_opening_copies(const GameObject &opening, const Mat4 &at, size_t first, std::vector<blockout::Piece> &pieces, BlockoutSurface *surface) {
  const std::vector<Mat4> place = blockout_opening_placements(opening);
  if (place.size() < 2 || first >= pieces.size()) return 0;
  const Vec3 a0 = at.column(0), a1 = at.column(1), a2 = at.column(2);
  if (!(std::fabs(dot(cross(a0, a1), a2)) > 1e-12f)) return 0;  // (a flattened opening: no inverse to carry its pieces by)
  const size_t end = pieces.size();
  const bool own = surface && surface->pieces.size() == end;  // (the surface's pieces are the snapshot's, in its order)
  const Mat4 back = at.inverse();
  std::vector<BlockoutSurface::Stack> stacked;
  for (size_t k = 1; k < place.size(); k++) {
    const Mat4 move = at * proper(place[k]) * back;
    for (size_t i = first; i < end; i++) {
      blockout::Piece q = pieces[i];
      q.to_blockout = move * q.to_blockout;
      q.id = blockout_copy_id(q.id, k);
      if (surface) {
        for (const BlockoutSurface::Stack &st : surface->stacks)
          if (st.index == i) {
            stacked.push_back(st);  // (the same key: the copies share one evaluation)
            stacked.back().index = pieces.size();
          }
        if (own) {
          BlockoutSurface::Piece sp = surface->pieces[i];
          sp.id = q.id;
          surface->pieces.push_back(sp);
        }
      }
      pieces.push_back(std::move(q));
    }
  }
  if (surface) surface->stacks.insert(surface->stacks.end(), stacked.begin(), stacked.end());
  return place.size() - 1;
}

/* The piece's enabled modifiers that it takes, in the stack's order (none when the piece takes no stack). */
void blockout_piece_stack(const GameObject &piece, std::vector<const Component *> &out) {
  out.clear();
  const BlockoutPiece *bp = piece.get<BlockoutPiece>();
  if (!bp || !blockout_piece_stack_refusal(*bp).empty()) return;
  const bool opening = bp->opening != 0;  // (round 546: an opening's Array and Mirror are its copies, not part of its hole's stack)
  for (const auto &c : piece.components)
    if (c->is_modifier() && c->enabled && taken(c->type_name()) && instance_refusal(*c).empty() && !(opening && blockout_opening_repeat(*c))) out.push_back(c.get());
}

bool blockout_piece_stack_live(const GameObject &piece) {
  std::vector<const Component *> stack;
  blockout_piece_stack(piece, stack);
  return !stack.empty();
}

static uint64_t modifier_key(const std::vector<const Component *> &stack) {
  if (stack.empty()) return 0;
  uint64_t h = kFnvBasis;
  for (const Component *c : stack) {
    h = (h ^ hash_component(const_cast<Component &>(*c))) * kFnvPrime;  // (hash_component reads only)
    if (const auto *array = fit_curve_array(*c)) {
      const auto *target = fit_curve_target(*array);
      h = hash_mix(hash_mix(h, target ? target->id : 0), array->modifier_dependency_hash());
    } else if (const auto *bend = dynamic_cast<const CurveModifier *>(c)) {
      const auto *target = deform_target(*bend);
      h = hash_mix(hash_mix(h, target ? target->id : 0), bend->modifier_dependency_hash());
    }
  }
  return h ? h : 1;
}

/* Taken modifier types, fields and authored reference dependencies, in stack order. */
uint64_t blockout_piece_stack_hash(const GameObject &piece) {
  std::vector<const Component *> stack;
  blockout_piece_stack(piece, stack);
  return modifier_key(stack);
}

/* The stack run over a piece's shape (a closed mesh in the piece's space), top to bottom, as an object's stack runs (vertex groups
 * carried by run_modifier). The caller passes the components it owns - on the build's worker, clones made by the snapshot. */
void blockout_piece_stack_run(const std::vector<const Component *> &stack, Mesh &m) {
  for (const Component *c : stack) run_modifier(*c, m);
  m.touch();
}

void blockout_piece_stack_note(const GameObject &piece, const blockout::Piece &numbers, size_t index, BlockoutSurface &surface,
                              const Mat4 *operand_to_piece, const Mat4 *cutter_to_opening) {
  BlockoutSurface::Stack st;
  st.index = index;
  st.authored_owner = piece.id;
  if (operand_to_piece && !surface.stacks.empty() && surface.stacks.back().authored_owner == piece.id) {
    const auto &previous = surface.stacks.back();
    st.modifier_key = previous.modifier_key;
    st.modifiers = previous.modifiers;
    st.reference_refusal = previous.reference_refusal;
  } else {
    std::vector<const Component *> stack;
    blockout_piece_stack(piece, stack);
    st.modifier_key = modifier_key(stack);
    if (!st.modifier_key) return;
    for (const Component *c : stack) {
      if (const auto *bend = dynamic_cast<const CurveModifier *>(c)) {
        auto local = std::make_shared<PieceCurve>(*bend);
        if (cutter_to_opening) {
          local->cutter = true;
          local->to_opening = *cutter_to_opening;
          st.modifier_key = mix_bytes(st.modifier_key, cutter_to_opening->m, sizeof(cutter_to_opening->m));
        }
        if (st.reference_refusal.empty()) {
          st.reference_refusal = capture_path(*bend, *local);
          if (!st.reference_refusal.empty())
            st.modifier_key = hash_mix(st.modifier_key, fnv1a(st.reference_refusal.data(), st.reference_refusal.size()));
        }
        st.modifiers.emplace_back(std::move(local));
        continue;
      }
      std::unique_ptr<Component> snapshot(c->clone());
      if (const auto *array = fit_curve_array(*c); array && st.reference_refusal.empty()) {
        auto &local = static_cast<ArrayModifier &>(*snapshot);
        float length = 0.0f;
        st.reference_refusal = snapshot_fit_length(*array, length);
        if (st.reference_refusal.empty()) {
          local.fit_type = 1;
          local.fit_length = length;
          local.curve.clear();
          st.modifier_key = mix_f(st.modifier_key, length);
        } else {
          st.modifier_key = hash_mix(st.modifier_key, fnv1a(st.reference_refusal.data(), st.reference_refusal.size()));
        }
      }
      st.modifiers.emplace_back(std::move(snapshot));
    }
  }
  st.key = (numbers_key(numbers) ^ st.modifier_key) * kFnvPrime;
  if (operand_to_piece) {
    st.reframe = true;
    st.operand_to_piece = *operand_to_piece;
    st.key = mix_bytes(hash_mix(st.key, numbers.id >> 44), operand_to_piece->m, sizeof(operand_to_piece->m));
  }
  surface.stacks.push_back(std::move(st));
}

void blockout_preset_stack_keys(BlockoutSurface &surface, size_t first) {
  if (first >= surface.stacks.size() || !preset_offset_stack(surface.stacks[first])) return;
  uint64_t group = hash_mix(kFnvBasis, surface.stacks.size() - first);
  for (size_t i = first; i < surface.stacks.size(); ++i) group = hash_mix(group, surface.stacks[i].key);
  for (size_t i = first; i < surface.stacks.size(); ++i) surface.stacks[i].key = hash_mix(surface.stacks[i].key, group);
}

size_t blockout_piece_stacks_apply(std::vector<blockout::Piece> &pieces, const BlockoutSurface &surface,
                                  std::string *structured_failure, std::vector<blockout::Skipped> *failures) {
  size_t evaluated = 0;
  const auto apply = [&](const BlockoutSurface::Stack &st, const Entry &e) {
    blockout::Piece &p = pieces[st.index];
    if (!e.why.empty() && (failures || (structured_failure && structured_failure->empty()))) {
      const auto owner = blockout_piece_owner(p.id);
      std::string names;
      for (const auto &mod : st.modifiers) names += (names.empty() ? "" : ", ") + short_name(mod->type_name());
      const std::string reason = e.why + " (" + names + ")";
      if (structured_failure && structured_failure->empty())
        *structured_failure = strprintf("piece %llu %s", (unsigned long long)owner, reason.c_str());
      if (failures && std::none_of(failures->begin(), failures->end(), [&](const blockout::Skipped &entry) {
            return entry.id == owner;
          })) failures->push_back({owner, reason});
    }
    if (e.mesh) as_mesh_piece(p, st, e.mesh);
    if (e.room) p.room_stack = e.room, p.mesh_key = st.key;
  };
  WorkerStack worker;
  for (size_t first = 0; first < surface.stacks.size();) {
    const auto &st = surface.stacks[first];
    if (st.index >= pieces.size()) {
      ++first;
      continue;
    }
    if (!preset_offset_stack(st)) {
      const uint64_t before = g_evaluations.load(std::memory_order_relaxed);
      const Entry e = evaluate(pieces[st.index], st, worker);
      evaluated += g_evaluations.load(std::memory_order_relaxed) != before;
      apply(st, e);
      ++first;
      continue;
    }
    const auto owner = blockout_piece_owner(pieces[st.index].id);
    size_t end = first + 1;
    while (end < surface.stacks.size()) {
      const auto &next = surface.stacks[end];
      if (!next.reframe || next.index >= pieces.size() || blockout_piece_owner(pieces[next.index].id) != owner) break;
      ++end;
    }
    std::vector<Entry> group;
    if (evaluate_preset(pieces, surface, first, end, group, worker)) evaluated += end - first;
    for (size_t i = first; i < end; ++i) apply(surface.stacks[i], group[i - first]);
    first = end;
  }
  return evaluated;
}

/* The picking's part (main thread): the noted pieces made mesh pieces from the cache only - never evaluating - so the faces' owners are
 * named from the meshes the build used. A piece whose stack is not in the cache (evicted, not built yet) stays as its numbers. */
void blockout_piece_stacks_cached(std::vector<blockout::Piece> &pieces, const BlockoutSurface &surface) {
  for (const BlockoutSurface::Stack &st : surface.stacks) {
    if (st.index >= pieces.size()) continue;
    Entry e;
    if (!cached(st.key, e)) continue;
    blockout::Piece &p = pieces[st.index];
    if (e.mesh) as_mesh_piece(p, st, e.mesh);
    if (e.room) p.room_stack = e.room, p.mesh_key = st.key;
  }
}

bool blockout_piece_stacked(const BlockoutSurface &surface, size_t index, const blockout::Piece &piece) {
  if (piece.shape != blockout::Shape::Mesh && !piece.room_stack) return false;
  for (const BlockoutSurface::Stack &st : surface.stacks)
    if (st.index == index) return piece.mesh_key == st.key;  // (the stack's mesh landed; a refused stack leaves the piece's own key)
  return false;
}

namespace {

/* An opening's line in the status (round 546): how many copies its Array and Mirror make, or why it is built once. */
void opening_status(const GameObject &g, std::vector<std::pair<std::string, bool>> &lines) {
  std::string why;
  const size_t copies = blockout_opening_placements(g, &why).size();
  if (copies > 1) lines.push_back({strprintf("'%s' is repeated by its Array and Mirror: %zu copies", g.name.c_str(), copies), false});
  if (!why.empty()) lines.push_back({"'" + g.name + "': " + why, true});
}

}  // namespace

void blockout_piece_stack_status(const GameObject &blockout, std::vector<std::pair<std::string, bool>> &lines) {
  std::vector<const GameObject *> pieces;
  blockout_piece_objects(blockout, pieces);
  size_t stacked = 0;
  std::string first;
  const Blockout *b = blockout.get<Blockout>();
  const blockout::Settings st = b ? b->settings() : blockout::Settings();
  const bool grid = st.path == blockout::Path::Field || (st.path == blockout::Path::Auto && !blockout::crisp_available());
  for (const GameObject *g : pieces) {
    const BlockoutPiece *bp = g->get<BlockoutPiece>();
    bool carries = false;
    for (const auto &c : g->components) carries = carries || (c->is_modifier() && c->enabled);
    if (!bp || !carries) continue;
    if (bp->opening != 0) opening_status(*g, lines);  // (round 546: its copies, or why it has none)
    const std::string why = blockout_piece_stack_refusal(*bp);
    if (!why.empty()) {
      lines.push_back({"'" + g->name + "': its modifiers do nothing - " + why, true});
      continue;
    }
    // Report unsupported modifiers and the distinct Fit Curve limit on opening repeats.
    for (const auto &c : g->components) {
      if (!c->is_modifier() || !c->enabled) continue;
      const std::string no = taken(c->type_name()) ? instance_refusal(*c) : blockout_piece_modifier_refusal(c->type_name());
      if (!no.empty()) lines.push_back({"'" + g->name + "': its " + short_name(c->type_name()) + " does nothing on a piece - " + no, true});
    }
    if (!blockout_piece_stack_live(*g)) continue;
    if (b) {
      const auto &bad = b->state.status.stack_failures;
      const auto no = std::find_if(bad.begin(), bad.end(), [&](const blockout::Skipped &entry) { return entry.id == g->id; });
      if (no != bad.end()) {
        const char *result = b->state.status.refusal.empty() ? " - it is built from its numbers" :
                             b->state.faces_mesh ? " - the last mesh stays" : " - the build was refused";
        lines.push_back({"'" + g->name + "': " + no->why + result, true});
        continue;
      }
    }
    if (grid)  // (ADR 0138: on the grid a piece is as coarse as the cell - a wire or shell thinner than it can go)
      for (const auto &c : g->components) {
        const auto *w = c->enabled ? dynamic_cast<const WireframeModifier *>(c.get()) : nullptr;
        const auto *sh = c->enabled ? dynamic_cast<const SolidifyModifier *>(c.get()) : nullptr;
        const float thin = w ? std::fabs(w->thickness) : sh ? std::fabs(sh->thickness) : 1e30f;
        if (thin < st.cell)
          lines.push_back({strprintf("'%s': its %s (%.3g m) is thinner than the Field Cell (%.3g m) - the grid may lose it", g->name.c_str(), w ? "Wireframe" : "Solidify", thin, st.cell), true});
      }
    if (stacked++ == 0) first = "'" + g->name + "' (" + modifier_names(*g) + ")";
  }
  if (stacked == 1) lines.push_back({first + " is built as a mesh: slower and less exact than its numbers", false});
  else if (stacked > 1) lines.push_back({strprintf("%zu pieces carry modifiers and are built as meshes (%s and %zu more): slower and less exact than numbers", stacked, first.c_str(), stacked - 1), false});
  if (stacked == 0) return;
  size_t entries = 0, bytes = 0;
  blockout_piece_stack_cache_size(entries, bytes);
  lines.push_back({strprintf("Evaluated piece stacks kept: %zu of %zu, %.1f of %.0f MB", entries, kCacheLimit, (double)bytes / 1048576.0, (double)kCacheBytes / 1048576.0), false});
}

uint64_t blockout_piece_stack_evaluations() { return g_evaluations.load(std::memory_order_relaxed); }
uint64_t blockout_piece_curve_samples() { return g_curve_samples.load(std::memory_order_relaxed); }

void blockout_piece_stack_cache_clear() {
  StackCache &c = cache();
  std::lock_guard<std::mutex> hold(c.lock);
  c.entries.clear();
  c.bytes = 0;
}

void blockout_piece_stack_cache_size(size_t &entries, size_t &bytes) {
  StackCache &c = cache();
  std::lock_guard<std::mutex> hold(c.lock);
  entries = c.entries.size(), bytes = c.bytes;
}

size_t blockout_piece_stack_cache_limit(bool in_bytes) { return in_bytes ? kCacheBytes : kCacheLimit; }

}  // namespace bl
