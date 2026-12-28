// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/physics/a126_physics_stairs.h"
#include "../../../src/scene/ac123/fit.h"
#include "../../../src/scene/ac123/profiles.h"

namespace {
using namespace bl::ac123;
using bl::artist126::physics::StairChoice;

void face(FitInput &in, std::initializer_list<uint32_t> corners) {
  in.corner_verts.insert(in.corner_verts.end(), corners);
  in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
  in.face_ids.push_back(in.face_ids.size() + 1);
}

void add_box(FitInput &in, Vec3 low, Vec3 high) {
  const auto start = uint32_t(in.positions.size());
  for (unsigned corner = 0; corner < 8; ++corner)
    in.positions.emplace_back(corner & 1 ? high.x : low.x, corner & 2 ? high.y : low.y,
                              corner & 4 ? high.z : low.z);
  constexpr unsigned sides[][4] = {
      {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4},
      {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6},
  };
  for (const auto &s : sides) face(in, {start + s[0], start + s[1], start + s[2], start + s[3]});
}

FitInput request() {
  FitInput in;
  in.token = {1, 23, 2, 4, 8, 12, 1, 0};
  in.world = Mat4::identity();
  in.face_offsets = {0};
  in.work_limit = 1u << 22;
  in.byte_limit = 1u << 22;
  return in;
}

void profile(FitInput &in, double max_error, int limit = 48) {
  auto settings = profile_defaults(ProfileId::Stairs);
  settings.max_missed = settings.max_excess = max_error;
  settings.limit = in.limit = limit;
  in.options = encode_profile(settings);
}

FitInput flight_with_landing(float overlap = 0) {
  auto in = request();
  add_box(in, {0, 0, 0}, {1, .25f, .5f + overlap});
  add_box(in, {0, 0, .5f}, {1, .5f, 1});
  add_box(in, {0, 0, 1}, {1, .5f, 2});
  profile(in, .5);
  in.token.source = geometry_source(in);
  return in;
}

FitInput room_stairs() {
  auto in = request();
  // Stair shell of the Editable Room Cache in examples/artist126/room/room.scene,
  // producer 2de027ed. Both caps are concave eight-corner polygons.
  for (float x : {4.75f, 5.75f}) {
    for (Vec2 yz : {Vec2{0, -1.5f}, {0, 1.5f}, {1.5f, 1.5f}, {1.5f, .5f},
                    {1, .5f}, {1, -.5f}, {.5f, -.5f}, {.5f, -1.5f}})
      in.positions.emplace_back(x, yz.x, yz.y);
  }
  face(in, {0, 1, 2, 3, 4, 5, 6, 7});
  face(in, {15, 14, 13, 12, 11, 10, 9, 8});
  for (uint32_t i = 0; i < 8; ++i) {
    uint32_t next = (i + 1) % 8;
    face(in, {next, i, i + 8, next + 8});
  }
  profile(in, .005);
  in.token.source = geometry_source(in);
  return in;
}

FitOptions choice(StairChoice mode) {
  FitOptions options;
  options.stair_choice = int(mode);
  return options;
}

bool diagnostic(const FitResult &result, const char *code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
                     [code](const Diagnostic &d) { return d.code == code && !d.repair.empty(); });
}

void ready(const FitInput &in, const FitResult &result, size_t count) {
  if (result.status != Status::Ready) {
    for (const auto &d : result.diagnostics)
      std::printf("    stair fit status %d, %s: %s\n", int(result.status), d.code.c_str(), d.repair.c_str());
  }
  CHECK(result.status == Status::Ready);
  CHECK(result.token == in.token);
  CHECK(valid_compound(result.compound));
  CHECK(result.compound.parts.size() == count);
}

void refused(const FitInput &in, const FitResult &result, Status expected) {
  if (result.status != expected) {
    for (const auto &d : result.diagnostics)
      std::printf("    expected %d, got %d, %s: %s\n", int(expected), int(result.status),
                  d.code.c_str(), d.repair.c_str());
  }
  CHECK(result.status == expected);
  CHECK(result.token == in.token);
  CHECK(result.compound.parts.empty());
  CHECK(!result.diagnostics.empty());
}

bool has_box(const Compound &set, Vec3 low, Vec3 high, std::optional<uint32_t> mask) {
  return std::any_of(set.parts.begin(), set.parts.end(), [&](const Part &p) {
    return p.shape == Shape::Box && p.center == (low + high) * .5f &&
           p.size == high - low && p.mask == mask;
  });
}

size_t ramp_count(const Compound &set, std::optional<uint32_t> mask) {
  return std::count_if(set.parts.begin(), set.parts.end(), [mask](const Part &p) {
    return p.shape == Shape::Hull && p.mask == mask;
  });
}
}  // namespace

void test_a126_physics_stairs() {
  test("stair choices: touching treads switch between a ramp and boxes while keeping the level landing", [] {
    const auto in = flight_with_landing();
    const auto shared = Part{}.mask;
    for (auto mode : {StairChoice::Automatic, StairChoice::Ramp, StairChoice::IndividualSteps}) {
      const auto result = fit(in, {}, choice(mode));
      const bool steps = mode == StairChoice::IndividualSteps;
      ready(in, result, steps ? 3 : 2);
      CHECK(has_box(result.compound, {0, 0, 1}, {1, .5f, 2}, shared));
      CHECK(ramp_count(result.compound, shared) == (steps ? 0 : 1));
      if (steps) {
        CHECK(has_box(result.compound, {0, 0, 0}, {1, .25f, .5f}, shared));
        CHECK(has_box(result.compound, {0, 0, .5f}, {1, .5f, 1}, shared));
      }
    }
    FitOptions legacy;
    legacy.convert_to_ramp = true;
    const auto old_ramp = fit(in, {}, legacy);
    ready(in, old_ramp, 2);
    CHECK(ramp_count(old_ramp.compound, shared) == 1);
  });

  test("stair choices: profile limits reject an explicit ramp or fall back to individual steps", [] {
    auto in = flight_with_landing();
    profile(in, .005);
    const auto automatic = fit(in);
    ready(in, automatic, 3);
    CHECK(ramp_count(automatic.compound, Part{}.mask) == 0);
    const auto ramp = fit(in, {}, choice(StairChoice::Ramp));
    refused(in, ramp, Status::Unresolved);
    CHECK(diagnostic(ramp, "error"));
    FitOptions legacy;
    legacy.convert_to_ramp = true;
    const auto old_ramp = fit(in, {}, legacy);
    refused(in, old_ramp, Status::Unresolved);
    CHECK(diagnostic(old_ramp, "error"));

    profile(in, .5, 2);
    ready(in, fit(in), 2);
    const auto limited = fit(in, {}, choice(StairChoice::IndividualSteps));
    refused(in, limited, Status::BudgetExceeded);
    CHECK(diagnostic(limited, "stairs.limit"));
  });

  test("stair choices: supported Hybrid splits walking and prop collision including the landing", [] {
    const auto in = flight_with_landing();
    auto options = choice(StairChoice::Hybrid);
    constexpr uint32_t player = 2, prop = 4;
    options.stair_hybrid_masks = {{player, prop}};
    PartFaces faces;
    options.result_faces = &faces;
    const auto result = fit(in, {}, options);
    ready(in, result, 5);
    CHECK(!diagnostic(result, "stairs.hybrid_shared"));
    CHECK(ramp_count(result.compound, player) == 1);
    CHECK(ramp_count(result.compound, prop) == 0);
    CHECK(has_box(result.compound, {0, 0, 1}, {1, .5f, 2}, player));
    CHECK(has_box(result.compound, {0, 0, 1}, {1, .5f, 2}, prop));
    CHECK(has_box(result.compound, {0, 0, 0}, {1, .25f, .5f}, prop));
    CHECK(has_box(result.compound, {0, 0, .5f}, {1, .5f, 1}, prop));
    CHECK(faces.size() == 5);
    auto next = in;
    next.previous = result.compound;
    next.allocation_floor = result.compound.high_water;
    ++next.token.request;
    options.previous_faces = faces;
    auto again = fit(next, {}, options);
    ready(next, again, 5);
    CHECK(faces == options.previous_faces);
    CHECK(again.compound.high_water == result.compound.high_water);
    auto edited = result;
    auto &parts = edited.compound.parts;
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Part &p) { return p.mask == 2; }), parts.end());
    CHECK(check_edited_fit(in, edited).status != Status::Ready);
  });

  test("stair choices: unavailable Hybrid filtering reports the shared-shape fallback", [] {
    auto in = flight_with_landing();
    const auto shared = Part{}.mask;
    auto options = choice(StairChoice::Hybrid);
    for (const auto &masks : {std::optional<std::array<uint32_t, 2>>{},
                              std::optional<std::array<uint32_t, 2>>{{2, 6}},
                              std::optional<std::array<uint32_t, 2>>{{0, 4}}}) {
      options.stair_hybrid_masks = masks;
      const auto result = fit(in, {}, options);
      ready(in, result, 2);
      CHECK(diagnostic(result, "stairs.hybrid_shared"));
      CHECK(ramp_count(result.compound, shared) == 1);
      CHECK(has_box(result.compound, {0, 0, 1}, {1, .5f, 2}, shared));
    }
    profile(in, .005);
    const auto exact = fit(in, {}, choice(StairChoice::Hybrid));
    ready(in, exact, 3);
    CHECK(diagnostic(exact, "stairs.hybrid_shared"));
    CHECK(ramp_count(exact.compound, shared) == 0);
  });

  test("stair choices: Mesh directs the user to the explicit static collider switch", [] {
    const auto in = flight_with_landing();
    const auto result = fit(in, {}, choice(StairChoice::Mesh));
    refused(in, result, Status::Unsupported);
    CHECK(diagnostic(result, "stairs.mesh"));
  });

  test("stair choices: the sample room stair with concave caps fits its original three treads", [] {
    const auto in = room_stairs();
    const auto result = fit(in);
    ready(in, result, 3);
    const auto shared = Part{}.mask;
    CHECK(has_box(result.compound, {4.75f, 0, -1.5f}, {5.75f, .5f, -.5f}, shared));
    CHECK(has_box(result.compound, {4.75f, 0, -.5f}, {5.75f, 1, .5f}, shared));
    CHECK(has_box(result.compound, {4.75f, 0, .5f}, {5.75f, 1.5f, 1.5f}, shared));
  });

  test("stair choices: overlapping, open or cancelled flights refuse a partial collider", [] {
    const auto overlap = flight_with_landing(.125f);
    refused(overlap, fit(overlap, {}, choice(StairChoice::IndividualSteps)), Status::Unsupported);
    auto open = room_stairs();
    open.face_offsets.pop_back();
    open.face_ids.pop_back();
    open.corner_verts.resize(open.face_offsets.back());
    open.token.source = geometry_source(open);
    refused(open, fit(open, {}, choice(StairChoice::Ramp)), Status::Unsupported);

    const auto in = flight_with_landing();
    Cancellation cancel;
    cancel.cancel();
    refused(in, fit(in, cancel), Status::Cancelled);
    ready(in, fit(in), 2);
  });
}
