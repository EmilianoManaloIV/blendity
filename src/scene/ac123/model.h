// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../core/math.h"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace bl { struct ColliderFit; }

namespace bl::ac123 {
using bl::Mat4;
using bl::Quat;
using bl::Vec3;

inline constexpr double kDistanceTolerance = 1e-6;
inline constexpr double kAngleTolerance = 1e-6;
inline constexpr int kMaxParts = std::numeric_limits<int>::max();  // Automatic, never an allocation size.
inline constexpr int kMaxHullVertices = 64;
inline constexpr int kMaxHullTriangles = 124;

enum class Shape : int { Box = 0, Sphere = 1, Capsule = 2, Hull = 3 };
struct Hull {
  std::vector<Vec3> vertices;
  std::vector<std::array<uint32_t, 3>> triangles;
};

struct Part {
  uint64_t id = 0;  // Positive, local to the owner.
  Shape shape = Shape::Box;
  Vec3 center, size;  // Owner-local metres, full lengths after padding.
  Quat rotation;
  float radius = 0, height = 0;  // Total height along local Y.
  bool manual = false, locked = false, trigger = false;
  std::string material;  // Empty inherits. An absent layer or mask also inherits.
  std::optional<int> layer;
  std::optional<uint32_t> mask;
  Hull hull;  // Part-local vertices and outward triangles.
};

struct Compound {
  uint64_t owner = 0, source = 0, high_water = 0;
  int limit = 32;
  float padding = 0;
  bool sampled = false, moving = false;
  std::vector<Part> parts;
  uint32_t version = 2, algorithm = 1;
  std::string dependencies, options;  // Canonical modifier and effective settings records.
};

// Validation never repairs data or discards unknown shapes. Output parameters change only on success.
bool valid_hull(const Hull &hull);
bool valid_part(const Part &part);
bool valid_compound(const Compound &set);
bool canonical_part(const Part &part, Part &out);
bool world_part(const Mat4 &world, const Part &local, Part &out);
bool migrate_legacy(const bl::ColliderFit &fit, uint64_t owner, uint64_t evaluated_source, Compound &out);
std::optional<uint64_t> allocate_id(uint64_t &high_water);
}  // namespace bl::ac123

// Compatibility for early AC123 clients during the namespace transition.
namespace blendity { namespace ac123 { using namespace ::bl::ac123; } }
