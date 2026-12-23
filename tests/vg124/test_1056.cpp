// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/regenerate.h"
#include "../../src/editor/vg124/sender.h"
#include "../../src/scene/vg124/events.h"
#include "../../src/scene/vg124/query.h"
#include "../../src/scene/vg124/runtime.h"
#include "../../src/scene/vg124/save.h"
#include "../../src/scene/vg124/wire.h"

#ifdef BL_VG124_BENCHMARK
#  include <chrono>
#  include <cstdio>
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <psapi.h>
#endif

namespace {
using namespace bl;
using namespace bl::vg124;

struct Measurement {
  double us = 0;
  size_t bytes = 0, queued = 0, events = 0;

  template<class F> void measure(F operation) {
#ifdef BL_VG124_BENCHMARK
    auto begin = std::chrono::steady_clock::now();
#endif
    operation();
#ifdef BL_VG124_BENCHMARK
    us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
#endif
  }
};

bool exercise(const std::string &mode, Measurement &result) {
  Scene scene;
  Model &model = scene.volume_groups;
  Group group;
  group.id = 1;
  group.label = "Gallery";
  auto owner = scene.create("Gallery owner")->id;
  constexpr size_t count = 256;
  std::vector<OccupancyContact> contacts;
  for (size_t i = 0; i < count; ++i) {
    Member box;
    box.owner = owner;
    box.id = i + 1;
    box.local.m[12] = float(i % 16) * 2;
    box.local.m[14] = float(i / 16) * 2;
    box.provenance = "grid/" + std::to_string(i);
    model.members.push_back(box);
    group.members.push_back(box.id);
    contacts.push_back({group.id, i + 1, box.id});
  }
  model.groups.push_back(group);
  if (!valid_model(model)) return false;

  if (mode == "index") {
    SpatialIndex index;
    for (const auto &box : model.members)
      if (!index.upsert(box, Mat4{})) return false;
    Mat4 moved;
    moved.m[13] = 2;
    bool ok = true;
    result.measure([&] {
      for (const auto &box : model.members) ok &= index.upsert(box, moved);
    });
    Point p;
    p.actor = 1;
    if (!ok || !index.sample(p).empty()) return false;
    p.position.y = 2;
    auto hits = index.sample(p);
    return hits.size() == 1 && hits.front().member == 1;
  }
  if (mode == "burst" || mode == "occupancy") {
    OccupancyReducer reducer;
    bool steady = mode == "occupancy";
    if (steady && reducer.advance(1, contacts).size() != count) return false;
    std::vector<Event> events;
    result.measure([&] { events = reducer.advance(2, contacts); });
    result.queued = result.events = events.size();
    for (const auto &e : events)
      if (e.kind != (steady ? EventKind::Stay : EventKind::Enter)) return false;
    return events.size() == count && reducer.advance(3, {}).size() == count;
  }
  if (mode == "generation") {
    Model empty;
    empty.groups.push_back(group);
    empty.groups.front().members.clear();
    Regeneration preview;
    result.measure([&] { preview = preview_regeneration(empty, 1, "grid/", model.members, 1); });
    return preview.valid && preview.added.size() == count && apply_regeneration(empty, preview, 1)
           && valid_model(empty);
  }
  if (mode == "reload") {
    auto text = save_volumes(scene);
    std::string error;
    bool ok = false;
    model = {};
    result.measure([&] { ok = load_volumes(text, scene, error); });
    return ok && model.members.size() == count && save_volumes(scene) == text;
  }
  if (mode == "play") {
    scene.create("Camera")->add<Camera>();
    PlayContext ctx;
    ctx.dt = 1.f / 60;
    ctx.key_down = [](int) { return false; };
    scene.start(ctx);
    auto step = [&] {
      ctx.time += ctx.dt;
      scene.update(ctx);
    };
    for (int i = 0; i < 24; ++i) step();
    result.measure([&] {
      for (int i = 0; i < 96; ++i) step();
    });
    result.us /= 96;
    const auto &events = volume_events(scene);
    result.queued = result.events = events.size();
    return events.size() == 2 && events[0].kind == EventKind::Stay &&
           events[1].kind == EventKind::Stay && events[0].target != events[1].target;
  }
  if (mode == "idle") {
    VolumeInputs inputs;
    Profile profile;
    profile.id = 42;
    profile.purpose = "audio";
    profile.label = "Hall";
    profile.fields["gain"] = 0.5;
    scene.volume_profiles.profiles.push_back(profile);
    model.groups.front().profile_keys.push_back("42");
    if (!inputs.refresh(scene)) return false;
    bool dirty = false;
    result.measure([&] {
      for (int i = 0; i < 96; ++i) dirty |= inputs.refresh(scene);
    });
    result.us /= 96;
    if (dirty) return false;
    scene.volume_profiles.profiles.front().fields["gain"] = 0.75;
    if (!inputs.refresh(scene) || inputs.refresh(scene)) return false;
    model.members.back().half_extents.y = 1;
    return inputs.refresh(scene) && !inputs.refresh(scene);
  }
  if (mode == "transport") {
    WireEvent input, output;
    input.group = input.seq = 1;
    input.settings = group;
    input.members = model.members;
    WireReceiver receiver(1);
    WireStatus status = WireStatus::Pending;
    result.measure([&] {
      auto lines = wire_encode(input);
      result.queued = lines.size();
      for (const auto &line : lines) {
        result.bytes += line.size() + 1;
        status = receiver.accept(line, output);
        if (status == WireStatus::Rejected) break;
      }
    });
    return status == WireStatus::Complete && output.members.size() == count && receiver.active();
  }
  return false;
}
} // namespace

#ifdef BL_VG124_BENCHMARK
int main(int argc, char **argv) {
  if (argc != 2) return 1;
  bl::register_builtin_components();
  Measurement m;
  if (!exercise(argv[1], m)) return 2;
  PROCESS_MEMORY_COUNTERS mem{};
  if (!GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof(mem))) return 3;
  std::printf("VG124 {\"elapsed_us\":%.12g,\"sync_bytes\":%zu,\"events\":%zu,"
              "\"queue_length\":%zu,\"peak_bytes\":%zu,\"retained_bytes\":%zu}\n",
              m.us, m.bytes, m.events, m.queued, mem.PeakWorkingSetSize, mem.WorkingSetSize);
}
#else
void run_vg124_1056_tests() {
  for (auto mode : {"index", "occupancy", "burst", "generation", "play", "reload", "transport", "idle"}) {
    Measurement m;
    CHECK(exercise(mode, m));
  }
}
#endif
