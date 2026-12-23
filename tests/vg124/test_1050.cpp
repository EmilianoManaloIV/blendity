// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/wire.h"

void run_vg124_1050_tests() {
  using namespace bl::vg124;
  test("Receiver replay accepts the reference lobby and ignores late actions after removal", [] {
    const std::string lobby =
#include "../fixtures/vg124-wire/lobby.inc"
        ;
    WireReceiver receiver(100);
    WireEvent event;
    CHECK(receiver.accept(lobby, event) == WireStatus::Complete);
    CHECK(receiver.active());
    CHECK(event.members.size() == 2);
    if (event.members.size() == 2) {
      CHECK(event.members[0].owner == 10 && event.members[1].owner == 10);
      CHECK(event.members[0].id == 1 && event.members[1].id == 2);
      CHECK(event.members[1].local.m[12] == 6);
    }
    CHECK(event.effects.size() == 1);
    if (event.effects.size() == 1) CHECK(event.effects.front().key == "unbound");
    CHECK(receiver.accept(R"({"t":"vg1","group":"100","seq":"2","op":"remove"})", event) ==
          WireStatus::Complete);
    CHECK(receiver.accept(lobby, event) == WireStatus::Rejected);
    CHECK(!receiver.active());
  });
}
