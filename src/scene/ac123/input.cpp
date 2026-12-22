// SPDX-License-Identifier: GPL-2.0-or-later
#include "input.h"
#include "../mesh.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace bl::ac123 {
namespace {
constexpr double eps = kDistanceTolerance;
using Id = uint32_t;

struct Point {
  double x, y, z;
  Point operator-(Point b) const { return {x-b.x, y-b.y, z-b.z}; }
};
double inner(Point a, Point b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
Point normal(Point a, Point b) {
  return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
double norm(Point a) { return std::sqrt(inner(a, a)); }

struct Triangle {
  Id face, v[3];
  Point p[3], n;
  double low, high;
  bool has(Id i) const { return v[0] == i || v[1] == i || v[2] == i; }
};

// Segment vs triangle separating axes, including in-plane axes for coplanar contact.
// Rebase before projection so a distant local origin doesn't hide a small gap.
bool touches(Point a, Point b, const Triangle &t) {
  Point d = b-a;
  auto apart = [&](Point axis) {
    double x = inner(axis, t.p[0]-a), y = inner(axis, t.p[1]-a), z = inner(axis, t.p[2]-a);
    double end = inner(axis, d), margin = eps*norm(axis);
    return std::min({x,y,z}) > std::max(0.,end)+margin ||
           std::max({x,y,z}) < std::min(0.,end)-margin;
  };
  if (apart(t.n) || apart(normal(t.n,d))) return false;
  for (int i = 0; i < 3; ++i) {
    Point side = t.p[(i+1)%3]-t.p[i];
    if (apart(normal(side,d)) || apart(normal(side,t.n))) return false;
  }
  return true;
}

bool crosses(const Triangle &a, const Triangle &b) {
  for (auto axis : {&Point::y, &Point::z}) {
    auto bounds = [axis](const Triangle &t) {
      return std::minmax({t.p[0].*axis, t.p[1].*axis, t.p[2].*axis});
    };
    auto x = bounds(a), y = bounds(b);
    if (x.second+eps < y.first || y.second+eps < x.first) return false;
  }
  int shared = 0, tip = 0;
  for (int i = 0; i < 3; ++i) {
    if (b.has(a.v[i])) ++shared;
    else tip = i;
  }
  if (shared == 3) return true;
  if (shared == 2) {
    // Adjacent faces can overlap only when folded back across their common edge.
    if (inner(a.n,b.n) >= 0) return false;
    int other = 0;
    while (a.has(b.v[other])) ++other;
    return std::abs(inner(b.n,a.p[tip]-b.p[0])) <= eps*norm(b.n) ||
           std::abs(inner(a.n,b.p[other]-a.p[0])) <= eps*norm(a.n);
  }
  // With a shared vertex an additional intersection must reach an opposite edge.
  for (int i = 0; i < 3; ++i) {
    int j = (i+1)%3;
    if (!b.has(a.v[i]) && !b.has(a.v[j]) && touches(a.p[i],a.p[j],b)) return true;
    if (!a.has(b.v[i]) && !a.has(b.v[j]) && touches(b.p[i],b.p[j],a)) return true;
  }
  return false;
}

struct Sets {
  std::vector<Id> parent;
  explicit Sets(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0u); }
  Id root(Id i) {
    while (parent[i] != i) {
      parent[i] = parent[parent[i]];
      i = parent[i];
    }
    return i;
  }
  void join(Id a, Id b) { parent[root(a)] = root(b); }
};

struct Budget {
  uint64_t left;
  const Cancellation &cancel;
  bool take(uint64_t amount = 1) {
    if (amount > left || cancel.cancelled()) return false;
    left -= amount;
    return true;
  }
  InputIssue stopped() const { return cancel.cancelled() ? InputIssue::Cancelled : InputIssue::Budget; }
};

InputIssue triangles(const FitInput &in, Budget &budget, std::vector<Triangle> &out) {
  Mesh mesh;
  for (Vec3 p : in.positions) {
    if (budget.cancel.cancelled()) return InputIssue::Cancelled;
    for (float x : {p.x,p.y,p.z})
      if (!finite_bits(x) || std::abs(x) > 1e6f) return InputIssue::Invalid;
  }
  for (Id v : in.corner_verts) if (v >= in.positions.size()) return InputIssue::Invalid;
  std::vector<Id> local, seen(in.positions.size(),UINT32_MAX);
  for (Id f = 0; f+1 < in.face_offsets.size(); ++f) {
    Id start = in.face_offsets[f], end = in.face_offsets[f+1];
    if (end < start || end > in.corner_verts.size() || end-start < 3) return InputIssue::Invalid;
    uint64_t n = end-start;
    if (n > 4096 || !budget.take(n > 4 ? n*n*n : n)) return budget.stopped();
    for (Id i = start; i < end; ++i) {
      Id &last = seen[in.corner_verts[i]];
      if (last == f) return InputIssue::Degenerate;
      last = f;
    }
    // Rebase only the triangulator's scratch face. Its float signed area loses
    // concave corners far from the origin. Keep the original coordinates below.
    mesh.face_offsets = {0,end-start};
    mesh.corner_verts.resize(end-start);
    mesh.positions.resize(end-start);
    std::iota(mesh.corner_verts.begin(),mesh.corner_verts.end(),0u);
    Vec3 origin = in.positions[in.corner_verts[start]];
    for (Id i = start; i < end; ++i)
      mesh.positions[i-start] = in.positions[in.corner_verts[i]]-origin;
    meshops::triangulate_face_local(mesh, 0, local);
    if (local.size() != 3*(n-2)) return InputIssue::Degenerate;
    for (size_t i = 0; i < local.size(); i += 3) {
      Triangle t{};
      t.face = f;
      for (int j = 0; j < 3; ++j) {
        t.v[j] = in.corner_verts[start+local[i+j]];
        Vec3 p = in.positions[t.v[j]];
        t.p[j] = {p.x,p.y,p.z};
      }
      auto [a,b,c] = t.p;
      t.n = normal(b-a,c-a);
      if (norm(t.n) <= eps*std::max({norm(b-a),norm(c-a),norm(c-b)})) return InputIssue::Degenerate;
      t.low = std::min({a.x,b.x,c.x});
      t.high = std::max({a.x,b.x,c.x});
      out.push_back(t);
    }
  }
  return InputIssue::None;
}

InputIssue intersections(const std::vector<Triangle> &ts, Budget &budget) {
  std::vector<Id> order(ts.size());
  std::iota(order.begin(),order.end(),0u);
  std::sort(order.begin(),order.end(),[&](Id a, Id b) {
    return ts[a].low == ts[b].low ? a < b : ts[a].low < ts[b].low;
  });
  for (size_t i = 0; i < order.size(); ++i) {
    const Triangle &a = ts[order[i]];
    for (size_t j = i+1; j < order.size(); ++j) {
      const Triangle &b = ts[order[j]];
      if (b.low > a.high+eps) break;
      if (!budget.take()) return budget.stopped();
      if (crosses(a,b)) return InputIssue::Intersection;
    }
  }
  return InputIssue::None;
}

struct Component {
  std::vector<Id> tris;
  int64_t vertices = 0, edges = 0;
};

Id next_corner(Id i) { return i%3 == 2 ? i-2 : i+1; }

InputIssue topology(const std::vector<Triangle> &ts, size_t vertices, Budget &budget,
                    std::vector<Component> &groups, std::vector<InputShell> &shells) {
  Sets components(ts.size()), fans(3*ts.size()), loops(vertices);
  std::map<std::pair<Id,Id>,Id> edges;
  auto vertex = [&](Id i) { return ts[i/3].v[i%3]; };
  for (Id i = 0; i < ts.size()*3; ++i) {
    if (!budget.take()) return budget.stopped();
    Id a = vertex(i), b = vertex(next_corner(i));
    auto inserted = edges.emplace(std::minmax(a,b),i);
    if (inserted.second) continue;
    Id &other = inserted.first->second;
    if (other == UINT32_MAX || vertex(other) == a) return InputIssue::Ambiguous;
    components.join(i/3,other/3);
    fans.join(i,next_corner(other));
    fans.join(next_corner(i),other);
    other = UINT32_MAX;
  }
  std::vector<Id> group(ts.size(),UINT32_MAX), first(vertices,UINT32_MAX);
  for (Id i = 0; i < ts.size(); ++i) {
    Id &g = group[components.root(i)];
    if (g == UINT32_MAX) {
      g = Id(groups.size());
      groups.emplace_back();
      shells.emplace_back();
    }
    groups[g].tris.push_back(i);
    auto &faces = shells[g].faces;
    if (faces.empty() || faces.back() != ts[i].face) faces.push_back(ts[i].face);
    for (Id j = 3*i; j < 3*i+3; ++j) {
      Id &seen = first[vertex(j)];
      if (seen == UINT32_MAX) {
        seen = j;
        ++groups[g].vertices;
      } else if (fans.root(seen) != fans.root(j)) return InputIssue::Ambiguous;
    }
  }
  for (const auto &entry : edges) {
    auto [a,b] = entry.first;
    Id g = group[components.root(first[a]/3)];
    ++groups[g].edges;
    if (entry.second == UINT32_MAX) continue;
    // A connected vertex fan gives degree two on the boundary. Each cycle closes once.
    if (loops.root(a) == loops.root(b)) ++shells[g].boundaries;
    else loops.join(a,b);
  }
  return InputIssue::None;
}

double solid_angle(const Triangle &t, Point p) {
  Point a = t.p[0]-p, b = t.p[1]-p, c = t.p[2]-p;
  double x = norm(a), y = norm(b), z = norm(c);
  return 2*std::atan2(inner(a,normal(b,c)), x*y*z+inner(a,b)*z+inner(b,c)*x+inner(c,a)*y);
}

InputIssue classify(const std::vector<Triangle> &ts, const std::vector<Component> &groups,
                    std::vector<InputShell> &shells, Budget &budget) {
  bool open = false;
  for (size_t i = 0; i < groups.size(); ++i) {
    const Component &g = groups[i];
    InputShell &s = shells[i];
    int64_t chi = g.vertices-g.edges+int64_t(g.tris.size());
    int64_t handles = 2-chi-int64_t(s.boundaries);
    if (handles < 0 || handles%2) return InputIssue::Ambiguous;
    s.holes = size_t(handles/2);
    s.watertight = !s.boundaries;
    if (!s.watertight) {
      open = s.thin = true;
      continue;
    }
    Point p = ts[g.tris.front()].p[0];
    double volume6 = 0, area2 = 0;
    for (Id id : g.tris) {
      const Triangle &t = ts[id];
      volume6 += inner(t.p[0]-p,t.n);
      area2 += norm(t.n);
    }
    double thickness = 2*std::abs(volume6)/(3*area2);
    if (thickness <= eps) return InputIssue::Ambiguous;
    s.thin = thickness <= 0.001;
    // After excluding crossings, one surface vertex represents the whole component.
    for (size_t j = 0; j < groups.size(); ++j) {
      if (!budget.take()) return budget.stopped();
      if (i == j || shells[j].boundaries) continue;
      double angle = 0;
      for (Id id : groups[j].tris) {
        if (!budget.take()) return budget.stopped();
        angle += solid_angle(ts[id],p);
      }
      double winding = std::abs(angle)/(4*std::acos(-1.));
      if (std::abs(winding-1) < 1e-6) ++s.depth;
      else if (!(winding < 1e-6)) return InputIssue::Ambiguous;
    }
  }
  return open ? InputIssue::Open : InputIssue::None;
}
}  // namespace

InputAnalysis analyze_input(const FitInput &in, const Cancellation &cancel) {
  if (cancel.cancelled()) return {InputIssue::Cancelled,{}};
  uint64_t n = in.corner_verts.size(), v = in.positions.size();
  if (!n || !v || n > UINT32_MAX/3 || v > UINT32_MAX || in.face_offsets.size() < 2 ||
      in.face_offsets.size() > n/3+1 || in.face_offsets.front() || in.face_offsets.back() != n)
    return {};
  Budget budget{in.work_limit,cancel};
  // Conservative scratch estimate includes map nodes, growing vectors and mesh copy.
  if (1024*n+64*v > in.byte_limit || !budget.take(n+v)) return {budget.stopped(),{}};
  std::vector<Triangle> ts;
  ts.reserve(size_t(n));
  InputIssue issue = triangles(in,budget,ts);
  std::vector<Component> groups;
  std::vector<InputShell> shells;
  if (issue == InputIssue::None) issue = topology(ts,size_t(v),budget,groups,shells);
  if (issue == InputIssue::None) issue = intersections(ts,budget);
  if (issue == InputIssue::None) issue = classify(ts,groups,shells,budget);
  if (cancel.cancelled()) issue = InputIssue::Cancelled;
  if (issue != InputIssue::None && issue != InputIssue::Open) shells.clear();
  return {issue,std::move(shells)};
}
}  // namespace bl::ac123
