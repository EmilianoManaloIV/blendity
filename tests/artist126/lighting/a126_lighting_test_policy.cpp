// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/lighting/a126_lighting_policy.h"

void test_a126_lighting_policy() {
  using namespace bl::artist126::lighting;
  test("lighting policy preserves inheritance and reset", [] {
    const Support both{true, true, true};
    CHECK(parse_policy("hybrid") == Policy::Hybrid);
    CHECK(parse_policy("blendity") == Policy::Blendity);
    CHECK(parse_policy("engine") == Policy::Engine);
    CHECK(!parse_policy("invalid"));
    auto policy = resolve(Policy::Engine, parse_policy("hybrid"), both);
    CHECK(policy.policy == Policy::Hybrid && policy.create_native && policy.transfer && !policy.rebuild);
    policy = resolve(Policy::Hybrid, parse_policy("blendity"), both);
    CHECK(policy.policy == Policy::Blendity && policy.create_native && policy.transfer && !policy.rebuild);
    policy = resolve(Policy::Hybrid, parse_policy("engine"), both);
    CHECK(policy.policy == Policy::Engine && policy.create_native && !policy.transfer && policy.rebuild);
    policy = resolve(Policy::Engine, std::nullopt, both);
    CHECK(policy.policy == Policy::Engine && policy.create_native && !policy.transfer && policy.rebuild);
  });
  test("lighting policy protects local lighting across modes", [] {
    for (const auto mode : {Policy::Hybrid, Policy::Blendity, Policy::Engine}) {
      const auto local = resolve(mode, {}, {true, true, true, false, true});
      CHECK(local.status == PolicyStatus::LocalOverride);
      CHECK(!local.create_native && !local.transfer && !local.rebuild);
      const auto missing = resolve(mode, {}, {true, true, true, true, false});
      CHECK(missing.status == PolicyStatus::PackageMissing);
      CHECK(!missing.create_native && !missing.transfer && !missing.rebuild);
      const auto unsupported = resolve(mode, {}, {});
      CHECK(unsupported.status == PolicyStatus::Unsupported);
      CHECK(!unsupported.create_native && !unsupported.transfer && !unsupported.rebuild);
    }
    CHECK(resolve(Policy::Blendity, {}, {true, false, true}).status == PolicyStatus::NeedsSourceBake);
    CHECK(resolve(Policy::Engine, {}, {true, true, false}).status == PolicyStatus::NeedsLocalBake);
    CHECK(resolve(Policy::Hybrid, {}, {true, false, true}).status == PolicyStatus::Rebuild);
    CHECK(resolve(Policy::Hybrid, {}, {true, false, false}).status == PolicyStatus::NeedsLocalBake);
  });
  test("each object lighting choice overrides and then restores each project choice", [] {
    const Support available{true, true, true};
    for (const auto project : {Policy::Hybrid, Policy::Blendity, Policy::Engine}) {
      for (const auto object : {Policy::Hybrid, Policy::Blendity, Policy::Engine}) {
        const auto override = resolve(project, object, available);
        CHECK(override.policy == object && override.create_native);
        CHECK(override.transfer == (object != Policy::Engine));
        CHECK(override.rebuild == (object == Policy::Engine));

        const auto guarded = resolve(project, object, {true, true, true, true, true});
        CHECK(guarded.policy == object && guarded.status == PolicyStatus::LocalOverride);
        CHECK(!guarded.create_native && !guarded.transfer && !guarded.rebuild);
      }
      const auto reset = resolve(project, std::nullopt, available);
      CHECK(reset.policy == project && reset.create_native);
      CHECK(reset.transfer == (project != Policy::Engine));
      CHECK(reset.rebuild == (project == Policy::Engine));
    }
  });
}
