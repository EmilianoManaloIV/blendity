// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/wire.h"

// Mirror volume_editor_test.gd's selected trigger on the producer side.
void run_vg124_1046_tests() {
  using namespace bl::vg124;
  CHECK(wire_offered(R"({"t":"client","app":"Godot","bridge":"1.2.4","caps":["skins"],"vg":1})"));
  WireEvent event;
  event.group = 12;
  event.seq = 1;
  auto &sensor = event.members.emplace_back();
  sensor.id = 31;
  sensor.owner = 4;
  sensor.part = 2;
  sensor.shape = Shape::TriggerPart;
  CHECK(wire_encode(event).empty());
  sensor.source_revision = 71;
  auto lines = wire_encode(event);
  CHECK(lines.size() == 1);
  if (lines.size() != 1) return;
  WireReceiver receiver(12);
  WireEvent result;
  CHECK(receiver.accept(lines.front(), result) == WireStatus::Complete);
  CHECK(result.members.size() == 1);
  if (result.members.size() != 1) return;
  CHECK(result.members.front().part == 2 && result.members.front().source_revision == 71);
  CHECK(result.members.front().shape == Shape::TriggerPart);
}
