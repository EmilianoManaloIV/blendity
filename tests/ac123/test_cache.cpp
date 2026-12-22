// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/cache.h"

namespace {
using bl::ac123::FitCache;
using bl::ac123::FitInput;
using bl::ac123::FitResult;

FitInput cache_region(uint64_t face = 11) {
  FitInput in;
  in.token = {1, 2, 3, 4, 5, 6, 7, 0};
  in.work_limit = in.byte_limit = 1000000;
  in.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  in.face_offsets = {0, 3};
  in.corner_verts = {0, 1, 2};
  in.face_ids = {face};
  in.dependencies = "bevel";
  in.options = "architecture";
  in.token.source = bl::ac123::geometry_source(in);
  return in;
}

FitResult cold_preview(const FitInput &in) {
  FitResult result;
  result.status = bl::ac123::Status::Ready;
  result.token = in.token;
  result.compound.owner = in.token.owner;
  result.compound.source = in.token.source;
  result.compound.dependencies = in.dependencies;
  result.compound.options = in.options;
  auto &box = result.compound.parts.emplace_back();
  box.id = result.compound.high_water = 1;
  box.size = {1, 1, 0.1f};
  box.material = "stone";
  result.protected_volumes.push_back(box);
  auto &note = result.diagnostics.emplace_back();
  note.owner = in.token.owner;
  note.part = 1;
  note.code = "sample";
  note.severity = bl::ac123::Severity::Info;
  result.diagnostics.emplace_back().severity = bl::ac123::Severity::Info;
  result.cost = 83;
  result.missed = 0.125;
  result.excess = 0.25;
  result.uncertainty = 0.5;
  result.observation = bl::ac123::Observation::Caution;
  return result;
}
}  // namespace

void run_ac123_cache_tests() {
  test("Auto Collider cache keeps one hundred instance previews independent", [] {
    FitCache cache;
    auto in = cache_region();
    auto original = cold_preview(in);
    CHECK(cache.store(in, original));
    original.compound.parts.clear();
    original.protected_volumes.clear();
    original.diagnostics.clear();
    for (uint64_t i = 1; i <= 100; ++i) {
      in.token.owner = 100 + i;
      in.token.request = 200 + i;
      in.token.incarnation = 300 + i;
      in.token.mesh_uid = 400 + i;
      const auto cold = cold_preview(in);
      FitResult hit;
      CHECK(cache.lookup(in, hit));
      CHECK(hit.token == cold.token && hit.compound.owner == cold.compound.owner);
      CHECK(hit.status == cold.status && hit.compound.source == cold.compound.source);
      CHECK(hit.cost == cold.cost && hit.observation == cold.observation);
      CHECK(hit.missed == cold.missed && hit.excess == cold.excess && hit.uncertainty == cold.uncertainty);
      CHECK(hit.compound.parts.size() == 1 && hit.compound.high_water == 1);
      CHECK(hit.protected_volumes.size() == 1 && hit.diagnostics.size() == 2);
      if (hit.compound.parts.empty() || hit.protected_volumes.empty() || hit.diagnostics.size() != 2) return;
      auto &part = hit.compound.parts[0];
      CHECK(part.id == 1 && part.material == "stone" && part.size.z == 0.1f && !part.manual);
      CHECK(hit.protected_volumes[0].size.x == 1);
      CHECK(hit.diagnostics[0].owner == in.token.owner && hit.diagnostics[1].owner == 0);
      CHECK(hit.diagnostics[0].part == 1 && hit.diagnostics[0].code == "sample");
      part.manual = true;
      hit.protected_volumes[0].size.x = 2;
      hit.diagnostics[0].code.clear();
    }
    CHECK(cache.size() == 1);
  });

  test("Auto Collider cache separates edits despite identical geometry fingerprints", [] {
    FitCache cache;
    auto in = cache_region();
    auto preview = cold_preview(in);
    preview.protected_volumes[0].center.x = 3;  // Clear of the fitted box at the origin.
    in.protected_volumes = preview.protected_volumes;
    CHECK(bl::ac123::validate_input(in) == bl::ac123::Status::Ready);
    // Protected space requires a passing observation before any hit can be tested.
    CHECK(preview.observation == bl::ac123::Observation::Caution);
    CHECK(!cache.store(in, preview));
    CHECK(cache.size() == 0);
    preview.observation = bl::ac123::Observation::Pass;
    CHECK(bl::ac123::check_apply(in, preview, in.token) == bl::ac123::Status::Ready);
    CHECK(cache.store(in, preview));
    FitResult out;
    out.cost = 99;
    // Keep the source unchanged to force comparison of the actual records.
    auto miss = [&](auto edit) {
      auto changed = in;
      edit(changed);
      CHECK(!cache.lookup(changed, out));
      CHECK(out.cost == 99);
    };
    miss([](FitInput &v) { v.positions[1].x += 0.01f; });
    miss([](FitInput &v) { v.corner_verts = {0, 2, 1}; });
    miss([](FitInput &v) { ++v.face_ids[0]; });
    miss([](FitInput &v) { v.dependencies += "2"; });
    miss([](FitInput &v) { v.options += "2"; });
    miss([](FitInput &v) { v.capabilities = "hull"; });
    miss([](FitInput &v) { v.world.m[0] = 2; });
    miss([](FitInput &v) { v.protected_volumes[0].mask = 0; });
    miss([](FitInput &v) { v.selected_faces = v.face_ids; });
    miss([](FitInput &v) { v.excluded_faces = v.face_ids; });
    miss([](FitInput &v) { v.routes = {{{0, 0, 0}, {1, 0, 0}}}; });
    miss([](FitInput &v) { ++v.seed; });
    miss([](FitInput &v) { ++v.work_limit; });
    miss([](FitInput &v) { ++v.byte_limit; });
    miss([](FitInput &v) { ++v.allocation_floor; });
    miss([](FitInput &v) { --v.limit; });
    miss([](FitInput &v) { v.padding = 0.01f; });
    miss([](FitInput &v) { v.moving = true; });
    CHECK(!cache.lookup(in, out, 2));
    CHECK(!cache.lookup(in, out, 1, "stairs"));
    CHECK(cache.lookup(in, out));
    CHECK(out.observation == bl::ac123::Observation::Pass);
  });

  test("Auto Collider cache rejects stale, edited and failed previews", [] {
    FitCache cache;
    auto in = cache_region();
    auto reject = [&](auto edit) {
      auto result = cold_preview(in);
      edit(result);
      CHECK(!cache.store(in, result));
    };
    reject([](FitResult &r) { ++r.token.request; });
    reject([](FitResult &r) { ++r.compound.owner; });
    reject([](FitResult &r) { ++r.compound.source; });
    reject([](FitResult &r) { r.status = bl::ac123::Status::Cancelled; });
    reject([](FitResult &r) { r.compound.parts[0].manual = true; });
    reject([](FitResult &r) { r.compound.parts[0].locked = true; });
    reject([](FitResult &r) { r.diagnostics[0].world_space = true; });
    reject([](FitResult &r) { ++r.diagnostics[0].owner; });
    reject([](FitResult &r) { r.compound.dependencies += "2"; });
    reject([](FitResult &r) { r.compound.options += "2"; });
    reject([](FitResult &r) { --r.compound.limit; });
    reject([](FitResult &r) { r.compound.padding = 0.01f; });
    reject([](FitResult &r) { r.compound.moving = true; });
    in.allocation_floor = 1;
    CHECK(!cache.store(in, cold_preview(in)));
    in.allocation_floor = 0;
    CHECK(cache.size() == 0);
    auto ready = cold_preview(in);
    CHECK(cache.store(in, ready));
    in.previous = ready.compound;
    CHECK(!cache.store(in, ready));
    FitResult out;
    CHECK(!cache.lookup(in, out));
  });

  test("Auto Collider cache invalidates dirty and unknown regions of just one source", [] {
    FitCache cache;
    auto a = cache_region(), b = cache_region(12), unknown = a, other = a;
    b.token.source = a.token.source;
    unknown.face_ids.clear();
    other.positions[1].x = 2;
    other.token.source = bl::ac123::geometry_source(other);
    for (const auto *region : {&a, &b, &unknown, &other})
      CHECK(cache.store(*region, cold_preview(*region)));
    cache.invalidate(a.token.source, {99, 11});
    FitResult out;
    CHECK(!cache.lookup(a, out));
    CHECK(!cache.lookup(unknown, out));
    CHECK(cache.lookup(b, out));
    CHECK(cache.lookup(other, out));
    cache.invalidate(a.token.source, {});
    CHECK(!cache.lookup(b, out));
    CHECK(cache.lookup(other, out));
  });

  test("Auto Collider cache evicts least recently used previews and clears on demand", [] {
    FitCache cache(2), disabled(0);
    auto a = cache_region(), b = cache_region(12), c = cache_region(13);
    FitResult out;
    CHECK(!disabled.store(a, cold_preview(a)) && !disabled.lookup(a, out));
    CHECK(cache.store(a, cold_preview(a)));
    auto replacement = cold_preview(a);
    replacement.cost = 88;
    CHECK(cache.store(a, replacement) && cache.size() == 1);
    CHECK(cache.store(b, cold_preview(b)));
    CHECK(cache.lookup(a, out) && out.cost == 88);
    CHECK(cache.store(c, cold_preview(c)) && cache.size() == 2);
    CHECK(!cache.lookup(b, out));
    CHECK(cache.lookup(a, out) && cache.lookup(c, out));
    cache.clear();
    CHECK(cache.size() == 0 && !cache.lookup(a, out));
  });
}
