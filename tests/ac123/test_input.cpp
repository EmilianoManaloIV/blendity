// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/input.h"

namespace {
using namespace bl::ac123;

FitInput snapshot_input() {
  FitInput in;
  in.token = {1, 2, 3, 4};
  in.work_limit = in.byte_limit = 1u << 24;
  in.face_offsets = {0};
  return in;
}

void add_face(FitInput &in, std::initializer_list<uint32_t> corners) {
  in.corner_verts.insert(in.corner_verts.end(), corners);
  in.face_offsets.push_back(uint32_t(in.corner_verts.size()));
  in.face_ids.push_back(100 + in.face_ids.size());
}

uint32_t square_loop(FitInput &in, float r, float z) {
  uint32_t i = uint32_t(in.positions.size());
  in.positions.insert(in.positions.end(), {{-r,-r,z}, {r,-r,z}, {r,r,z}, {-r,r,z}});
  return i;
}

void connect_loops(FitInput &in, uint32_t a, uint32_t b) {
  for (uint32_t i = 0; i < 4; ++i) {
    uint32_t j = (i+1)%4;
    add_face(in, {a+i, a+j, b+j, b+i});
  }
}

void add_slab(FitInput &in, float r, float z) {
  uint32_t a = square_loop(in, r, -z), b = square_loop(in, r, z);
  add_face(in, {a+3, a+2, a+1, a});
  add_face(in, {b, b+1, b+2, b+3});
  connect_loops(in, a, b);
}

void add_tetra(FitInput &in, float origin, float step) {
  uint32_t i = uint32_t(in.positions.size());
  float end = origin + step;
  in.positions.insert(in.positions.end(), {{origin,origin,origin}, {end,origin,origin},
                                           {origin,end,origin}, {origin,origin,end}});
  add_face(in, {i, i+2, i+1});
  add_face(in, {i, i+1, i+3});
  add_face(in, {i, i+3, i+2});
  add_face(in, {i+1, i+2, i+3});
}

void check_nested(const FitInput &in) {
  auto result = analyze_input(in);
  CHECK(result.solid());
  CHECK(result.shells.size() == 3);
  std::set<size_t> depths;
  for (auto &shell : result.shells) {
    CHECK(shell.watertight && !shell.holes && !shell.boundaries);
    depths.insert(shell.depth);
    // The middle shell was authored first, then the island, then the outer wall.
    uint32_t first = shell.depth == 1 ? 0 : shell.depth == 2 ? 6 : 12;
    std::sort(shell.faces.begin(), shell.faces.end());
    CHECK(shell.faces.size() == 6);
    for (size_t i = 0; i < shell.faces.size(); ++i) CHECK(shell.faces[i] == first+i);
  }
  CHECK((depths == std::set<size_t>{0, 1, 2}));
}

void check_refused(const InputAnalysis &result, InputIssue expected) {
  CHECK(result.issue == expected);
  CHECK(!result.solid() && result.shells.empty());
}
}  // namespace

void run_ac123_input_tests() {
  using namespace bl::ac123;
  test("Auto Colliders preserve cavity and island depths when winding reverses", [] {
    auto in = snapshot_input();
    for (float r : {2.f, 1.f, 3.f}) add_slab(in, r, r);
    check_nested(in);
    for (size_t i = 1; i < in.face_offsets.size(); ++i)
      std::reverse(in.corner_verts.begin()+in.face_offsets[i-1], in.corner_verts.begin()+in.face_offsets[i]);
    check_nested(in);
  });

  test("Auto Colliders distinguish sheet boundaries from a tunnel through a solid", [] {
    auto in = snapshot_input();
    auto a = square_loop(in, 2, 1), b = square_loop(in, 1, 1);
    connect_loops(in, a, b);
    auto open = analyze_input(in);
    CHECK(!open.solid() && open.issue == InputIssue::Open);
    CHECK(open.shells.size() == 1);
    if (!open.shells.empty()) {
      const auto &s = open.shells.front();
      CHECK(!s.watertight && s.thin && s.boundaries == 2 && !s.holes);
    }
    auto c = square_loop(in, 1, -1), d = square_loop(in, 2, -1);
    connect_loops(in, b, c);
    connect_loops(in, c, d);
    connect_loops(in, d, a);
    add_slab(in, .5f, .5f);  // Inside the tunnel, outside the solid.
    auto closed = analyze_input(in);
    CHECK(closed.solid() && closed.shells.size() == 2);
    size_t holes = 0;
    for (const auto &s : closed.shells) {
      CHECK(s.watertight && !s.depth && !s.boundaries);
      holes += s.holes;
    }
    CHECK(holes == 1);
  });

  test("Auto Colliders keep the notch of a concave sheet open", [] {
    auto in = snapshot_input();
    in.positions = {{0,0,0}, {3,0,0}, {3,1,0}, {1,1,0}, {1,3,0}, {0,3,0},
                    {2,2,0}, {3,2,0}, {2,3,0}};
    add_face(in, {0,1,2,3,4,5});
    add_face(in, {6,7,8});
    auto result = analyze_input(in);
    CHECK(result.issue == InputIssue::Open && result.shells.size() == 2);
    CHECK(!result.solid());
    std::reverse(in.corner_verts.begin(), in.corner_verts.begin()+6);
    for (auto &p : in.positions) {
      p.x += 10000;
      p.y += 10000;
    }
    result = analyze_input(in);
    CHECK(result.issue == InputIssue::Open && result.shells.size() == 2);
    CHECK(!result.solid());
  });

  test("Auto Colliders reject near contact across a folded edge in either face order", [] {
    auto in = snapshot_input();
    in.positions = {{0,0,0}, {1,0,0}, {0,1,0}, {0,.1f,5e-7f}};
    add_face(in, {0,1,2});
    add_face(in, {1,0,3});
    check_refused(analyze_input(in), InputIssue::Intersection);
    auto mid = in.corner_verts.begin()+3;
    std::swap_ranges(in.corner_verts.begin(), mid, mid);
    check_refused(analyze_input(in), InputIssue::Intersection);
  });

  test("Auto Colliders preserve large shells and refuse unresolved dimensions", [] {
    auto in = snapshot_input();
    // 0932 bounded_point accepts coordinates up to and including one million metres.
    add_tetra(in, 999900.f, 100);
    CHECK(analyze_input(in).solid());
    in = snapshot_input();
    add_tetra(in, 1e7f, 100);
    check_refused(analyze_input(in), InputIssue::Invalid);
    in = snapshot_input();
    add_tetra(in, 0, 1e-8f);
    CHECK(!analyze_input(in).solid());
  });

  test("Auto Colliders flag thin closed walls at millimetre scale", [] {
    for (float height : {.001f, .0011f}) {
      auto in = snapshot_input();
      add_slab(in, 1, height/2);
      auto result = analyze_input(in);
      CHECK(result.solid() && result.shells.size() == 1);
      if (!result.shells.empty()) CHECK(result.shells[0].thin == (height == .001f));
    }
  });

  test("Auto Colliders refuse malformed surfaces and broken connectivity", [] {
    auto in = snapshot_input();
    CHECK(!analyze_input(in).solid());
    add_tetra(in, 0, 1);
    CHECK(analyze_input(in).solid());
    auto bad = in;
    bad.face_offsets[1] = UINT32_MAX;
    CHECK(!analyze_input(bad).solid());
    bad = in;
    bad.corner_verts[0] = 4;
    CHECK(!analyze_input(bad).solid());
    bad = in;
    bad.positions[0].x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!analyze_input(bad).solid());
    bad.positions[0] = {.5f, .5f, 0};
    CHECK(!analyze_input(bad).solid());
    bad = in;
    std::swap(bad.corner_verts[0], bad.corner_verts[1]);
    CHECK(!analyze_input(bad).solid());
    bad = in;
    bad.positions.push_back({0,-1,0});
    add_face(bad, {0, 1, 4});
    CHECK(!analyze_input(bad).solid());
    add_tetra(in, 0, -1);
    std::replace(in.corner_verts.begin(), in.corner_verts.end(), 4u, 0u);
    CHECK(!analyze_input(in).solid());  // Two otherwise closed fans share one vertex.
  });

  test("Auto Colliders accept separate solids with overlapping bounds and reject contact", [] {
    for (float h : {1.f, .5f, .4f}) {
      auto in = snapshot_input();
      add_tetra(in, 0, 1);
      add_tetra(in, h, -h);
      // The first surface has x+y+z <= 1, the second has x+y+z >= 2h.
      auto result = analyze_input(in);
      if (h == 1) {
        CHECK(result.solid() && result.shells.size() == 2);
        for (const auto &s : result.shells) CHECK(!s.depth);
      } else {
        CHECK(!result.solid() && result.shells.empty());
      }
    }
  });

  test("Auto Colliders reject a closed surface folded through its base", [] {
    auto in = snapshot_input();
    add_slab(in, 1, 1);
    in.positions[4] = {0, .25f, -2};
    CHECK(!analyze_input(in).solid());
  });

  test("Auto Colliders publish no partial solids after cancellation or budget exhaustion", [] {
    auto in = snapshot_input();
    add_slab(in, 2, 2);
    add_slab(in, 1, 1);
    CHECK(analyze_input(in).solid());
    Cancellation stop;
    stop.cancel();
    check_refused(analyze_input(in, stop), InputIssue::Cancelled);
    in.work_limit = 1;
    check_refused(analyze_input(in), InputIssue::Budget);
    std::swap(in.work_limit, in.byte_limit);
    check_refused(analyze_input(in), InputIssue::Budget);
  });
}
