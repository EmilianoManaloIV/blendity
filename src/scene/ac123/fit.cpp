// SPDX-License-Identifier: GPL-2.0-or-later
#include "fit.h"
#include "../../editor/artist126/physics/a126_physics_angles.h"
#include "../../editor/artist126/physics/a126_physics_stairs.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>
#include <tuple>

#include "../mesh.h"
#include "adaptive.h"
#include "budget.h"
#include "cache.h"
#include "hulls.h"
#include "input.h"
#include "merge.h"
#include "metrics.h"
#include "oriented.h"
#include "profiles.h"
#include "voids.h"

namespace bl::ac123 {
namespace {
using artist126::physics::StairChoice;

FitResult failure(const FitInput &in, Status status, const char *code, std::string repair,
                  const Part *part = nullptr) {
  FitResult result;
  result.token = in.token;
  result.status = status;
  Diagnostic d;
  d.stage = "fit";
  d.owner = in.token.owner;
  d.code = code;
  d.repair = std::move(repair);
  if (part) {
    d.part = part->id;
    d.position = part->center;
  }
  result.diagnostics.push_back(std::move(d));
  return result;
}

bool settings(const FitInput &in, ProfileSettings &profile) {
  profile = profile_defaults(ProfileId::Architecture);
  return in.options.empty() || (decode_profile(in.options, profile) && profile.limit == in.limit &&
                                profile.padding == in.padding && profile.moving == in.moving);
}

// Removing a partial shell changes the interior. Never measure that surface
// with a closed-solid parity test, or fill a cavity by excluding its wall.
bool complete_regions(const FitInput &in, const InputAnalysis &analysis) {
  if (in.excluded_faces.empty()) return true;
  if (!analysis.solid() || !in.selected_faces.empty()) return false;
  std::set<uint64_t> omitted(in.excluded_faces.begin(), in.excluded_faces.end());
  if (omitted.size() >= in.face_ids.size()) return false;
  for (auto &shell : analysis.shells) {
    if (shell.depth) return false;
    size_t skipped = 0;
    for (auto f : shell.faces) skipped += omitted.count(in.face_ids[f]);
    if (skipped && skipped != shell.faces.size()) return false;
  }
  return true;
}

// Analysis has already checked the triangulation. Use the same boundary for
// parity, volume sampling and convex decomposition, retaining the original
// snapshot and source face IDs for ownership and refit.
FitInput triangles(const FitInput &in, const Cancellation &cancel) {
  FitInput t = in;
  // Metrics probe local geometry. The snapshot stores route feet in world metres.
  if (!t.routes.empty()) {
    const auto local = in.world.inverse();
    for (auto &route : t.routes)
      for (auto &foot : route) foot = local.point(foot);
  }
  Mesh mesh;
  t.corner_verts.clear();
  t.face_offsets.clear();
  // Evaluate the entire reconstructed set after selection reconciliation.
  t.selected_faces.clear();
  t.excluded_faces.clear();
  std::set<uint64_t> omitted(in.excluded_faces.begin(), in.excluded_faces.end());
  t.face_ids.clear();
  t.face_offsets.push_back(0);
  std::vector<uint32_t> local;
  for (size_t f = 0; f + 1 < in.face_offsets.size(); ++f) {
    if (cancel.cancelled()) break;
    if (!omitted.empty() && omitted.count(in.face_ids[f])) continue;
    const auto start = in.face_offsets[f], count = in.face_offsets[f + 1] - start;
    mesh.face_offsets = {0, count};
    mesh.positions.resize(count);
    mesh.corner_verts.resize(count);
    std::iota(mesh.corner_verts.begin(), mesh.corner_verts.end(), 0u);
    const Vec3 origin = in.positions[in.corner_verts[start]];
    for (uint32_t i = 0; i < count; ++i) mesh.positions[i] = in.positions[in.corner_verts[start + i]] - origin;
    meshops::triangulate_face_local(mesh, 0, local);
    for (uint32_t j : local) {
      t.corner_verts.push_back(in.corner_verts[in.face_offsets[f] + j]);
      if (t.corner_verts.size() % 3 == 0) t.face_offsets.push_back(uint32_t(t.corner_verts.size()));
    }
  }
  return t;
}

// All producers and manual edits converge here. Do not pad a retained part again.
FitResult evaluate(const FitInput &in, FitResult r, const ProfileSettings &profile, const FitInput &surface,
                   bool solid, const Cancellation &cancel, const RouteCheck &check_route,
                   const InputAnalysis *angled = nullptr, const std::vector<Part> *stairs = nullptr,
                   const std::optional<std::array<uint32_t, 2>> &hybrid = {}) {
  auto &set = r.compound;
  if (r.token != in.token || set.owner != in.token.owner || set.source != in.token.source ||
      set.limit != in.limit || set.padding != in.padding || set.moving != in.moving ||
      set.options != in.options || set.dependencies != in.dependencies)
    return failure(in, Status::Stale, "source", "Refresh the preview after changing the mesh or settings.");
  if (r.status != Status::Ready || !valid_compound(set))
    return failure(in, Status::Invalid, "parts", "Check part dimensions, identifiers and limits.");
  VoidMap map;
  map.complete = true;
  map.exclusions = in.protected_volumes;
  map.openings = r.protected_volumes;
  for (const Part &part : set.parts) {
    if (cancel.cancelled()) return failure(in, Status::Cancelled, "cancelled", "Request a fresh preview.");
    if (!part.trigger && !preserves_openings(map, part))
      return failure(in, Status::Unresolved, "protected",
                     "Move the part or reduce padding to preserve the opening.", &part);
  }
  std::vector<Part> player, props;
  if (hybrid) {
    for (const auto &p : set.parts) {
      if (p.mask == (*hybrid)[0]) player.push_back(p);
      else if (p.mask == (*hybrid)[1]) props.push_back(p);
      else return failure(in, Status::Unresolved, "stairs.hybrid_filters",
                          "Keep separate player and prop filters on the stair parts.");
    }
  }
  {
    const auto &walking_parts = hybrid ? player : set.parts;
    const auto m = measure_fit(surface, walking_parts, solid, 12, cancel);
    // Sheets have measurable coverage but no interior volume.
    if (m.status != Status::Ready && (solid || m.status != Status::Unresolved))
      return failure(in, m.status, "measurement", "Check geometry and sampling limits.");
    if (m.blocked || m.observation == Observation::Blocked)
      return failure(in, Status::Unresolved, "blocked", "Keep the required passage open.");
    // The sampled missed fraction and excess volume are display metrics.
    // Profile limits are distances in local metres, including padded corners.
    FitDistanceBounds bounds{Status::Unsupported};
    if (angled) bounds = artist126::physics::angled_distance_bounds(in, *angled, set.parts, cancel);
    auto distance = [&](const std::vector<Part> &parts) {
      if (stairs) {
        auto proof = artist126::physics::stair_distance_bounds(in, *stairs, parts, cancel);
        if ((proof.status == Status::Ready && proof.missed <= profile.max_missed &&
             proof.excess <= profile.max_excess) || proof.status == Status::Cancelled) return proof;
        // The generic proof can be tighter at exact limits.
        auto generic = fit_distance_bounds(surface, parts, solid, cancel);
        if (generic.status == Status::Ready && proof.status == Status::Ready) {
          generic.missed = std::min(proof.missed, generic.missed);
          generic.excess = std::min(proof.excess, generic.excess);
        }
        return generic.status == Status::Ready || proof.status != Status::Ready ? generic : proof;
      }
      return fit_distance_bounds(surface, parts, solid, cancel);
    };
    if (bounds.status == Status::Unsupported) bounds = distance(walking_parts);
    if (hybrid && bounds.status == Status::Ready) {
      auto second = distance(props);
      bounds.status = second.status;
      bounds.missed = std::max(bounds.missed, second.missed);
      bounds.excess = std::max(bounds.excess, second.excess);
    }
    if (bounds.status != Status::Ready)
      return failure(in, bounds.status, "distance_bounds",
                     "Cannot bound fitting distances. Check the geometry and work limits.");
    if (!(bounds.missed >= 0 && bounds.missed <= profile.max_missed && bounds.excess >= 0 &&
          bounds.excess <= profile.max_excess)) {
      auto rejected = failure(in, Status::Unresolved, "error", "Reduce padding or increase fitting accuracy.");
      auto &d = rejected.diagnostics.front();
      const bool missed = !(bounds.missed >= 0 && bounds.missed <= profile.max_missed);
      d.units = "m";
      d.observed = missed ? bounds.missed : bounds.excess;
      d.limit = missed ? profile.max_missed : profile.max_excess;
      return rejected;
    }
    r.missed = m.missed;
    r.excess = m.excess;
    r.uncertainty = std::max(r.uncertainty, m.uncertainty);
    r.observation = m.observation;
    if (set.sampled) r.observation = Observation::Unknown;
  }
  // A sampled volume estimate never certifies a route. Require fresh sweep
  // evidence for each candidate and discard previous evidence after edits.
  r.route_checks.clear();
  Compound player_set;
  if (hybrid && !in.routes.empty()) {
    player_set = set;
    player_set.parts = std::move(player);
  }
  for (size_t i = 0; i < in.routes.size(); ++i) {
    if (!check_route)
      return failure(in, Status::Unsupported, "route_verifier",
                     "Supply an avatar sweep for each required route.");
    auto verdict = check_route(in, hybrid ? player_set : set, i, cancel);
    if (cancel.cancelled()) return failure(in, Status::Cancelled, "cancelled", "Request a fresh preview.");
    if (verdict != Observation::Pass)
      return failure(in, Status::Unresolved, "route", "Resolve blocked or uncertain route clearance.");
    r.route_checks.push_back(verdict);
  }
  // Pass here is the constraint verdict from separating projections and
  // required sweeps. Keep coverage uncertainty and sampled warnings intact.
  if (!in.protected_volumes.empty() || !r.protected_volumes.empty() || !in.routes.empty())
    r.observation = Observation::Pass;
  const auto budget = allocate_scene_budget({set}, {UINT64_MAX, UINT64_MAX});
  if (!budget.valid || !budget.fits)
    return failure(in, Status::BudgetExceeded, "cost", "Check the part budget and locked parts.");
  r.cost = budget.requested.simulation;
  const auto status = check_apply(in, r, in.token, cancel);
  if (status != Status::Ready)
    return failure(in, status, "apply", "Check the transform and retained identifiers.");
  sort_diagnostics(r.diagnostics);
  return r;
}

// Associate whole source faces with their closest generated region. Use source
// IDs only, never the order of a previous preview or a saved part index.
double distance_to_part(Vec3 point, const Part &p) {
  Vec3 q = p.rotation.conjugate().rotate(point - p.center);
  if (p.shape == Shape::Hull) {
    double outside = 0;
    for (auto t : p.hull.triangles) {
      Vec3 a = p.hull.vertices[t[0]];
      auto n = normalize(cross(p.hull.vertices[t[1]] - a, p.hull.vertices[t[2]] - a));
      outside = std::max(outside, double(dot(q - a, n)));
    }
    return outside;
  }
  if (p.shape == Shape::Box) {
    Vec3 d = Vec3(std::abs(q.x), std::abs(q.y), std::abs(q.z)) - p.size * 0.5f;
    return length(vmax(d, Vec3{}));
  }
  if (p.shape == Shape::Capsule) {
    float half = std::max(0.f, p.height * 0.5f - p.radius);
    q.y -= std::clamp(q.y, -half, half);
  }
  return std::max(0.f, length(q) - p.radius);
}

PartFaces provenance(const FitInput &in, const Compound &set, const Cancellation &cancel) {
  PartFaces result;
  std::set<uint64_t> omitted(in.excluded_faces.begin(), in.excluded_faces.end());
  for (size_t f = 0; f < in.face_ids.size(); ++f) {
    if (cancel.cancelled()) return {};
    if (omitted.count(in.face_ids[f])) continue;
    Vec3 center;
    for (auto i = in.face_offsets[f]; i < in.face_offsets[f + 1]; ++i)
      center += in.positions[in.corner_verts[i]];
    center = center / float(in.face_offsets[f + 1] - in.face_offsets[f]);
    double best = HUGE_VAL;
    uint64_t id = 0;
    for (const auto &p : set.parts) {
      double distance = distance_to_part(center, p);
      if (distance < best) {
        best = distance;
        id = p.id;
      }
    }
    if (id) result[id].push_back(in.face_ids[f]);
  }
  return result;
}

using StairMasks = std::optional<std::array<uint32_t, 2>>;

// The same landing belongs to both audiences. Match its source faces once
// per filter and allocate both channels from the same owner high-water mark.
Compound channel(Compound set, uint32_t mask) {
  auto &parts = set.parts;
  parts.erase(std::remove_if(parts.begin(), parts.end(), [mask](const Part &p) {
    return p.mask != mask;
  }), parts.end());
  return set;
}

PartFaces associations(const FitInput &in, const Compound &set, const Cancellation &cancel,
                       const StairMasks &masks) {
  if (!masks) return provenance(in, set, cancel);
  PartFaces faces;
  for (auto mask : *masks) faces.merge(provenance(in, channel(set, mask), cancel));
  return faces;
}

RefitResult reconcile_stairs(const FitInput &in, const PartFaces &previous, const Compound &set,
                             const Cancellation &cancel, const StairMasks &masks) {
  if (!masks) return refit(in, previous, set, provenance(in, set, cancel));
  RefitResult joined;
  joined.diagnostic.code = "stairs.filters";
  joined.diagnostic.repair = "The saved fit needs matching player and prop filters. Keep shared collision or generate a new filtered fit on a duplicate.";
  if (!in.previous || previous.size() != in.previous->parts.size()) return joined;
  auto input = in;
  input.allocation_floor = std::max(in.allocation_floor, in.previous->high_water);
  joined.compound = set;
  joined.compound.parts.clear();
  size_t matched = 0;
  for (auto mask : *masks) {
    input.previous = channel(*in.previous, mask);
    PartFaces before;
    for (const auto &part : input.previous->parts) {
      const auto it = previous.find(part.id);
      if (it == previous.end()) return joined;
      before.emplace(*it);
    }
    if (before.empty()) return joined;
    matched += before.size();
    auto next = channel(set, mask);
    auto result = refit(input, before, next, provenance(in, next, cancel));
    if (result.status != Status::Ready) return result;
    input.allocation_floor = result.compound.high_water;
    joined.faces.merge(result.faces);
    for (auto &p : result.compound.parts) joined.compound.parts.push_back(std::move(p));
  }
  if (matched != previous.size()) return joined;
  joined.compound.high_water = input.allocation_floor;
  joined.status = Status::Ready;
  return joined;
}

FitResult cancelled_fit(const FitInput &in) {
  return failure(in, Status::Cancelled, "cancelled", "Request a fresh preview.");
}

std::string cache_options(const FitOptions &o) {
  std::string key = "fit-v5";
  key.append(reinterpret_cast<const char *>(&o.resolution), sizeof(float));
  key.append(reinterpret_cast<const char *>(&o.sheet_thickness), sizeof(float));
  key.push_back(char(o.sheet_side));
  key.push_back(char(o.convert_to_ramp));
  key.push_back(char(o.stair_choice));
  if (o.stair_hybrid_masks)
    for (const auto &mask : *o.stair_hybrid_masks)
      key.append(reinterpret_cast<const char *>(&mask), sizeof mask);
  return key;
}

// Reconcile depth slices only where a panel touches the end of the gap.
// A detached wall must not hide a doorway, even with a floor spanning both.
// Adaptive cuts may split one backing panel into several rectangles. Prove
// full coverage of every height band before dropping automatic protection.
bool backed_gap(const std::vector<Part> &boxes, const Part &gap, double depth, int side) {
  const double left = gap.center.x - 0.5 * gap.size.x, right = gap.center.x + 0.5 * gap.size.x;
  const double bottom = gap.center.y - 0.5 * gap.size.y, top = gap.center.y + 0.5 * gap.size.y;
  struct Rect {
    double x0, x1, y0, y1;
  };
  std::vector<Rect> panels;
  for (const auto &p : boxes) {
    if (p.center.z - side * 0.5 * p.size.z != depth) continue;
    Rect r{p.center.x - 0.5 * p.size.x, p.center.x + 0.5 * p.size.x, p.center.y - 0.5 * p.size.y,
           p.center.y + 0.5 * p.size.y};
    if (r.x0 < right && r.x1 > left && r.y0 < top && r.y1 > bottom) panels.push_back(r);
  }
  std::sort(panels.begin(), panels.end(), [](Rect a, Rect b) { return a.x0 < b.x0; });
  for (double y = bottom; y < top;) {
    double x = left, next = top;
    for (auto r : panels) {
      if (r.y0 > y || r.y1 <= y) continue;
      if (r.x0 > x) return false;
      x = std::max(x, r.x1);
      next = std::min(next, r.y1);
    }
    if (x < right) return false;
    y = next;
  }
  return true;
}

bool wall_openings(std::vector<Part> boxes, bool across, std::vector<Part> &out, const Cancellation &cancel) {
  auto exchange = [across](Part &p) {
    if (!across) return;
    std::swap(p.center.x, p.center.z);
    std::swap(p.size.x, p.size.z);
  };
  std::vector<double> levels;
  for (auto &p : boxes) {
    exchange(p);
    levels.push_back(p.center.z - 0.5 * p.size.z);
    levels.push_back(p.center.z + 0.5 * p.size.z);
  }
  std::sort(levels.begin(), levels.end());
  levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
  constexpr size_t scan_budget = 8000000;
  if (boxes.empty()) return true;
  if (levels.size() > scan_budget / boxes.size()) return false;
  size_t remaining = scan_budget;
  struct Gap {
    Part opening;
    double lo, hi;
  };
  std::vector<Gap> gaps;
  std::vector<Part> wall;
  for (size_t i = 1; i < levels.size(); ++i) {
    if (cancel.cancelled()) return false;
    const double lo = levels[i - 1], hi = levels[i];
    if (hi == lo) continue;
    wall.clear();
    for (const auto &p : boxes) {
      if (p.center.z + 0.5 * p.size.z <= lo || p.center.z - 0.5 * p.size.z >= hi) continue;
      wall.push_back(p);
      // Normalize depth for projection and validate the stored slice below.
      wall.back().center.z = 0;
      wall.back().size.z = 1;
    }
    if (wall.size() < 2) continue;
    if (wall.size() > remaining / wall.size()) return false;
    remaining -= wall.size() * wall.size();
    auto map = detect_openings(wall);
    if (!map.complete || map.openings.size() > remaining / boxes.size()) return false;
    remaining -= map.openings.size() * boxes.size();
    for (auto &opening : map.openings) gaps.push_back({std::move(opening), lo, hi});
  }

  // An unrelated box can split the same gap at any depth. Restore the
  // continuous run before testing its two ends for backing.
  auto frame = [](const Gap &g) {
    const auto &p = g.opening;
    return std::make_tuple(p.center.x, p.center.y, p.size.x, p.size.y);
  };
  std::sort(gaps.begin(), gaps.end(), [&](const Gap &a, const Gap &b) {
    return frame(a) == frame(b) ? a.lo < b.lo : frame(a) < frame(b);
  });
  for (size_t i = 0; i < gaps.size(); ++i) {
    if (cancel.cancelled()) return false;
    auto &gap = gaps[i];
    while (i + 1 < gaps.size() && gap.hi == gaps[i + 1].lo && frame(gap) == frame(gaps[i + 1]))
      gap.hi = gaps[++i].hi;
    auto &opening = gap.opening;
    if (backed_gap(boxes, opening, gap.lo, -1) || backed_gap(boxes, opening, gap.hi, 1)) continue;
    // Adaptive cells store float centres and widths. Two coincident cut planes
    // can round apart by less than a contact tolerance. Test merged runs only,
    // so a real opening split into tiny slices still gets its full protection.
    if (gap.hi - gap.lo <= kDistanceTolerance) continue;
    const double center = (gap.lo + gap.hi) / 2, width = gap.hi - gap.lo;
    opening.center.z = float(center);
    opening.size.z = float(width);
    if (!valid_part(opening) ||
        std::abs(opening.center.z - center) + std::abs(opening.size.z - width) / 2 > kDistanceTolerance)
      return false;
    exchange(opening);
    opening.id = out.size() + 1;
    out.push_back(std::move(opening));
  }
  return true;
}

// Only the adaptive source boxes can consume automatic air, and only by
// the requested padding. Leave unbounded faces (e.g. a tunnel mouth) intact.
// Subsequent candidates and manual edits must respect this same residual.
bool padded_opening(Part &gap, const std::vector<Part> &boxes, float padding) {
  double lower[3]{}, upper[3]{};
  for (const Part &box : boxes) {
    double from_low[3], from_high[3];
    bool near = true;
    for (int i = 0; i < 3; ++i) {
      double delta = double(gap.center[i]) - box.center[i];
      double half = (double(gap.size[i]) + box.size[i]) / 2;
      from_low[i] = delta - half;
      from_high[i] = -delta - half;
      if (std::abs(delta) >= half + padding) near = false;
    }
    if (!near) continue;
    for (int i = 0; i < 3; ++i) {
      if (from_low[i] >= -kDistanceTolerance)
        lower[i] = std::max(lower[i], padding - std::max(0.0, from_low[i]));
      if (from_high[i] >= -kDistanceTolerance)
        upper[i] = std::max(upper[i], padding - std::max(0.0, from_high[i]));
    }
  }
  Part residual = gap;
  for (int i = 0; i < 3; ++i) {
    const double size = gap.size[i] - lower[i] - upper[i];
    const double center = gap.center[i] + (lower[i] - upper[i]) / 2;
    residual.size[i] = float(size);
    residual.center[i] = float(center);
    if (std::abs(residual.center[i] - center) + std::abs(residual.size[i] - size) / 2 > kDistanceTolerance)
      return false;
  }
  if (!valid_part(residual)) return false;
  gap = std::move(residual);
  return true;
}

bool convex(const FitInput &in, const Cancellation &cancel) {
  if (in.positions.size() > in.work_limit / in.face_offsets.size()) return false;
  for (size_t f = 1; f < in.face_offsets.size(); ++f) {
    if (cancel.cancelled()) return false;
    auto i = in.face_offsets[f - 1];
    auto v = [&](int k) { return in.positions[in.corner_verts[i + k]]; };
    Vec3 n = normalize(cross(v(1) - v(0), v(2) - v(0)));
    if (!length_sq(n)) return false;
    bool positive = false, negative = false;
    for (auto p : in.positions) {
      double d = dot(n, p - v(0));
      positive |= d > kDistanceTolerance;
      negative |= d < -kDistanceTolerance;
      if (positive && negative) return false;
    }
  }
  return true;
}

struct SectionPoint {
  double x, y;
};

using Section = std::vector<SectionPoint>;

// Offset a counterclockwise section by intersecting shifted support planes.
// The four axis supports are redundant at zero padding. At acute corners
// they bevel the tip instead of extending a ramp far beyond its footprint.
bool prism(const Section &section, double front, double back, int axis, double pad, Part &part, Part &bounds) {
  double left = section[0].x, right = left, bottom = section[0].y, top = bottom;
  for (auto p : section) {
    left = std::min(left, p.x);
    right = std::max(right, p.x);
    bottom = std::min(bottom, p.y);
    top = std::max(top, p.y);
  }
  const int u = 2 - axis;
  bounds.id = part.id;
  bounds.center[u] = float((left + right) / 2);
  bounds.center.y = float((bottom + top) / 2);
  bounds.center[axis] = float((front + back) / 2);
  bounds.size[u] = float(right - left + 2 * pad);
  bounds.size.y = float(top - bottom + 2 * pad);
  bounds.size[axis] = float(back - front + 2 * pad);
  if (!valid_part(bounds)) return false;
  Section poly{{left - pad, bottom - pad},
               {right + pad, bottom - pad},
               {right + pad, top + pad},
               {left - pad, top + pad}};
  bool sloped = false;
  for (size_t i = 0; i < section.size(); ++i) {
    auto a = section[i], b = section[(i + 1) % section.size()];
    const double dx = b.x - a.x, dy = b.y - a.y;
    if (!dx || !dy) continue;
    sloped = true;
    const double shift = pad * std::sqrt(dx * dx + dy * dy);
    auto distance = [&](SectionPoint p) { return dx * (p.y - a.y) - dy * (p.x - a.x) + shift; };
    Section clipped;
    for (size_t j = 0; j < poly.size(); ++j) {
      auto p = poly[j], q = poly[(j + 1) % poly.size()];
      const double d = distance(p), e = distance(q);
      if (d >= 0) clipped.push_back(p);
      if ((d < 0 && e > 0) || (d > 0 && e < 0)) {
        double t = d / (d - e);
        clipped.push_back({p.x + t * (q.x - p.x), p.y + t * (q.y - p.y)});
      }
    }
    poly = std::move(clipped);
  }
  if (!sloped) {
    part = bounds;
    return true;
  }
  if (!pad) poly = section;
  if (poly.size() < 3 || poly.size() > kMaxHullVertices / 2) return false;
  part.shape = Shape::Hull;
  auto &h = part.hull;
  for (double z : {front - pad, back + pad}) {
    for (auto p : poly) {
      Vec3 v;
      v[u] = float(p.x);
      v.y = float(p.y);
      v[axis] = float(z);
      if (std::abs(v[u] - p.x) > kDistanceTolerance || std::abs(v.y - p.y) > kDistanceTolerance ||
          std::abs(v[axis] - z) > kDistanceTolerance)
        return false;
      h.vertices.push_back(v);
    }
  }
  uint32_t n = uint32_t(poly.size());
  for (uint32_t i = 0; i < n; ++i) {
    const auto j = (i + 1) % n;
    if (i && j) {
      h.triangles.push_back({0, j, i});
      h.triangles.push_back({n, n + i, n + j});
    }
    h.triangles.push_back({i, j, n + j});
    h.triangles.push_back({i, n + j, n + i});
  }
  if (axis == 0)
    for (auto &t : h.triangles) std::swap(t[1], t[2]);
  return valid_part(part);
}

// Closed, single-span horizontal extrusions. Each side triangle projects
// onto one boundary segment. Cut at original vertices, never at grid samples.
bool extrusion(const FitInput &surface, int axis, FitResult &result, const Cancellation &cancel) {
  const auto &v = surface.positions;
  const auto &indices = surface.corner_verts;
  if (indices.empty() || indices.size() > 4096 || indices.size() > surface.work_limit / 128) return false;
  const int u = 2 - axis;
  float front = v[indices.front()][axis], back = front;
  for (auto i : indices) {
    front = std::min(front, v[i][axis]);
    back = std::max(back, v[i][axis]);
  }
  if (front == back) return false;
  std::vector<std::pair<SectionPoint, SectionPoint>> edges;
  std::vector<double> cuts;
  bool slope = false;
  for (size_t f = 0; f < indices.size(); f += 3) {
    Vec3 a = v[indices[f]], b = v[indices[f + 1]], c = v[indices[f + 2]];
    for (Vec3 p : {a, b, c})
      if (p[axis] != front && p[axis] != back) return false;
    if (a[axis] == b[axis] && b[axis] == c[axis]) continue;
    if (b[axis] == c[axis])
      std::swap(a, c);
    else if (a[axis] == c[axis])
      std::swap(b, c);
    if ((a[u] != c[u] || a.y != c.y) && (b[u] != c[u] || b.y != c.y)) return false;
    if (a[axis] != front || a[u] == b[u]) continue;
    if (a[u] > b[u]) std::swap(a, b);
    edges.push_back({{a[u], a.y}, {b[u], b.y}});
    slope |= a.y != b.y;
    cuts.push_back(a[u]);
    cuts.push_back(b[u]);
  }
  if (!slope) return false;
  std::sort(cuts.begin(), cuts.end());
  cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
  if (cuts.size() < 2 || edges.size() > surface.work_limit / (cuts.size() - 1)) return false;
  std::vector<Section> columns;
  for (size_t i = 1; i < cuts.size(); ++i) {
    const double x = cuts[i - 1], y = cuts[i];
    if (cancel.cancelled()) return false;
    Section lines;
    for (const auto &edge : edges) {
      const auto a = edge.first, b = edge.second;
      if (a.x > x || b.x < y) continue;
      auto height = [&](double t) { return t == b.x ? b.y : a.y + (t - a.x) * (b.y - a.y) / (b.x - a.x); };
      lines.push_back({height(x), height(y)});
    }
    if (lines.size() != 2) return false;
    auto lo = lines[0], hi = lines[1];
    if (lo.x + lo.y > hi.x + hi.y) std::swap(lo, hi);
    if (lo.x > hi.x || lo.y > hi.y) return false;
    columns.push_back({{x, lo.x}, {y, lo.y}, {y, hi.y}, {x, hi.x}});
  }
  // A convex flight and landing need just one hull. Build the perimeter
  // from its ordered lower and upper chains, removing straight seams.
  bool convex_chain = true;
  for (size_t i = 1; i < columns.size(); ++i) {
    const auto &a = columns[i - 1], &b = columns[i];
    const double l = a[1].x - a[0].x, r = b[1].x - b[0].x;
    convex_chain &= a[1].y == b[0].y && a[2].y == b[3].y && (a[1].y - a[0].y) * r <= (b[1].y - b[0].y) * l &&
                    (a[2].y - a[3].y) * r >= (b[2].y - b[3].y) * l;
  }
  if (convex_chain) {
    Section loop;
    for (auto &s : columns) loop.push_back(s[0]);
    loop.push_back(columns.back()[1]);
    for (auto i = columns.rbegin(); i != columns.rend(); ++i) loop.push_back((*i)[2]);
    loop.push_back(columns.front()[3]);
    auto same = [](SectionPoint a, SectionPoint b) { return a.x == b.x && a.y == b.y; };
    loop.erase(std::unique(loop.begin(), loop.end(), same), loop.end());
    if (same(loop.front(), loop.back())) loop.pop_back();
    Section ring;
    for (size_t i = 0; i < loop.size(); ++i) {
      auto a = loop[(i + loop.size() - 1) % loop.size()], b = loop[i], c = loop[(i + 1) % loop.size()];
      if ((b.x - a.x) * (c.y - b.y) != (b.y - a.y) * (c.x - b.x)) ring.push_back(b);
    }
    if (ring.size() < 3) return false;
    columns = {ring};
  }
  std::vector<Part> spans;
  const double ceiling = columns.front()[2].y;
  for (auto &s : columns) {
    Part p, box;
    p.id = spans.size() + 1;
    if (!prism(s, front, back, axis, surface.padding, p, box)) return false;
    result.compound.parts.push_back(std::move(p));
    if (axis == 0) {
      std::swap(box.size.x, box.size.z);
      std::swap(box.center.x, box.center.z);
    }
    if (!convex_chain) {
      // Project in a common ceiling frame. Independent float centre and
      // height rounding otherwise creates spurious slits above the arch.
      if (s[2].y != ceiling || s[3].y != ceiling) return false;
      box.center.y = -box.size.y * .5f;
    }
    spans.push_back(box);
  }
  auto map = detect_openings(spans);
  if (surface.padding && spans.size() > 1) {
    for (auto &box : spans) {
      box.size -= Vec3(2 * surface.padding);
      box.center.y = -box.size.y * .5f;
    }
    auto raw = detect_openings(spans);
    if (!raw.complete || raw.openings.size() != map.openings.size()) return false;
  }
  if (!map.complete) return false;
  for (auto &gap : map.openings) {
    const double height = ceiling + surface.padding + gap.center.y;
    gap.center.y = float(height);
    if (std::abs(height - gap.center.y) > kDistanceTolerance || !valid_part(gap)) return false;
    if (axis == 0) {
      std::swap(gap.size.x, gap.size.z);
      std::swap(gap.center.x, gap.center.z);
    }
    result.protected_volumes.push_back(gap);
  }
  result.token = surface.token;
  result.status = Status::Ready;
  return true;
}

// A stair parser result plus disjoint box interiors proves that touching
// shells still describe a solid union.
bool stair_solid(const InputAnalysis &analysis, const FitInput &surface, const FitResult &exact,
                 const Cancellation &cancel) {
  return analysis.solid() ||
         ((analysis.issue == InputIssue::Intersection || analysis.issue == InputIssue::Ambiguous) &&
          exact.status == Status::Ready &&
          artist126::physics::disjoint_stair_shells(surface, exact.compound.parts, cancel));
}

const std::vector<Part> *stair_proof(const InputAnalysis &analysis, const FitResult &exact) {
  if (exact.status != Status::Ready ||
      std::any_of(analysis.shells.begin(), analysis.shells.end(),
                  [](const InputShell &shell) { return shell.depth != 0; }))
    return nullptr;
  return &exact.compound.parts;
}

void shared_stair_warning(const FitInput &in, FitResult &candidate) {
  Diagnostic d;
  d.stage = "stairs";
  d.code = "stairs.hybrid_shared";
  d.owner = in.token.owner;
  d.severity = Severity::Warning;
  d.repair = "Separate player and prop filters are unavailable. Both use the same stair collision.";
  candidate.diagnostics.push_back(std::move(d));
}
}  // namespace

FitResult check_edited_fit(const FitInput &in, FitResult edited, const Cancellation &cancel,
                           const RouteCheck &check_route) {
  const auto status = validate_input(in, cancel);
  if (status != Status::Ready)
    return failure(in, status, "snapshot", "Refresh the evaluated geometry and constraints.");
  ProfileSettings profile;
  if (!settings(in, profile))
    return failure(in, Status::Invalid, "profile", "Refresh the active profile settings.");
  const auto analysis = analyze_input(in, cancel);
  if (cancel.cancelled()) return cancelled_fit(in);
  if (analysis.issue == InputIssue::Budget)
    return failure(in, Status::BudgetExceeded, "analysis", "Increase the analysis budget or split the mesh.");
  if (!complete_regions(in, analysis))
    return failure(in, Status::Unsupported, "excluded", "Exclude complete independent shells before fitting.");
  auto surface = triangles(in, cancel);
  FitResult stairs;
  if (profile.id == ProfileId::Stairs && in.selected_faces.empty() && in.excluded_faces.empty())
    stairs = artist126::physics::stair_candidate(surface, false, kMaxParts, cancel);
  const bool solid = stair_solid(analysis, surface, stairs, cancel);
  if (cancel.cancelled()) return cancelled_fit(in);
  if (!solid && analysis.issue != InputIssue::Open)
    return failure(in, Status::Unsupported, "surface", "Repair ambiguous or intersecting shells.");
  const auto *proof = stair_proof(analysis, stairs);
  // Detached edits have no target capability context. Do not approve a
  // combined set by checking prop treads as if they were player collision.
  for (const auto &d : edited.diagnostics)
    if (d.code == "stairs.filtered")
      return failure(in, Status::Unsupported, "stairs.filtered", "Regenerate filtered stairs after editing.");
  return evaluate(in, std::move(edited), profile, surface, solid, cancel, check_route, &analysis, proof);
}

FitResult fit(const FitInput &in, const Cancellation &cancel, const FitOptions &o) {
  const auto status = validate_input(in, cancel);
  if (status != Status::Ready)
    return failure(in, status, "snapshot", "Check evaluated geometry, request generation and work limits.");
  ProfileSettings profile;
  if (!settings(in, profile) || !finite_bits(o.resolution) || !finite_bits(o.sheet_thickness) ||
      !(o.resolution > 0 && o.resolution <= 1e6f) || !(o.sheet_thickness >= 0 && o.sheet_thickness <= 1e6f) ||
      !artist126::physics::valid_stair_choice(o.stair_choice) ||
      ((o.convert_to_ramp || o.stair_choice != int(StairChoice::Automatic)) && profile.id != ProfileId::Stairs))
    return failure(in, Status::Invalid, "options",
                   "Check the profile, resolution, thickness and ramp selection.");

  StairChoice stair_choice = static_cast<StairChoice>(o.stair_choice);
  if (stair_choice == StairChoice::Automatic && o.convert_to_ramp) stair_choice = StairChoice::Ramp;
  if (stair_choice == StairChoice::Mesh)
    return failure(in, Status::Unsupported, "stairs.mesh", "Use the explicit static Mesh Collider switch.");
  const auto hybrid = (stair_choice == StairChoice::Hybrid && !in.moving && o.stair_hybrid_masks &&
                       (*o.stair_hybrid_masks)[0] && (*o.stair_hybrid_masks)[1] &&
                       !((*o.stair_hybrid_masks)[0] & (*o.stair_hybrid_masks)[1]))
                          ? o.stair_hybrid_masks : std::nullopt;

  FitResult best;
  const auto key = cache_options(o);
  const bool reuse =
      o.cache && in.routes.empty() && !in.previous && in.selected_faces.empty() && in.excluded_faces.empty();
  if (reuse && o.cache->lookup(in, best, 1, key) && check_apply(in, best, in.token, cancel) == Status::Ready) {
    if (o.result_faces) {
      auto faces = associations(in, best.compound, cancel, hybrid);
      if (cancel.cancelled()) return cancelled_fit(in);
      *o.result_faces = std::move(faces);
    }
    return best;
  }
  best = failure(in, Status::Unsupported, "geometry", "Split this mesh into simpler closed solids.");
  auto analysis = analyze_input(in, cancel);
  if (cancel.cancelled()) return cancelled_fit(in);
  if (analysis.issue == InputIssue::Budget)
    return failure(in, Status::BudgetExceeded, "analysis", "Increase the analysis budget or split the mesh.");
  if (!complete_regions(in, analysis))
    return failure(in, Status::Unsupported, "excluded", "Exclude complete independent shells before fitting.");
  auto surface = triangles(in, cancel);
  FitResult stairs;
  if (profile.id == ProfileId::Stairs) {
    if (!in.excluded_faces.empty() || !in.selected_faces.empty())
      return failure(in, Status::Unsupported, "stairs.selection", "Fit complete stairs with zero padding.");
    stairs = artist126::physics::stair_candidate(surface, false, kMaxParts, cancel);
  }
  const bool solid = stair_solid(analysis, surface, stairs, cancel);
  if (cancel.cancelled()) return cancelled_fit(in);
  if (!solid && analysis.issue != InputIssue::Open)
    return failure(in, Status::Unsupported, "surface", "Repair nonmanifold, degenerate or intersecting shells.");
  PartFaces winner;
  std::vector<Part> protected_space;
  auto reject = [&](FitResult r) {
    if (best.status == Status::Ready) return;
    if (!best.diagnostics.empty() &&
        (best.diagnostics.front().code == "protected" || best.diagnostics.front().code == "distance_bounds" ||
         best.diagnostics.front().code == "error"))
      return;
    if (r.diagnostics.empty()) r = failure(in, r.status, "candidate", "Check the mesh and fitting limits.");
    r.compound = {};
    best = std::move(r);
  };
  auto consider = [&](FitResult r, const InputAnalysis *angled = nullptr) {
    if (cancel.cancelled()) return;
    if (r.status != Status::Ready) return reject(std::move(r));
    auto &set = r.compound;
    if (profile.id == ProfileId::Stairs && solid) {
      if (set.parts.size() > size_t(in.limit))
        return reject(failure(in, Status::BudgetExceeded, "stairs.limit", "Increase the stair part limit."));
    } else {
      auto merged = simplify_parts(set.parts, in.limit);
      if (!merged.ok) return reject(failure(in, Status::BudgetExceeded, "simplify", merged.reason));
      set.parts = std::move(merged.parts);
    }
    set.owner = in.token.owner;
    set.source = in.token.source;
    set.limit = in.limit;
    set.padding = in.padding;
    set.options = in.options;
    set.dependencies = in.dependencies;
    set.moving = in.moving;
    // Refit owns persistent allocation. Its temporary keys must also work
    // when no fresh IDs remain but all matches survive.
    const bool reconcile = in.previous || !in.selected_faces.empty() || !in.excluded_faces.empty();
    set.high_water = reconcile ? 0 : in.allocation_floor;
    for (auto &p : set.parts) {
      auto id = allocate_id(set.high_water);
      if (!id) return reject(failure(in, Status::Unresolved, "ids", "No remaining part identifiers."));
      p.id = *id;
    }
    PartFaces faces;
    if (reconcile) {
      auto matched = reconcile_stairs(in, o.previous_faces, set, cancel, hybrid);
      if (matched.status != Status::Ready) {
        r.status = matched.status;
        r.diagnostics = {matched.diagnostic};
        return reject(std::move(r));
      }
      set = std::move(matched.compound);
      faces = std::move(matched.faces);
    } else if (o.result_faces) {
      faces = associations(in, set, cancel, hybrid);
    }
    // A sampled gap can cut through a pitched roof. For a proven unpadded
    // reconstruction, discard only those conflicts. Keep every clear gap
    // so later manual edits still have to preserve it.
    if (angled && !in.padding && !protected_space.empty() &&
        artist126::physics::angled_distance_bounds(in, *angled, set.parts, cancel).status == Status::Ready) {
      VoidMap sample;
      sample.complete = true;
      for (const auto &gap : protected_space) {
        if (cancel.cancelled()) return;
        sample.openings.assign(1, gap);
        if (std::all_of(set.parts.begin(), set.parts.end(),
                        [&](const Part &part) { return preserves_openings(sample, part); }))
          r.protected_volumes.push_back(gap);
      }
    } else {
      r.protected_volumes.insert(r.protected_volumes.end(), protected_space.begin(), protected_space.end());
    }
    const auto *proof = stair_proof(analysis, stairs);
    auto candidate = evaluate(in, std::move(r), profile, surface, solid, cancel, o.check_route,
                              angled, proof, hybrid);
    if (candidate.status != Status::Ready) return reject(std::move(candidate));
    // Equal scores keep the first producer in the fixed traversal below.
    auto score = [](const FitResult &v) {
      return std::make_tuple(v.cost, v.compound.parts.size(), v.missed, v.excess, v.uncertainty);
    };
    if (best.status != Status::Ready || score(candidate) < score(best)) {
      best = std::move(candidate);
      winner = std::move(faces);
    }
  };

  if (!solid) {
    if (stair_choice != StairChoice::Automatic)
      return failure(in, Status::Unsupported, "stairs.open", "Close the stair surface before fitting.");
    if (!o.sheet_thickness)
      return failure(in, Status::Unsupported, "open", "Choose an explicit sheet thickness and side.");
    auto sheet = in;
    sheet.allocation_floor = 0;
    sheet.previous.reset();
    sheet.selected_faces.clear();
    consider(fit_sheets(sheet, o.sheet_thickness, o.sheet_side, cancel));
  } else if (profile.id == ProfileId::Stairs) {
    auto attempt = [&](FitResult candidate, const InputAnalysis *angled = nullptr) {
      if (stair_choice == StairChoice::Hybrid && candidate.status == Status::Ready && !hybrid)
        shared_stair_warning(in, candidate);
      consider(std::move(candidate), angled);
    };
    if (stair_choice != StairChoice::IndividualSteps) {
      auto ramp = artist126::physics::stair_candidate(surface, true, in.limit, cancel);
      if (hybrid && ramp.status == Status::Ready) {
        if (stairs.status != Status::Ready) return stairs;
        Diagnostic filtered;
        filtered.code = "stairs.filtered";
        filtered.stage = "stairs";
        filtered.owner = in.token.owner;
        filtered.severity = Severity::Info;
        filtered.repair = "Player and prop filters are separate. Regenerate to change the fit.";
        ramp.diagnostics.push_back(std::move(filtered));
        for (auto &p : ramp.compound.parts) p.mask = (*hybrid)[0];
        for (auto p : stairs.compound.parts) {
          p.mask = (*hybrid)[1];
          ramp.compound.parts.push_back(std::move(p));
        }
      }
      attempt(std::move(ramp));
    }
    if (best.status != Status::Ready &&
        (stair_choice == StairChoice::Automatic || stair_choice == StairChoice::IndividualSteps ||
         (stair_choice == StairChoice::Hybrid && !hybrid))) {
      attempt(stairs);
      if (best.status != Status::Ready && stairs.status == Status::Unsupported && analysis.solid()) {
        auto individual = artist126::physics::fit_angled_validated(in, analysis, cancel);
        if (individual.status == Status::Ready) attempt(std::move(individual), &analysis);
      }
    }
  } else {
    const bool single = analysis.shells.size() == 1 && !analysis.shells.front().holes;
    // A sampled cell boundary can lie inside the actual wall. For a proven
    // extrusion, use its own aperture instead of treating sampled cells as
    // a veto against the source geometry. Explicit exclusions always apply.
    bool projected = false;
    if (single && in.excluded_faces.empty()) {
      for (int axis : {2, 0}) {
        FitResult candidate;
        if (!extrusion(surface, axis, candidate, cancel)) continue;
        protected_space = std::move(candidate.protected_volumes);
        candidate.protected_volumes.clear();
        consider(std::move(candidate));
        projected = true;
        break;
      }
    }
    // Preserve air from the unpadded cut cells even when the requested limit
    // would otherwise eliminate the only representation of an opening.
    surface.padding = projected ? in.padding : 0;
    surface.limit = kMaxParts;
    auto cells = adaptive_fit(surface, cancel, o.resolution);
    surface.padding = in.padding;
    surface.limit = in.limit;
    if (cells.status == Status::Ready && !projected) {
      if (!wall_openings(cells.compound.parts, false, protected_space, cancel) ||
          !wall_openings(cells.compound.parts, true, protected_space, cancel)) {
        if (cancel.cancelled()) return cancelled_fit(in);
        return failure(in, Status::Unresolved, "openings", "Split the mesh into individual walls.");
      }
      // Run the producer's float-storage and displacement checks with
      // padding enabled, keeping the residual for all later checks.
      if (in.padding) {
        for (Part &gap : protected_space) {
          if (cancel.cancelled()) return cancelled_fit(in);
          if (!padded_opening(gap, cells.compound.parts, in.padding))
            return failure(in, Status::Unresolved, "protected", "Reduce padding to keep the opening clear.",
                           &gap);
        }
        surface.limit = kMaxParts;
        cells = adaptive_fit(surface, cancel, o.resolution);
        surface.limit = in.limit;
        // Adjacent offset openings can lose a strip of protection where
        // their padded shoulders meet. Also project the final cuts across
        // those joins. Keep the original residuals so a vanished opening
        // can never be accepted merely because it no longer projects.
        if (cells.status == Status::Ready &&
            (!wall_openings(cells.compound.parts, false, protected_space, cancel) ||
             !wall_openings(cells.compound.parts, true, protected_space, cancel))) {
          if (cancel.cancelled()) return cancelled_fit(in);
          return failure(in, Status::Unresolved, "openings", "Reduce padding or split the mesh into walls.");
        }
      }
    }
    auto angled = artist126::physics::fit_angled_validated(in, analysis, cancel);
    if (angled.status == Status::Ready) consider(std::move(angled), &analysis);
    consider(std::move(cells));

    if (single && convex(surface, cancel)) {
      for (auto shape : {Shape::Box, Shape::Sphere, Shape::Capsule}) {
        if (cancel.cancelled()) return cancelled_fit(in);
        Part p;
        if (!fit_oriented(in.positions, shape, in.padding, 1, p)) continue;
        FitResult r;
        r.status = Status::Ready;
        r.token = in.token;
        r.compound.parts.push_back(std::move(p));
        consider(std::move(r));
      }
    }
    if (single && !in.padding && !cancel.cancelled() && in.positions.size() <= 4096 &&
        surface.corner_verts.size() <= 3 * 4096) {
      Hull boundary;
      boundary.vertices = in.positions;
      const auto &v = surface.corner_verts;
      for (size_t i = 0; i < v.size(); i += 3) boundary.triangles.push_back({v[i], v[i + 1], v[i + 2]});
      std::vector<Vec3> cavities;
      for (const auto &p : in.protected_volumes) cavities.push_back(p.center);
      for (const auto &p : protected_space) cavities.push_back(p.center);
      std::vector<Hull> pieces;
      if (decompose_hulls(boundary, cavities, in.limit, pieces)) {
        FitResult r;
        r.token = in.token;
        r.status = Status::Ready;
        for (auto &hull : pieces) {
          Part p;
          p.shape = Shape::Hull;
          p.id = r.compound.parts.size() + 1;
          p.hull = std::move(hull);
          r.compound.parts.push_back(std::move(p));
        }
        consider(std::move(r));
      }
    }
  }
  if (cancel.cancelled()) return cancelled_fit(in);
  if (best.status == Status::Ready) {
    if (reuse) o.cache->store(in, best, 1, key);
    if (cancel.cancelled()) return cancelled_fit(in);
    if (o.result_faces) *o.result_faces = std::move(winner);
  }
  return best;
}
}  // namespace bl::ac123
