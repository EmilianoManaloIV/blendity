// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <utility>

#include "../../src/editor/ll125/ll125_compare_ui.h"
#include "../../src/editor/ll125/ll125_workspace.h"

namespace {
namespace disk = std::filesystem;
disk::path workspace_fixture() {
  const auto run = test_run_dir(test_dir(), test_run_stamp(), std::random_device{}() % 100000u);
  auto project = disk::u8path(run) / "1083 project";
  disk::create_directories(project);
  return project;
}

// Locked 1132 Display captures. Digests are for the two 12-byte files below.
void write_pair(const disk::path &dir, const std::string &profile, const std::string &revision, bool locked) {
  auto display = [&](const std::string &app, const std::string &digest) {
    return R"({"Display":{"version":1,"profile":")" + app + R"(","image":")" + digest +
           R"(","build":"test","hardware":"gpu1","scene":"mansion","revision":")" + revision +
           R"(","camera":"door","pose":"pose1","frame":42,"time_us":1750000,"seed":7,)"
           R"("width":2,"height":2,"crop":[0,0,2,2],"eye":"Mono","projection":"Perspective",)"
           R"("near_m":0.1,"far_m":1000,"lens":50,"sensor_mm":36,"pixel_aspect":1,"shift_x":0,"shift_y":0,)"
           R"("output":"Display","exposure_ev":0,"color_space":"sRGB","view":"standard","filters":["bloom-v1"],)"
           R"("quality":"high","jitter":"off","denoise":"off"}})";
  };
  std::ofstream(dir / "reference.Display.rgb", std::ios::binary) << "abcdefghijkl";
  std::ofstream(dir / "destination.Display.rgb", std::ios::binary) << "mnopqrstuvwx";
  std::ofstream(dir / "pair.json") << R"({"locked":)" << (locked ? "true" : "false")
      << R"(,"calibrated":true,"route":"preview","reference":)"
      << display("Blendity", "d682ed4ca4d989c134ec94f1551e1ec580dd6d5a6ecde9f3d35e6e4a717fbde4")
      << R"(,"destination":)" << display(profile, "a9ff63d25df2d2d1ad036a3ed6aa32baa4c349c54fd35c6447be21f7ab7a8ef1")
      << "}";
}
void run_live_palette(Editor &ed, const std::string &query) {
  platform::Event key{};
  key.type = platform::EventType::KeyDown;
  key.key = platform::KEY_K;
  key.mods = platform::MOD_CTRL;
  ed.step_frame_headless({key});
  CHECK(ed.ui_for_test().any_popup_open());
  std::vector<platform::Event> input;
  for (char c : query) {
    platform::Event text{};
    text.type = platform::EventType::Text;
    text.codepoint = c;
    input.push_back(text);
  }
  ed.step_frame_headless(input);
  key.key = platform::KEY_ENTER;
  key.mods = 0;
  ed.step_frame_headless({key});
  ed.step_frame_headless();
}
}  // namespace

void run_ll125_1083_tests() {
  using bl::ll125::Workspace;
  test("1083: saved scenes opt into identity separately and never replace damaged markers", [] {
    const auto project = workspace_fixture();
    const auto scene = project / "first.scene", other = project / "second.scene";
    std::ofstream(scene) << "first";
    std::ofstream(other) << "second";
    Workspace ws;
    ws.scope(project.u8string(), "", 1);
    CHECK(!ws.enable_identity());
    ws.scope(project.u8string(), scene.u8string(), 2);
    CHECK(ws.token.empty() && !disk::exists(project / "first.scene.ll125"));
    CHECK(ws.enable_identity());
    const auto first = ws.token;
    CHECK(!first.empty());
    CHECK(ws.select("godot"));
    ws.confirm_bake = true;
    ws.scope(project.u8string(), other.u8string(), 3);
    CHECK(ws.active == 2 && !ws.confirm_bake && ws.token.empty());
    CHECK(ws.enable_identity() && ws.token != first);
    ws.scope(project.u8string(), scene.u8string(), 4);
    CHECK(ws.token == first);
    const auto identity = project / "first.scene.ll125" / "identity";
    std::ofstream(identity) << "broken";
    ws.scope(project.u8string(), scene.u8string(), 5);
    CHECK(ws.token.empty() && !ws.enable_identity());
    CHECK(disk::file_size(identity) == 6);
    const auto outside = project / "outside.scene";
    std::ofstream(outside) << "outside";
    ws.scope((project / "first.scene.ll125").u8string(), outside.u8string(), 6);
    CHECK(ws.token.empty() && !ws.enable_identity());
  });
  test("1083: reconnecting the same destination invalidates old pause and resume actions", [] {
    Workspace ws;
    ll125::Sessions sessions;
    const auto hello = R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|transport=1"})";
    CHECK(!sessions.observe(4, hello, "scene").empty());
    if (sessions.status().size() != 1) { CHECK(false); return; }
    const auto original = sessions.status().front();
    CHECK(ws.transfer(sessions, original, true));
    const auto paused = sessions.status().front();
    CHECK(paused.paused);
    sessions.forget(4);
    CHECK(!ws.transfer(sessions, paused, false));
    CHECK(!sessions.observe(4, hello, "scene").empty());
    if (sessions.status().size() != 1) { CHECK(false); return; }
    CHECK(!ws.transfer(sessions, original, true));
    CHECK(!sessions.status().front().paused);
    CHECK(ws.transfer(sessions, sessions.status().front(), true));
    CHECK(!ws.transfer(sessions, paused, false));
    CHECK(sessions.status().front().paused);
    CHECK(ws.transfer(sessions, sessions.status().front(), false));
    CHECK(!sessions.status().front().paused);
  });
  test("1083: project presets belong to the loaded peer and must be reloaded after switching", [] {
    const auto project = workspace_fixture(), scene = project / "room.scene";
    std::ofstream(scene) << "room";
    Workspace ws;
    ws.scope(project.u8string(), scene.u8string(), 1);
    CHECK(ws.enable_identity());
    ll125::Sessions sessions;
    sessions.observe(1, R"({"t":"client","ll125":"1|unity-a|ready|transport=1"})", ws.token);
    sessions.observe(2, R"({"t":"client","ll125":"1|unity-b|ready|transport=1"})", ws.token);
    const auto peers = sessions.status();
    CHECK(peers.size() == 2);
    if (peers.size() != 2) return;
    CHECK(!ws.preset(peers[0], true));
    CHECK(ws.preset(peers[0], false));
    ws.draft.exclude.insert("lights");
    CHECK(!ws.preset(peers[1], true));
    CHECK(ws.preset(peers[0], true));
    CHECK(ws.preset(peers[1], false) && ws.draft.allows("lights"));
    CHECK(ws.preset(peers[0], false) && !ws.draft.allows("lights"));
    CHECK(ws.select("blender") && ws.select("unity"));
    CHECK(!ws.preset(peers[0], true));
    CHECK(ws.preset(peers[0], false));
    std::ofstream(project / "room.scene.ll125" / "identity") << "broken";
    CHECK(!ws.preset(peers[0], true));
    ws.scope(project.u8string(), "", 2);
    CHECK(!ws.preset(peers[0], true) && !ws.preset(peers[0], false));
  });
  test("1083: comparison accepts verified locked pairs sharing one reference and distinct destinations", [] {
    const auto dir = workspace_fixture();
    std::array<ll125::CompareInput, 5> frames{};
    write_pair(dir, "UnityUrp", "", true);
    CHECK(!ll125::load_capture_pair(dir.u8string(), frames));
    write_pair(dir, "UnityUrp", "rev1", false);
    CHECK(!ll125::load_capture_pair(dir.u8string(), frames));
    write_pair(dir, "UnityUrp", "rev1", true);
    std::ofstream(dir / "destination.Display.rgb", std::ios::binary) << "xnopqrstuvwx";
    CHECK(!ll125::load_capture_pair(dir.u8string(), frames));
    for (const auto &injection : {std::pair{"{", R"("sampler":null,)"},
                                  std::pair{R"("destination":{)", R"("seed_state":"unknown",)"},
                                  std::pair{R"("seed":7,)", R"("seed":null,)"},
                                  std::pair{R"("Display":{)", R"("sampler":{"version":2},)"}}) {
      write_pair(dir, "UnityUrp", "rev1", true);
      const auto file = dir / "pair.json";
      std::ifstream input(file);
      std::string bytes;
      std::getline(input, bytes);
      input.close();
      const std::string prefix = injection.first;
      const auto pos = bytes.find(prefix);
      CHECK(pos != std::string::npos);
      if (pos != std::string::npos) {
        bytes.insert(pos + prefix.size(), injection.second);
        std::ofstream(file) << bytes;
        CHECK(!ll125::load_capture_pair(dir.u8string(), frames));
      }
    }
    write_pair(dir, "UnityUrp", "rev1", true);
    CHECK(ll125::load_capture_pair(dir.u8string(), frames));
    CHECK(frames[0].frame.pixels.size() == 4 && frames[1].frame.pixels.size() == 4);
    CHECK(!frames[1].frame.has_depth);
    CHECK(!ll125::load_capture_pair(dir.u8string(), frames));
    write_pair(dir, "UnrealLumen", "rev2", true);
    CHECK(!ll125::load_capture_pair(dir.u8string(), frames));
    CHECK(frames[2].frame.pixels.empty());
    write_pair(dir, "UnrealLumen", "rev1", true);
    CHECK(ll125::load_capture_pair(dir.u8string(), frames));
    CHECK(frames[2].frame.look.profile == ll125::LookProfile::UnrealLumen);
  });
  test("1083: console targets only a current staged transfer session", [] {
    Editor ed;
    ed.init_headless(1024, 768);
    const bool started = ed.livelink_start(0);
    CHECK(started);
    if (!started) return;
    auto &sessions = ed.livelink_for_test()->sessions();
    const auto hello = R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|transport=1"})";
    sessions.observe(17, hello, "scene");
    const auto first = sessions.status();
    CHECK(first.size() == 1);
    if (first.size() != 1) return;
    const auto id = first.front().binding.session;
    ed.command("livelink pause " + id);
    CHECK(sessions.status().front().paused);
    ed.command("livelink resume " + id);
    CHECK(!sessions.status().front().paused);
    sessions.forget(17);
    sessions.observe(17, hello, "scene");
    ed.command("livelink pause " + id);
    const auto fresh = sessions.status();
    CHECK(fresh.size() == 1 && !fresh.front().paused && fresh.front().binding.session != id);
    ed.livelink_stop();
  });
  test("1083: offline destinations retain their labels and show listener failures", [] {
    const auto cards = Workspace::cards({}, 0, "port occupied");
    CHECK(cards[0].app == "Unity" && cards[1].app == "Unreal");
    CHECK(cards[2].app == "Godot" && cards[3].app == "Blender");
    for (const auto &card : cards) {
      CHECK(card.clients.empty());
      CHECK(card.error.find("port occupied") != std::string::npos);
    }
  });
  test("1083: legacy versions remain distinct and shared queued bytes are never assigned to one client", [] {
    const std::string version = "Unity 6000 (bridge 1.2.4)";
    const auto cards = Workspace::cards({"unity", version, "Godot 4", "Unrealistic", "a client"}, 123, "");
    CHECK(cards[0].clients.size() == 2);
    if (cards[0].clients.size() == 2) {
      CHECK(cards[0].clients[0].find("unknown") != std::string::npos);
      CHECK(cards[0].clients[1] == version);
    }
    CHECK(cards[1].clients.empty() && cards[3].clients.empty());
    CHECK(cards[2].clients.size() == 1 && cards[2].clients.front() == "Godot 4");
    for (int i : {0, 2}) {
      CHECK(cards[i].pending.find("unknown") != std::string::npos);
      CHECK(cards[i].error.find("unreported") != std::string::npos);
    }
    const auto next = Workspace::cards({"Blender 5"}, 123, "");
    CHECK(next[0].clients.empty() && next[2].clients.empty());
    CHECK(next[3].pending.find("123 B") != std::string::npos);
  });
  test("1083: inspect offline peers by keyboard at narrow and wide widths without editing the scene", [] {
    for (int width : {740, 1400}) {
      Editor ed;
      ed.init_headless(width, 760);
      ed.set_keymap_preset(width == 740 ? "Blender" : "Unity");
      ed.record_buttons_for_test(true);
      ed.livelink_stop();
      const auto steps = ed.undo_steps_for_test();
      const bool automatic = ed.livelink_autostart_pref_for_test();
      run_live_palette(ed, "inspect godot live link");
      Recti row;
      for (const std::string app : {"unity", "unreal", "godot", "blender"})
        CHECK(ed.button_rect_for_test("livelink:peer:" + app, row) && row.w > 0);
      CHECK(ed.button_rect_for_test("livelink:selected:godot", row));
      ed.step_frame_headless();
      const Recti panel = ed.window_rect_for_test(WindowKind::LiveLink);
      CHECK(ed.button_rect_for_test("livelink:selected:godot", row) && row.y >= panel.y &&
            row.bottom() <= panel.bottom() && row.x >= panel.x && row.right() <= panel.right());
      CHECK(ed.button_rect_for_test("livelink:start", row));
      CHECK(ed.button_rect_for_test("livelink:autostart", row));
      ed.command("livelink peer other");
      ed.command("livelink peer unity extra");
      ed.command("livelink reconnect godot");
      ed.step_frame_headless();
      CHECK(ed.button_rect_for_test("livelink:selected:godot", row));
      CHECK(!ed.livelink_for_test() || !ed.livelink_for_test()->running());
      CHECK(ed.undo_steps_for_test() == steps);
      CHECK(ed.livelink_autostart_pref_for_test() == automatic);
    }
  });
  test("1083: switching while a legacy bridge joins preserves it until Reconnect All", [] {
    Editor ed;
    ed.init_headless(1280, 800);
    ed.record_buttons_for_test(true);
    ed.command("livelink peer unity");
    const bool started = ed.livelink_start(0);
    CHECK(started);
    if (!started) return;
    const int port = ed.livelink_for_test()->port();
    net::LineClient client;
    CHECK(client.connect(port));
    CHECK(client.send(R"({"t":"client","app":"Unity 6000","bridge":"1.2.4"})"));
    ed.command("livelink peer blender");
    Recti row;
    const std::string label = "livelink:client Unity 6000 (bridge 1.2.4)";
    for (int i = 0; i < 80 && !ed.button_rect_for_test(label, row); ++i) ed.step_frame_headless();
    CHECK(ed.button_rect_for_test(label, row));
    CHECK(ed.button_rect_for_test("livelink:selected:blender", row));
    CHECK(ed.button_rect_for_test("livelink:reconnect", row));
    run_live_palette(ed, "reconnect all live link bridges");
    CHECK(ed.last_palette_command_for_test() == "livelink reconnect all");
    CHECK(ed.livelink_for_test()->running() && ed.livelink_for_test()->port() > 0);
    CHECK(!ed.button_rect_for_test(label, row));
    net::LineClient replacement;
    CHECK(replacement.connect(ed.livelink_for_test()->port()));
    CHECK(replacement.send(R"({"t":"client","app":"Unity 6001"})"));
    const std::string fresh = "livelink:client Unity 6001";
    for (int i = 0; i < 80 && !ed.button_rect_for_test(fresh, row); ++i) ed.step_frame_headless();
    CHECK(ed.button_rect_for_test(fresh, row));
    CHECK(!ed.button_rect_for_test(label, row));
    ed.livelink_stop();
  });
}
