// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/events.h"

#include <initializer_list>

namespace {

using bl::vg124::Event;
using bl::vg124::EventKind;
using bl::vg124::Id;
using bl::vg124::OccupancyContact;
using bl::vg124::OccupancyReducer;
using bl::vg124::Target;

void check_events(const std::vector<Event> &actual, std::initializer_list<Event> expected) {
  CHECK(actual.size() == expected.size());
  if (actual.size() != expected.size()) return;
  size_t index = 0;
  for (const Event &event : expected) {
    const Event &observed = actual[index++];
    CHECK(observed.group == event.group);
    CHECK(observed.actor == event.actor);
    CHECK(observed.kind == event.kind);
    CHECK(observed.step == event.step);
    CHECK(observed.target == event.target);
  }
}

}  // namespace

void run_vg124_1015_tests() {
  test("VG124 occupancy: lobby crossing has one enter and one exit", [] {
    // Mirrors the eight lobby.json ticks. At y=z=2, member 1 spans x=[0,4]
    // and member 2 spans x=[4,8]. Inject duplicate collider contributions.
    const float x_at_tick[] = {-1.0f, 0.5f, 2.0f, 3.75f, 4.0f, 4.25f, 7.5f, 9.0f};
    OccupancyReducer reducer;
    for (Id step = 0; step < std::size(x_at_tick); ++step) {
      const float x = x_at_tick[step];
      std::vector<OccupancyContact> contacts;
      if (x >= 0.0f && x <= 4.0f) {
        contacts.push_back({100, 200, 1});
        contacts.push_back({100, 200, 1});
      }
      if (x >= 4.0f && x <= 8.0f) {
        contacts.push_back({100, 200, 2});
        contacts.push_back({100, 200, 2});
      }
      const std::vector<Event> events = reducer.advance(step, contacts);
      if (step == 0) CHECK(events.empty());
      else if (step == 1) check_events(events, {{100, 200, EventKind::Enter, 1}});
      else if (step == 7) check_events(events, {{100, 200, EventKind::Exit, 7}});
      else check_events(events, {{100, 200, EventKind::Stay, step}});
    }
  });

  test("VG124 occupancy: actor and camera visits survive member handoffs independently", [] {
    OccupancyReducer reducer;
    const OccupancyContact first_actor_left{100, 200, 1};
    const OccupancyContact first_actor_right{100, 200, 2};
    const OccupancyContact other_actor{100, 201, 1};
    const OccupancyContact camera{100, 200, 2, Target::Camera};

    check_events(reducer.advance(1, {other_actor, camera, first_actor_left, first_actor_left}),
                 {{100, 200, EventKind::Enter, 1},
                  {100, 200, EventKind::Enter, 1, Target::Camera},
                  {100, 201, EventKind::Enter, 1}});
    check_events(reducer.advance(2, {camera, first_actor_right, first_actor_left}),
                 {{100, 200, EventKind::Stay, 2},
                  {100, 200, EventKind::Stay, 2, Target::Camera},
                  {100, 201, EventKind::Exit, 2}});
    check_events(reducer.advance(3, {other_actor, first_actor_right}),
                 {{100, 200, EventKind::Stay, 3},
                  {100, 200, EventKind::Exit, 3, Target::Camera},
                  {100, 201, EventKind::Enter, 3}});
    // The actor can change directly from one member to another at a step boundary.
    check_events(reducer.advance(4, {other_actor, first_actor_left, first_actor_left}),
                 {{100, 200, EventKind::Stay, 4}, {100, 201, EventKind::Stay, 4}});
    check_events(reducer.advance(5, {camera}),
                 {{100, 200, EventKind::Exit, 5},
                  {100, 200, EventKind::Enter, 5, Target::Camera},
                  {100, 201, EventKind::Exit, 5}});
  });

  test("VG124 occupancy: teleport out and back starts a new visit", [] {
    OccupancyReducer reducer;
    const OccupancyContact left{100, 200, 1};
    const OccupancyContact right{100, 200, 2};
    const OccupancyContact listener{100, 200, 2, Target::Listener};
    const std::vector<Event> initial = reducer.advance(0, {listener, left});
    check_events(reducer.advance(10, {listener}),
                 {{100, 200, EventKind::Exit, 10},
                  {100, 200, EventKind::Stay, 10, Target::Listener}});
    check_events(reducer.advance(15, {right, listener}),
                 {{100, 200, EventKind::Enter, 15},
                  {100, 200, EventKind::Stay, 15, Target::Listener}});
    check_events(initial, {{100, 200, EventKind::Enter, 0},
                           {100, 200, EventKind::Enter, 0, Target::Listener}});
  });

  test("VG124 occupancy: partial unload cancels only visits without remaining support", [] {
    OccupancyReducer reducer;
    const OccupancyContact remaining_member{100, 200, 2};
    const OccupancyContact same_actor_other_group{101, 200, 2};
    const OccupancyContact other_actor_other_group{101, 201, 3};
    check_events(reducer.advance(0, {other_actor_other_group, same_actor_other_group,
                                    {100, 201, 1}, {100, 201, 1}, {100, 200, 1},
                                    {100, 200, 1, Target::Camera}, remaining_member}),
                 {{100, 200, EventKind::Enter, 0},
                  {100, 200, EventKind::Enter, 0, Target::Camera},
                  {100, 201, EventKind::Enter, 0},
                  {101, 200, EventKind::Enter, 0},
                  {101, 201, EventKind::Enter, 0}});
    check_events(reducer.cancel_member(0, 1),
                 {{100, 200, EventKind::Cancel, 0, Target::Camera},
                  {100, 201, EventKind::Cancel, 0}});
    CHECK(reducer.cancel_member(0, 1).empty());
    check_events(reducer.advance(1, {remaining_member, same_actor_other_group, other_actor_other_group}),
                 {{100, 200, EventKind::Stay, 1},
                  {101, 200, EventKind::Stay, 1},
                  {101, 201, EventKind::Stay, 1}});
    check_events(reducer.cancel_group(1, 100), {{100, 200, EventKind::Cancel, 1}});
    check_events(reducer.cancel_actor(1, 200), {{101, 200, EventKind::Cancel, 1}});
    check_events(reducer.advance(2, {other_actor_other_group}), {{101, 201, EventKind::Stay, 2}});
    check_events(reducer.cancel_all(2), {{101, 201, EventKind::Cancel, 2}});

    // The second unload must see the first even before another snapshot.
    check_events(reducer.advance(0, {{100, 200, 1}, remaining_member}),
                 {{100, 200, EventKind::Enter, 0}});
    CHECK(reducer.cancel_member(0, 1).empty());
    check_events(reducer.cancel_member(0, 2), {{100, 200, EventKind::Cancel, 0}});
  });

  test("VG124 occupancy: restore resumes or cancels visits without reentering", [] {
    OccupancyReducer reducer;
    const OccupancyContact actor{100, 200, 1};
    const OccupancyContact camera{100, 200, 1, Target::Camera};
    const OccupancyContact listener{100, 200, 1, Target::Listener};
    check_events(reducer.advance(0, {{100, 201, 1}, camera, actor}),
                 {{100, 200, EventKind::Enter, 0},
                  {100, 200, EventKind::Enter, 0, Target::Camera},
                  {100, 201, EventKind::Enter, 0}});
    check_events(reducer.advance(2, {listener, actor, {90, 202, 3}}, true),
                 {{90, 202, EventKind::Stay, 2},
                  {100, 200, EventKind::Stay, 2},
                  {100, 200, EventKind::Cancel, 2, Target::Camera},
                  {100, 200, EventKind::Stay, 2, Target::Listener},
                  {100, 201, EventKind::Cancel, 2}});
    check_events(reducer.advance(3, {camera, actor}),
                 {{90, 202, EventKind::Exit, 3},
                  {100, 200, EventKind::Stay, 3},
                  {100, 200, EventKind::Enter, 3, Target::Camera},
                  {100, 200, EventKind::Exit, 3, Target::Listener}});
  });

  test("VG124 occupancy: stale steps leave visits intact and reset permits tick zero", [] {
    OccupancyReducer reducer;
    const OccupancyContact actor{100, 200, 1};
    const OccupancyContact other_actor{100, 201, 2};
    check_events(reducer.advance(0, {actor, other_actor}),
                 {{100, 200, EventKind::Enter, 0}, {100, 201, EventKind::Enter, 0}});
    CHECK(reducer.advance(0, {}, true).empty());
    check_events(reducer.cancel_actor(5, 200), {{100, 200, EventKind::Cancel, 5}});
    CHECK(reducer.advance(4, {}).empty());
    CHECK(reducer.cancel_member(4, 2).empty());
    CHECK(reducer.cancel_all(4).empty());
    check_events(reducer.advance(5, {other_actor, actor}),
                 {{100, 200, EventKind::Enter, 5}, {100, 201, EventKind::Stay, 5}});
    CHECK(reducer.advance(5, {}, true).empty());
    check_events(reducer.cancel_all(5),
                 {{100, 200, EventKind::Cancel, 5}, {100, 201, EventKind::Cancel, 5}});
    check_events(reducer.advance(0, {other_actor}), {{100, 201, EventKind::Enter, 0}});
  });

  test("VG124 occupancy: old scenes and invalid contact IDs produce no spurious visits", [] {
    OccupancyReducer reducer;
    // A scene with no groups, or only unresolved or disabled members,
    // contributes an empty snapshot at the reducer boundary.
    CHECK(reducer.advance(0, {}).empty());
    const std::vector<OccupancyContact> invalid = {
        {0, 200, 1}, {100, 0, 1}, {100, 200, 0}, {100, 200, 1, static_cast<Target>(99)}};
    CHECK(reducer.advance(1, invalid).empty());

    const OccupancyContact actor{100, 200, 1};
    std::vector<OccupancyContact> mixed = invalid;
    mixed.push_back(actor);
    check_events(reducer.advance(2, mixed), {{100, 200, EventKind::Enter, 2}});
    check_events(reducer.advance(3, {actor}), {{100, 200, EventKind::Stay, 3}});
    check_events(reducer.advance(4, invalid), {{100, 200, EventKind::Exit, 4}});
    CHECK(reducer.advance(5, {}).empty());
  });
}
