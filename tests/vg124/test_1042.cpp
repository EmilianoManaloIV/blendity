// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/wire.h"

void run_vg124_1042_tests() {
  test("Unity vg1: editor replay fixture matches the native receiver", [] {
    using namespace bl::vg124;
    // Same AC2 jamb, profile and analytic member as ReplayTests in the Unity package.
    WireReceiver receiver(UINT64_MAX);
    WireEvent event;
    const std::string set =
        R"({"t":"vg1","group":"18446744073709551615","seq":"1","op":"set","name":"Hall","enabled":true,)"
        R"("priority":-2,"weight":1,"distance":0,"transition":0,"mask":4294967295,"actors":true,)"
        R"("cameras":true,"listeners":true,"color":[1,0,0,1],"profiles":["42"],"effects":[{"id":"42",)"
        R"("label":"Door","purpose":"trigger","version":1,"key":"door","fields":{}}],"index":0,"count":1,)"
        R"("members":[{"id":"9","owner":"868","part":"1","source":"71","enabled":true,"shape":"part"},)"
        R"({"id":"10","owner":"868","part":"0","source":"0","enabled":true,"shape":"box",)"
        R"("local":[1,0,0,0,0,1,0,0,0,0,1,0,2,3,4,1],"half":[1,2,3]}]})";
    CHECK(receiver.accept(set, event) == WireStatus::Complete);
    CHECK(receiver.active());
    CHECK(event.members.size() == 2 && event.members[0].source_revision == 71 &&
          event.members[1].local.m[12] == 2);
    CHECK(event.effects.size() == 1 && event.effects[0].key == "door");
    CHECK(receiver.accept(R"({"t":"vg1","group":"18446744073709551615","seq":"2","op":"remove"})",
                          event) == WireStatus::Complete);
    CHECK(receiver.accept(set, event) == WireStatus::Rejected);
    CHECK(!receiver.active());
  });
}
