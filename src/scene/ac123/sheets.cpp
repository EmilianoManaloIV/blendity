// SPDX-License-Identifier: GPL-2.0-or-later
#include "sheets.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>
#include <set>

namespace bl::ac123 {
namespace {
using Index = uint32_t;
using Links = std::map<Index, Index>;
enum class Topology { Open, Closed, Nonmanifold, Cancelled };

// Each vertex link must be one directed path (rim) or one cycle (interior).
// A branching link also catches repeated directed edges and inconsistent winding.
bool single_fan(const Links &next) {
  std::set<Index> incoming;
  for (auto edge : next)
    if (!incoming.insert(edge.second).second) return false;
  Index start = next.begin()->first;
  for (auto edge : next)
    if (!incoming.count(edge.first)) start = edge.first;
  Index current = start;
  for (size_t i = 0; i < next.size(); ++i) {
    auto it = next.find(current);
    if (it == next.end()) return false;
    current = it->second;
    if (current == start) return i + 1 == next.size();
  }
  return !next.count(current);
}

Topology topology(const FitInput &in, const Cancellation &cancel) {
  std::map<Index, Links> fans;
  std::map<Index, std::set<Index>> graph;
  for (size_t f = 1; f < in.face_offsets.size(); ++f) {
    if (cancel.cancelled()) return Topology::Cancelled;
    Index first = in.face_offsets[f-1], end = in.face_offsets[f];
    std::set<Index> seen;
    for (Index i = first; i < end; ++i) {
      Index a = in.corner_verts[i], b = in.corner_verts[i+1 == end ? first : i+1];
      Index prev = in.corner_verts[i == first ? end-1 : i-1];
      if (!seen.insert(a).second || !fans[a].emplace(prev, b).second)
        return Topology::Nonmanifold;
      graph[a].insert(b);
      graph[b].insert(a);
    }
  }
  for (const auto &fan : fans) {
    if (cancel.cancelled()) return Topology::Cancelled;
    if (!single_fan(fan.second)) return Topology::Nonmanifold;
  }

  // Every connected component needs a boundary, including in mixed selections.
  while (!graph.empty()) {
    std::vector<Index> todo{graph.begin()->first};
    bool rim = false;
    while (!todo.empty()) {
      if (cancel.cancelled()) return Topology::Cancelled;
      auto it = graph.find(todo.back());
      todo.pop_back();
      if (it == graph.end()) continue;
      rim |= it->second.size() > fans.at(it->first).size();
      todo.insert(todo.end(), it->second.begin(), it->second.end());
      graph.erase(it);
    }
    if (!rim) return Topology::Closed;
  }
  return Topology::Open;
}

// Evaluate planar and sidedness predicates before rounding the output hull.
struct Direction {
  double x, y, z;
  Direction cross(Direction b) const { return {y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}; }
  double dot(Direction b) const { return x*b.x + y*b.y + z*b.z; }
  Direction unit() const {
    const double len = std::sqrt(dot(*this));
    return len > 0 ? Direction{x/len, y/len, z/len} : Direction{};
  }
};

Direction delta(Vec3 a, Vec3 b) {
  return {double(a.x)-b.x, double(a.y)-b.y, double(a.z)-b.z};
}

bool prism(const std::vector<Vec3> &face, float depth, SheetSide side, Part &part) {
  const Index n = Index(face.size());
  Direction normal = delta(face[1], face[0]).cross(delta(face[2], face[0])).unit();
  if (!(normal.dot(normal) > 0.99f)) return false;
  // Require every other corner strictly inside each directed half-plane.
  // Merely checking consecutive turns would accept a star polygon.
  for (Index i = 0; i < n; ++i) {
    Index j = (i+1)%n;
    Direction inward = normal.cross(delta(face[j], face[i]).unit());
    if (!(std::abs(normal.dot(delta(face[i], face[0]))) <= kDistanceTolerance)) return false;
    for (Index k = 0; k < n; ++k)
      if (k != i && k != j && !(inward.dot(delta(face[k], face[i])) > kDistanceTolerance))
        return false;
  }
  float low = side == SheetSide::Positive ? 0 : side == SheetSide::Negative ? -depth : -depth/2;
  part.shape = Shape::Hull;
  auto &h = part.hull;
  for (float offset : {low, low + depth})
    for (Vec3 v : face) {
      Vec3 point{float(v.x + normal.x*offset), float(v.y + normal.y*offset), float(v.z + normal.z*offset)};
      if (std::abs(normal.dot(delta(point, v))-offset) > kDistanceTolerance) return false;
      h.vertices.push_back(point);
    }
  for (Index i = 1; i+1 < n; ++i) {
    h.triangles.push_back({0, i+1, i});
    h.triangles.push_back({n, n+i, n+i+1});
  }
  for (Index i = 0; i < n; ++i) {
    Index j = (i+1)%n;
    h.triangles.push_back({i, j, n+j});
    h.triangles.push_back({i, n+j, n+i});
    if (!(std::abs(normal.dot(delta(h.vertices[n+i], h.vertices[i]))-depth) <= kDistanceTolerance))
      return false;
  }
  return valid_part(part);
}

// Keep translation, endpoint and radius in double until the separation test.
// Adding them individually in float can round both increments away.
struct Bounds {
  double lo[3]{}, hi[3]{};
  bool empty = true;
  void add(Direction v) {
    const double xyz[] = {v.x, v.y, v.z};
    for (int i = 0; i < 3; ++i) {
      lo[i] = empty ? xyz[i] : std::min(lo[i], xyz[i]);
      hi[i] = empty ? xyz[i] : std::max(hi[i], xyz[i]);
    }
    empty = false;
  }
};

Bounds protected_bounds(const Part &p) {
  Bounds box;
  const Quat q = p.rotation;
  const Direction u{q.x, q.y, q.z};
  const double norm = u.dot(u) + double(q.w)*q.w;
  double rotation_guard = 0;
  auto add = [&](Direction v) {
    // Float normalization and the two cross products in Quat::rotate can
    // lose low bits even on an axis whose final extent is near zero.
    if (u.dot(u) > 0)
      rotation_guard = std::max(rotation_guard, 64 * std::numeric_limits<float>::epsilon() *
                                std::sqrt(v.dot(v)));
    const Direction t = u.cross(v), r = u.cross(t);
    // Cover the stored rotation and its normalized equivalent.
    for (double scale : {2.0, 2.0/norm})
      box.add({p.center.x + v.x + scale*(q.w*t.x + r.x),
               p.center.y + v.y + scale*(q.w*t.y + r.y),
               p.center.z + v.z + scale*(q.w*t.z + r.z)});
  };
  if (p.shape == Shape::Hull) {
    for (Vec3 v : p.hull.vertices) add({v.x, v.y, v.z});
  } else if (p.shape == Shape::Box) {
    for (double x : {-0.5, 0.5})
      for (double y : {-0.5, 0.5})
        for (double z : {-0.5, 0.5}) add({p.size.x*x, p.size.y*y, p.size.z*z});
  } else {
    const double half = p.shape == Shape::Capsule ? 0.5*p.height - p.radius : 0;
    add({0, half, 0});
    add({0, -half, 0});
    for (int i = 0; i < 3; ++i) {
      box.lo[i] -= p.radius;
      box.hi[i] += p.radius;
    }
  }
  for (int i = 0; i < 3; ++i) {
    box.lo[i] -= rotation_guard;
    box.hi[i] += rotation_guard;
    // Also include the stored coordinates if translation rounds outwards.
    box.lo[i] = std::min(box.lo[i], double(float(box.lo[i])));
    box.hi[i] = std::max(box.hi[i], double(float(box.hi[i])));
  }
  return box;
}

bool separated(const Bounds &a, const Bounds &b) {
  for (int i = 0; i < 3; ++i)
    if (a.lo[i]-b.hi[i] > kDistanceTolerance || b.lo[i]-a.hi[i] > kDistanceTolerance)
      return true;
  return false;
}
}  // namespace

FitResult fit_sheets(const FitInput &in, float depth, SheetSide side, const Cancellation &cancel) {
  auto fail = [&](Status status, const char *code, const char *repair, Severity severity = Severity::Error) {
    FitResult result;
    result.token = in.token;
    result.status = status;
    Diagnostic d;
    d.stage = "sheets";
    d.code = code;
    d.repair = repair;
    d.owner = in.token.owner;
    d.severity = severity;
    result.diagnostics.push_back(d);
    return result;
  };
  Status status = validate_input(in, cancel);
  if (status != Status::Ready)
    return fail(status, "sheet_input", "Check the geometry and request settings.");
  if (!finite_bits(depth) || !(depth > kDistanceTolerance && depth <= 1e6f) ||
      (side != SheetSide::Positive && side != SheetSide::Negative && side != SheetSide::Centered))
    return fail(Status::Invalid, "sheet_depth", "Choose a side and a finite positive thickness.");
  if (in.padding != 0 || in.previous || !in.selected_faces.empty() || !in.excluded_faces.empty())
    return fail(Status::Unsupported, "sheet_options", "Use a fresh sheet selection with zero padding.");
  const size_t count = in.face_offsets.size()-1;
  if (count > size_t(in.limit) || in.corner_verts.size() > count * (kMaxHullVertices/2) ||
      in.protected_volumes.size() > in.work_limit / count ||
      in.corner_verts.size() * 1024 + count * 512 > in.byte_limit ||
      in.corner_verts.size() * 32 + count * in.protected_volumes.size() > in.work_limit)
    return fail(Status::BudgetExceeded, "sheet_budget", "Reduce the face count or increase the fit budget.");
  for (size_t f = 0; f < count; ++f) {
    Index n = in.face_offsets[f+1] - in.face_offsets[f];
    if (n < 3 || n > kMaxHullVertices/2)
      return fail(Status::Unsupported, "sheet_size", "Split faces into convex panels of 3 to 32 corners.");
  }
  auto kind = topology(in, cancel);
  if (kind == Topology::Cancelled) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
  if (kind == Topology::Nonmanifold)
    return fail(Status::Unresolved, "sheet_nonmanifold", "Split nonmanifold vertices and edges and check winding.",
                Severity::Warning);
  if (kind == Topology::Closed)
    return fail(Status::Unsupported, "sheet_closed", "Use solid fitting for closed components.");

  // Include the cost of copying protected geometry and metadata into the result.
  uint64_t remaining = in.byte_limit - in.corner_verts.size()*1024 - count*512;
  auto reserve = [&](size_t bytes) {
    if (bytes > remaining) return false;
    remaining -= bytes;
    return true;
  };
  if (!reserve(in.options.size()) || !reserve(in.dependencies.size()))
    return fail(Status::BudgetExceeded, "sheet_metadata", "Increase the fit memory budget.");
  std::vector<Bounds> openings;

  for (const Part &volume : in.protected_volumes) {
    if (cancel.cancelled()) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
    if (!reserve(sizeof(Part) + 2*sizeof(Bounds)) || !reserve(volume.material.size()) ||
        !reserve(volume.hull.vertices.size()*sizeof(Vec3)) ||
        !reserve(volume.hull.triangles.size()*sizeof(std::array<Index, 3>)))
      return fail(Status::BudgetExceeded, "sheet_protection", "Increase the fit memory budget.");
    openings.push_back(protected_bounds(volume));
  }
  FitResult result;
  result.token = in.token;
  Compound set;
  set.owner = in.token.owner;
  set.source = in.token.source;
  set.options = in.options;
  set.dependencies = in.dependencies;
  set.moving = in.moving;
  set.limit = in.limit;
  set.high_water = in.allocation_floor;
  for (size_t f = 0; f < count; ++f) {
    if (cancel.cancelled()) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
    auto id = allocate_id(set.high_water);
    if (!id) return fail(Status::BudgetExceeded, "sheet_id", "No part IDs remain.");
    Part part;
    part.id = *id;
    std::vector<Vec3> face;
    for (Index i = in.face_offsets[f]; i < in.face_offsets[f+1]; ++i)
      face.push_back(in.positions[in.corner_verts[i]]);
    if (!prism(face, depth, side, part))
      return fail(Status::Unresolved, "sheet_face", "Split into planar convex faces and check thickness.");
    Bounds panel;
    for (Vec3 p : part.hull.vertices) panel.add({p.x, p.y, p.z});
    for (const Bounds &opening : openings) {
      if (cancel.cancelled()) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
      if (separated(panel, opening)) continue;
      auto conflict = fail(Status::Unresolved, "sheet_opening", "Check protected space or change thickness or side.");
      auto &d = conflict.diagnostics.front();
      if (!in.face_ids.empty()) d.feature = in.face_ids[f];
      Vec3 position;
      for (int axis = 0; axis < 3; ++axis)
        position[axis] = float(0.5 * (std::max(panel.lo[axis], opening.lo[axis]) +
                                     std::min(panel.hi[axis], opening.hi[axis])));
      d.position = position;
      return conflict;
    }
    set.parts.push_back(std::move(part));
  }
  status = validate_compound(set);
  if (status != Status::Ready) return fail(status, "sheet_result", "Check panel dimensions and fit settings.");
  if (cancel.cancelled()) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
  result.protected_volumes.reserve(in.protected_volumes.size());
  for (const Part &volume : in.protected_volumes) {
    if (cancel.cancelled()) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
    result.protected_volumes.push_back(volume);
  }
  result.compound = std::move(set);
  result.cost = count;
  if (cancel.cancelled()) return fail(Status::Cancelled, "sheet_cancel", "Retry the fit.");
  result.status = Status::Ready;
  return result;
}
}  // namespace bl::ac123
