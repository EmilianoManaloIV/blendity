// SPDX-License-Identifier: GPL-2.0-or-later
#include "fit.h"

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
#include "stairs.h"
#include "voids.h"

namespace bl::ac123 {
namespace {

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
                   bool solid, const Cancellation &cancel, const RouteCheck &check_route) {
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
  {
    const auto m = measure_fit(surface, set.parts, solid, 12, cancel);
    // Sheets have measurable coverage but no interior volume.
    if (m.status != Status::Ready && (solid || m.status != Status::Unresolved))
      return failure(in, m.status, "measurement", "Check geometry and sampling limits.");
    if (m.blocked || m.observation == Observation::Blocked)
      return failure(in, Status::Unresolved, "blocked", "Keep the required passage open.");
    // The sampled missed fraction and excess volume are display metrics.
    // Profile limits are distances in local metres, including padded corners.
    const auto bounds = fit_distance_bounds(surface, set.parts, solid, cancel);
    if (bounds.status != Status::Ready)
      return failure(in, bounds.status, "distance_bounds",
                     "Cannot bound fitting distances. Check the geometry and work limits.");
    if (!(bounds.missed >= 0 && bounds.missed <= profile.max_missed &&
          bounds.excess >= 0 && bounds.excess <= profile.max_excess)) {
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
  for (size_t i = 0; i < in.routes.size(); ++i) {
    if (!check_route)
      return failure(in, Status::Unsupported, "route_verifier",
                     "Supply an avatar sweep for each required route.");
    auto verdict = check_route(in, set, i, cancel);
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

FitResult cancelled_fit(const FitInput &in) {
  return failure(in, Status::Cancelled, "cancelled", "Request a fresh preview.");
}

std::string cache_options(const FitOptions &o) {
  std::string key = "fit-v2";
  key.append(reinterpret_cast<const char *>(&o.resolution), sizeof(float));
  key.append(reinterpret_cast<const char *>(&o.sheet_thickness), sizeof(float));
  key.push_back(char(o.sheet_side));
  key.push_back(char(o.convert_to_ramp));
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
    Rect r{p.center.x - 0.5 * p.size.x, p.center.x + 0.5 * p.size.x,
           p.center.y - 0.5 * p.size.y, p.center.y + 0.5 * p.size.y};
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

bool wall_openings(std::vector<Part> boxes, bool across, std::vector<Part> &out,
                   const Cancellation &cancel) {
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
    auto map = detect_openings(wall);
    if (!map.complete) return false;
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
  if (!analysis.solid() && analysis.issue != InputIssue::Open)
    return failure(in, Status::Unsupported, "surface", "Repair ambiguous or intersecting shells.");
  if (!complete_regions(in, analysis))
    return failure(in, Status::Unsupported, "excluded", "Exclude complete independent shells before fitting.");
  auto surface = triangles(in, cancel);
  if (cancel.cancelled()) return cancelled_fit(in);
  return evaluate(in, std::move(edited), profile, surface, analysis.solid(), cancel, check_route);
}

FitResult fit(const FitInput &in, const Cancellation &cancel, const FitOptions &o) {
  const auto status = validate_input(in, cancel);
  if (status != Status::Ready)
    return failure(in, status, "snapshot", "Check evaluated geometry, request generation and work limits.");
  ProfileSettings profile;
  if (!settings(in, profile) || !finite_bits(o.resolution) || !finite_bits(o.sheet_thickness) ||
      !(o.resolution > 0 && o.resolution <= 1e6f) || !(o.sheet_thickness >= 0 && o.sheet_thickness <= 1e6f) ||
      (o.convert_to_ramp && profile.id != ProfileId::Stairs))
    return failure(in, Status::Invalid, "options",
                   "Check the profile, resolution, thickness and ramp selection.");

  FitResult best;
  const auto key = cache_options(o);
  const bool reuse =
      o.cache && in.routes.empty() && !in.previous && in.selected_faces.empty() && in.excluded_faces.empty();
  if (reuse && o.cache->lookup(in, best, 1, key) && check_apply(in, best, in.token, cancel) == Status::Ready) {
    if (o.result_faces) {
      auto faces = provenance(in, best.compound, cancel);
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
  if (!analysis.solid() && analysis.issue != InputIssue::Open)
    return failure(in, Status::Unsupported, "surface",
                   "Repair nonmanifold, degenerate or intersecting shells.");

  if (!complete_regions(in, analysis))
    return failure(in, Status::Unsupported, "excluded", "Exclude complete independent shells before fitting.");
  auto surface = triangles(in, cancel);
  if (cancel.cancelled()) return cancelled_fit(in);
  PartFaces winner;
  std::vector<Part> protected_space;
  auto reject = [&](FitResult r) {
    if (best.status == Status::Ready) return;
    if (!best.diagnostics.empty() && best.diagnostics.front().code == "protected") return;
    if (r.diagnostics.empty()) r = failure(in, r.status, "candidate", "Check the mesh and fitting limits.");
    r.compound = {};
    best = std::move(r);
  };
  auto consider = [&](FitResult r) {
    if (cancel.cancelled()) return;
    if (r.status != Status::Ready) return reject(std::move(r));
    auto &set = r.compound;
    auto merged = simplify_parts(set.parts, in.limit);
    if (!merged.ok) return reject(failure(in, Status::BudgetExceeded, "simplify", merged.reason));
    set.parts = std::move(merged.parts);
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
      auto matched = refit(in, o.previous_faces, set, provenance(in, set, cancel));
      if (matched.status != Status::Ready) {
        r.status = matched.status;
        r.diagnostics = {matched.diagnostic};
        return reject(std::move(r));
      }
      set = std::move(matched.compound);
      faces = std::move(matched.faces);
    } else if (o.result_faces) {
      faces = provenance(in, set, cancel);
    }
    r.protected_volumes.insert(r.protected_volumes.end(), protected_space.begin(), protected_space.end());
    auto candidate = evaluate(in, std::move(r), profile, surface, analysis.solid(), cancel, o.check_route);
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

  if (!analysis.solid()) {
    if (!o.sheet_thickness)
      return failure(in, Status::Unsupported, "open", "Choose an explicit sheet thickness and side.");
    auto sheet = in;
    sheet.allocation_floor = 0;
    sheet.previous.reset();
    sheet.selected_faces.clear();
    consider(fit_sheets(sheet, o.sheet_thickness, o.sheet_side, cancel));
  } else if (profile.id == ProfileId::Stairs) {
    auto stairs = in;
    stairs.previous.reset();
    stairs.allocation_floor = 0;
    consider(fit_stairs(stairs, cancel, o.convert_to_ramp));
  } else {
    // Preserve air from the unpadded cut cells even when the requested limit
    // would otherwise eliminate the only representation of an opening.
    surface.padding = 0;
    surface.limit = kMaxParts;
    auto cells = adaptive_fit(surface, cancel, o.resolution);
    surface.padding = in.padding;
    surface.limit = in.limit;
    if (cells.status == Status::Ready) {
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
            return failure(in, Status::Unresolved, "protected", "Reduce padding to keep the opening clear.", &gap);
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
    consider(std::move(cells));

    const bool single = analysis.shells.size() == 1 && !analysis.shells.front().holes;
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
