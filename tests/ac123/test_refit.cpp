// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/refit.h"

namespace {
using namespace bl::ac123;

Part box(uint64_t id, float x) {
  Part p;
  p.id = id;
  p.center = {x, 1, 0};
  p.size = {1, 2, 0.2f};
  return p;
}

struct Door {
  FitInput input;
  Compound candidate;
  PartFaces previous{{5, {1, 2}}, {9, {3}}, {11, {4}}};
  PartFaces current{{3, {4}}, {2, {3}}, {1, {2, 1}}};

  Door() {
    input.token.owner = 42;
    input.token.source = 8;
    input.face_ids = {1, 2, 3, 4};
    candidate.owner = 42;
    candidate.source = 8;
    candidate.high_water = 3;
    candidate.parts = {box(3, 1.1f), box(2, -1.1f), box(1, 0)};
    input.previous = candidate;
    auto &old = *input.previous;
    old.source = 7;
    old.high_water = 20;
    old.parts = {box(5, 0), box(9, -0.8f), box(11, 0.8f)};
    auto &floor = old.parts.front();
    floor.manual = true;
    floor.center.y = -0.05f;
    floor.size = {4, 0.1f, 3};
    floor.material = "oak";
    floor.layer = 7;
    floor.mask = 13;
  }
  RefitResult run() const { return refit(input, previous, candidate, current); }
};

void refused(const RefitResult &r) {
  CHECK(r.status != Status::Ready);
  CHECK(!r.diagnostic.code.empty());
  CHECK(r.compound.parts.empty());
  CHECK(r.faces.empty());
}
}  // namespace

void run_ac123_refit_tests() {
  using namespace bl::ac123;
  test("Refit widens a doorway and keeps its manual or locked floor", [] {
    Door d;
    for (bool locked : {false, true}) {
      auto &floor = d.input.previous->parts.front();
      floor.locked = locked;
      floor.manual = !locked;
      auto r = d.run();
      CHECK(r.status == Status::Ready && r.compound.high_water == 20);
      CHECK(r.compound.parts.size() == 3);
      if (r.compound.parts.size() != 3) return;
      const auto &p = r.compound.parts;
      CHECK(p[0].id == 5 && p[0].locked == locked && p[0].manual == !locked);
      CHECK(p[0].center.y == -0.05f && p[0].size.x == 4 && p[0].size.y == 0.1f && p[0].size.z == 3);
      CHECK(p[0].material == "oak" && p[0].layer == 7 && p[0].mask == 13);
      CHECK(p[1].id == 9 && p[2].id == 11 && r.faces == d.previous);
      CHECK_NEAR(p[2].center.x - p[1].center.x - 1, 1.2f, 1e-5);
    }
  });
  test("Refit keeps unselected parts and removes excluded automatic faces", [] {
    Door d;
    d.input.selected_faces = {4};
    auto r = d.run();
    CHECK(r.status == Status::Ready && r.compound.parts.size() == 3);
    if (r.compound.parts.size() != 3) return;
    CHECK(r.compound.parts[1].center.x == -0.8f && r.compound.parts[2].center.x == 1.1f);
    d.input.excluded_faces = {4};
    r = d.run();
    CHECK(r.status == Status::Ready && r.faces.size() == 2 && !r.faces.count(11));
    d.candidate.parts.clear();
    d.current.clear();
    r = d.run();
    CHECK(r.status == Status::Ready && r.faces.size() == 2 && !r.faces.count(11));
    d.input.selected_faces = {1};
    refused(d.run());
  });
  test("Refit accepts an automatic floor regenerated without the excluded face", [] {
    Door d;
    d.input.excluded_faces = {2};
    d.input.previous->parts.front() = box(5, 0);
    refused(d.run());
    d.current[1] = {1};
    auto r = d.run();
    CHECK(r.status == Status::Ready && r.faces[5] == std::vector<uint64_t>{1});
    d.input.previous->parts.front().locked = true;
    refused(d.run());
  });
  test("Refit identifies the orphan when a manual floor splits or loses a face", [] {
    Door d;
    d.current[1] = {1};
    d.current[4] = {2};
    d.candidate.parts.push_back(box(4, 0));
    d.candidate.high_water = 4;
    auto r = d.run();
    refused(r);
    CHECK(r.status == Status::Unresolved && r.diagnostic.part == 5);
    d.current.erase(4);
    d.candidate.parts.pop_back();
    d.input.face_ids.erase(d.input.face_ids.begin() + 1);
    r = d.run();
    refused(r);
    CHECK(r.status == Status::Unresolved && r.diagnostic.part == 5 && r.diagnostic.feature == 2);
  });
  test("Refit refuses orphaned edits and ambiguous boundaries atomically", [] {
    Door d;
    d.input.excluded_faces = {1, 2};
    refused(d.run());
    d.input.excluded_faces = {77};
    refused(d.run());
    d.input.excluded_faces.clear();
    d.input.selected_faces = {3};
    d.current[2].push_back(4);
    refused(d.run());
    d.input.selected_faces.clear();
    d.current[2] = {3};
    d.current.erase(1);
    d.candidate.parts.pop_back();
    refused(d.run());
    d.current[2].push_back(1);
    refused(d.run());
    d.input.face_ids.erase(d.input.face_ids.begin());
    refused(d.run());
  });
  test("Refit split and merge allocate stable fresh IDs without wrapping", [] {
    Door d;
    d.input.allocation_floor = 100;
    d.input.previous->parts.front() = box(5, 0);
    d.current = {{1, {3, 4}}, {2, {2}}, {3, {1}}};
    auto r = d.run();
    PartFaces expected{{101, {1}}, {102, {2}}, {103, {3, 4}}};
    CHECK(r.status == Status::Ready && r.faces == expected);
    std::swap(d.candidate.parts.front(), d.candidate.parts.back());
    CHECK(d.run().faces == expected);
    std::swap(d.current[1], d.current[3]);
    std::swap(d.candidate.parts.front().id, d.candidate.parts.back().id);
    CHECK(d.run().faces == expected);
    d.input.allocation_floor = UINT64_MAX - 3;
    CHECK(d.run().compound.high_water == UINT64_MAX);
    ++d.input.allocation_floor;
    refused(d.run());
  });
  test("Refit rejects unrelated owners and missing or invalid face records", [] {
    Door d;
    ++d.input.previous->owner;
    refused(d.run());
    --d.input.previous->owner;
    ++d.candidate.owner;
    refused(d.run());
    --d.candidate.owner;
    d.current[2] = {4};
    refused(d.run());
    d.current[2] = {3, 3};
    refused(d.run());
    d.current[2] = {0};
    refused(d.run());
    d.current.erase(2);
    refused(d.run());
  });
}
