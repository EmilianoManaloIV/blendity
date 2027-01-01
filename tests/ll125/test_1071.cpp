// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/editor/livelink.h"
#include "../../src/editor/ll125/ll125_session.h"
#include <cstdlib>
#include <chrono>
#include <thread>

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
  test("1600: compact Unity reflection transfer leaves the ordinary light on its existing route", [] {
    Scene scene;
    scene.create("Lamp")->add<Light>();
    scene.create("Reflection")->add<ReflectionProbeComponent>();
    livelink::Link link;
    CHECK(link.start(0));
    if (!link.running()) return;
    link.set_interval_for_test(0);
    net::LineClient client;
    CHECK(client.connect(link.port()));
    CHECK(client.send(R"({"t":"client","app":"Unity","ll125":"1|roomtest|ready|rp=1"})"));
    int reflections = 0, lights = 0;
    for (int i = 1; i <= 30; ++i) {
      link.tick(scene, false, i * .05, nullptr, 7, "room");
      std::string line, bin;
      while (client.read(line, bin, 3)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto j = parser.value();
        if (j["t"].str == "light") ++lights;
        if (j["t"].str != "ll125_lights") continue;
        CHECK(j["body"]["type"].str == "probe" && j["body"]["kind"].integer() == 1);
        ++reflections;
      }
    }
    CHECK(reflections == 1);
    CHECK(lights == 1);
    link.stop();
  });
  test("Live Link 1071: world survives mixed preview capabilities and an environment rejection", [] {
    Scene scene;
    scene.environment.mode = 0;  // Gradient in every db998174b four-receiver capture.
    livelink::Link link;
    CHECK(link.start(0));
    if (!link.running()) return;
    link.set_interval_for_test(0);
    const char *offers[] = {"sky|ready|lights=1,environment=1", "lamp|ready|lights=1",
                            "busy|busy|lights=1,environment=1", "future|ready|lights=1,environment=2",
                            "alone|ready|environment=1"};
    net::LineClient clients[5];
    int worlds[5]{}, announcements[5]{}, previews = 0;
    Json sky;
    double now = 0;
    auto connect = [&](int i) {
      CHECK(clients[i].connect(link.port()));
      CHECK(clients[i].send(std::string(R"({"t":"client","ll125":"1|)") + offers[i] + R"(,ack=1"})"));
    };
    auto step = [&] {
      now += 0.05;
      link.tick(scene, false, now, nullptr, 7, "room");
      for (int i = 0; i < 5; ++i) {
        std::string line, bin;
        while (clients[i].read(line, bin, 3)) {
          JsonParser parser{line.data(), line.data() + line.size()};
          const auto j = parser.value();
          if (j["t"].str == "world") {
            CHECK(j["mode"].str == "gradient");
            ++worlds[i];
          }
          if (j["t"].str == "ll125") ++announcements[i];
          if (j["t"].str != "ll125_lights") continue;
          CHECK(i == 0 && j["feature"].str == "lights" && j["owner"].str == "0");
          CHECK(j["body"]["type"].str == "environment" && j["body"]["mode"].integer() == 0);
          CHECK(j["body"]["hdri_asset"].str == "0" && worlds[i] == previews + 1);
          sky = j;
          ++previews;
        }
      }
    };
    for (int i = 0; i < 5; ++i) connect(i);
    for (int n = 0; n < 100; ++n) {
      step();
      if (previews && announcements[0] && announcements[1] && announcements[2] && announcements[3] && announcements[4]) break;
    }
    CHECK(previews == 1);
    for (int i = 0; i < 5; ++i) CHECK(worlds[i] == 1 && announcements[i] == 1);
    for (const auto &row : link.sessions().status())
      CHECK(row.pending == (row.binding.peer == "sky" ? 1u : 0u) && !row.applied && !row.rejected);
    JsonWriter ack;
    ack.obj().key("t").str("ll125_ack").key("feature").str("lights").key("v").integer(1)
        .key("peer").str("sky").key("scene").str("room").key("session").str(sky["session"].str)
        .key("revision").str(sky["revision"].str).key("owner").str("0").key("status").str("rejected").end();
    CHECK(clients[0].send(ack.out));
    bool rejected = false;
    for (int n = 0; n < 100 && !rejected; ++n) {
      step();
      for (const auto &row : link.sessions().status())
        if (row.binding.peer == "sky") rejected = row.rejected == 1 && !row.applied && !row.pending;
    }
    CHECK(rejected);
    const auto old = sky["session"].str;
    clients[0].close();
    connect(0);
    for (int n = 0; n < 100 && previews < 2; ++n) step();
    CHECK(previews == 2 && worlds[0] == 2 && sky["session"].str != old);
    for (const auto &row : link.sessions().status())
      if (row.binding.session == sky["session"].str) CHECK(!link.sessions().receive(row.client, ack.out));
  });

  test("Live Link 1071: a reviewed socket transform writes one receipt, skips the origin and supports Undo", [] {
    Editor ed;
    ed.init_headless(640, 400);
    const auto id = ed.scene().create("Incoming transform fixture")->id;
    const auto object = std::to_string(id);
    const auto journal = fs::join(test_dir(), "1071-receipts");
    livelink::Link link;
    CHECK(link.start(0));
    if (!link.running()) return;
    link.set_interval_for_test(0);
    link.sessions().editor_context(&ed, journal);
    net::LineClient sender, observer;
    CHECK(sender.connect(link.port()) && observer.connect(link.port()));
    CHECK(sender.send(R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|edits=1,ack=1"})"));
    CHECK(observer.send(legacy_1071));
    Json base, ack;
    int echoes = 0, forwarded = 0, receipts = 0;
    bool synced = false;
    double now = 0;
    auto step = [&] {
      now += 0.05;
      link.tick(ed.scene(), false, now, nullptr, 7, "room");
      for (auto *client : {&sender, &observer}) {
        std::string line, bin;
        while (client->read(line, bin, 5)) {
          JsonParser parser{line.data(), line.data() + line.size()};
          const Json j = parser.value();
          const auto &t = j["t"].str;
          if (client == &observer && t == "sync_end") synced = true;
          if (t == "transform" && j["id"].number() == double(id)) {
            if (client == &sender) ++echoes;
            else ++forwarded;
          }
          if (t == "ll125_edit_base" && j["id"].str == object) {
            CHECK(client == &sender);
            base = j;
          }
          if (t == "ll125_ack") {
            CHECK(client == &sender);
            ack = j;
            ++receipts;
          }
        }
      }
    };
    for (int n = 0; n < 200 && (!link.sessions().review() || !synced); ++n) step();
    auto *review = link.sessions().review();
    CHECK(review && synced && base.type == Json::Null);
    if (!review) return;
    CHECK(review->policy() == ll125::ReviewPolicy::Stopped);
    review->set_policy(ll125::ReviewPolicy::Review);
    for (int n = 0; n < 100 && base.type == Json::Null; ++n) step();
    const auto session = base["session"].str, target = base["target"].str, sequence = base["sequence"].str;
    CHECK(!session.empty() && target == "v1/room/object/" + object + "/root");
    if (session.empty()) return;
    const std::string value = "[3,0,0,0,0,0,1,1,1,1]";
    JsonWriter w;
    w.obj().key("t").str("ll125_proposal").key("feature").str("edits").key("v").integer(1)
        .key("version").integer(1).key("kind").str("proposal").key("peer").str("unity-a")
        .key("origin").str("unity-a").key("scene").str("room").key("project").str("room")
        .key("session").str(session).key("sequence").str(sequence).key("changes").arr()
        .obj().key("target").str(target).key("field").str("transform").key("base").str(base["base"].str)
        .key("value").str(value).end().end().end();
    CHECK(sender.send(w.out));
    bool staged = false;
    for (int n = 0; n < 200 && !staged; ++n) {
      step();
      staged = review->select("unity-a", 0, true);
    }
    const auto file = fs::join(journal, session + "_1.json");
    CHECK(staged && !receipts && !fs::exists(file));
    CHECK(ed.scene().find(id)->local().position.x == 0);
    if (!staged) return;
    CHECK(review->accept("unity-a").status == ll125::EditStatus::Applied);
    CHECK(ed.scene().find(id)->local().position.x == 3);
    std::string saved;
    CHECK(fs::read_file(file, saved) && !fs::exists(file + ".part"));
    JsonParser parser{saved.data(), saved.data() + saved.size()};
    const Json record = parser.value();
    CHECK(record["writes"].size() == 1 && record["writes"][0]["target"].str == target);
    CHECK(record["writes"][0]["after"].str == value && record["sequence"].str == sequence);
    for (int n = 0; n < 100 && (!receipts || !forwarded); ++n) step();
    step();
    CHECK(receipts == 1 && !echoes && forwarded == 1);
    CHECK(ack["status"].str == "applied" && ack["session"].str == session && ack["sequence"].str == sequence);
    CHECK(ack["revision"].str == record["revision"].str);
    CHECK(review->undo("unity-a").status == ll125::EditStatus::Applied);
    CHECK(ed.scene().find(id)->local().position.x == 0);
    CHECK(fs::exists(fs::join(journal, session + "_2.json")));
  });

  test("Live Link 1071: a second editing connection does not inherit pre-existing trust", [] {
    Editor ed;
    ed.init_headless(640, 400);
    net::Server server;
    ll125::Sessions sessions;
    sessions.editor_context(&ed, fs::join(test_dir(), "1071-trust"));
    sessions.observe(1, R"({"t":"client","ll125":"1|first|ready|edits=1"})", "room");
    sessions.update(server, ed.scene(), nullptr, false, true);
    auto *review = sessions.review();
    CHECK(review);
    if (!review) return;
    review->set_policy(ll125::ReviewPolicy::TrustedTransforms);
    sessions.observe(2, R"({"t":"client","ll125":"1|second|ready|edits=1"})", "room");
    // Build a single, deterministic first field at revision two.
    Scene &scene = ed.scene();
    GameObject *first = nullptr;
    scene.for_each_ordered([&](GameObject &g, int) { if (!first && g.id) first = &g; });
    if (!first) first = scene.create("First");
    first->set_local(Transform{});
    sessions.update(server, scene, nullptr, false, true);
    const auto *binding = sessions.binding(2);
    CHECK(binding);
    if (!binding) return;
    const auto target = "v1/room/object/" + std::to_string(first->id) + "/root";
    ll125::EditProposal p{1, "room", "second", 1, {{target, "transform", 2, "[321,0,0,0,0,0,1,1,1,1]"}}};
    CHECK(review->stage(p).status == ll125::EditStatus::Review);
    CHECK(first->local().position.x != 321);
  });

  test("Live Link 1071: saved scene tokens retain all 128 characters, invalid scopes drop the session", [] {
    ll125::Sessions s;
    for (int length : {65, 128}) {
      const std::string scene(length, 'a');
      const auto line = s.observe(1, ready_1071, scene);
      JsonParser parser{line.data(), line.data() + line.size()};
      CHECK(parser.value()["scene"].str == scene);
      const auto rows = s.status();
      CHECK(rows.size() == 1 && rows[0].persistent && rows[0].binding.scene == scene);
    }
    CHECK(s.observe(1, ready_1071, std::string(129, 'a')).empty());
    CHECK(!s.binding(1));
    CHECK(!s.observe(1, ready_1071, "live_77").empty());
    const auto rows = s.status();
    CHECK(rows.size() == 1 && !rows[0].persistent);
  });

  test("Live Link 1071: Unity and Godot material receipts require the current owner, session and revision", [] {
    for (bool godot : {false, true}) {
      net::Server server;
      CHECK(server.start(0));
      if (!server.running()) return;
      net::LineClient client;
      CHECK(client.connect(server.port()));
      std::vector<int> ids;
      for (int i = 0; i < 200 && ids.empty(); ++i) {
        ids = server.take_new_clients();
        if (ids.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
      CHECK(ids.size() == 1);
      if (ids.size() != 1) return;
      const int id = ids.front();
      server.ready(id);
      ll125::Sessions s;
      const auto hello = godot ? R"({"t":"client","app":"Godot 4","ll125":"1|test|ready|ack=1,materials=1"})"
                               : R"({"t":"client","app":"Unity","ll125":"1|test|ready|ack=1,materials=1"})";
      CHECK(!s.observe(id, hello, "room").empty());
      if (!s.binding(id)) return;
      const auto binding = *s.binding(id);
      auto counts = [&](uint64_t pending, uint64_t applied, uint64_t rejected) {
        const auto rows = s.status();
        CHECK(rows.size() == 1 && rows[0].client == id && rows[0].pending == pending &&
              rows[0].applied == applied && rows[0].rejected == rejected);
      };
      auto fields = [](bool numeric) -> std::string {
        return numeric ? R"({"key":3,"surface":2})" : R"({"key":3,"surface":{"version":1}})";
      };
      std::string previous;
      CHECK(!s.material(server, 42, 2, 3, 17, [](bool) { return std::string{}; }));
      counts(0, 0, 0);
      for (int n = 0; n < 2; n++) {
        CHECK(s.material(server, 42, 2, 3, 17 + n, fields));
        CHECK(!s.material(server, 42, 2, 3, 17 + n, fields));
        std::string line, bin;
        CHECK(client.read(line, bin));
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto j = parser.value();
        CHECK(parser.ok && j["t"].str == "ll125_materials");
        CHECK(j["feature"].str == "materials" && j["owner"].str == "42" && j["id"].integer() == 42);
        CHECK(j["v"].integer() == 1 && j["version"].integer() == 1 && j["session"].str == binding.session);
        CHECK(godot ? j["surface"].integer() == 2 : j["surface"]["version"].integer() == 1);
        CHECK(j["revision"].type == Json::Str);
        const auto revision = j["revision"].str;
        CHECK(!revision.empty() && revision != previous);
        previous = revision;
        auto receipt = [&](const std::string &session, const char *owner, const char *status) {
          JsonWriter w;
          w.obj().key("t").str("ll125_ack").key("feature").str("materials").key("v").integer(1)
              .key("version").integer(1).key("peer").str("test").key("scene").str("room")
              .key("session").str(session).key("revision").str(revision).key("owner").str(owner)
              .key("status").str(status).end();
          return s.receive(id, w.out);
        };
        counts(1, n, 0);
        CHECK(!receipt("stale", "42", "applied"));
        CHECK(!receipt(binding.session, "41", "applied"));
        CHECK(!receipt(binding.session, "42", "queued"));
        counts(1, n, 0);
        const char *status = n ? "rejected" : "applied";
        CHECK(receipt(binding.session, "42", status));
        CHECK(!receipt(binding.session, "42", status));
        counts(0, 1, n);
      }
      CHECK(s.material(server, 42, 2, 3, 19, fields));
      counts(1, 1, 1);
      for (int i = 1; i < 48; ++i) CHECK(s.material(server, 100 + i, 2, 3, 19, fields));
      CHECK(!s.material(server, 500, 2, 3, 19, fields));
      CHECK(!s.resume_descriptors());
      counts(48, 1, 1);
      CHECK(!s.observe(id, hello, "gallery").empty());
      counts(0, 0, 0);
    }
  });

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
