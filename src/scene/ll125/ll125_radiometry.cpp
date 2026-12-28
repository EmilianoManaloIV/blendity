// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_radiometry.h"

namespace bl::ll125 {
namespace {

bool finite_vector(Vec3 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z);
}

bool valid_frame(const LightFrame &f) {
  constexpr float tolerance = 1e-4f;
  return finite_vector(f.position) && finite_vector(f.forward) && finite_vector(f.up) &&
         std::abs(dot(f.forward, f.forward) - 1) <= tolerance &&
         std::abs(dot(f.up, f.up) - 1) <= tolerance && std::abs(dot(f.forward, f.up)) <= tolerance;
}

bool compatible(LightKind kind, LightUnit unit) {
  switch (kind) {
    case LightKind::Directional: return unit == LightUnit::Lux;
    case LightKind::Point: return unit == LightUnit::Candela || unit == LightUnit::Lumen;
    case LightKind::Spot: return unit == LightUnit::Candela;
    case LightKind::Rectangle:
    case LightKind::Disc: return unit == LightUnit::Nit || unit == LightUnit::Lumen;
  }
  return false;
}

LightUnit effective_unit(const LightSpec &l) {
  return l.unit == LightUnit::Unknown ? l.assumed_unit : l.unit;
}

}  // namespace

const char *validate_light(const LightSpec &l) {
  if (!valid_frame(l.frame)) return "Invalid world position or orientation";
  if (l.unit != LightUnit::Unknown && l.assumed_unit != LightUnit::Unknown)
    return "Remove the assumption for a tagged light";
  if (effective_unit(l) == LightUnit::Unknown) return "Specify a unit or an explicit approximation";
  if (!compatible(l.kind, effective_unit(l))) return "Unsupported light kind or intensity unit";
  if (!finite_bits(l.intensity) || l.intensity < 0 || !finite_bits(l.range_m) || l.range_m <= 0)
    return "Expected nonnegative intensity and positive range";
  if (!finite_vector(l.color) || l.color.x < 0 || l.color.y < 0 || l.color.z < 0)
    return "Expected nonnegative linear RGB";
  if (!finite_bits(l.kelvin) || (l.kelvin != 0 && (l.kelvin < 1000 || l.kelvin > 40000)))
    return "Expected temperature off or 1000 to 40000 K";
  if (!finite_bits(l.inner_deg) || !finite_bits(l.outer_deg) || l.inner_deg < 0 ||
      l.outer_deg <= 0 || l.outer_deg >= 180 || l.inner_deg > l.outer_deg)
    return "Invalid full cone angles";
  if (!finite_bits(l.width_m) || !finite_bits(l.height_m) || l.width_m <= 0 || l.height_m <= 0)
    return "Expected positive emitter dimensions";
  if (l.mode < 0 || l.mode > 2 || l.shadows < 0 || l.shadows > 2)
    return "Unknown light mode or shadow type";
  if (!finite_bits(l.shadow_strength) || l.shadow_strength < 0 || l.shadow_strength > 1 ||
      !finite_bits(l.shadow_radius_m) || l.shadow_radius_m < 0 || !finite_bits(l.shadow_angle_deg) ||
      l.shadow_angle_deg < 0 || l.shadow_angle_deg > 90)
    return "Invalid shadow strength, radius or angle";
  return nullptr;
}

std::optional<AxialReference> axial_reference(const LightSpec &l, float distance_m) {
  if (validate_light(l) || !finite_bits(distance_m) || distance_m <= 0 ||
      l.kind == LightKind::Rectangle || l.kind == LightKind::Disc)
    return std::nullopt;
  const Vec3 target = l.frame.position + l.frame.forward * distance_m;
  if (!finite_vector(target)) return std::nullopt;
  // Preserve target rounding under /fp:fast when a small offset is lost at world scale.
  const double tolerance = double(distance_m) * 1e-4;
  for (int i = 0; i < 3; ++i) {
    const volatile float rounded = target[i];
    const double delta = double(rounded) - l.frame.position[i];
    if (std::abs(delta - double(l.frame.forward[i]) * distance_m) > tolerance)
      return std::nullopt;
  }
  double lux = l.intensity;
  if (effective_unit(l) == LightUnit::Lumen) lux /= 4.0 * kPi;
  if (l.kind != LightKind::Directional) lux /= double(distance_m) * distance_m;
  return AxialReference{target, lux, l.unit == LightUnit::Unknown};
}

const char *validate_probe(const ProbeSpec &p) {
  if (!valid_frame(p.frame) || !finite_vector(p.size_m) ||
      p.size_m.x <= 0 || p.size_m.y <= 0 || p.size_m.z <= 0)
    return "Invalid probe frame or influence dimensions";
  if (!p.revision || (p.kind != ProbeKind::Irradiance && p.kind != ProbeKind::Reflection))
    return "Missing probe revision or unknown probe kind";
  if (p.samples == ProbeSamples::None)
    return p.sample_count || p.sample_revision ? "Unexpected capture metadata on configuration" : nullptr;
  const auto expected = p.kind == ProbeKind::Irradiance ? ProbeSamples::Irradiance : ProbeSamples::Reflection;
  if (p.samples != expected || !p.sample_count) return "Missing or mismatched probe samples";
  if (p.sample_revision != p.revision) return "Stale probe samples, recapture required";
  return nullptr;
}

}  // namespace bl::ll125
