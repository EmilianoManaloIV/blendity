// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"

#include <atomic>
#include <memory>

namespace bl::ac123 {
enum class Status { Ready, Invalid, Unsupported, BudgetExceeded, Unresolved, Stale, Cancelled };
enum class Severity { Info, Warning, Error };
enum class Observation { Pass, Caution, Blocked, Unknown };

struct Diagnostic {
  std::string code, stage, repair;
  Severity severity = Severity::Error;
  uint64_t owner = 0, part = 0, feature = 0;
  std::optional<Vec3> position;
  bool world_space = false;
  std::string units;
  std::optional<double> observed, limit, uncertainty;
};

// Advance request on any change to settings, constraints, dependencies, transform or prior component.
struct RequestToken {
  uint64_t scene = 0, owner = 0, incarnation = 0, request = 0;
  uint64_t mesh_uid = 0, mesh_version = 0, evaluation = 0, source = 0;
  bool operator==(const RequestToken &other) const;
  bool operator!=(const RequestToken &other) const { return !(*this == other); }
};

struct Cancellation {
  void cancel() { flag->store(true); }
  bool cancelled() const { return flag->load(); }
 private:
  std::shared_ptr<std::atomic<bool>> flag = std::make_shared<std::atomic<bool>>(false);
};

struct FitInput {
  RequestToken token;
  Mat4 world;
  std::vector<Vec3> positions;
  std::vector<uint32_t> face_offsets, corner_verts;
  std::vector<uint64_t> face_ids;
  std::optional<Compound> previous;
  std::vector<Part> protected_volumes;
  std::vector<uint64_t> excluded_faces, selected_faces;
  std::vector<std::vector<Vec3>> routes;
  std::string dependencies, options, capabilities;  // Include profile, avatar, body and resolved physics.
  uint64_t seed = 0, work_limit = 0, byte_limit = 0, allocation_floor = 0;
  int limit = 32;
  float padding = 0;
  bool moving = false;
};
using Snapshot = std::shared_ptr<const FitInput>;

struct FitResult {
  RequestToken token;
  Status status = Status::Unresolved;
  Compound compound;
  std::vector<Diagnostic> diagnostics;
  std::vector<Part> protected_volumes;
  double missed = 0, excess = 0, uncertainty = 0;
  uint64_t cost = 0;  // Relative simulation cost (0951), independent of fit work units.
  Observation observation = Observation::Unknown;
  std::vector<Observation> route_checks;  // One sweep result per required route in input order.
};

namespace detail {
bool check_part(const Part &, const Cancellation *);
bool check_set(const Compound &, const Cancellation *);
bool convert_part(const Mat4 &, const Part &, Part &, const Cancellation *);
}  // namespace detail

// Zero means invalid geometry or cancellation. Same mixing as cc1 on its supported domain.
uint64_t geometry_source(const FitInput &input, const Cancellation &cancel = {});
Status validate_input(const FitInput &input, const Cancellation &cancel = {});
Status validate_compound(const Compound &set);
// Use the immutable snapshot accepted by validate_input. The caller must also
// confirm current owner state and target support before committing a ready result.
Status check_apply(const FitInput &input, const FitResult &result, const RequestToken &current,
                   const Cancellation &cancel = {});
void sort_diagnostics(std::vector<Diagnostic> &diagnostics);
}  // namespace bl::ac123
