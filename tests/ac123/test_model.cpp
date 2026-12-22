// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/api.h"
#include "../../src/scene/colliders.h"

namespace {
using namespace bl::ac123;

constexpr uint64_t kTetraSource = 5913101056977467139ull;
constexpr uint64_t kLargePartId = 9007199254740993ull;
constexpr char kLegacyParts[] = "cc1 5913101056977467139 32 0 0 1 7 1 0 0.5 0.5 0.5 1 1 1 0 0 0 1 0 0";

Hull tetrahedron() {
  return {{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
          {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}}};
}

FitInput tetrahedron_input() {
  const Hull tetra = tetrahedron();
  FitInput input;
  input.token = {1, 42, 1, 1, 27, 3, 5, kTetraSource};
  input.positions = tetra.vertices;
  input.face_offsets = {0, 3, 6, 9, 12};
  for (const auto &triangle : tetra.triangles)
    input.corner_verts.insert(input.corner_verts.end(), triangle.begin(), triangle.end());
  input.work_limit = 4096;
  input.byte_limit = 65536;
  return input;
}

Part box() {
  Part part;
  part.id = 8;
  part.size = {2, 4, 6};
  part.center = {1, 2, 3};
  part.rotation = {0, 0, 0.70710678f, 0.70710678f};
  return part;
}

Part sphere() {
  Part part;
  part.id = 9;
  part.shape = Shape::Sphere;
  part.radius = 0.5f;
  part.trigger = true;
  part.layer = 3;
  part.mask = 1;
  part.material = "floor";
  return part;
}

Part capsule() {
  Part part;
  part.id = 10;
  part.shape = Shape::Capsule;
  part.radius = 0.25f;
  part.height = 2;
  return part;
}

Part hull_part() {
  Part part;
  part.id = kLargePartId;
  part.shape = Shape::Hull;
  part.hull = tetrahedron();
  return part;
}

Compound one_part(Part part) {
  Compound result;
  result.owner = 42;
  result.source = kTetraSource;
  result.high_water = part.id;
  result.parts.push_back(std::move(part));
  return result;
}

FitResult ready_result(const FitInput &input) {
  FitResult result;
  result.token = input.token;
  result.status = Status::Ready;
  result.compound = one_part(box());
  result.compound.limit = input.limit;
  result.compound.padding = input.padding;
  result.compound.moving = input.moving;
  result.compound.dependencies = input.dependencies;
  result.compound.options = input.options;
  return result;
}

double signed_volume(const Hull &hull) {
  double volume = 0;
  for (const auto &triangle : hull.triangles) {
    const Vec3 a = hull.vertices.at(triangle[0]);
    const Vec3 b = hull.vertices.at(triangle[1]);
    const Vec3 c = hull.vertices.at(triangle[2]);
    volume += dot(a, cross(b, c)) / 6.0;
  }
  return volume;
}

void check_vec(Vec3 actual, Vec3 expected) {
  CHECK_NEAR(actual.x, expected.x, kDistanceTolerance);
  CHECK_NEAR(actual.y, expected.y, kDistanceTolerance);
  CHECK_NEAR(actual.z, expected.z, kDistanceTolerance);
}
}  // namespace

void run_ac123_model_tests() {
  test("Auto Colliders model: a cc1 manual part can be upgraded only against the matching mesh", [] {
    const FitInput input = tetrahedron_input();
    CHECK(geometry_source(input) == kTetraSource);

    Scene scene;
    GameObject *owner = scene.create("Legacy tetrahedron");
    const MeshPtr mesh = std::make_shared<Mesh>();
    mesh->positions = input.positions;
    mesh->face_offsets = input.face_offsets;
    mesh->corner_verts = input.corner_verts;
    owner->add<MeshFilter>()->mesh = mesh;
    auto *saved = owner->add<CompoundColliderComponent>();
    saved->data = kLegacyParts;
    std::vector<ColliderPart> parts;
    CHECK(compound_parts(*owner, parts));
    CHECK(parts.size() == 1);
    if (parts.size() != 1) return;

    const ColliderPart &legacy = parts.front();
    CHECK(legacy.id == 7 && legacy.manual && legacy.shape == 0);
    CHECK(legacy.size == Vec3(1, 1, 1));
    CHECK(legacy.center == Vec3(0.5f, 0.5f, 0.5f));
    ColliderFit fit;
    fit.source = kTetraSource;
    fit.parts = parts;
    Compound upgraded;
    CHECK(migrate_legacy(fit, 42, geometry_source(input), upgraded));
    CHECK(upgraded.owner == 42 && upgraded.high_water == 7 && upgraded.source == kTetraSource);
    CHECK(upgraded.parts.size() == 1);
    if (upgraded.parts.size() == 1) {
      const Part &part = upgraded.parts.front();
      CHECK(part.id == 7 && part.manual && part.locked && !part.trigger);
      CHECK(part.center == legacy.center && part.size == legacy.size);
      CHECK(part.material.empty() && !part.layer && !part.mask);
    }
    CHECK(saved->data == kLegacyParts);

    FitInput changed = input;
    changed.positions[1].x = 2;
    CHECK(geometry_source(changed) != kTetraSource);
    CHECK(!migrate_legacy(fit, 42, geometry_source(changed), upgraded));
    CHECK(upgraded.source == kTetraSource && upgraded.high_water == 7);
    auto exported = std::make_shared<Mesh>();
    exported->positions = changed.positions;
    exported->face_offsets = changed.face_offsets;
    exported->corner_verts = changed.corner_verts;
    CHECK(!compound_parts(*owner, parts, exported.get()) && parts.empty());
    for (const std::string bad : {std::string(kLegacyParts) + " trailing",
                                  std::string(kLegacyParts).substr(0, sizeof(kLegacyParts) - 3)}) {
      saved->data = bad;
      CHECK(!compound_parts(*owner, parts) && parts.empty());
      CHECK(saved->data == bad);
    }
    saved->data = kLegacyParts;
    owner->get<MeshFilter>()->mesh = exported;
    CHECK(!compound_parts(*owner, parts) && parts.empty());
    CHECK(saved->data == kLegacyParts);
  });

  test("Auto Colliders model: a disabled single collider still takes precedence", [] {
    Scene scene;
    GameObject *owner = scene.create("Existing single collider");
    owner->add<MeshFilter>()->mesh = primitives::cube();
    auto *single = owner->add<ColliderComponent>();
    single->enabled = false;
    single->shape = 0;
    single->fit = false;
    single->center = {1, 2, 3};
    single->size = {2, 4, 6};
    ColliderFit preview;
    std::string error;
    CHECK(!preview_compound(*owner, 32, 0, preview, error));
    CHECK(!single->enabled && !single->fit && single->shape == 0);
    CHECK(single->center == Vec3(1, 2, 3) && single->size == Vec3(2, 4, 6));
    CHECK(!owner->get<CompoundColliderComponent>());
  });

  test("Auto Colliders model: tagged shapes keep their dimensions, overrides and exact IDs", [] {
    for (const Part &part : {box(), sphere(), capsule(), hull_part()})
      CHECK(validate_compound(one_part(part)) == Status::Ready);

    Part world;
    const Part local_box = box();
    CHECK(world_part(Mat4::identity(), local_box, world));
    const Vec3 half = world.size * 0.5f;
    const auto absolute = [](Vec3 v) { return Vec3(std::abs(v.x), std::abs(v.y), std::abs(v.z)); };
    const Vec3 extents = absolute(world.rotation.rotate({half.x, 0, 0})) +
                         absolute(world.rotation.rotate({0, half.y, 0})) +
                         absolute(world.rotation.rotate({0, 0, half.z}));
    check_vec(world.center - extents, {-1, 1, 0});
    check_vec(world.center + extents, {3, 3, 6});

    CHECK(world_part(Mat4::identity(), sphere(), world));
    CHECK_NEAR(2 * world.radius, 1, kDistanceTolerance);
    CHECK(world.trigger && world.layer == 3 && world.mask == 1 && world.material == "floor");
    Part no_contacts = sphere();
    no_contacts.mask = 0;
    CHECK(canonical_part(no_contacts, world));
    CHECK(world.mask.has_value() && *world.mask == 0);
    Compound moving = one_part(sphere());
    moving.moving = true;
    CHECK(validate_compound(moving) != Status::Ready);

    CHECK(world_part(Mat4::identity(), capsule(), world));
    CHECK_NEAR(world.height / 2 - world.radius, 0.75, kDistanceTolerance);
    CHECK(world_part(Mat4::identity(), hull_part(), world));
    CHECK(world.id == kLargePartId && world.id > 9007199254740992ull);
    CHECK_NEAR(signed_volume(world.hull), 1.0 / 6, 1e-9);
  });

  test("Auto Colliders model: malformed and unknown records refuse the entire set", [] {
    Compound unsupported = one_part(box());
    unsupported.version = 9;
    CHECK(validate_compound(unsupported) == Status::Unsupported);
    unsupported = one_part(box());
    unsupported.parts.front().shape = static_cast<Shape>(99);
    CHECK(validate_compound(unsupported) == Status::Unsupported);
    unsupported.parts.front().shape = static_cast<Shape>(4);  // Mesh remains single-only.
    CHECK(validate_compound(unsupported) == Status::Unsupported);

    Compound invalid = one_part(box());
    invalid.parts.push_back(box());
    CHECK(validate_compound(invalid) == Status::Invalid);
    invalid = one_part(box());
    invalid.parts.front().id = 0;
    CHECK(validate_compound(invalid) == Status::Invalid);
    invalid = one_part(box());
    invalid.padding = -0.01f;
    CHECK(validate_compound(invalid) == Status::Invalid);

    Part part = box();
    part.center.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!valid_part(part));
    part = box();
    part.size.y = std::numeric_limits<float>::infinity();
    CHECK(!valid_part(part));
    part = box();
    part.center.y = 1000001;
    CHECK(!valid_part(part));
    part = box();
    part.rotation = {0, 0, 0, 0};
    CHECK(!valid_part(part));
    part = box();
    part.size.x = 0.001f;
    CHECK(!valid_part(part));
    part = capsule();
    part.height = 0.5f;
    CHECK(!valid_part(part));
    part = sphere();
    part.layer = 32;
    CHECK(!valid_part(part));

    Hull hull = tetrahedron();
    std::swap(hull.triangles[0][1], hull.triangles[0][2]);
    CHECK(!valid_hull(hull));
    hull = tetrahedron();
    hull.triangles[0][0] = 4;
    CHECK(!valid_hull(hull));
    hull = tetrahedron();
    hull.triangles.pop_back();
    CHECK(!valid_hull(hull));
    hull = tetrahedron();
    hull.vertices[3].z = 0;
    CHECK(!valid_hull(hull));
  });

  test("Auto Colliders model: world transforms preserve local data and reject unsafe primitives", [] {
    const Mat4 mirror = Mat4::translate({10, 0, 0}) * Mat4::scale({-2, 3, 4});
    const Part local = box();
    Part transformed;
    CHECK(world_part(mirror, local, transformed));
    check_vec(transformed.center, {8, 6, 12});
    check_vec(transformed.size, {6, 8, 24});
    check_vec(transformed.rotation.rotate({1, 0, 0}), {0, 1, 0});
    check_vec(transformed.rotation.rotate({0, 1, 0}), {1, 0, 0});
    check_vec(transformed.rotation.rotate({0, 0, 1}), {0, 0, -1});
    CHECK(local.center == Vec3(1, 2, 3) && local.size == Vec3(2, 4, 6));

    CHECK(!world_part(mirror, sphere(), transformed));
    CHECK(!world_part(mirror, capsule(), transformed));
    CHECK(transformed.id == local.id && transformed.size == Vec3(6, 8, 24));
    CHECK(world_part(mirror, hull_part(), transformed));
    CHECK(valid_hull(transformed.hull));
    CHECK_NEAR(signed_volume(transformed.hull), 4, 1e-9);

    CHECK(!world_part(Mat4::scale({0, 1, 1}), local, transformed));
    Part wide = box();
    wide.center = {};
    wide.rotation = {};
    wide.size = Vec3(1000);
    CHECK(!world_part(Mat4::scale(Vec3(1.1f)), wide, transformed));
    CHECK(world_part(Mat4::scale(Vec3(2)), wide, transformed));
    Mat4 shear;
    shear.at(0, 1) = 0.25f;
    CHECK(!world_part(shear, local, transformed));
    CHECK(world_part(shear, hull_part(), transformed));
    CHECK_NEAR(signed_volume(transformed.hull), 1.0 / 6, 1e-9);
  });

  test("Auto Colliders model: quaternion signs and hull order share a canonical representation", [] {
    Part p = box();
    Part q = p;
    q.rotation = {-0.0f, -0.0f, -p.rotation.z, -p.rotation.w};
    p.center.x = 0;
    q.center.x = -0.0f;
    Part first, second;
    CHECK(canonical_part(p, first));
    CHECK(canonical_part(q, second));
    CHECK(first.rotation.x == second.rotation.x && first.rotation.y == second.rotation.y &&
          first.rotation.z == second.rotation.z && first.rotation.w == second.rotation.w);
    CHECK(first.rotation.w > 0 && !std::signbit(second.center.x));

    p = q = hull_part();
    std::reverse(q.hull.vertices.begin(), q.hull.vertices.end());
    std::reverse(q.hull.triangles.begin(), q.hull.triangles.end());
    for (auto &triangle : q.hull.triangles) {
      for (uint32_t &index : triangle) index = 3 - index;
      std::rotate(triangle.begin(), triangle.begin() + 1, triangle.end());
    }
    CHECK(canonical_part(p, first));
    CHECK(canonical_part(q, second));
    CHECK(first.hull.vertices == second.hull.vertices);
    CHECK(first.hull.triangles == second.hull.triangles);
    CHECK(first.id == kLargePartId && second.id == kLargePartId);
    CHECK(kDistanceTolerance == 0.000001 && kAngleTolerance == 0.000001);
  });

  test("Auto Colliders model: complete sets respect the part budget and never reuse issued IDs", [] {
    FitInput input = tetrahedron_input();
    input.limit = 64;
    FitResult result = ready_result(input);
    auto &set = result.compound;
    set.parts.clear();
    set.high_water = 0;
    Part part = box();
    for (uint64_t id = 1; id <= 64; ++id) {
      const auto allocated = allocate_id(set.high_water);
      CHECK(allocated == id);
      part.id = id;
      set.parts.push_back(part);
    }
    CHECK(check_apply(input, result, input.token) == Status::Ready);
    part.id = 65;
    set.high_water = 65;
    set.parts.push_back(part);
    CHECK(check_apply(input, result, input.token) == Status::BudgetExceeded);
    CHECK(validate_compound(set) == Status::Invalid);

    input = tetrahedron_input();
    input.previous = one_part(box());
    input.allocation_floor = 10;
    result = ready_result(input);
    result.compound.high_water = 10;
    CHECK(check_apply(input, result, input.token) == Status::Ready);  // Retain existing ID 8.
    result.compound.parts.front().id = 10;
    CHECK(check_apply(input, result, input.token) == Status::Invalid);  // Retired ID.
    result.compound.parts.front().id = 11;
    result.compound.high_water = 11;
    CHECK(check_apply(input, result, input.token) == Status::Ready);

    uint64_t high_water = UINT64_MAX - 1;
    CHECK(allocate_id(high_water) == UINT64_MAX);
    CHECK(!allocate_id(high_water) && high_water == UINT64_MAX);
  });

  test("Auto Colliders model: evaluated snapshots validate geometry, provenance and request budgets", [] {
    const FitInput source = tetrahedron_input();
    CHECK(validate_input(source) == Status::Ready);
    const bl::ac123::Snapshot pinned = std::make_shared<const FitInput>(source);
    FitInput input = source;
    input.positions.front().x = -0.0f;
    CHECK(geometry_source(input) == kTetraSource);
    input.positions[1].x = 2;
    CHECK(geometry_source(*pinned) == kTetraSource);
    CHECK(validate_input(input) == Status::Stale);
    input = source;
    input.face_offsets[2] = 2;
    CHECK(validate_input(input) == Status::Invalid);
    input = source;
    input.corner_verts.back() = 4;
    CHECK(validate_input(input) == Status::Invalid);
    input = source;
    input.face_ids = {11, 12, 13, 14};
    input.byte_limit = 4*sizeof(Vec3) + 17*sizeof(uint32_t) + 4*sizeof(uint64_t);
    CHECK(validate_input(input) == Status::BudgetExceeded);
    input.byte_limit += 4*sizeof(uint64_t);
    CHECK(validate_input(input) == Status::Ready);
    input.byte_limit = source.byte_limit;
    input.selected_faces = {12};
    CHECK(validate_input(input) == Status::Ready);
    input.excluded_faces = {15};
    CHECK(validate_input(input) == Status::Unresolved);
    input.excluded_faces.clear();
    input.face_ids.back() = 13;
    CHECK(validate_input(input) == Status::Invalid);
    input = source;
    input.work_limit = 1;
    CHECK(validate_input(input) == Status::BudgetExceeded);
    input = source;
    input.options.assign(static_cast<size_t>(input.byte_limit) + 1, 'x');
    CHECK(validate_input(input) == Status::BudgetExceeded);
    input = source;
    input.token.source = 0;
    CHECK(validate_input(input) != Status::Ready);
  });

  test("Auto Colliders model: diagnostic order stays stable across producers", [] {
    std::vector<Diagnostic> diagnostics(6);
    diagnostics[0].stage = "validate";
    diagnostics[1].stage = diagnostics[2].stage = diagnostics[3].stage =
        diagnostics[4].stage = diagnostics[5].stage = "fit";
    diagnostics[1].owner = 43;
    diagnostics[2].owner = diagnostics[3].owner = diagnostics[4].owner = diagnostics[5].owner = 42;
    diagnostics[2].part = 9;
    diagnostics[3].part = diagnostics[4].part = diagnostics[5].part = 8;
    diagnostics[3].feature = 12;
    diagnostics[4].feature = diagnostics[5].feature = 11;
    diagnostics[0].code = "stage";
    diagnostics[1].code = "owner";
    diagnostics[2].code = "part";
    diagnostics[3].code = "feature";
    diagnostics[4].code = "z-code";
    diagnostics[5].code = "a-code";
    sort_diagnostics(diagnostics);
    const std::vector<std::string> expected = {"a-code", "z-code", "feature", "part", "owner", "stage"};
    std::vector<std::string> actual;
    for (const auto &entry : diagnostics) actual.push_back(entry.code);
    CHECK(actual == expected);
  });

  test("Auto Colliders model: stale, blocked and cancelled previews cannot be applied", [] {
    FitInput input = tetrahedron_input();
    input.options = "profile=entry";
    input.dependencies = "stairs=2";
    CHECK(validate_input(input) == Status::Ready);
    FitResult result = ready_result(input);
    CHECK(check_apply(input, result, input.token) == Status::Ready);

    for (uint64_t RequestToken::*field : {&RequestToken::scene, &RequestToken::owner, &RequestToken::incarnation,
                                        &RequestToken::request, &RequestToken::mesh_uid, &RequestToken::mesh_version,
                                        &RequestToken::evaluation, &RequestToken::source}) {
      RequestToken current = input.token;
      ++(current.*field);
      CHECK(check_apply(input, result, current) == Status::Stale);
    }

    result.compound.dependencies = "stairs=1";
    CHECK(check_apply(input, result, input.token) == Status::Stale);
    result = ready_result(input);
    result.compound.options = "profile=other";
    CHECK(check_apply(input, result, input.token) == Status::Stale);
    result = ready_result(input);
    result.compound.parts.push_back(sphere());
    result.compound.high_water = 9;
    result.compound.parts.back().radius = 0;
    CHECK(check_apply(input, result, input.token) == Status::Invalid);
    result = ready_result(input);
    result.status = Status::Unsupported;
    CHECK(check_apply(input, result, input.token) == Status::Unsupported);
    result.status = Status::Unresolved;
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    result = ready_result(input);
    result.diagnostics.emplace_back().code = "protected-space-conflict";
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);

    result = ready_result(input);
    input.routes = {{{0, 0, 0}, {0, 0, 2}}};
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    result.observation = Observation::Caution;
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    result.observation = Observation::Pass;
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    result.route_checks = {Observation::Blocked};
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    result.route_checks = {Observation::Pass};
    CHECK(check_apply(input, result, input.token) == Status::Ready);
    result.route_checks.clear();
    result.observation = Observation::Unknown;
    input.routes.clear();
    input.protected_volumes = {box()};
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    input.protected_volumes.clear();
    result.observation = Observation::Blocked;
    CHECK(check_apply(input, result, input.token) == Status::Unresolved);
    result.observation = Observation::Unknown;
    const Cancellation observer;
    Cancellation requester = observer;
    CHECK(check_apply(input, result, input.token, observer) == Status::Ready);
    requester.cancel();
    CHECK(observer.cancelled());
    CHECK(geometry_source(input, observer) == 0);
    CHECK(validate_input(input, observer) == Status::Cancelled);
    CHECK(check_apply(input, result, input.token, observer) == Status::Cancelled);
  });
}
