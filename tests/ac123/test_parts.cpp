// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ac123/parts.h"

namespace bl::ac123 {
namespace {
FitInput fixture() {
  FitInput in;
  in.token = {1, 2, 3, 4, 5, 6, 7, 8};
  in.world = Mat4::translate({10, 0, 0});
  in.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  in.face_offsets = {0, 3};
  in.corner_verts = {0, 1, 2};
  in.face_ids = {87};
  in.allocation_floor = 55;
  Part first, second;
  first.id = 7;
  first.size = Vec3(1);
  second.id = 23;
  second.center = {4, 0, 0};
  second.size = {4, 2, 1};
  second.trigger = true;
  auto &set = in.previous.emplace();
  set.owner = in.token.owner;
  set.source = in.token.source;
  set.parts = {first, second};
  set.high_water = 42;
  CHECK(valid_compound(set));
  return in;
}

// Every accepted operation must offer exactly one install, including after repeated previews.
bool accept(PartTools &tools, FitInput &in) {
  int calls = 0;
  auto install = [&](const PartState &s) {
    ++calls;
    in.previous = s.compound;
    in.excluded_faces = s.excluded_faces;
    in.protected_volumes = s.protected_volumes;
    return true;
  };
  bool ok = tools.commit(in.token, install);
  CHECK(ok);
  CHECK(!tools.commit(in.token, install));
  CHECK(calls == 1);
  ++in.token.request;
  return ok;
}

void refuse(PartTools &tools, const RequestToken &token) {
  int calls = 0;
  CHECK(!tools.commit(token, [&](const PartState &) { ++calls; return true; }));
  CHECK(calls == 0);
}

void parts_tests() {
  test("Auto Collider parts: snapping uses gesture start and leaves siblings alone", [] {
    auto in = fixture();
    for (auto action : {PartAction::Move, PartAction::Resize, PartAction::Rotate}) {
      PartTools tools(in);
      CHECK(!tools.select(2));
      CHECK(tools.select(23));
      PartEdit e;
      e.action = action;
      e.axis = 2;
      e.snap = .5f;
      e.value = Vec3(1);
      e.radians = .9f;
      CHECK(tools.preview(e));
      e.value = {1.2f, action == PartAction::Move ? -.6f : .6f, 2.4f};
      e.radians = -.6f;
      CHECK(tools.preview(e));
      CHECK(tools.result().selected == 23);
      CHECK(!in.previous->parts.back().manual);
      FitInput out = in;
      if (!accept(tools, out)) return;
      const auto &parts = out.previous->parts;
      CHECK(parts.size() == 2);
      if (parts.size() != 2) return;
      CHECK(parts[0].id == 7 && !parts[0].manual && parts[0].center == Vec3());
      const auto &p = parts[1];
      CHECK(p.id == 23 && p.manual && p.trigger);
      if (action == PartAction::Move) CHECK(p.center == Vec3(5, -.5f, 2.5f));
      if (action == PartAction::Resize) CHECK(p.size == Vec3(1, .5f, 2.5f));
      if (action == PartAction::Rotate)
        CHECK(length(p.rotation.rotate({1, 0, 0}) - Vec3(std::cos(.5f), -std::sin(.5f), 0)) < 1e-5f);
    }
  });

  test("Auto Collider parts: add fresh ID, lock, unlock and delete", [] {
    auto in = fixture();
    PartTools add(in);
    PartEdit e;
    e.action = PartAction::Add;
    e.added = in.previous->parts.front();
    e.added.center = {8, 0, 0};
    CHECK(add.preview(e));
    auto id = add.result().selected;
    CHECK(id > in.allocation_floor);
    if (!accept(add, in)) return;
    CHECK(in.previous->high_water >= id);
    PartTools lock(in);
    CHECK(lock.select(id));
    e.action = PartAction::Lock;
    CHECK(lock.preview(e));
    if (!accept(lock, in)) return;
    for (auto action : {PartAction::Move, PartAction::Resize, PartAction::Rotate,
                        PartAction::Delete, PartAction::Split, PartAction::Lock}) {
      PartTools blocked(in);
      CHECK(blocked.select(id));
      e.action = action;
      e.value = Vec3(2);
      e.radians = 1;
      CHECK(!blocked.preview(e));
      refuse(blocked, in.token);
    }
    for (auto action : {PartAction::Unlock, PartAction::Delete}) {
      PartTools change(in);
      CHECK(change.select(id));
      e.action = action;
      CHECK(change.preview(e));
      if (!accept(change, in)) return;
    }
    CHECK(in.previous->parts.size() == 2 && in.previous->high_water >= id);
    PartTools again(in);
    CHECK(!again.select(id));
    e.action = PartAction::Add;
    CHECK(again.preview(e));
    CHECK(again.result().selected > id);
  });

  test("Auto Collider parts: rotated local split merges only across matching shared faces", [] {
    auto in = fixture();
    in.previous->parts[1].rotation = Quat::axis_angle({0, 0, 1}, 1.57079633f);
    PartTools split(in);
    CHECK(split.select(23));
    PartEdit e;
    e.action = PartAction::Split;
    CHECK(split.preview(e));
    const auto selected = split.result().selected;
    CHECK(split.preview(e));
    CHECK(split.result().selected == selected);
    if (!accept(split, in)) return;
    CHECK(in.previous->high_water == 57);
    const auto parts = in.previous->parts;
    CHECK(parts.size() == 3);
    if (parts.size() != 3) return;
    CHECK(parts[0].id == 7 && parts[2].id == selected);
    // At a quarter turn the two X coordinates may differ by a rounding step.
    CHECK(std::min(parts[1].id, parts[2].id) == 56);
    CHECK(std::max(parts[1].id, parts[2].id) == 57);
    CHECK(parts[1].size == Vec3(2, 2, 1) && parts[2].size == parts[1].size);
    CHECK(length(parts[1].center - Vec3(4, -1, 0)) < 1e-5f);
    CHECK(length(parts[2].center - Vec3(4, 1, 0)) < 1e-5f);
    CHECK(parts[1].manual && parts[2].manual && parts[2].id > in.allocation_floor);
    e.action = PartAction::Merge;
    e.other = parts[2].id;
    auto reject_partner = [&](Part partner) {
      auto miss = in;
      miss.previous->parts[2] = partner;
      PartTools merge(miss);
      CHECK(merge.select(parts[1].id));
      CHECK(!merge.preview(e));
      refuse(merge, miss.token);
    };
    Part partner = parts[2];
    partner.center.y += .0001f;
    reject_partner(partner);
    partner = parts[2];
    partner.trigger = false;
    reject_partner(partner);
    partner = parts[2];
    partner.locked = true;
    reject_partner(partner);
    PartTools merge(in);
    CHECK(merge.select(parts[1].id));
    CHECK(merge.preview(e));
    CHECK(merge.result().selected == 58);
    CHECK(merge.preview(e));
    CHECK(merge.result().selected == 58);
    if (!accept(merge, in)) return;
    CHECK(in.previous->high_water == 58);
    const auto &merged = in.previous->parts;
    CHECK(merged.size() == 2);
    if (merged.size() != 2) return;
    CHECK(merged[0].id == 7 && merged[1].id == 58 && merged[1].size == Vec3(4, 2, 1));
    CHECK(length(merged[1].center - Vec3(4, 0, 0)) < 1e-5f);
  });

  test("Auto Collider parts: reversed split orders IDs by center and selects the positive half", [] {
    auto in = fixture();
    constexpr auto last = std::numeric_limits<uint64_t>::max();
    in.previous->high_water = last - 2;
    in.previous->parts[1].rotation = Quat(0, 0, 1, 0);
    PartTools split(in);
    CHECK(split.select(23));
    PartEdit e;
    e.action = PartAction::Split;
    CHECK(split.preview(e));
    CHECK(split.result().selected == last - 1);
    if (!accept(split, in)) return;
    CHECK(in.previous->high_water == last);
    auto &parts = in.previous->parts;
    CHECK(parts.size() == 3);
    if (parts.size() != 3) return;
    CHECK(parts[0].id == 7);
    for (size_t i = 1; i < 3; ++i)
      CHECK((parts[i].id == last - 1 && parts[i].center == Vec3(3, 0, 0)) ||
            (parts[i].id == last && parts[i].center == Vec3(5, 0, 0)));
    PartTools exhausted(in);
    CHECK(!exhausted.select(23));
    CHECK(exhausted.select(last));
    e.action = PartAction::Merge;
    e.other = last - 1;
    CHECK(!exhausted.preview(e));
    CHECK(exhausted.result().selected == last);
    CHECK(exhausted.result().compound.high_water == last);
    CHECK(exhausted.result().compound.parts.size() == 3);
    refuse(exhausted, in.token);

    // Reverse the merge operands with one ID left above the session floor.
    parts[1].id = 60;
    parts[2].id = 61;
    in.previous->high_water = 61;
    in.allocation_floor = last - 1;
    PartTools merge(in);
    CHECK(merge.select(61));
    e.other = 60;
    CHECK(merge.preview(e));
    CHECK(merge.result().selected == last);
    if (!accept(merge, in)) return;
    CHECK(in.previous->high_water == last && in.previous->parts.size() == 2);
    if (in.previous->parts.size() == 2) CHECK(in.previous->parts.back().id == last);
  });

  test("Auto Collider parts: one remaining ID cannot publish half a split", [] {
    auto in = fixture();
    in.allocation_floor = std::numeric_limits<uint64_t>::max() - 1;
    PartTools split(in);
    CHECK(split.select(23));
    PartEdit e;
    e.action = PartAction::Split;
    CHECK(!split.preview(e));
    CHECK(split.result().selected == 23);
    const auto &set = split.result().compound;
    CHECK(set.high_water == 42 && set.parts.size() == 2);
    if (set.parts.size() == 2) {
      CHECK(set.parts[0].id == 7 && set.parts[1].id == 23);
      CHECK(set.parts[1].size == Vec3(4, 2, 1) && set.parts[1].center == Vec3(4, 0, 0));
    }
    refuse(split, in.token);
  });

  test("Auto Collider parts: refuse a merge whose midpoint rounds away and stale options", [] {
    auto in = fixture();
    auto &parts = in.previous->parts;
    parts[0].center.x = 999999.875f;
    parts[1].center.x = 999999.9375f;
    parts[0].size = parts[1].size = Vec3(.0625f);
    parts[1].trigger = false;
    PartTools merge(in);
    CHECK(merge.select(7));
    PartEdit e;
    e.action = PartAction::Merge;
    e.other = 23;
    CHECK(!merge.preview(e));
    refuse(merge, in.token);
    PartTools protect(in);
    e.action = PartAction::Protect;
    e.value = parts[0].center;
    e.corner = {parts[1].center.x, 1, 1};
    CHECK(!protect.preview(e));
    refuse(protect, in.token);
    in.options = "changed";
    PartTools stale(in);
    CHECK(!stale.select(7));
  });

  test("Auto Collider parts: draw a snapped void and toggle a local face outline", [] {
    auto in = fixture();
    PartTools protect(in);
    PartEdit e;
    e.action = PartAction::Protect;
    e.snap = 1;
    e.value = {3.2f, 2.8f, 3.1f};
    e.corner = {1.1f, .9f, .8f};
    CHECK(protect.preview(e));
    if (!accept(protect, in)) return;
    CHECK(in.protected_volumes.size() == 1);
    if (in.protected_volumes.empty()) return;
    const auto box = in.protected_volumes.front();
    CHECK(box.center == Vec3(2) && box.size == Vec3(2));
    PartTools exclude(in);
    e.action = PartAction::ToggleFace;
    e.other = 86;
    CHECK(!exclude.preview(e));
    e.other = 87;
    CHECK(exclude.preview(e));
    std::set<std::pair<int, int>> edges;
    int face = 0, volume = 0;
    auto line = [&](ConstraintKind kind, uint64_t id, Vec3 a, Vec3 b) {
      CHECK(!(a == b));
      if (kind == ConstraintKind::ExcludedFace) {
        ++face;
        CHECK(id == 87);
        for (auto p : {a, b})
          CHECK(std::find(in.positions.begin(), in.positions.end(), p) != in.positions.end());
        return;
      }
      ++volume;
      CHECK(id == box.id);
      CHECK(length(a - b) == 2);
      auto index = [](Vec3 p) {
        for (int i = 0; i < 3; ++i) CHECK(p[i] == 1 || p[i] == 3);
        return (p.x == 3) + 2 * (p.y == 3) + 4 * (p.z == 3);
      };
      int i = index(a), j = index(b);
      edges.emplace(std::min(i, j), std::max(i, j));
    };
    CHECK(draw_part_constraints(in, exclude.result(), line));
    CHECK(face == 3 && volume == 12 && edges.size() == 12);
    auto orphan = in;
    orphan.face_ids[0] = 88;
    CHECK(!draw_part_constraints(orphan, exclude.result(), line));
    CHECK(face == 3);
    if (!accept(exclude, in)) return;
    in.excluded_faces.push_back(87);  // Duplicate source records must toggle off together.
    PartTools restore(in);
    CHECK(restore.preview(e));
    if (accept(restore, in)) CHECK(in.excluded_faces.empty());
  });

  test("Auto Collider parts: cancelled, stale or invalid drags never install an earlier preview", [] {
    auto in = fixture();
    auto start = [](PartTools &tools) {
      CHECK(tools.select(23));
      PartEdit move;
      move.value = Vec3(1);
      CHECK(tools.preview(move));
    };
    PartTools cancelled(in);
    start(cancelled);
    cancelled.cancel();
    refuse(cancelled, in.token);
    for (auto field : {&RequestToken::scene, &RequestToken::incarnation, &RequestToken::request,
                       &RequestToken::mesh_version, &RequestToken::source}) {
      PartTools stale(in);
      start(stale);
      auto token = in.token;
      ++(token.*field);
      refuse(stale, token);
    }
    auto reject = [&](const PartEdit &e) {
      PartTools tools(in);
      start(tools);
      CHECK(!tools.preview(e));
      refuse(tools, in.token);
    };
    PartEdit e;
    e.snap = 1;
    e.value = Vec3(.1f);
    reject(e);
    e.action = PartAction::Resize;
    reject(e);
    e.value = {-1, 2, 3};
    reject(e);
    e.value.x = std::numeric_limits<float>::quiet_NaN();
    reject(e);
    e.value = Vec3(1);
    e.action = PartAction::Rotate;
    e.radians = std::numeric_limits<float>::infinity();
    reject(e);
    e = PartEdit{};
    e.action = PartAction::Protect;
    e.corner = {1, 1, 0};
    reject(e);
    e.action = PartAction::Add;
    e.added = in.previous->parts.front();
    in.previous->limit = in.limit = 2;
    reject(e);
    e.action = PartAction::Split;
    reject(e);
    in.previous->limit = in.limit = 32;
    in.allocation_floor = std::numeric_limits<uint64_t>::max();
    reject(e);
  });
}
}  // namespace
}  // namespace bl::ac123

void run_ac123_parts_tests() {
  bl::ac123::parts_tests();
}
