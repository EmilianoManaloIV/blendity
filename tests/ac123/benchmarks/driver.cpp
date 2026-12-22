// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone console program, linked against the measured release library objects.
#include "core/jobs.h"
#include "scene/colliders.h"
#include "scene/mesh.h"
#include "scene/physics.h"
#include "scene/scene.h"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

namespace {
using namespace bl;
using Clock = std::chrono::steady_clock;
using Ns = std::chrono::nanoseconds;

void check(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}

PROCESS_MEMORY_COUNTERS memory() {
  PROCESS_MEMORY_COUNTERS counters{};
  check(GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) != 0, "working set unavailable");
  return counters;
}

// Freeze the 0871 and 0901 fixtures from tests/test_physics.cpp at 2e7fbd1a.
void fit_box(Mesh &m, Vec3 center, Vec3 size) {
  const auto box = primitives::cube(1.f);
  const auto start = (uint32_t)m.positions.size();
  for (auto v : box->positions) m.add_vert(v * size + center);
  for (size_t i = 0; i < box->face_count(); i++) {
    const auto *v = box->face_verts(i);
    m.add_face({start + v[0], start + v[1], start + v[2], start + v[3]});
  }
}
GameObject *fit_door(Scene &s) {
  auto *g = s.create("Door");
  auto m = std::make_shared<Mesh>();
  fit_box(*m, {-1.25f, 1, 0}, {0.5f, 2, 0.5f});
  fit_box(*m, {1.25f, 1, 0}, {0.5f, 2, 0.5f});
  fit_box(*m, {0, 2.25f, 0}, {3, 0.5f, 0.5f});
  // Deliberately no MeshRenderer. A triangle fallback cannot pass the Jolt controls.
  g->add<MeshFilter>()->mesh = m;
  return g;
}
GameObject *fit_probe(Scene &s, Vec3 p, bool moving) {
  auto *g = s.create("Probe");
  auto *rb = g->add<Rigidbody>();
  rb->use_gravity = !moving;
  rb->bounciness = 0;
  if (moving) rb->velocity = {0, 0, 4};
  auto *col = g->add<ColliderComponent>();
  col->fit = false;
  col->size = Vec3(0.2f);
  g->set_local_position(p);
  return g;
}

void vector_text(std::ostream &out, Vec3 v) {
  out << v.x << ',' << v.y << ',' << v.z << ' ';
}

struct Fixture {
  Scene scene;
  std::vector<GameObject *> owners;
  int limit;
  std::string model;
  explicit Fixture(const std::string &name) : limit(name == "taper" ? 32 : 3) {
    auto g = fit_door(scene);
    auto f = g->get<MeshFilter>();
    if (name == "connected") {
      auto m = f->mesh = std::make_shared<Mesh>();
      const Vec2 outline[] = {{-1.5f, 0}, {-1, 0}, {-1, 2}, {1, 2}, {1, 0}, {1.5f, 0}, {1.5f, 2.5f}, {-1.5f, 2.5f}};
      for (float z : {-0.25f, 0.25f})
        for (auto p : outline) m->add_vert({p.x, p.y, z});
      m->add_face({7, 6, 5, 4, 3, 2, 1, 0});
      m->add_face({8, 9, 10, 11, 12, 13, 14, 15});
      for (uint32_t a = 0; a < 8; a++) {
        const uint32_t b = (a + 1) % 8;
        m->add_face({a, b, b + 8, a + 8});
      }
    } else if (name == "taper") {
      f->mesh = primitives::cube();
      for (auto &v : f->mesh->positions)
        if (v.y > 0) v.x *= 0.6f;
    } else {
      check(name == "door" || name == "batch", "unknown model");
    }
    std::ostringstream out;
    out << std::setprecision(9) << physics_jolt_available() << ' ' << name << " shared identity pad0 limit" << limit;
    out << " vertices ";
    for (auto p : f->mesh->positions) vector_text(out, p);
    out << " offsets";
    for (auto n : f->mesh->face_offsets) out << ' ' << n;
    out << " corners";
    for (auto n : f->mesh->corner_verts) out << ' ' << n;
    out << " positions";
    for (int i = 0; i < (name == "batch" ? 100 : 1); ++i) {
      if (i) {
        g = scene.create("Door");
        g->add<MeshFilter>()->mesh = f->mesh;
      }
      Vec3 p{float(i % 10 * 5), 0, float(i / 10 * 5)};
      g->set_local_position(p);
      out << ' ';
      vector_text(out, p);
      owners.push_back(g);
    }
    LARGE_INTEGER frequency;
    check(QueryPerformanceFrequency(&frequency) != 0, "clock");
    out << "workers " << JobSystem::global().thread_count() << " qpc " << frequency.QuadPart;
    model = out.str();
  }
};

std::string record(const std::vector<ColliderPart> &parts) {
  std::ostringstream out;
  out << std::setprecision(9);
  for (const auto &p : parts) {
    check(p.id && p.shape == 0, "expected boxes");
    out << p.id << ',' << p.shape << ',' << p.manual << ' ';
    vector_text(out, p.center);
    vector_text(out, p.size);
    out << p.rotation.x << ',' << p.rotation.y << ',' << p.rotation.z << ',' << p.rotation.w
        << ',' << p.radius << ',' << p.height << '|';
  }
  return out.str();
}

void replay(Scene &s, bool control, std::vector<long long> &steps) {
  auto pass = fit_probe(s, {0, 1, -2}, true);
  auto stop = fit_probe(s, {1.25f, 1, -2}, true);
  for (auto g : {pass, stop}) {
    auto c = g->get<ColliderComponent>();
    c->shape = 2;
    c->radius = 0.2f;
    c->height = 1.8f;
  }
  PlayContext ctx;
  s.start(ctx);
  check(s.physics != nullptr, "missing Jolt world");
  ctx.dt = 1.f / 60.f;
  for (int i = 0; i < 90; ++i) {
    if (control) {
      s.update(ctx);
    } else {
      auto start = Clock::now();
      physics_world_step(*s.physics, ctx.dt);
      auto end = Clock::now();
      steps.push_back(std::chrono::duration_cast<Ns>(end - start).count());
    }
  }
  check(pass->world_position().z > 1 && std::abs(stop->world_position().z + 0.45f) <= 0.09f, "capsule result");
}

void sample(Fixture &f, const std::string &phase, int index) {
  std::string error;
  std::vector<ColliderFit> fits(f.owners.size());
  std::vector<std::string> diagnostics(f.owners.size());
  std::vector<long long> steps;
  steps.reserve(90);
  auto before = memory().WorkingSetSize;
  auto start = Clock::now();
  for (size_t i = 0; i < fits.size(); ++i)
    if (!preview_compound(*f.owners[i], f.limit, 0, fits[i], diagnostics[i])) throw std::runtime_error(diagnostics[i]);
  auto end = Clock::now();
  int total = 0;
  for (size_t i = 0; i < fits.size(); ++i) {
    check(diagnostics[i] == diagnostics.front(), "different diagnostics for repeated owners");
    auto &fit = fits[i];
    auto &g = *f.owners[i];
    check(!g.get<CompoundColliderComponent>(), "preview mutated scene");
    if (f.limit == 32) {
      check(fit.sampled && fit.parts.size() > 1 && fit.parts.size() <= 32, "taper");
    } else {
      check(!fit.sampled && fit.parts.size() == 3, "door");
      auto hit = [&](Vec3 p) {
        for (const auto &part : fit.parts) if (collider_contains(part, p)) return true;
        return false;
      };
      check(hit({1.25f, 1, 0}) && hit({-1.25f, 1, 0}) && hit({0, 2.25f, 0}) &&
                !hit({0, 1, 0}) && !hit({0.99f, 1.99f, 0}), "door probes");
    }
    total += int(fit.parts.size());
    if (phase != "cold" && phase != "warm") check(apply_compound(g, fit, error), error);
  }
  if (phase == "edit") {
    const size_t target = fits.size() == 1 ? 0 : 49;
    auto &g = *f.owners[target];
    auto &fit = fits[target];
    check(preview_compound(g, 3, 0, fit, error) && fit.parts.size() == 3, "prepare edit");
    auto &p = fit.parts.front();
    before = memory().WorkingSetSize;
    start = Clock::now();
    p.size.y = 1.9f;
    p.manual = true;
    bool applied = apply_compound(g, fit, error);
    end = Clock::now();
    check(applied, error);
    ColliderFit refit;
    check(preview_compound(g, 3, 0.05f, refit, error) && refit.parts.size() == 3 &&
              record({refit.parts.front()}) == record({p}), "manual refit");
  }
  std::string output;
  for (size_t i = 0; i < fits.size(); ++i) {
    auto expected = record(fits[i].parts);
    if (phase != "cold" && phase != "warm") {
      std::vector<ColliderPart> saved;
      check(compound_parts(*f.owners[i], saved) && record(saved) == expected, "saved parts changed");
    }
    output += expected + "/";
  }
  if (phase == "physics" || phase == "control") {
    before = memory().WorkingSetSize;
    replay(f.scene, phase == "control", steps);
    if (phase == "control") return;
  }
  auto peak = memory().PeakWorkingSetSize;
  std::cout << "ROW " << index << ' ' << before << ' ' << peak << ' ' << total << ' '
            << (steps.empty() ? std::chrono::duration_cast<Ns>(end - start).count() : 0);
  for (auto ns : steps) std::cout << ' ' << ns;
  std::cout << " #" << fits.front().sampled << ':';
  // Encode arbitrary UTF-8 messages without introducing a delimiter or newline.
  constexpr char hex[] = "0123456789abcdef";
  for (unsigned char c : diagnostics.front()) std::cout << hex[c >> 4] << hex[c & 15];
  std::cout << '#' << output << std::endl;
}
}  // namespace

int main(int argc, char **argv) {
  try {
    check(argc == 3, "expected model and phase");
    check(GetPriorityClass(GetCurrentProcess()) == NORMAL_PRIORITY_CLASS, "driver priority");
    std::string name = argv[1], phase = argv[2];
    Fixture fixed(name);
    if (phase == "describe") {
      std::cout << "MODEL " << fixed.model << '\n';
      return 0;
    }
    std::string frozen;
    check(bool(std::getline(std::cin, frozen)) && frozen == fixed.model, "model or backend drift");
    if (phase == "check") {
      if (name == "connected") {
        bl::ColliderFit refused;
        std::string error;
        auto g = fixed.owners.front();
        check(!bl::preview_compound(*g, 2, 0, refused, error) && refused.parts.empty() &&
                  !g->get<bl::CompoundColliderComponent>(), "limit control");
        std::cout << "REFUSAL " << error << '\n';
      }
      if (name == "door" && bl::physics_jolt_available()) sample(fixed, "control", 0);
      std::cout << "CHECK OK\n";
    } else if (phase == "cold") {
      sample(fixed, phase, 0);
    } else {
      check(phase == "warm" || phase == "edit" || phase == "physics", "unknown phase");
      for (int i = 0; i < 35; ++i) {
        if (phase == "warm") sample(fixed, phase, i);
        else {
          Fixture fresh(name);
          check(frozen == fresh.model, "model drift");
          sample(fresh, phase, i);
        }
      }
    }
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "0934: " << e.what() << '\n';
    return 1;
  }
}
