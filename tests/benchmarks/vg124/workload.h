// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../../test_common.h"
#include <iostream>

// Reproduce the round 1006 gallery trajectories and endpoint tolerances.
namespace gallery1010 {
enum Test { Floor, Opening, Wall, Tread, Drum, Deck };
struct Probe {
  GameObject *g;
  Vec3 p;
  Test test;
  float y;
};
inline std::vector<Probe> populate(Scene &scene, int sceneIndex) {
  std::vector<Probe> probes;
  auto spawn = [&](Test t, Vec3 p, Vec3 velocity, float surface = 0.f) {
    auto *g = scene.create("QA " + std::to_string(probes.size()));
    g->set_world_position(p);
    auto *c = g->add<ColliderComponent>();
    c->shape = 1;
    c->fit = false;
    c->radius = .125f;
    auto *rb = g->add<Rigidbody>();
    rb->bounciness = 0;
    rb->drag = 0;
    rb->velocity = velocity;
    rb->use_gravity = t != Wall && t != Opening;
    probes.push_back({g, p, t, surface + .125f});
  };
  if (sceneIndex == 1) {
    for (int i = 0; i < 8; i++) {
      float x = 6.f * i - 21;
      for (float side : {-1.f, 1.f})
        spawn(Floor, {x + .625f * side, .375f, -4}, {0, 0, 4});
      spawn(Opening, {x, 1, -3}, {0, 0, 3});
      spawn(Opening, {x - 2, 1.75f, -3}, {0, 0, 3});
      spawn(Wall, {x + 1.875f, 1, -3}, {0, 0, 3});
      spawn(Wall, {x, 3, -3}, {0, 0, 3});
    }
  } else if (sceneIndex == 2) {
    for (int i = 0; i < 6; i++) {
      float x = 14.f * (i % 3 - 1), z = i < 3 ? -6.f : 15.f;
      for (int j = 0; j < 12; j++) {
        float y = .25f * (j + 1);
        spawn(Tread, {x - .875f, y + .375f, z - 11.25f + .5f * j}, {1, 0, 0},
              y);
      }
      for (float offset : {-1.f, 0.f, 1.f})
        spawn(Drum, {x + offset, 3.375f, z - 2}, {0, 0, 2.5f}, 3);
      spawn(Deck, {x - .75f, 3.375f, z - 4.75f}, {1, 0, 0}, 3);
    }
  }
  return probes;
}

inline int failures(const std::vector<Probe> &probes, bool verbose = false) {
  int errors = 0;
  for (const auto &v : probes) {
    Vec3 q = v.g->world_position();
    bool ok = std::isfinite(q.x + q.y + q.z);
    if (v.test == Opening)
      ok &= q.z > 2.8f;
    else if (v.test == Wall)
      ok &= q.z < -.3f && q.z > -.5f;
    else {
      ok &= std::abs(q.y - v.y) < .035f;
      if (v.test == Floor)
        ok &= q.z > .5f;
      else if (v.test == Drum)
        ok &= q.z > v.p.z + 2.8f;
      else
        ok &= q.x > v.p.x + 1.15f;
    }
    if (!ok) {
      if (verbose && errors < 6)
        std::cerr << "FAILED " << v.g->name << " probe " << int(v.test)
                  << " xyz " << q.x << "," << q.y << "," << q.z << " target y "
                  << v.y << std::endl;
      ++errors;
    }
  }

  return errors;
}
} // namespace gallery1010
