// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_radiometry.h"

#include <limits>

void run_ll125_1066_tests() {
  using namespace bl::ll125;
  test("Live Link spot targets follow the world axis in metres before tint", [] {
    LightSpec spot;
    spot.kind = LightKind::Spot;
    spot.unit = LightUnit::Candela;
    spot.intensity = 100;
    spot.inner_deg = 20;
    spot.outer_deg = 40;
    spot.frame.position = {1, 2, 3};
    const auto near_hit = axial_reference(spot, 1);
    const auto far_hit = axial_reference(spot, 2);
    CHECK(near_hit && near_hit->target == Vec3(1, 2, 4) && near_hit->lux == 100);
    CHECK(far_hit && far_hit->target == Vec3(1, 2, 5) && far_hit->lux == 25 && !far_hit->approximate);

    spot.frame.forward = {-1, 0, 0};
    spot.color = {1, 0.25f, 0};
    spot.kelvin = 3000;
    const auto rotated = axial_reference(spot, 2);
    CHECK(rotated && rotated->target == Vec3(-1, 2, 3) && rotated->lux == 25);
    CHECK(!axial_reference(spot, 0));
    CHECK(!axial_reference(spot, -1));
    CHECK(!axial_reference(spot, std::numeric_limits<float>::quiet_NaN()));
    CHECK(!axial_reference(spot, 1e-20f));  // Target rounds back onto the emitter.
    spot.frame.position = {1e8f, 0, 0};
    CHECK(!axial_reference(spot, 1));  // Single precision loses the metre at this offset.
    CHECK(!axial_reference(spot, 7));  // Rounds to 8 m, a distinct but wrong target.
    CHECK(axial_reference(spot, 8).has_value());
    spot.frame.forward = {0, 1, 0};
    CHECK(!axial_reference(spot, 1));
    spot.frame.forward = {0, 0, 2};
    CHECK(validate_light(spot));
  });

  test("Live Link untagged brightness needs an explicit compatible approximation", [] {
    LightSpec point;
    point.intensity = 100;
    CHECK(validate_light(point));
    CHECK(!axial_reference(point, 2));
    point.assumed_unit = LightUnit::Lux;
    CHECK(validate_light(point));
    point.assumed_unit = LightUnit::Candela;
    const auto assumed = axial_reference(point, 2);
    CHECK(assumed && assumed->approximate && assumed->lux == 25);
    CHECK(point.unit == LightUnit::Unknown);
    point.unit = LightUnit::Lumen;
    CHECK(validate_light(point));
    point.assumed_unit = LightUnit::Unknown;
    const auto flux = axial_reference(point, 2);
    CHECK(flux && !flux->approximate);
    if (flux) CHECK_NEAR(flux->lux, 1.989436789, 1e-6);  // 100 lm over a sphere of radius 2 m.

    LightSpec sun;
    sun.kind = LightKind::Directional;
    sun.unit = LightUnit::Lux;
    sun.intensity = 750;
    const auto distant = axial_reference(sun, 8);
    CHECK(distant && distant->lux == 750);
  });

  test("Live Link rejects invalid cone, colour, range and shadow settings", [] {
    LightSpec good;
    good.kind = LightKind::Spot;
    good.unit = LightUnit::Candela;
    good.intensity = 20;
    good.inner_deg = 95;
    good.outer_deg = 120;
    good.kelvin = 40000;
    good.mode = 2;
    CHECK(!validate_light(good));
    const auto invalid = [good](auto field, auto value) {
      auto light = good;
      light.*field = value;
      return validate_light(light) != nullptr && !axial_reference(light, 1);
    };
    CHECK(invalid(&LightSpec::unit, LightUnit::Lumen));
    CHECK(invalid(&LightSpec::inner_deg, 121));
    CHECK(invalid(&LightSpec::outer_deg, 180));
    CHECK(invalid(&LightSpec::kelvin, 999));
    CHECK(invalid(&LightSpec::kelvin, 40001));
    CHECK(invalid(&LightSpec::color, Vec3(0, std::numeric_limits<float>::quiet_NaN(), 1)));
    CHECK(invalid(&LightSpec::intensity, std::numeric_limits<float>::infinity()));
    CHECK(invalid(&LightSpec::range_m, 0));
    CHECK(invalid(&LightSpec::shadows, 3));
    CHECK(invalid(&LightSpec::mode, -1));
    CHECK(invalid(&LightSpec::shadow_strength, 1.1f));
    CHECK(invalid(&LightSpec::shadow_radius_m, -1));
    CHECK(invalid(&LightSpec::shadow_angle_deg, 91));
  });

  test("Live Link rectangular and elliptical lights never claim point lux", [] {
    for (auto kind : {LightKind::Rectangle, LightKind::Disc}) {
      LightSpec area;
      area.kind = kind;
      area.intensity = 80;
      area.width_m = 2;
      for (auto unit : {LightUnit::Nit, LightUnit::Lumen}) {
        area.unit = unit;
        CHECK(!validate_light(area));
        CHECK(!axial_reference(area, 2));
      }
      area.height_m = 0;
      CHECK(validate_light(area));
      area.height_m = 1;
      area.width_m = -1;
      CHECK(validate_light(area));
    }
  });

  test("Live Link probe placement survives stale capture and accepts matching recapture", [] {
    ProbeSpec probe;
    CHECK(validate_probe(probe));
    probe.revision = 12;
    CHECK(!validate_probe(probe));
    probe.size_m.y = 0;
    CHECK(validate_probe(probe));
    probe.size_m.y = 2;
    probe.sample_revision = 12;
    CHECK(validate_probe(probe));
    probe.samples = ProbeSamples::Irradiance;
    CHECK(validate_probe(probe));
    probe.sample_count = 9;
    CHECK(!validate_probe(probe));
    probe.kind = ProbeKind::Reflection;
    CHECK(validate_probe(probe));
    probe.samples = ProbeSamples::Reflection;
    ++probe.revision;
    const auto stale = probe;
    CHECK(validate_probe(stale));
    auto retry = stale;
    retry.sample_revision = retry.revision;
    CHECK(!validate_probe(retry));
    CHECK(stale.sample_revision == 12 && stale.revision == 13 && validate_probe(stale));
  });
}
