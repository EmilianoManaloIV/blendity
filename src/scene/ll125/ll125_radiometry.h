// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../core/math.h"

#include <optional>

namespace bl::ll125 {

// World metres, Blendity axes. Right = cross(up, forward).
struct LightFrame {
  Vec3 position{}, forward{0, 0, 1}, up{0, 1, 0};
};

enum class LightKind { Directional, Point, Spot, Rectangle, Disc };
enum class LightUnit { Unknown, Lux, Candela, Lumen, Nit };

struct LightSpec {
  LightFrame frame;
  LightKind kind = LightKind::Point;
  LightUnit unit = LightUnit::Unknown, assumed_unit = LightUnit::Unknown;
  float intensity = 0, range_m = 10;
  Vec3 color{1};  // Linear sRGB before temperature.
  float kelvin = 0;  // Disabled at zero.
  float inner_deg = 21.8f, outer_deg = 30;
  float width_m = 1, height_m = 1;
  int mode = 0, shadows = 2;  // Same codes as scene.h Light.
  float shadow_strength = 1, shadow_radius_m = 0, shadow_angle_deg = 0;
};

struct AxialReference {
  Vec3 target;
  double lux;
  bool approximate;
};

enum class ProbeKind { Irradiance, Reflection };
enum class ProbeSamples { None, Irradiance, Reflection };

struct ProbeSpec {
  LightFrame frame;
  Vec3 size_m{1};
  ProbeKind kind = ProbeKind::Irradiance;
  uint64_t revision = 0;
  ProbeSamples samples = ProbeSamples::None;
  uint64_t sample_revision = 0, sample_count = 0;
};

// Return nullptr on success or a static diagnostic. Payload verification is separate.
const char *validate_light(const LightSpec &light);
const char *validate_probe(const ProbeSpec &probe);
// Ideal normal incidence before tint, occlusion and renderer falloff. See ADR 0214.
std::optional<AxialReference> axial_reference(const LightSpec &light, float distance_m);

}  // namespace bl::ll125
