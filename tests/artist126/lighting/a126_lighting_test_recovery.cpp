// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/lighting/a126_lighting_recovery.h"

void test_a126_lighting_recovery() {
  using namespace bl::artist126::lighting;
  const LightingTarget wall{"p1", "b1", "s1", "17", "mesh"};
  const LightingTarget probe{"p1", "b1", "s1", "18", "reflection"};
  const LightmapBinding binding{wall, 7, 3, 1, 0, {0.5f, 0.5f, 0.25f, 0}};
  const BakeReference first{BakeAssetKind::Lightmap, "atlas1", binding};
  const BakeReference second{BakeAssetKind::Lightmap, "atlas2", binding};
  const BakeReference cube{BakeAssetKind::ReflectionProbe, "cube1", {}};
  const auto check = [&](const BakeReference &ref) {
    if (ref.kind == BakeAssetKind::ReflectionProbe) return ref.asset == cube.asset;
    return ref.binding && binding_matches(*ref.binding, binding, {2, 1}) &&
           (ref.asset == first.asset || ref.asset == second.asset);
  };

  test("lighting replacement keeps the previous valid bake on cancellation, failure and rollback", [&] {
    LightingRecovery recovery(wall, "open1");
    const auto start = recovery.begin(1, false);
    CHECK(start && recovery.replace(*start, first, check, false));
    const auto job = recovery.begin(2, false);
    CHECK(job && recovery.cancel(*job));
    if (!job) return;
    const auto retry = recovery.begin(2, false);
    CHECK(retry && retry->attempt != job->attempt);
    if (!retry) return;
    CHECK(!recovery.replace(*job, second, check, false));
    CHECK(!recovery.replace(*retry, cube, check, false));

    auto invalid = second;
    invalid.binding->st[0] = kNaN;
    const auto bad_shape = recovery.begin(2, false);
    CHECK(bad_shape && !recovery.replace(*bad_shape, invalid, [](const BakeReference &) { return true; }, false));
    CHECK(recovery.record().current && recovery.record().current->asset == "atlas1");

    const auto older = recovery.begin(3, false);
    std::optional<ReplacementTicket> newer;
    CHECK(older && !recovery.replace(*older, second, [&](const BakeReference &) {
      newer = recovery.begin(4, false);
      return true;
    }, false));
    CHECK(recovery.record().current && recovery.record().current->asset == "atlas1");
    CHECK(newer && recovery.replace(*newer, second, check, false));
    CHECK(recovery.record().current && recovery.record().current->asset == "atlas2");
    CHECK(recovery.rollback(check, false));
    CHECK(recovery.record().current && recovery.record().current->asset == "atlas1");
    CHECK(!recovery.begin(4, false));
  });

  test("lighting reopen validates native references and fences earlier session completions", [&] {
    LightingRecovery original(wall, "open1");
    const auto a = original.begin(6, false);
    CHECK(a && original.replace(*a, first, check, false));
    const auto b = original.begin(7, false);
    CHECK(b && original.replace(*b, second, check, false));
    const auto late = original.begin(8, false);
    LightingRecovery reopened(wall, "open2");
    CHECK(reopened.reopen(original.record(), check, false));
    CHECK(reopened.record().current && reopened.record().current->asset == "atlas2");
    const auto replacement = reopened.begin(8, false);
    CHECK(replacement && late && !reopened.replace(*late, first, check, false));
    CHECK(replacement && !reopened.replace(*replacement, first, check, true));
    CHECK(reopened.record().current && reopened.record().current->asset == "atlas2");
    CHECK(!reopened.rollback(check, true));
    CHECK(!reopened.reopen(original.record(), check, false));

    LightingRecovery missing(wall, "open3");
    CHECK(missing.reopen(original.record(), [&](const BakeReference &ref) {
      return ref.asset == first.asset && check(ref);
    }, false));
    CHECK(missing.record().current && missing.record().current->asset == "atlas1");
    auto invalid = original.record();
    ++invalid.version;
    LightingRecovery unknown(wall, "open4");
    CHECK(!unknown.reopen(invalid, check, false));
  });

  test("deleted probes stay deleted across reopen and local edits protect generated probes", [&] {
    LightingRecovery original(probe, "open1", BakeAssetKind::ReflectionProbe);
    CHECK(!original.begin(1, true));
    const auto initial = original.begin(1, false);
    CHECK(initial && original.replace(*initial, cube, check, false));
    CHECK(!original.remove(2, true));
    CHECK(original.record().current && original.record().current->asset == "cube1");
    const auto pending = original.begin(2, false);
    CHECK(original.remove(3, false));
    CHECK(pending && !original.replace(*pending, cube, check, false));
    CHECK(!original.record().current);

    LightingRecovery reopened(probe, "open2", BakeAssetKind::ReflectionProbe);
    CHECK(reopened.reopen(original.record(), check, false));
    CHECK(reopened.record().deleted && !reopened.begin(4, false));
    CHECK(reopened.restore(4, false));
    const auto restored = reopened.begin(5, false);
    CHECK(restored && reopened.replace(*restored, cube, check, false));
  });
  test("lighting keeps the current bake if rollback verification fails or a newer job starts", [&] {
    LightingRecovery recovery(wall, "open1");
    const auto a = recovery.begin(1, false);
    CHECK(a && recovery.replace(*a, first, check, false));
    const auto b = recovery.begin(2, false);
    CHECK(b && recovery.replace(*b, second, check, false));
    CHECK(!recovery.rollback([](const BakeReference &) { return false; }, false));
    CHECK(recovery.record().current && recovery.record().current->asset == second.asset);
    CHECK(recovery.record().previous && recovery.record().previous->asset == first.asset);

    std::optional<ReplacementTicket> pending;
    CHECK(!recovery.rollback([&](const BakeReference &reference) {
      pending = recovery.begin(3, false);
      return check(reference);
    }, false));
    CHECK(recovery.record().current && recovery.record().current->asset == second.asset);
    CHECK(pending && recovery.replace(*pending, first, check, false));
    CHECK(recovery.record().current && recovery.record().current->asset == first.asset);
  });
}
