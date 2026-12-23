// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../src/scene/vg124/events.h"
#include "../../src/scene/vg124/query.h"
#include <cstdio>

namespace bl::vg124::stress {

// Many overlapping analytic regions belong to one logical building.
// Every actor has two collider contributions per member.
inline int overlap(Id count) {
  int problems = 0;
  auto check = [&](bool ok, const char *phase) {
    if (!ok && ++problems <= 10) std::fprintf(stderr, "VG124 failed %s\n", phase);
  };
  SpatialIndex index;
  Member box;
  box.owner = 10;
  for (Id i = 1; i <= count; ++i) {
    box.id = i;
    check(index.upsert(box, Mat4{}), "insert");
  }
  OccupancyReducer reducer;
  Point point;
  point.actor = 200;
  auto snapshot = [&](Id step, Id stride, EventKind kind, bool restore = false) {
    const auto hits = index.sample(point);
    check(hits.size() == count / stride, "hit count");
    std::vector<OccupancyContact> contacts;
    Id expected = stride;
    for (const auto &hit : hits) {
      check(hit.member == expected, "hit identity");
      expected += stride;
      for (ActorId actor : {200, 201}) {
        contacts.push_back({100, actor, hit.member});
        contacts.push_back({100, actor, hit.member});
      }
    }
    const auto events = reducer.advance(step, contacts, restore);
    check(events.size() == 2, "event count");
    for (size_t i = 0; i < events.size(); ++i)
      check(events[i].actor == 200 + i && events[i].group == 100 &&
            events[i].kind == kind && events[i].step == step, "event identity");
  };
  snapshot(1, 1, EventKind::Enter);
  for (Id i = 1; i <= count; i += 2) {
    box.id = i;
    check(index.upsert(box, Mat4::translate({8, 0, 0})), "move");
  }
  snapshot(2, 2, EventKind::Stay);
  for (Id i = 2; i < count; i += 2) index.erase(i);
  snapshot(3, count, EventKind::Stay);
  auto cancelled = [&](const std::vector<Event> &events, ActorId actor) {
    check(events.size() == 1 && events.front().actor == actor &&
          events.front().kind == EventKind::Cancel, "cancel");
  };
  cancelled(reducer.cancel_actor(4, 200), 200);
  check(reducer.cancel_actor(4, 200).empty(), "duplicate destruction");
  cancelled(reducer.cancel_member(4, count), 201);
  check(reducer.advance(4, {}).empty(), "unload replay");
  snapshot(5, count, EventKind::Stay, true);
  check(reducer.cancel_all(6).size() == 2, "disconnect");
  snapshot(1, count, EventKind::Stay, true);
  box.id = count;
  box.enabled = false;
  check(!index.upsert(box, Mat4{}) && index.sample(point).empty(), "disabled replacement");
  const auto exits = reducer.advance(2, {});
  check(exits.size() == 2 && exits[0].kind == EventKind::Exit &&
        exits[1].kind == EventKind::Exit, "exit");
  check(reducer.advance(3, {}).empty(), "duplicate exit");
  return problems;
}

} // namespace bl::vg124::stress
