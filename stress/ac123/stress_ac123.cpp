// SPDX-License-Identifier: GPL-2.0-or-later
#include "session.h"
#include "../../src/editor/editor.h"
#include "../../src/editor/ac123/controller.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace bl::ac123 {
namespace {
using Clock = std::chrono::steady_clock;
struct Sample {
  int edit;
  const char *phase;
  long long ns;
  uint64_t resident;
};

struct Session {
  Editor editor;
  std::vector<uint64_t> owners;
  std::vector<Sample> samples;

  // Include synchronous dispatch work in the first interval. Buffer output
  // until the end so the log sink doesn't throttle the worker.
  void frame(int edit, const char *phase, Clock::time_point start = Clock::now()) {
    editor.step_frame_headless();
    auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
    samples.push_back({edit, phase, elapsed.count(), 0});
  }

  bool memory(int edit, const char *phase) {
    auto bytes = sys::working_set_bytes();
    samples.push_back({edit, phase, 0, bytes});
    return bytes != 0;
  }

  bool run(const MeshPtr &narrow, const MeshPtr &wide) {
    // Touch the bounded log before taking resident samples. Leave room for
    // all remaining requests, cancellations and checkpoints after the wait cap.
    samples.resize(102000);
    samples.clear();
    editor.init_headless(1600, 900);
    for (int i = 0; i < 100; ++i) {
      auto *door = editor.scene().create("Session Door");
      door->set_local_position({5.f * (i % 10), 0, 5.f * (i / 10)});
      door->add<MeshFilter>()->mesh = narrow;
      owners.push_back(door->id);
    }
    for (int i = 0; i < 5; ++i) editor.step_frame_headless();
    auto &controller = editor.auto_colliders();
    if (!memory(0, "before")) return false;
    for (int edit = 1; edit <= 1000; ++edit) {
      if (edit % 100 == 1) {
        auto start = Clock::now();
        if (!controller.preview_batch(editor, owners) || !controller.busy()) return false;
        controller.cancel();
        frame(edit, "cancel", start);
        for (int i = 0; i < 10; ++i) frame(edit, "settle");
        if (!memory(edit, "after_cancel") || controller.busy() || !controller.batch.rows().empty()) return false;
        for (auto id : owners) {
          auto *obj = editor.scene().find(id);
          if (!obj || controller.pending(id) || obj->get<ColliderComponent>() ||
              obj->get<CompoundColliderComponent>()) return false;
        }
      }
      auto id = owners[36];
      auto *door = editor.scene().find(id);
      if (!door || !door->get<MeshFilter>()) return false;
      door->get<MeshFilter>()->mesh = edit % 2 ? wide : narrow;
      auto start = Clock::now();
      if (!controller.preview(editor, id)) return false;
      frame(edit, "request", start);
      while (controller.busy()) {
        if (Clock::now() - start > std::chrono::seconds(30) || samples.size() >= 100000) return false;
        frame(edit, "wait");
      }
      if (!controller.pending(id)) return false;
      controller.cancel();
      if (edit % 100 == 0 && !memory(edit, "checkpoint")) return false;
    }
    return memory(1000, "end");
  }
};
}  // namespace

int stress_session(const char *path) {
  std::ifstream input(path);
  auto narrow = read_stress_door(input);
  auto wide = read_stress_door(input);
  std::string extra;
  if (!narrow || !wide || (input >> extra)) return 1;
  auto session = std::make_unique<Session>();
  bool ok = session->run(narrow, wide);
  if (!ok) std::fprintf(stderr, "0968 session failed: %s\n", session->editor.auto_colliders().status.c_str());
  for (auto &s : session->samples)
    std::printf("AC0968 %d %s %lld %llu\n", s.edit, s.phase, s.ns, (unsigned long long)s.resident);
  std::printf("AC0968 %s\n", ok ? "complete" : "failed");
  return ok ? 0 : 1;
}
}  // namespace bl::ac123

int run_ac123_stress() {
  const char *path = std::getenv("BLENDITY_AC123_DOORS");
  if (!path || !*path) {
    std::puts("AC0968 skipped (set BLENDITY_AC123_DOORS in a reserved timing window)");
    return 1;
  }
  return bl::ac123::stress_session(path);
}
