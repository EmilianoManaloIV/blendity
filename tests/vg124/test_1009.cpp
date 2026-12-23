// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"

void run_vg124_1009_tests() {
  test("VG124 reference lobby: point trace through adjacent rooms", [] {
    constexpr char input[] =
#include "../fixtures/vg124/lobby.inc"
        ;
    JsonParser parser{input, input + sizeof(input) - 1};
    const Json scene = parser.value();
    CHECK(parser.ok);
    const Json &boxes = scene["boxes"];
    const Json &path = scene["actors"][0]["path"];
    const Json &weights = scene["expected"]["weights"][0][2];
    const Json &events = scene["expected"]["events"];
    CHECK(boxes.size() == 2);
    CHECK(boxes[0]["bounds"][3].number() == boxes[1]["bounds"][0].number());
    CHECK(path.size() == 8);
    CHECK(weights.size() == path.size());
    CHECK(events.size() == 2);
    bool inside = false;
    size_t next = 0;
    for (size_t tick = 0; tick < path.size(); ++tick) {
      // The union is one 8 x 4 x 4 prism. Ignore the shared x=4 face.
      double depth = 1;
      for (int axis = 0; axis < 3; ++axis) {
        const double p = path[tick][axis].number();
        depth = std::min(depth, std::min(p, (axis == 0 ? 8 : 4) - p));
      }
      CHECK_NEAR(weights[tick].number(-1), std::max(0.0, depth), 1e-6);
      if ((depth > 0) == inside) continue;
      inside = depth > 0;
      const Json &event = events[next++];
      CHECK(event[0].integer() == static_cast<int>(tick));
      CHECK(event[1].str == "200");
      CHECK(event[2].str == "100");
      CHECK(event[3].str == (inside ? "Enter" : "Exit"));
    }
    CHECK(next == events.size());
  });
}
