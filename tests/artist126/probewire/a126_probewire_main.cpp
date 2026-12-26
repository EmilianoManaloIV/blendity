// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/core/json.h"
#include "../../../src/core/net_server.h"
#include "../../../src/editor/livelink.h"
#include "../../../src/editor/ll125/ll125_session.h"
#include "../../../src/render/reflection_probe.h"

namespace {
using namespace bl::artist126::probes;

struct ProbeReader {
  net::LineClient socket;
  int sync = 0, pending = 0, bakes = 0, configs = 0, groups = 0, reflections = 0;
  bool announced = false;
  Json config, group, reflection;
  std::string bytes;

  void receive() {
    std::string line, bin;
    while (socket.read(line, bin, 5)) {
      JsonParser parser{line.data(), line.data() + line.size()};
      const auto j = parser.value();
      CHECK(parser.ok);
      const auto &t = j["t"].str;
      if (t == "ll125") announced = j["ready"].b;
      if (t == "sync_end") ++sync;
      if (t == "lightvolume") ++configs, config = j;
      if (t == "lightvolumebake") {
        CHECK(configs > bakes + pending && config["bake_in_blendity"].b);
        if (j["await_volume_hello"].b) ++pending;
        else { CHECK(announced); ++bakes; }
        bytes = bin;
      }
      if (t != "ll125_lights") continue;
      const auto &body = j["body"];
      if (body["type"].str == "probe_group") ++groups, group = body;
      if (body["type"].str == "probe" && body["kind"].integer() == 1) ++reflections, reflection = body;
    }
  }
};

// Seed the non-const scratch editor with completed CPU fixtures instead of launching a bake.
template<class T> T &fixture_cache(const T &cache) { return const_cast<T &>(cache); }

bool seed_bakes(Editor &ed, GameObject &volume, GameObject &group, GameObject &mirror) {
  const auto key = ed.linked_probe_key(false);
  const auto grid = begin_light_volume_bake(volume, key);
  const auto eye = begin_reflection_capture(mirror, ed.linked_probe_key(true));
  if (!grid || !eye) return false;
  auto &sh = ed.light_volume_bakes_for_test()[volume.id];
  std::copy(grid->resolution.begin(), grid->resolution.end(), sh.res);
  sh.rotation = grid->rotation;
  sh.l0.assign(sh.count(), Vec3(1, 2, 3));
  sh.l1r = sh.l1g = sh.l1b = std::vector<Vec3>(sh.count(), Vec3(0));
  sh.validity.assign(sh.count(), 1);
  auto proof = finish_light_volume_bake(*grid, sh);
  if (!proof) return false;
  fixture_cache(ed.linked_volumes()).emplace(volume.id, *proof);
  fixture_cache(ed.linked_groups())[group.id] = {key, group.probe_group()->positions, std::vector<ProbeSH>(1)};
  ReflectionProbeBake cube;
  cube.has_capture = true;
  cube.size = eye->placement.resolution;
  cube.capture_eye = eye->placement.spec.frame.position;
  cube.capture_near = eye->placement.near_clip;
  cube.capture_far = eye->placement.far_clip;
  for (auto &face : cube.faces) face.assign(cube.size * cube.size, Vec3(1));
  auto capture = finish_reflection_capture(*eye, cube);
  if (!capture) return false;
  fixture_cache(ed.linked_reflections()).emplace(mirror.id, *capture);
  return true;
}
}  // namespace

void test_a126_probewire() {
  test("Lighting adds one undoable Reflection Probe and blocks the same click in Play", [] {
    Editor ed;
    ed.init_headless(1400, 900);
    ed.record_buttons_for_test(true);
    ed.command("layout Lighting & Rendering");
    ed.command("window Lighting");
    auto click = [&](bool blocked) {
      for (int i = 0; i < 3; ++i) ed.step_frame_headless();
      Recti r{};
      CHECK(ed.button_rect_for_test("Add Reflection Probe", r));
      CHECK(ed.button_disabled_why_for_test("Add Reflection Probe").empty() == !blocked);
      if (r.w > 0) r34_click(ed, r.x + r.w / 2, r.y + r.h / 2);
    };
    const auto initial = ed.scene().objects().size();
    click(false);
    auto *created = ed.active_object_for_test();
    CHECK(created && created->get<ReflectionProbeComponent>());
    CHECK(ed.scene().objects().size() == initial + 1);
    ed.command("undo");
    CHECK(ed.scene().objects().size() == initial);
    ed.command("play");
    CHECK(ed.playing_for_test());
    const auto playing = ed.scene().objects().size();
    click(true);
    CHECK(ed.scene().objects().size() == playing);
    ed.command("stop");
  });

  test("Live Link keeps silent readers, upgrades only late Unity and revokes cached lighting in Engine", [] {
    Editor ed;
    ed.init_headless(640, 400);
    auto &scene = ed.scene();
    auto *volume = scene.create("Volume");
    auto *v = volume->add<LightVolumeComponent>();
    v->bake_in_blendity = true;
    v->adaptive_resolution = false;
    v->resolution[0] = 2;
    v->resolution[1] = v->resolution[2] = 1;
    auto *group = scene.create("Group");
    auto *points = group->add<LightProbeGroupComponent>();
    points->positions = {Vec3(1, 2, 3)};
    auto *mirror = scene.create("Mirror");
    mirror->add<ReflectionProbeComponent>()->resolution = 16;
    const bool seeded = seed_bakes(ed, *volume, *group, *mirror);
    CHECK(seeded);
    if (!seeded) return;
    const auto expected = light_volume_to_unity(ed.light_volume_bakes_for_test().at(volume->id)).bytes();
    livelink::Link link;
    CHECK(link.start(0));
    if (!link.running()) return;
    link.sessions().editor_context(&ed, fs::join(test_dir(), "1270-probes"));
    link.sessions().hybrid_probe = [](uint64_t) { return true; };
    link.set_light_volume_bakes(&ed.light_volume_bakes_for_test(), 1);
    link.set_interval_for_test(0);
    ProbeReader silent, unity, godot;
    std::string scope = "invalid scope";
    bool engine = false;
    double now = 0;
    auto step = [&] {
      now += 0.05;
      link.tick(scene, false, now, nullptr, 7, scope, artist126::mesh::Event::Edit,
                [&](uint64_t) { return !engine; });
      for (auto *p : {&silent, &unity, &godot}) p->receive();
    };
    for (auto *p : {&silent, &unity, &godot}) CHECK(p->socket.connect(link.port()));
    for (int i = 0; i < 100 && !(silent.sync && unity.sync && godot.sync); ++i) step();
    for (auto *p : {&silent, &unity, &godot}) {
      CHECK(p->sync == 1 && p->pending == 1 && p->bakes == 0 && p->bytes == expected);
    }
    CHECK(godot.socket.send(R"({"t":"client","app":"Godot","ll125":"1|gd|ready|lights=1,probes=1,lighting126=1"})"));
    CHECK(unity.socket.send(R"({"t":"client","app":"Unity","ll125":"1|unity|ready|lights=1,probes=1,lighting126=1,volumes126=1"})"));
    for (int i = 0; i < 50 && link.sessions().status().size() < 2; ++i) step();
    CHECK(link.sessions().status().size() == 2);
    CHECK(!unity.bakes && !unity.groups && !godot.groups);
    scope = "room";
    for (int i = 0; i < 100 && !(unity.bakes && unity.reflections && godot.reflections); ++i) step();
    for (int i = 0; i < 4; ++i) step();
    CHECK(unity.bakes == 1 && unity.bytes == expected && unity.pending == 1);
    CHECK(unity.groups == 1 && unity.group["sh"].size() == 1);
    CHECK(unity.reflections == 1 && unity.reflection["capture"]["size"].integer() == 16);
    CHECK(godot.groups == 1 && godot.group["positions"].size() == 1 && !godot.group["sh"].size());
    CHECK(godot.reflections == 1 && godot.reflection["capture"].type == Json::Null);
    CHECK(!silent.groups && !silent.reflections && !silent.bakes && silent.pending == 1);
    CHECK(!godot.bakes && godot.pending == 1);
    // A client may offer capabilities before its first sync. The announcement must precede its bake.
    ProbeReader early;
    CHECK(early.socket.connect(link.port()));
    CHECK(early.socket.send(R"({"t":"client","app":"Unity","ll125":"1|early|ready|lighting126=1,volumes126=1"})"));
    for (int i = 0; i < 100 && !early.bakes; ++i) {
      step();
      early.receive();
    }
    CHECK(early.sync == 1 && early.bakes == 1 && early.bytes == expected);
    early.socket.close();
    engine = true;
    link.set_interval_for_test(3600);
    link.lighting_policy_changed();
    for (int i = 0; i < 30 && unity.reflections < 2; ++i) step();
    CHECK(unity.groups == 2 && !unity.group["sh"].size() && unity.group["positions"].size() == 1);
    CHECK(unity.reflections == 2 && unity.reflection["capture"].type == Json::Null);
    CHECK(unity.config["bake"].b && !unity.config["bake_in_blendity"].b);
    CHECK(silent.config["bake_in_blendity"].b);
    link.set_interval_for_test(0);
    link.set_light_volume_bakes(&ed.light_volume_bakes_for_test(), 2);
    points->positions.resize(4096, Vec3(2, 3, 4));
    link.lighting_policy_changed();
    for (int i = 0; i < 50 && !(unity.groups >= 3 && godot.groups >= 2); ++i) step();
    CHECK(unity.group["positions"].size() == 4096 && godot.group["positions"].size() == 4096);
    points->positions.emplace_back(5.f, 6.f, 7.f);
    link.lighting_policy_changed();
    for (int i = 0; i < 50 && unity.groups < 4; ++i) step();
    CHECK(unity.groups == 4 && unity.group["positions"].size() == 4097 && godot.groups == 2);
    scene.destroy(group);
    link.lighting_policy_changed();
    for (int i = 0; i < 50 && !(unity.group["retire"].b && godot.group["retire"].b); ++i) step();
    CHECK(unity.groups == 5 && unity.group["retire"].b);
    CHECK(godot.groups == 3 && godot.group["retire"].b);
    CHECK(unity.bakes == 1 && unity.pending == 1 && silent.pending == 1 && godot.pending == 1);

    auto *oversize = scene.create("Too large for Godot");
    oversize->add<LightProbeGroupComponent>()->positions.assign(4097, Vec3(3, 2, 1));
    link.lighting_policy_changed();
    for (int i = 0; i < 50 && unity.groups < 6; ++i) step();
    CHECK(unity.groups == 6 && godot.groups == 3);
    scene.destroy(oversize);
    link.lighting_policy_changed();
    for (int i = 0; i < 50 && unity.groups < 7; ++i) step();
    for (int i = 0; i < 3; ++i) step();
    CHECK(unity.groups == 7 && unity.group["retire"].b && godot.groups == 3);

    // A changed native buffer without a new proof must never replay to the verified peer.
    ed.light_volume_bakes_for_test().at(volume->id).l0.front().x += 1;
    engine = false;
    link.set_light_volume_bakes(&ed.light_volume_bakes_for_test(), 3);
    link.lighting_policy_changed();
    for (int i = 0; i < 50 && !(silent.pending == 2 && unity.config["bake_in_blendity"].b); ++i) step();
    CHECK(silent.pending == 2 && silent.bytes != expected);
    CHECK(unity.config["bake_in_blendity"].b && unity.bakes == 1 && godot.bakes == 0);
    ed.light_volume_bakes_for_test().clear();
    link.set_light_volume_bakes(&ed.light_volume_bakes_for_test(), 4);
    for (int i = 0; i < 50 && !unity.config["bake"].b; ++i) step();
    CHECK(unity.config["bake"].b && !unity.config["bake_in_blendity"].b);
    CHECK(unity.bakes == 1 && godot.bakes == 0 && godot.pending == 1);
  });
}
