// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/inference.h"

using namespace bl::vg124;

namespace {

// Store each polygon with its own corners, as an import with split vertices can.
void polygon(Mesh &mesh, std::initializer_list<Vec3> corners) {
  for (Vec3 corner : corners) {
    mesh.corner_verts.push_back(static_cast<uint32_t>(mesh.positions.size()));
    mesh.positions.push_back(corner);
  }
  mesh.face_offsets.push_back(static_cast<uint32_t>(mesh.corner_verts.size()));
}

void wall(Mesh &mesh, int axis, Vec3 lo, Vec3 hi, bool positive = true,
          bool triangulate = false) {
  Vec3 b = lo, d = lo;
  b[(axis + 1) % 3] = hi[(axis + 1) % 3];
  d[(axis + 2) % 3] = hi[(axis + 2) % 3];
  if (!positive) std::swap(b, d);
  if (triangulate) {
    polygon(mesh, {lo, b, hi});
    polygon(mesh, {lo, hi, d});
  } else {
    polygon(mesh, {lo, b, hi, d});
  }
}

Mesh narrow_hall(bool triangulate = false, bool roof = true) {
  Mesh mesh;
  wall(mesh, 0, {2, 5, 9}, {2, 7, 9.125f}, true, triangulate);
  wall(mesh, 0, {42, 5, 9}, {42, 7, 9.125f}, false, triangulate);
  wall(mesh, 2, {2, 5, 9}, {42, 7, 9}, true, triangulate);
  wall(mesh, 2, {2, 5, 9.125f}, {42, 7, 9.125f}, false, triangulate);
  wall(mesh, 1, {2, 5, 9}, {42, 5, 9.125f}, true, triangulate);
  if (roof) wall(mesh, 1, {2, 7, 9}, {42, 7, 9.125f}, false, triangulate);
  return mesh;
}

Mesh adjoining_rooms() {
  Mesh mesh;
  for (float y : {0.0f, 3.0f}) {
    wall(mesh, 1, {0, y, 0}, {4, y, 4});
    wall(mesh, 1, {4, y, 0}, {7, y, 2});
  }
  wall(mesh, 0, {0, 0, 0}, {0, 3, 4});
  wall(mesh, 0, {4, 0, 2}, {4, 3, 4});
  wall(mesh, 0, {7, 0, 0}, {7, 3, 2});
  wall(mesh, 2, {0, 0, 0}, {7, 3, 0});
  wall(mesh, 2, {4, 0, 2}, {7, 3, 2});
  wall(mesh, 2, {0, 0, 4}, {4, 3, 4});
  return mesh;
}

InferenceRequest request_at(Vec3 seed) {
  InferenceRequest request;
  request.owner = 9007199254740993ULL;
  request.revision = 72;
  request.seed = seed;
  return request;
}

void check_refused(const InferenceResult &result, const InferenceRequest &request,
                   InferenceState state) {
  CHECK(result.state == state);
  CHECK(result.owner == request.owner);
  CHECK(result.revision == request.revision);
  CHECK(result.boxes.empty());
  CHECK((result.reason.find("Draw") != std::string::npos ||
         result.reason.find("draw") != std::string::npos));
  CHECK(result.reason.find("fit") != std::string::npos);
}

bool overlaps(const InferenceBox &a, const InferenceBox &b) {
  for (int axis = 0; axis < 3; ++axis)
    if (a.hi[axis] <= b.lo[axis] || b.hi[axis] <= a.lo[axis]) return false;
  return true;
}

void check_region(const InferenceResult &result, const InferenceRequest &request,
                  const InferenceBox &bounds, float volume) {
  CHECK(result.state == InferenceState::Inferred);
  CHECK(result.owner == request.owner);
  CHECK(result.revision == request.revision);
  float actual_volume = 0;
  for (size_t i = 0; i < result.boxes.size(); ++i) {
    const InferenceBox &box = result.boxes[i];
    for (int axis = 0; axis < 3; ++axis) {
      CHECK(box.lo[axis] >= bounds.lo[axis]);
      CHECK(box.hi[axis] <= bounds.hi[axis]);
      CHECK(box.hi[axis] > box.lo[axis]);
    }
    for (size_t j = 0; j < i; ++j) CHECK(!overlaps(box, result.boxes[j]));
    const Vec3 size = box.hi - box.lo;
    actual_volume += size.x * size.y * size.z;
  }
  CHECK_NEAR(actual_volume, volume, 0.00001f);
}

} // namespace

void run_vg124_1031_tests() {
  test("1031 narrow hall encloses an old split-vertex triangulated mesh", [] {
    const Mesh hall = narrow_hall(true);
    auto request = request_at({3, 6, 9.0625f});
    request.revision = 0;  // A legacy caller may have no revision.
    check_region(infer_region(hall, request), request, {{2, 5, 9}, {42, 7, 9.125f}}, 10);
  });

  test("1031 clicked face seeds in its winding direction", [] {
    const Mesh hall = narrow_hall();
    auto request = request_at({42, 6, 9.0625f});
    request.face = 1;
    check_region(infer_region(hall, request), request, {{2, 5, 9}, {42, 7, 9.125f}}, 10);
    request.seed.x = 41;
    check_refused(infer_region(hall, request), request, InferenceState::Unresolved);
  });

  test("1031 temporary portal isolates one of two bent adjoining rooms", [] {
    const Mesh rooms = adjoining_rooms();
    const auto positions = rooms.positions;
    const auto offsets = rooms.face_offsets;
    const auto corners = rooms.corner_verts;
    auto request = request_at({2, 1, 1});

    const auto joined = infer_region(rooms, request);
    check_region(joined, request, {{0, 0, 0}, {7, 3, 4}}, 66);
    const InferenceBox outside_corner{{4, 0, 2}, {7, 3, 4}};
    for (const auto &box : joined.boxes) CHECK(!overlaps(box, outside_corner));

    request.cuts.push_back({{4, 0, 0}, {4, 3, 2}});
    check_region(infer_region(rooms, request), request, {{0, 0, 0}, {4, 3, 4}}, 48);
    request.seed = {6, 1, 1};
    check_region(infer_region(rooms, request), request, {{4, 0, 0}, {7, 3, 2}}, 18);
    request.cuts.clear();
    check_region(infer_region(rooms, request), request, {{0, 0, 0}, {7, 3, 4}}, 66);
    CHECK(rooms.positions == positions);
    CHECK(rooms.face_offsets == offsets);
    CHECK(rooms.corner_verts == corners);
  });

  test("1031 open roof and a one-ULP exterior slit both require review", [] {
    Mesh hall = narrow_hall(false, false);
    const auto request = request_at({3, 6, 9.0625f});
    check_refused(infer_region(hall, request), request, InferenceState::Uncertain);
    wall(hall, 1, {2, 7, 9}, {4, 7, 9.125f});
    wall(hall, 1, {std::nextafter(4.0f, 5.0f), 7, 9}, {42, 7, 9.125f});
    check_refused(infer_region(hall, request), request, InferenceState::Uncertain);
  });

  test("1031 duplicate split-vertex wall makes its seams ambiguous", [] {
    Mesh hall = narrow_hall();
    wall(hall, 0, {2, 5, 9}, {2, 7, 9.125f});
    const auto request = request_at({3, 6, 9.0625f});
    check_refused(infer_region(hall, request), request, InferenceState::Uncertain);
  });

  test("1031 detached temporary cuts cannot invent an enclosure", [] {
    Mesh mesh;
    wall(mesh, 0, {10, 0, 0}, {10, 1, 1});
    auto request = request_at({0.5f, 0.5f, 0.5f});
    request.cuts = {
      {{0, 0, 0}, {0, 1, 1}}, {{1, 0, 0}, {1, 1, 1}},
      {{0, 0, 0}, {1, 0, 1}}, {{0, 1, 0}, {1, 1, 1}},
      {{0, 0, 0}, {1, 1, 0}}, {{0, 0, 1}, {1, 1, 1}},
    };
    check_refused(infer_region(mesh, request), request, InferenceState::Uncertain);
  });

  test("1031 touching triangulated shells with split vertices require review", [] {
    Mesh mesh;
    for (float x : {0.0f, 1.0f}) {
      const Vec3 lo{x, 0, 0}, hi{x + 1, 1, 1};
      for (int axis = 0; axis < 3; ++axis) {
        Vec3 low_face_hi = hi, high_face_lo = lo;
        low_face_hi[axis] = lo[axis];
        high_face_lo[axis] = hi[axis];
        wall(mesh, axis, lo, low_face_hi, false, true);
        wall(mesh, axis, high_face_lo, hi, true, true);
      }
    }
    const auto request = request_at({0.5f, 0.5f, 0.5f});
    check_refused(infer_region(mesh, request), request, InferenceState::Uncertain);
  });

  test("1031 malformed or missing mesh data and invalid seeds give manual fallback", [] {
    Mesh hall = narrow_hall();
    auto request = request_at({3, 6, 9.0625f});
    check_refused(infer_region(Mesh{}, request), request, InferenceState::Unresolved);

    const uint32_t original_corner = hall.corner_verts.front();
    hall.corner_verts.front() = static_cast<uint32_t>(hall.positions.size());
    check_refused(infer_region(hall, request), request, InferenceState::Unresolved);
    CHECK(hall.corner_verts.front() == hall.positions.size());

    hall.corner_verts.front() = original_corner;
    hall.positions.front().x += 0.5f;
    check_refused(infer_region(hall, request), request, InferenceState::Unresolved);
    hall.positions.front().x -= 0.5f;

    request.seed.x = kNaN;
    check_refused(infer_region(hall, request), request, InferenceState::Unresolved);
    request.seed.x = 3;
    request.face = static_cast<int>(hall.face_count());
    check_refused(infer_region(hall, request), request, InferenceState::Unresolved);
    request.face = -1;
    request.owner = 0;
    check_refused(infer_region(hall, request), request, InferenceState::Unresolved);
  });

  test("1031 budget and cancellation discard every inferred box", [] {
    const Mesh rooms = adjoining_rooms();
    auto request = request_at({2, 1, 1});
    const size_t budget = request.max_cells;
    request.max_cells = 1;
    check_refused(infer_region(rooms, request), request, InferenceState::Unresolved);
    request.max_cells = budget;

    int polls = 0;
    request.cancelled = [&] { ++polls; return false; };
    check_region(infer_region(rooms, request), request, {{0, 0, 0}, {7, 3, 4}}, 66);
    CHECK(polls > 2);
    const int stop_after = std::max(2, polls - 1);
    polls = 0;
    request.cancelled = [&] { return ++polls >= stop_after; };
    check_refused(infer_region(rooms, request), request, InferenceState::Cancelled);
    CHECK(polls >= stop_after);
    request.cancelled = [] { return true; };
    check_refused(infer_region(rooms, request), request, InferenceState::Cancelled);
  });
}
