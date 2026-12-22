// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <tuple>

namespace bl::ac123 {
namespace {
bool bounded_point(Vec3 v) {
  for (float n : {v.x,v.y,v.z}) if (!finite_bits(n) || std::abs(n) > 1e6f) return false;
  return true;
}

bool valid_world(const Mat4 &m) {
  for (float n : m.m) if (!finite_bits(n)) return false;
  if (m.m[3] || m.m[7] || m.m[11] || m.m[15] != 1) return false;
  Vec3 axes[3];
  for (int i = 0; i < 3; ++i) {
    Vec3 v{m.at(0,i), m.at(1,i), m.at(2,i)};
    const double len = std::sqrt(double(v.x)*v.x + double(v.y)*v.y + double(v.z)*v.z);
    if (len <= kDistanceTolerance) return false;
    axes[i] = v * float(1 / len);
  }
  return std::abs(dot(cross(axes[0], axes[1]), axes[2])) > kDistanceTolerance;
}

bool valid_token(const RequestToken &t) {
  return t.scene && t.owner && t.incarnation && t.request && t.source;
}
}  // namespace

bool RequestToken::operator==(const RequestToken &b) const {
  return std::tie(scene,owner,incarnation,request,mesh_uid,mesh_version,evaluation,source) ==
         std::tie(b.scene,b.owner,b.incarnation,b.request,b.mesh_uid,b.mesh_version,b.evaluation,b.source);
}

uint64_t geometry_source(const FitInput &in, const Cancellation &cancel) {
  const auto &offset = in.face_offsets;
  if (cancel.cancelled() || in.positions.empty() || in.positions.size() > UINT32_MAX ||
      offset.size() < 2 || offset.size()-1 > UINT32_MAX || offset.front() ||
      offset.back() != in.corner_verts.size()) return 0;
  uint64_t key = 14695981039346656037ull;
  auto mix = [&](uint32_t word) { key = (key ^ word) * 1099511628211ull; };
  mix(uint32_t(in.positions.size()));
  for (const auto &v : in.positions) {
    if (cancel.cancelled() || !bounded_point(v)) return 0;
    for (float n : {v.x,v.y,v.z}) {
      uint32_t bits = 0;
      if (n != 0) std::memcpy(&bits, &n, sizeof(bits));
      mix(bits);
    }
  }
  for (size_t i = 1; i < offset.size(); ++i) {
    if (cancel.cancelled() || offset[i] < offset[i-1] || offset[i]-offset[i-1] < 3 ||
        offset[i] > in.corner_verts.size()) return 0;
    mix(offset[i]-offset[i-1]);
  }
  for (auto index : in.corner_verts) {
    if (cancel.cancelled() || index >= in.positions.size()) return 0;
    mix(index);
  }
  return key;
}

static Status set_status(const Compound &s, const Cancellation *cancel) {
  if (s.version != 2 || s.algorithm != 1) return Status::Unsupported;
  if (s.parts.size() > kMaxParts || (s.limit > 0 && s.parts.size() > size_t(s.limit)))
    return Status::Invalid;
  for (const auto &p : s.parts)
    if (int(p.shape) < 0 || int(p.shape) > int(Shape::Hull)) return Status::Unsupported;
  const bool valid = detail::check_set(s, cancel);
  if (cancel && cancel->cancelled()) return Status::Cancelled;
  return valid ? Status::Ready : Status::Invalid;
}

Status validate_compound(const Compound &s) {
  return set_status(s, nullptr);
}

Status validate_input(const FitInput &in, const Cancellation &cancel) {
  if (cancel.cancelled()) return Status::Cancelled;
  if (!valid_token(in.token) || in.limit < 1 || in.limit > kMaxParts || !finite_bits(in.padding) ||
      in.padding < 0 || in.padding > 1 || !valid_world(in.world)) return Status::Invalid;
  uint64_t bytes = in.byte_limit, work = in.work_limit;
  auto charge = [&](size_t count, size_t width) {
    if (count > bytes / width || count > work) return false;
    bytes -= count * width;
    work -= count;
    return true;
  };
  if (!charge(in.positions.size(), sizeof(Vec3)) || !charge(in.face_offsets.size(), sizeof(uint32_t)) ||
      !charge(in.corner_verts.size(), sizeof(uint32_t)) || !charge(in.face_ids.size(), sizeof(uint64_t)) ||
      !charge(in.selected_faces.size(), sizeof(uint64_t)) || !charge(in.excluded_faces.size(), sizeof(uint64_t)) ||
      !charge(in.protected_volumes.size(), sizeof(Part)) || !charge(in.routes.size(), sizeof(std::vector<Vec3>)))
    return Status::BudgetExceeded;
  auto charge_part = [&](const Part &p) {
    return charge(p.hull.vertices.size(), sizeof(Vec3)) &&
           charge(p.hull.triangles.size(), sizeof(std::array<uint32_t,3>)) &&
           charge(p.material.size(), 1);
  };
  if (!charge(in.options.size(), 1) || !charge(in.dependencies.size(), 1) ||
      !charge(in.capabilities.size(), 1)) return Status::BudgetExceeded;
  const auto source = geometry_source(in, cancel);
  if (cancel.cancelled()) return Status::Cancelled;
  if (!source) return Status::Invalid;
  if (source != in.token.source) return Status::Stale;
  if (in.previous) {
    if (in.previous->owner != in.token.owner) return Status::Stale;
    if (!charge(in.previous->parts.size(), sizeof(Part)) || !charge(in.previous->options.size(), 1) ||
        !charge(in.previous->dependencies.size(), 1)) return Status::BudgetExceeded;
    for (const auto &p : in.previous->parts) {
      if (cancel.cancelled()) return Status::Cancelled;
      if (!charge_part(p)) return Status::BudgetExceeded;
    }
    const auto status = set_status(*in.previous, &cancel);
    if (status != Status::Ready) return status;
  }
  if (!in.face_ids.empty() && in.face_ids.size() != in.face_offsets.size()-1) return Status::Invalid;
  // Reserve one contiguous scratch copy. Individual heap operations bound the
  // cancellation interval even for large face sets.
  if (!charge(in.face_ids.size(), sizeof(uint64_t))) return Status::BudgetExceeded;
  if (cancel.cancelled()) return Status::Cancelled;
  std::vector<uint64_t> ids;
  ids.reserve(in.face_ids.size());
  for (auto id : in.face_ids) {
    if (cancel.cancelled()) return Status::Cancelled;
    if (!id) return Status::Invalid;
    ids.push_back(id);
    std::push_heap(ids.begin(), ids.end());
  }
  for (size_t n = ids.size(); n > 1; --n) {
    if (cancel.cancelled()) return Status::Cancelled;
    std::pop_heap(ids.begin(), ids.begin() + n);
    if (ids[n-1] == ids.front()) return Status::Invalid;
  }
  for (auto list : {&in.selected_faces, &in.excluded_faces}) {
    for (auto id : *list) {
      if (cancel.cancelled()) return Status::Cancelled;
      if (!std::binary_search(ids.begin(), ids.end(), id)) return Status::Unresolved;
    }
  }
  for (const auto &p : in.protected_volumes) {
    if (cancel.cancelled()) return Status::Cancelled;
    if (!charge_part(p)) return Status::BudgetExceeded;
    if (!detail::check_part(p, &cancel)) return cancel.cancelled() ? Status::Cancelled : Status::Invalid;
  }
  for (const auto &route : in.routes) {
    if (cancel.cancelled()) return Status::Cancelled;
    if (!charge(route.size(), sizeof(Vec3))) return Status::BudgetExceeded;
    if (route.empty()) return Status::Invalid;
    for (auto v : route) {
      if (cancel.cancelled()) return Status::Cancelled;
      if (!bounded_point(v)) return Status::Invalid;
    }
  }
  return cancel.cancelled() ? Status::Cancelled : Status::Ready;
}

Status check_apply(const FitInput &in, const FitResult &result, const RequestToken &current,
                   const Cancellation &cancel) {
  if (cancel.cancelled()) return Status::Cancelled;
  if (result.token != current || in.token != current) return Status::Stale;
  if (result.status != Status::Ready) return result.status;
  if (!valid_token(current)) return Status::Invalid;
  if (result.observation == Observation::Blocked) return Status::Unresolved;
  if ((!in.routes.empty() || !in.protected_volumes.empty()) && result.observation != Observation::Pass)
    return Status::Unresolved;
  if (result.route_checks.size() != in.routes.size()) return Status::Unresolved;
  for (auto route : result.route_checks) {
    if (cancel.cancelled()) return Status::Cancelled;
    if (route != Observation::Pass) return Status::Unresolved;
  }
  const auto &s = result.compound;
  if (s.owner != current.owner || s.source != current.source || s.options != in.options ||
      s.dependencies != in.dependencies || s.moving != in.moving || s.padding != in.padding ||
      s.limit != in.limit) return Status::Stale;
  if (s.parts.size() > size_t(in.limit)) return Status::BudgetExceeded;
  const auto status = set_status(s, &cancel);
  if (status != Status::Ready) return status;
  for (double n : {result.missed,result.excess,result.uncertainty})
    if (!finite_bits(n) || n < 0) return Status::Invalid;
  for (const auto &d : result.diagnostics) {
    if (cancel.cancelled()) return Status::Cancelled;
    if (d.severity == Severity::Error) return Status::Unresolved;
  }
  const uint64_t floor = std::max(in.allocation_floor, in.previous ? in.previous->high_water : uint64_t(0));
  if (s.high_water < floor) return Status::Invalid;
  for (const auto &p : s.parts) {
    if (cancel.cancelled()) return Status::Cancelled;
    if (p.id <= floor && (!in.previous || std::none_of(in.previous->parts.begin(), in.previous->parts.end(),
        [&](const Part &old) { return old.id == p.id; }))) return Status::Invalid;
    Part world;
    if (!detail::convert_part(in.world, p, world, &cancel))
      return cancel.cancelled() ? Status::Cancelled : Status::Unsupported;
  }
  return cancel.cancelled() ? Status::Cancelled : Status::Ready;
}

void sort_diagnostics(std::vector<Diagnostic> &diagnostics) {
  std::stable_sort(diagnostics.begin(), diagnostics.end(), [](const Diagnostic &a, const Diagnostic &b) {
    return std::tie(a.stage,a.owner,a.part,a.feature,a.code) < std::tie(b.stage,b.owner,b.part,b.feature,b.code);
  });
}
}  // namespace bl::ac123
