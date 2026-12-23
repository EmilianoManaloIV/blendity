// SPDX-License-Identifier: GPL-2.0-or-later
#include "../benchmarks/vg124/workload.h"

void run_vg124_1010_tests() {
  for (int index : {0, 1, 2}) {
    Scene scene;
    auto probes = gallery1010::populate(scene, index);
    CHECK(probes.size() == size_t(index * 48));
    CHECK(gallery1010::failures(probes) == int(probes.size()));
    for (auto &probe : probes) {
      auto target = probe.p;
      target.y = probe.y;
      if (probe.test == gallery1010::Wall)
        target.z = -.4f;
      else if (probe.test == gallery1010::Opening)
        target.z = 3;
      else if (probe.test == gallery1010::Floor)
        target.z = 1;
      else if (probe.test == gallery1010::Drum)
        target.z += 3;
      else
        target.x += 2;
      probe.g->set_world_position(target);
    }
    CHECK(gallery1010::failures(probes) == 0);
  }
}
