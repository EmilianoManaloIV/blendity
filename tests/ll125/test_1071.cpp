// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/editor/livelink.h"
#include "../../src/editor/ll125/ll125_session.h"
#include <cstdlib>

namespace {
constexpr auto ready_1071 = R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|lights=1,probes=1,transport=1"})";
constexpr auto busy_1071 = R"({"t":"client","app":"Godot","ll125":"1|godot-b|busy|lights=1"})";
constexpr auto legacy_1071 = R"({"t":"client","app":"Unreal","caps":["skins"],"vg":1})";
constexpr auto bad_1071 = R"({"t":"client","app":"Blender","ll125":"1|blender-c|ready|lights=1,lights=2"})";

struct Observation1071 {
  int sync = 0, lights = 0, announcements = 0, extended = 0, play = 0;
  std::string session;
  int placements = 0, retirements = 0;
  uint64_t probe_revision = 0;

  void read(net::LineClient &client, int index, uint64_t owner) {
    std::string line, bin;
    while (client.read(line, bin, 5)) {
      JsonParser parser{line.data(), line.data() + line.size()};
      const Json j = parser.value();
      CHECK(parser.ok);
      const auto &t = j["t"].str;
      if (t == "sync_end") sync++;
      if (t == "light" && j["id"].number() == double(owner)) lights++;
      if (t == "play" && j["playing"].b) play++;
      if (t == "ll125") {
        announcements++;
        CHECK(index < 2 && j["peer"].str == (index == 0 ? "unity-a" : "godot-b"));
        CHECK(j["ready"].type == Json::Bool && j["ready"].b == (index == 0));
        CHECK(j["scene"].str == "room" && !j["session"].str.empty());
        session = j["session"].str;
      }
      if (t.find("ll125_") == 0) {
        CHECK(index == 0 && t == "ll125_lights" && j["feature"].str == "lights");
        CHECK(j["peer"].str == "unity-a" && j["scene"].str == "room");
        CHECK(!session.empty() && j["session"].str == session);
        if (j["body"]["type"].str == "lights") {
          CHECK(j["owner"].str == std::to_string(owner) && j["body"]["lights"].size() == 1);
          extended++;
        }
        if (j["body"]["type"].str == "probe") {
          const auto &body = j["body"];
          CHECK(j["owner"].str == std::to_string(owner) && body["owner"].str == j["owner"].str);
          CHECK(body["kind"].integer() == 1 && body["revision"].str == j["revision"].str);
          const auto revision = std::strtoull(j["revision"].str.c_str(), nullptr, 10);
          CHECK(revision > probe_revision);
          probe_revision = revision;
          if (body["retire"].b) retirements++;
          else {
            CHECK(body["position"].size() == 3 && body["position"][0].number() == (placements ? 3 : 0));
            placements++;
          }
        }
      }
    }
  }
};
}  // namespace

void run_ll125_1071_tests() {
  test("Live Link 1071: a reconnect or scene switch rejects stale work even with reused peer names", [] {
    ll125::Sessions s;
    CHECK(s.observe(1, "", "room").empty());
    CHECK(!s.observe(1, ready_1071, "room").empty());
    CHECK(s.observe(1, ready_1071, "room").empty());
    CHECK(!s.observe(2, ready_1071, "room").empty());
    CHECK(!s.observe(3, busy_1071, "room").empty());
    CHECK(s.observe(4, legacy_1071, "room").empty());
    CHECK(s.observe(5, bad_1071, "room").empty());
    CHECK(!s.binding(4) && !s.binding(5));
    CHECK(s.binding(1) && s.binding(2) && s.binding(3));
    if (!s.binding(1) || !s.binding(2) || !s.binding(3)) return;
    const auto a = *s.binding(1), b = *s.binding(2);
    CHECK(!s.allows(3, *s.binding(3), "lights", 1));
    CHECK(!s.allows(1, b, "lights", 1));
    CHECK(!s.allows(1, a, "lights", 2));
    CHECK(!s.allows(1, a, "materials", 1));
    auto enqueue = [&](const ll125::Binding &binding) {
      return s.push(1, binding, "lights", 1, "v1/room/asset/a", 1, "123456789", false);
    };
    CHECK(enqueue(a));
    CHECK(s.pause(1, a, true));
    CHECK(!s.pause(1, b, false));
    CHECK(!s.push(1, a, "lights", 1, "big", 2, std::string(65537, 'x'), false));
    CHECK(s.push(2, b, "lights", 1, "v1/room/asset/a", 1, "other", false));
    const auto rows = s.status();
    CHECK(rows.size() == 5 && rows[0].paused && !rows[1].paused && rows[1].bytes == 5);
    s.forget(1);
    const auto remaining = s.status();
    CHECK(!remaining.empty() && remaining.front().client == 2 && remaining.front().depth == 1);
    CHECK(!enqueue(a));
    CHECK(!s.observe(1, ready_1071, "room").empty());
    CHECK(!enqueue(a) && s.binding(1));
    if (!s.binding(1)) return;
    const auto next = *s.binding(1);
    CHECK(enqueue(next));
    CHECK(!s.observe(1, ready_1071, "gallery").empty());
    CHECK(!enqueue(next));
    CHECK(s.allows(2, b, "lights", 1));
    CHECK(s.observe(2, ready_1071, "../invalid").empty());
    CHECK(!s.allows(2, b, "lights", 1));
    s.clear();
    CHECK(!s.binding(1) && !s.binding(2));
  });

  test("Live Link 1071: four clients retain scene and play messages, only the ready late hello gets light updates", [] {
    Scene scene;
    GameObject *lamp = scene.create("Lamp");
    Light *light = lamp->add<Light>();
    light->type = 1;
    auto *probe = lamp->add<ReflectionProbeComponent>();
    livelink::Link link;
    CHECK(link.start(0));
    if (!link.running()) return;
    link.set_interval_for_test(0);
    net::LineClient clients[4];
    Observation1071 seen[4];
    for (auto &client : clients) CHECK(client.connect(link.port()));
    CHECK(clients[1].send(busy_1071));
    CHECK(clients[2].send(legacy_1071));
    CHECK(clients[3].send(bad_1071));
    double now = 0;
    auto step = [&](bool playing) {
      now += 0.05;
      link.tick(scene, playing, now, nullptr, 7, "room");
      for (int i = 0; i < 4; i++) seen[i].read(clients[i], i, lamp->id);
    };
    for (int n = 0; n < 100; n++) {
      step(false);
      if (seen[0].sync && seen[1].sync && seen[2].sync && seen[3].sync && seen[1].announcements) break;
    }
    for (const auto &peer : seen) CHECK(peer.sync == 1 && peer.lights == 1 && !peer.extended);
    CHECK(!seen[0].announcements);
    CHECK(clients[0].send(ready_1071));
    for (int n = 0; n < 100 && !seen[0].extended; n++) step(false);
    CHECK(seen[0].extended == 1);
    light->intensity += 1;
    for (int n = 0; n < 100 && seen[0].extended < 2; n++) step(true);
    for (int n = 0; n < 50; n++) {
      step(true);
      if (seen[0].lights == 2 && seen[1].lights == 2 && seen[2].lights == 2 && seen[3].lights == 2) break;
    }
    CHECK(seen[0].extended == 2);
    for (int i = 0; i < 4; i++) {
      CHECK(seen[i].play == 1 && seen[i].lights == 2 && seen[i].sync == 1);
      CHECK(seen[i].announcements == (i < 2 ? 1 : 0));
    }
    CHECK(seen[0].placements == 1 && !seen[0].retirements);
    lamp->set_local_position({3, 0, 0});
    for (int n = 0; n < 100 && seen[0].placements < 2; n++) step(true);
    CHECK(seen[0].placements == 2 && !seen[0].retirements);
    probe->enabled = false;
    for (int n = 0; n < 100 && !seen[0].retirements; n++) step(true);
    step(true);
    CHECK(seen[0].placements == 2 && seen[0].retirements == 1);
  });
}
