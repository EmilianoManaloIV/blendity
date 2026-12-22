// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../stress/ac123/session.h"
#include <sstream>

void run_ac123_stress_tests() {
  test("0968: door session converts fixture units once and rejects broken triangles", [] {
    std::istringstream input("3 1 0 0 0 640 0 0 0 2000 0 0 1 2");
    auto door = bl::ac123::read_stress_door(input);
    CHECK(door && door->face_count() == 1 && std::abs(door->positions[1].x - 0.64f) < 1e-6f);
    for (auto indices : {"0 1 3", "0 1 1", "0 1"}) {
      std::istringstream broken(std::string("3 1 0 0 0 640 0 0 0 2000 0 ") + indices);
      CHECK(!bl::ac123::read_stress_door(broken));
    }
  });
}
