// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"

namespace {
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
