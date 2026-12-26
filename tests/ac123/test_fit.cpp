// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../src/scene/ac123/cache.h"
#include "../../src/scene/ac123/fit.h"
#include "../../src/scene/ac123/metrics.h"
#include "../../src/scene/ac123/profiles.h"
#include "../../src/scene/ac123/sweep.h"
#include "../test_common.h"

namespace {
namespace ac = bl::ac123;

ac::FitInput cube_snapshot() {
  ac::FitInput in;
  in.token = {1, 2, 3, 4, 5, 6, 7, 0};
  in.work_limit = in.byte_limit = 64000000;
  in.positions = {{0, 0, 0},   {.5f, 0, 0},   {.5f, .5f, 0},   {0, .5f, 0},
                  {0, 0, .5f}, {.5f, 0, .5f}, {.5f, .5f, .5f}, {0, .5f, .5f}};
  in.corner_verts = {0, 3, 2, 1, 4, 5, 6, 7, 0, 1, 5, 4, 1, 2, 6, 5, 2, 3, 7, 6, 3, 0, 4, 7};
  in.face_offsets = {0, 4, 8, 12, 16, 20, 24};
  in.face_ids = {11, 12, 13, 14, 15, 16};
  in.token.source = ac::geometry_source(in);
  return in;
}

// Extrude a triangulated front cap without depending on a model importer.
ac::FitInput sloped_snapshot(bool arch, float padding) {
  auto in = cube_snapshot();
  if (arch) {
    in.positions = {{-1.5f, 0, 2.9f}, {-.6f, 0, 2.9f}, {-.6f, 1.6f, 2.9f}, {0, 2.2f, 2.9f}, {.6f, 1.6f, 2.9f},
                    {.6f, 0, 2.9f},   {1.5f, 0, 2.9f}, {1.5f, 3, 2.9f},    {-1.5f, 3, 2.9f}};
    in.corner_verts = {1, 0, 8, 2, 1, 8, 3, 2, 8, 8, 7, 3, 7, 4, 3, 7, 5, 4, 7, 6, 5};
  } else {
    // QA03 flight and landing, extruded across X.
    in.positions = {{2.2f, 0, 10.4f}, {2.2f, 0, 6}, {2.2f, 1.44f, 9.2f}, {2.2f, 1.44f, 10.4f}};
    in.corner_verts = {1, 0, 3, 3, 2, 1};
  }
  const auto n = uint32_t(in.positions.size());
  const auto count = uint32_t(in.corner_verts.size());
  for (uint32_t i = 0; i < count; i += 3) {
    const auto &v = in.corner_verts;
    in.corner_verts.insert(in.corner_verts.end(), {n + v[i + 2], n + v[i + 1], n + v[i]});
  }
  for (uint32_t i = 0; i < n; ++i) {
    Vec3 p = in.positions[i];
    if (arch)
      p.z = 3.1f;
    else
      p.x = 3.8f;
    in.positions.push_back(p);
    const auto j = (i + 1) % n;
    in.corner_verts.insert(in.corner_verts.end(), {i, j, n + j, i, n + j, n + i});
  }
  in.face_offsets = {0};
  in.face_ids.clear();
  for (uint32_t i = 0; i < in.corner_verts.size(); i += 3) {
    in.face_offsets.push_back(i + 3);
    in.face_ids.push_back(11 + i / 3);
  }
  in.padding = padding;
  in.token.source = ac::geometry_source(in);
  return in;
}

void report_ramp_failure(const ac::FitResult &r, float pad, float cap) {
  if (r.status == ac::Status::Ready && r.compound.parts.size() == 1) return;
  std::printf("  Ramp cap X=%.9g padding=%.9g status=%d parts=%zu\n", cap, pad, int(r.status),
              r.compound.parts.size());
  for (const auto &d : r.diagnostics)
    std::printf("    %s/%s: %s\n", d.stage.c_str(), d.code.c_str(), d.repair.c_str());
}

void refused(const ac::FitResult &r) {
  CHECK(r.status != ac::Status::Ready);
  CHECK(r.compound.parts.empty());
  CHECK(std::any_of(r.diagnostics.begin(), r.diagnostics.end(), [](const ac::Diagnostic &d) {
    return !d.code.empty() && !d.repair.empty() && d.severity == ac::Severity::Error;
  }));
}

bool one_box(const ac::FitResult &r) {
  bool ok = r.status == ac::Status::Ready && r.compound.parts.size() == 1 &&
            r.compound.parts.front().shape == ac::Shape::Box;
  CHECK(ok);
  return ok;
}

void same_box(const ac::FitResult &a, const ac::FitResult &b) {
  if (!one_box(a) || !one_box(b)) return;
  const auto &x = a.compound.parts.front();
  const auto &y = b.compound.parts.front();
  CHECK(x.id == y.id && x.id != 0);
  CHECK(x.center.x == y.center.x && x.center.y == y.center.y && x.center.z == y.center.z);
  CHECK(x.size.x == y.size.x && x.size.y == y.size.y && x.size.z == y.size.z);
  CHECK(x.rotation.x == y.rotation.x && x.rotation.y == y.rotation.y && x.rotation.z == y.rotation.z &&
        x.rotation.w == y.rotation.w);
  CHECK(a.cost == b.cost && a.missed == b.missed && a.excess == b.excess);
}
}  // namespace

void run_ac123_fit_tests() {
  test("ac123 fit: equal box fits keep geometry, IDs and source faces across cache reuse", [] {
    auto in = cube_snapshot();
    in.allocation_floor = 41;
    const auto plain = ac::fit(in);
    if (!one_box(plain)) return;
    CHECK(plain.cost == 2);
    CHECK(plain.compound.parts.front().id > 41);
    CHECK_NEAR(plain.compound.parts.front().size.x, .5, 1e-6);
    ac::FitCache cache;
    ac::FitOptions options;
    options.cache = &cache;
    ac::PartFaces cold, warm;
    options.result_faces = &cold;
    same_box(plain, ac::fit(in, {}, options));
    CHECK(cache.size() == 1);
    ++in.token.request;
    options.result_faces = &warm;
    const auto hit = ac::fit(in, {}, options);
    same_box(plain, hit);
    CHECK(hit.token == in.token);
    CHECK(cold == warm && warm.size() == 1);
    CHECK(warm[plain.compound.parts.front().id] == in.face_ids);

    ac::Cancellation stop;
    stop.cancel();
    auto cancelled = ac::fit(in, stop, options);
    refused(cancelled);
    CHECK(cancelled.status == ac::Status::Cancelled);
    in.positions.front().x = .125f;
    auto stale = ac::fit(in, {}, options);
    refused(stale);
    CHECK(stale.status == ac::Status::Stale);
  });

  test("ac123 fit: lowest simulation cost wins only when clearance survives padding and edits", [] {
    auto in = cube_snapshot();
    auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
    // Permit the enclosing sphere, including its conservative distance bound.
    profile.max_excess = 1;
    in.options = ac::encode_profile(profile);
    ac::FitCache cache;
    ac::FitOptions options;
    options.cache = &cache;
    auto cheap = ac::fit(in, {}, options);
    CHECK(cheap.status == ac::Status::Ready && cheap.cost == 1);
    CHECK(cheap.compound.parts.size() == 1 && cheap.compound.parts.front().shape == ac::Shape::Sphere);

    ac::Part gap;
    gap.id = 90;
    gap.center = {.5625f, .25f, .25f};
    gap.size = {.0625f, .25f, .25f};  // Starts 1/32 m beyond the cube.
    in.protected_volumes.push_back(gap);
    ++in.token.request;
    auto safe = ac::fit(in, {}, options);
    if (!one_box(safe)) return;
    CHECK(safe.cost == 2);
    safe.compound.parts.front().manual = true;
    same_box(safe, ac::check_edited_fit(in, safe));
    safe.compound.parts.front().center.x += .0625f;
    auto blocked = ac::check_edited_fit(in, safe);
    refused(blocked);
    CHECK(!blocked.diagnostics.empty() && blocked.diagnostics.front().code == "protected");

    ++in.token.request;
    in.padding = profile.padding = .0625f;
    in.options = ac::encode_profile(profile);
    auto padded = ac::fit(in, {}, options);
    refused(padded);
    CHECK(!padded.diagnostics.empty() && padded.diagnostics.front().code == "protected");
  });

  test("ac123 fit: refitting a padded locked part keeps its old ID and dimensions", [] {
    auto in = cube_snapshot();
    in.padding = .0078125f;
    // Each face moves less than 10 mm, but corners move 13.53 mm.
    auto strict = ac::fit(in);
    refused(strict);
    CHECK(strict.status == ac::Status::Unresolved);
    auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
    profile.padding = in.padding;
    profile.max_excess = .014;
    in.options = ac::encode_profile(profile);
    ++in.token.request;
    ac::PartFaces faces;
    ac::FitOptions options;
    options.result_faces = &faces;
    auto original = ac::fit(in, {}, options);
    if (!one_box(original)) return;
    CHECK_NEAR(original.compound.parts.front().size.x, .515625, 1e-6);
    CHECK(original.excess == 0);  // No cell centre samples this thin shell.
    in.previous = original.compound;
    in.previous->parts.front().locked = true;
    in.allocation_floor = in.previous->high_water;
    ++in.token.request;
    options.previous_faces = faces;
    auto retained = ac::fit(in, {}, options);
    same_box(original, retained);
    CHECK(!retained.compound.parts.empty() && retained.compound.parts.front().locked);
    CHECK(faces == options.previous_faces);
    ++in.token.request;
    in.allocation_floor = in.previous->high_water = UINT64_MAX;
    same_box(original, ac::fit(in, {}, options));
    ++in.token.request;
    options.previous_faces.clear();
    refused(ac::fit(in, {}, options));
  });

  test("ac123 fit: manual coverage uses missed distance while reporting missed surface fraction", [] {
    auto in = cube_snapshot();
    auto preview = ac::fit(in);
    if (!one_box(preview)) return;
    auto &part = preview.compound.parts.front();
    part.manual = true;
    // All face samples miss this slightly inset box. Every corner is
    // nevertheless within the 20 mm Architecture distance limit.
    part.size = Vec3(.49f);
    auto inset = ac::check_edited_fit(in, preview);
    CHECK(inset.status == ac::Status::Ready && inset.missed > .99);
    part.size = Vec3(.46f);
    auto undersized = ac::check_edited_fit(in, preview);
    refused(undersized);
    if (!undersized.diagnostics.empty()) {
      const auto &d = undersized.diagnostics.front();
      CHECK(d.code == "error" && d.units == "m");
      CHECK(d.observed && d.limit && *d.observed > *d.limit && *d.limit == .02);
    }
  });

  test("ac123 fit: a sloped arch keeps its opening after padding and respects explicit exclusions", [] {
    for (float pad : {0.f, .01f}) {
      auto in = sloped_snapshot(true, pad);
      auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
      profile.padding = pad;
      profile.max_excess = .020;
      in.options = ac::encode_profile(profile);
      auto r = ac::fit(in);
      CHECK(r.status == ac::Status::Ready);
      CHECK(std::any_of(r.compound.parts.begin(), r.compound.parts.end(),
                        [](const auto &p) { return p.shape == ac::Shape::Hull; }));
      CHECK(std::any_of(r.protected_volumes.begin(), r.protected_volumes.end(), [&](const auto &p) {
        return std::abs(p.center.x) < 1e-6 && std::abs(p.size.x - (1.2f - 2 * pad)) < 1e-6 &&
               p.center.y - p.size.y / 2 < 1 && p.center.y + p.size.y / 2 > 1;
      }));
      ac::Part keep;
      keep.id = 90;
      keep.center = {0, 2.6f, 3};
      keep.size = {.1f, .1f, .1f};
      in.protected_volumes.push_back(keep);
      ++in.token.request;
      auto blocked = ac::fit(in);
      refused(blocked);
      CHECK(!blocked.diagnostics.empty() && blocked.diagnostics.front().code == "protected");
    }
  });

  test("ac123 fit: ramp padding follows the slope and strict limits reject padded corners", [] {
    for (float pad : {0.f, .01f}) {
      auto in = sloped_snapshot(false, pad);
      auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
      profile.padding = pad;
      if (pad) {
        in.options = ac::encode_profile(profile);
        refused(ac::fit(in));
        ++in.token.request;
      }
      profile.max_excess = .020;
      in.options = ac::encode_profile(profile);
      auto r = ac::fit(in);
      report_ramp_failure(r, pad, 2.2f);
      CHECK(r.status == ac::Status::Ready && r.compound.parts.size() == 1);
      if (r.compound.parts.size() != 1) continue;
      const auto &p = r.compound.parts.front();
      CHECK(p.shape == ac::Shape::Hull);
      // The source incline is y = .45 * (z - 6). Check its outward support.
      float support = -100;
      for (auto v : p.hull.vertices) {
        const auto q = p.center + p.rotation.rotate(v);
        support = std::max(support, q.y - .45f * (q.z - 6));
      }
      CHECK_NEAR(support, pad * std::sqrt(1.f + .45f * .45f), 2e-6);
    }
  });

  test("ac123 fit: coplanar ramp vertices stay on the slope across extrusion axes", [] {
    // This width also exposes cancellation with separately rounded products,
    // so the regression does not require a compiler that contracts multiply-add.
    constexpr float cap = .000003f;
    for (float pad : {0.f, .01f}) {
      auto in = sloped_snapshot(false, pad);
      for (auto &v : in.positions)
        if (v.x == 2.2f) v.x = cap;
      in.token.source = ac::geometry_source(in);
      auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
      profile.padding = pad;
      profile.max_excess = .020;
      in.options = ac::encode_profile(profile);
      auto r = ac::fit(in);
      report_ramp_failure(r, pad, cap);
      CHECK(r.status == ac::Status::Ready && r.compound.parts.size() == 1);
      if (r.compound.parts.size() != 1) continue;
      auto &part = r.compound.parts.front();
      CHECK(part.shape == ac::Shape::Hull);
      // Cyclic permutations preserve orientation. Rotate the already fitted
      // hull with the mesh to test the distance proof independently of Y-up generation.
      auto cycle = [](Vec3 &p) { p = {p.z, p.x, p.y}; };
      for (int axis = 0; axis < 3; ++axis) {
        for (int start = 0; start < 3; ++start) {
          in.token.source = ac::geometry_source(in);
          const auto proof = ac::fit_distance_bounds(in, r.compound.parts, true);
          if (proof.status != ac::Status::Ready)
            std::printf("  Ramp axis=%d start=%d padding=%.9g proof=%d\n", axis, start, pad, int(proof.status));
          CHECK(proof.status == ac::Status::Ready);
          CHECK(proof.missed <= ac::kDistanceTolerance);
          CHECK(proof.excess <= (pad ? profile.max_excess : ac::kDistanceTolerance));
          if (pad) CHECK(proof.excess > .010);
          for (auto it = in.corner_verts.begin(); it != in.corner_verts.end(); it += 3)
            std::rotate(it, it + 1, it + 3);
        }
        for (auto &p : in.positions) cycle(p);
        cycle(part.center);
        const auto q = part.rotation;
        part.rotation = {q.z, q.x, q.y, q.w};
        for (auto &p : part.hull.vertices) cycle(p);
      }
    }
  });

  test("ac123 fit: a one-part limit cannot bridge the protected gap between solids", [] {
    auto in = cube_snapshot();
    const auto other = in;
    for (auto p : other.positions) in.positions.push_back(p + Vec3(1, 0, 0));
    for (auto i : other.corner_verts) in.corner_verts.push_back(i + 8);
    for (auto i : other.face_offsets)
      if (i) in.face_offsets.push_back(i + 24);
    for (auto id : other.face_ids) in.face_ids.push_back(id + 6);
    in.token.source = ac::geometry_source(in);
    ac::Part gap;
    gap.id = 50;
    gap.size = {.25f, .25f, .25f};
    gap.center = {.75f, .25f, .25f};
    in.protected_volumes.push_back(gap);
    in.limit = 2;
    auto pair = ac::fit(in);
    CHECK(pair.status == ac::Status::Ready && pair.compound.parts.size() == 2);
    ++in.token.request;
    in.limit = 1;
    refused(ac::fit(in));
  });

  test("ac123 fit: padding reserves the residual doorway and rejects further intrusion", [] {
    for (int width : {659, 660, 661, 20, 21}) {
      auto in = cube_snapshot();
      const auto other = in;
      for (auto p : other.positions) in.positions.push_back(p + Vec3(.5f + width / 1000.f, 0, 0));
      for (auto i : other.corner_verts) in.corner_verts.push_back(i + 8);
      for (auto i : other.face_offsets)
        if (i) in.face_offsets.push_back(i + 24);
      for (auto id : other.face_ids) in.face_ids.push_back(id + 6);
      in.token.source = ac::geometry_source(in);
      auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
      in.padding = profile.padding = .01f;
      profile.max_excess = .020;
      in.options = ac::encode_profile(profile);
      auto r = ac::fit(in);
      if (width <= 21) {
        refused(r);
        CHECK(!r.diagnostics.empty() && r.diagnostics.front().code == "protected");
        continue;
      }
      CHECK(r.status == ac::Status::Ready && !r.protected_volumes.empty());
      if (r.status != ac::Status::Ready || r.protected_volumes.empty()) continue;
      for (const auto &air : r.protected_volumes) {
        CHECK_NEAR(air.size.x, (width - 20) / 1000.f, 1e-6);
        CHECK_NEAR(air.center.x, .5f + width / 2000.f, 1e-6);
      }
      CHECK_NEAR(r.protected_volumes.front().size.z, .5f, 1e-6);
      auto &parts = r.compound.parts;
      auto left = std::find_if(parts.begin(), parts.end(), [](const auto &p) { return p.center.x < .5f; });
      CHECK(left != parts.end());
      if (left == parts.end()) continue;
      left->manual = true;
      left->center.x += .001f;
      auto blocked = ac::check_edited_fit(in, r);
      refused(blocked);
      CHECK(!blocked.diagnostics.empty() && blocked.diagnostics.front().code == "protected");
    }
  });

  test("ac123 fit: a raised window permits manual filling only with backing and no explicit protection", [] {
    for (bool backed : {false, true}) {
      auto in = cube_snapshot();
      const float end = backed ? .25f : .5f;
      // Front outer and inner loops, then rear outer and reveal end loops.
      in.positions = {{-3, 0, -.5f}, {3, 0, -.5f},  {3, 4, -.5f}, {-3, 4, -.5f}, {-1, 1, -.5f}, {1, 1, -.5f},
                      {1, 3, -.5f},  {-1, 3, -.5f}, {-3, 0, .5f}, {3, 0, .5f},   {3, 4, .5f},   {-3, 4, .5f},
                      {-1, 1, end},  {1, 1, end},   {1, 3, end},  {-1, 3, end}};
      in.corner_verts.clear();
      in.face_offsets = {0};
      in.face_ids.clear();
      auto quad = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        in.corner_verts.insert(in.corner_verts.end(), {a, b, c, d});
        in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
        in.face_ids.push_back(11 + in.face_ids.size());
      };
      for (uint32_t i = 0; i < 4; ++i) {
        const auto j = (i + 1) % 4;
        quad(i, i + 4, j + 4, j);
        quad(i, j, j + 8, i + 8);
        quad(j + 4, i + 4, i + 12, j + 12);
        if (!backed) quad(i + 8, j + 8, j + 12, i + 12);
      }
      if (backed) {
        quad(8, 9, 10, 11);
        quad(15, 14, 13, 12);
      }
      in.token.source = ac::geometry_source(in);
      auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
      profile.max_excess = 8;  // Isolate opening checks from the distance limit.
      in.options = ac::encode_profile(profile);
      auto preview = ac::fit(in);
      CHECK(preview.status == ac::Status::Ready && !preview.compound.parts.empty());
      if (preview.status != ac::Status::Ready || preview.compound.parts.empty()) continue;
      CHECK(preview.protected_volumes.empty() == backed);

      ac::Part wall;
      wall.id = preview.compound.parts.front().id;
      wall.manual = true;
      wall.center = {0, 2, 0};
      wall.size = {6, 4, 1};
      preview.compound.parts = {wall};
      if (backed) {
        CHECK(one_box(ac::check_edited_fit(in, preview)));
        ac::Part keep;
        keep.id = 90;
        keep.center = {0, 2, -.25f};
        keep.size = {1, 1, .25f};
        in.protected_volumes.push_back(keep);
      }
      auto blocked = ac::check_edited_fit(in, preview);
      refused(blocked);
      CHECK(!blocked.diagnostics.empty() && blocked.diagnostics.front().code == "protected");
    }
  });

  test("ac123 fit: a detached rear wall cannot hide a front opening from manual edit checks", [] {
    auto in = cube_snapshot();
    const auto cube = in;
    auto append = [&](Vec3 scale, Vec3 shift) {
      const auto base = uint32_t(in.positions.size());
      const auto start = in.face_offsets.back();
      for (auto p : cube.positions) in.positions.push_back(p * scale + shift);
      for (auto v : cube.corner_verts) in.corner_verts.push_back(base + v);
      for (auto i : cube.face_offsets)
        if (i) in.face_offsets.push_back(start + i);
      for (size_t f = 0; f < cube.face_ids.size(); ++f) in.face_ids.push_back(in.face_ids.back() + 1);
    };
    append({1, 1, 1}, {1, 0, 0});
    append({3, 1, 1}, {0, 0, 1});
    append({1, 1, 3}, {-1, 0, 0});  // Detached side panel spans both depths.
    append({3, 1, 3}, {0, -1, 0});  // Detached floor spans both depths.
    in.token.source = ac::geometry_source(in);
    auto profile = ac::profile_defaults(ac::ProfileId::Architecture);
    profile.max_excess = 1;
    in.options = ac::encode_profile(profile);
    auto preview = ac::fit(in);
    CHECK(preview.status == ac::Status::Ready);
    if (preview.status != ac::Status::Ready) return;
    auto &parts = preview.compound.parts;
    const ac::SweepProfile probe{.05f, .25f, .01f};
    const std::vector<Vec3> passage{{.75f, .125f, -.125f}, {.75f, .125f, .75f}};
    CHECK(!preview.protected_volumes.empty());
    CHECK(ac::sweep_route(parts, passage, probe).state == ac::SweepState::Clear);
    CHECK(ac::sweep_route(parts, {{.25f, .125f, .25f}}, probe).state == ac::SweepState::Blocked);
    CHECK(ac::sweep_route(parts, {{.75f, .125f, 1.25f}}, probe).state == ac::SweepState::Blocked);
    auto left = std::find_if(parts.begin(), parts.end(), [](const ac::Part &p) {
      return p.center.x > 0 && p.center.x < .5f && p.center.z < .5f && p.center.y > 0;
    });
    CHECK(left != parts.end());
    if (left == parts.end()) return;

    const auto left_index = size_t(left - parts.begin());
    // The detached side panel leaves a second protected gap to the left.
    auto side_edit = preview;
    auto &side_left = side_edit.compound.parts[left_index];
    side_left.manual = true;
    side_left.center.x -= .03125f;
    side_left.size.x += .0625f;
    const auto side_blocked = ac::check_edited_fit(in, side_edit);
    refused(side_blocked);
    CHECK(!side_blocked.diagnostics.empty() && side_blocked.diagnostics.front().code == "protected");

    // The front panel can grow upward, keeping its footprint and bottom edge.
    auto safe_edit = preview;
    auto &safe_left = safe_edit.compound.parts[left_index];
    safe_left.manual = true;
    safe_left.center.y += .03125f;
    safe_left.size.y += .0625f;
    const auto safe = ac::check_edited_fit(in, safe_edit);
    CHECK(safe.status == ac::Status::Ready && safe.compound.parts.size() == parts.size());
    CHECK(std::any_of(safe.compound.parts.begin(), safe.compound.parts.end(), [&](const ac::Part &p) {
      return p.id == safe_left.id && p.manual && p.center.y == safe_left.center.y && p.size.y == safe_left.size.y;
    }));
    CHECK(ac::sweep_route(safe.compound.parts, passage, probe).state == ac::SweepState::Clear);

    left->manual = true;
    left->center.x += .25f;
    left->size.x += .5f;
    auto blocked = ac::check_edited_fit(in, preview);
    refused(blocked);
    CHECK(!blocked.diagnostics.empty() && blocked.diagnostics.front().code == "protected");

    // The detached rear shell can be omitted as a unit. Removing just one
    // face would leave an open parity surface and must be refused.
    in.excluded_faces = {23, 24, 25, 26, 27, 28};
    ++in.token.request;
    auto front = ac::fit(in);
    CHECK(front.status == ac::Status::Ready && front.compound.parts.size() == 4);
    in.excluded_faces.pop_back();
    ++in.token.request;
    refused(ac::fit(in));
  });

  test("ac123 fit: a world-space route probe inside a translated part blocks the preview", [] {
    auto in = cube_snapshot();
    in.world.at(0, 3) = 8;
    in.routes = {{{8.25f, .25f, .25f}}};
    auto blocked = ac::fit(in);
    refused(blocked);
    CHECK(!blocked.diagnostics.empty() && blocked.diagnostics.front().code == "blocked");
  });

  test("ac123 fit: required route evidence is fresh for every candidate and edit", [] {
    auto in = cube_snapshot();
    in.routes = {{{2, 2, 2}, {3, 2, 2}}, {{4, 2, 2}, {5, 2, 2}}};
    refused(ac::fit(in));
    ac::FitOptions options;
    ac::FitCache cache;
    options.cache = &cache;
    options.check_route = [](const auto &, const auto &, size_t, const auto &) {
      return ac::Observation::Pass;
    };
    auto ready = ac::fit(in, {}, options);
    if (!one_box(ready)) return;
    CHECK(cache.size() == 0);
    CHECK(ready.route_checks == std::vector<ac::Observation>(2, ac::Observation::Pass));
    refused(ac::check_edited_fit(in, ready));
    options.check_route = [](const auto &, const auto &, size_t index, const auto &) {
      return index ? ac::Observation::Unknown : ac::Observation::Pass;
    };
    refused(ac::check_edited_fit(in, ready, {}, options.check_route));
    ac::Cancellation stop;
    options.check_route = [&](const auto &, const auto &, size_t, const auto &) {
      stop.cancel();
      return ac::Observation::Pass;
    };
    auto stopped = ac::fit(in, stop, options);
    refused(stopped);
    CHECK(stopped.status == ac::Status::Cancelled);
  });

  test("ac123 fit: invalid geometry, open shells and exhausted budgets leave no installable parts", [] {
    refused(ac::fit({}));
    auto in = cube_snapshot();
    in.positions.front().z = std::numeric_limits<float>::quiet_NaN();
    refused(ac::fit(in));
    in = cube_snapshot();
    in.byte_limit = 1;
    auto limited = ac::fit(in);
    refused(limited);
    CHECK(limited.status == ac::Status::BudgetExceeded);
    in = cube_snapshot();
    in.face_ids.pop_back();
    in.face_offsets.pop_back();
    in.corner_verts.resize(20);
    in.token.source = ac::geometry_source(in);
    auto open = ac::fit(in);
    refused(open);
    CHECK(open.status == ac::Status::Unsupported);
  });
}
