// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/report_views.h"
#include "../src/editor/report_store.h"
#include "../src/core/diagnostic_events.h"
#include <algorithm>

namespace {
struct ReportWindow {
  Editor ed;
  std::string clipboard;

  ReportWindow(int width, int height) {
    ed.init_headless(width, height);
    ed.record_buttons_for_test(true);
    auto &ui = const_cast<ui::Context &>(ed.ui_for_test());
    ui.clipboard_set = [&](const std::string &s) { clipboard = s; };
    ui.clipboard_get = [&] { return clipboard; };
    ed.step_frame_headless();
  }

  ~ReportWindow() { reports::close(); }

  void key(int code, int mods = 0) {
    platform::Event e{};
    e.type = platform::EventType::KeyDown;
    e.key = code;
    e.mods = mods;
    ed.step_frame_headless({e});
    e.type = platform::EventType::KeyUp;
    ed.step_frame_headless({e});
  }

  void move(int x, int y) {
    platform::Event e{};
    e.type = platform::EventType::MouseMove;
    e.x = x;
    e.y = y;
    ed.step_frame_headless({e});
  }

  void click(Recti r, int button = 0) {
    CHECK(!r.empty());
    if (r.empty()) return;
    platform::Event e{};
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    move(e.x, e.y);
    e.button = button;
    e.type = platform::EventType::MouseDown;
    ed.step_frame_headless({e});
    e.type = platform::EventType::MouseUp;
    ed.step_frame_headless({e});
    ed.step_frame_headless();
  }

  void button(const std::string &label) {
    Recti r{};
    if (!ed.button_rect_for_test(label, r)) std::printf("Unavailable button %s\n", label.c_str());
    CHECK(ed.button_rect_for_test(label, r));
    click(r);
  }

  void check_menu(const std::string &action) {
    Recti r;
    CHECK(ed.button_rect_for_test(action, r));
    CHECK(!ed.button_rect_for_test("menu:Create AI Prompt", r));
    CHECK(!ed.button_rect_for_test("AI Prompt", r));
    CHECK(!reports::visible());
    key(platform::KEY_ESCAPE);
  }
};
}  // namespace

void tests_report_integration() {
  test("Crash Reports keeps the narrow editor's scene intact", [] {
    ReportWindow w(740, 510);
    const auto serial = w.ed.scene().serial;
    w.ed.command("reports");
    w.ed.step_frame_headless();
    CHECK(reports::visible());
    w.key(platform::KEY_DELETE);
    CHECK(w.ed.scene().serial == serial);
    w.key(platform::KEY_ESCAPE);
    CHECK(!reports::visible());
  });

  test("Old shortcuts and right-click menus leave Hierarchy, Inspector and tab actions available", [] {
    for (const char *preset : {"Unity", "Blender"}) {
      ReportWindow w(1200, 800);
      w.ed.command(std::string("keymap ") + preset);
      w.ed.parse_keymap_overrides("edit.ai_prompt=Ctrl+Shift+F8;mode.edit_toggle=Ctrl+Shift+E");
      CHECK(w.ed.shortcut_text_for_test("edit.ai_prompt").empty());
      CHECK(w.ed.shortcut_text_for_test("mode.edit_toggle") == "Ctrl+Shift+E");
      CHECK(w.ed.keymap_overrides_text().find("edit.ai_prompt") == std::string::npos);
      w.ed.command("select Cube");
      w.ed.step_frame_headless();
      const auto selection = w.ed.volume_selection();
      int x = 0, y = 0;
      CHECK(w.ed.hierarchy_row_for_test("Cube", x, y));
      w.move(x, y);
      for (int code : {platform::KEY_F11, platform::KEY_F8}) {
        w.key(code, platform::MOD_CTRL | platform::MOD_SHIFT);
        CHECK(!reports::visible());
      }
      CHECK(w.ed.volume_selection() == selection);
      std::vector<LogEntry> messages;
      const auto start = Log::fetch(0, messages);
      messages.clear();
      w.ed.command("prompt");
      Log::fetch(start, messages);
      CHECK(std::any_of(messages.begin(), messages.end(), [](const LogEntry &entry) {
        return entry.text.find("Unknown command 'prompt'") != std::string::npos;
      }));
      w.ed.step_frame_headless();
      CHECK(!reports::visible());
      w.button("menubar:Window");
      Recti r;
      CHECK(!w.ed.button_rect_for_test("menu:AI Prompt", r));
      w.check_menu("menu:Crash Reports");
      w.click({x, y, 1, 1}, 1);
      w.check_menu("menu:Rename");
      CHECK(w.ed.button_rect_for_test("label:Position", r));
      w.click(r, 1);
      w.check_menu("menu:Reset to Default");
      w.click(w.ed.tab_rect_for_test(WindowKind::Scene), 1);
      w.check_menu("menu:Close Tab");
    }
  });

  test("Scene view right-button navigation leaves the viewport free of popups", [] {
    ReportWindow w(1200, 800);
    w.ed.command("feel Unity");
    const Recti view = w.ed.scene_view_rect();
    const int x = view.x + view.w / 2, y = view.y + view.h / 2;
    w.click({x, y, 1, 1}, 1);
    CHECK(!w.ed.ui_for_test().any_popup_open());
    w.move(x, y);
    platform::Event e{};
    e.button = 1;
    e.x = x;
    e.y = y;
    e.type = platform::EventType::MouseDown;
    w.ed.step_frame_headless({e});
    const float yaw = w.ed.scene_camera_for_test().yaw;
    w.move(x + 30, y);
    e.x = x + 30;
    e.type = platform::EventType::MouseUp;
    w.ed.step_frame_headless({e});
    CHECK(std::fabs(w.ed.scene_camera_for_test().yaw - yaw) > 1.f);
    CHECK(!w.ed.ui_for_test().any_popup_open());
    CHECK(!reports::visible());
  });

  test("Animation keys keep their tangent menu and Delete Keys action", [] {
    ReportWindow w(1500, 1000);
    w.ed.command("layout Animation");
    w.ed.command("select Cube");
    w.ed.command("anim new ReportKeys");
    w.ed.command("anim key . Position 1 0 0");
    w.ed.command("anim key . Position 1 20 1");
    w.ed.command("anim key . Position 1 40 0");
    for (int i = 0; i < 2; ++i) w.ed.step_frame_headless();
    w.button("Curves");
    for (int i = 0; i < 2; ++i) w.ed.step_frame_headless();
    int x = 0, y = 0;
    const bool point = w.ed.anim_curve_point_for_test(0, 20, -1, x, y);
    CHECK(point);
    if (!point) return;
    w.click({x, y, 1, 1}, 1);
    Recti r;
    CHECK(w.ed.button_rect_for_test("menu:Flat", r));
    CHECK(!w.ed.button_rect_for_test("AI Prompt", r));
    w.button("Delete Keys");
    const auto clip = w.ed.anim_clip_for_test();
    const auto *track = clip ? clip->find("", "Position", 1) : nullptr;
    CHECK(track && track->keys.size() == 2 && track->key_at(20) < 0);
    CHECK(track && track->key_at(0) >= 0 && track->key_at(40) >= 0);
  });

  test("Crash Reports consumes the alert on display and keeps the report available to copy and pin", [] {
    ReportWindow w(740, 510);
    const char *original = std::getenv("BLENDITY_PREFS_DIR");
    const std::string prefs = original ? original : "";
    set_env("BLENDITY_PREFS_DIR", fs::join(test_dir(), "report-window"));
    const auto root = diagnostics::directory();
    CHECK(fs::make_dirs(root));
    const auto report = fs::join(root, "1551-42.report");
    const auto marker = fs::join(root, "1551-42.new");
    CHECK(fs::write_file(report, "Blendity report 1\nSession: 1551-42\nOutcome: Unexpected exit\n"
                                 "Last action: Save started\npassword=private123\n"));
    CHECK(fs::write_file(marker, ""));
    w.button("menubar:Window");
    CHECK(fs::exists(marker));
    w.button("menu:Crash Reports");
    CHECK(reports::visible());
    CHECK(!fs::exists(marker));
    w.button("Copy Report");
    CHECK(w.clipboard.find("Save started") != std::string::npos);
    CHECK(w.clipboard.find("private123") == std::string::npos);
    w.button("Pin");
    CHECK(fs::exists(report));
    CHECK(fs::exists(fs::join(root, "1551-42.pin")));
    w.button("Close");
    CHECK(!reports::visible());
    w.clipboard.clear();
    w.ed.command("reports");
    w.ed.step_frame_headless();
    Recti pinned;
    for (const auto &button : w.ed.ui_for_test().button_rects)
      if (button.first.find("Pinned  ") == 0 && button.first.find("1551-42") != std::string::npos)
        pinned = button.second;
    w.click(pinned);
    w.button("Copy Report");
    CHECK(w.clipboard.find("Save started") != std::string::npos);
    CHECK(w.clipboard.find("private123") == std::string::npos);
    w.button("Limits");
    w.button("Apply Limits");
    CHECK(fs::exists(fs::join(root, "events.cfg")));
    CHECK(fs::exists(fs::join(root, "report_limits.cfg")));
    CHECK(fs::exists(fs::join(root, "1551-42.pin")));
    w.button("Close");
    set_env("BLENDITY_PREFS_DIR", prefs);
  });

  test("Copied crash reports hide private paths and credentials", [] {
    const auto text = reports::redact("Failed join\nC:\\Users\\Private\\scene\npassword=sample\n"
                                      "Authorization: Bearer sample\n/home/artist/test\nSmart Combine");
    CHECK(text.find("Private") == std::string::npos);
    CHECK(text.find("sample") == std::string::npos);
    CHECK(text.find("artist") == std::string::npos);
    CHECK(text.find("Failed join\n[redacted]") != std::string::npos);
    CHECK(text.find("Smart Combine") != std::string::npos);
  });


  test("Crash history keeps pinned reports and ignores damaged records and scene files", [] {
    const char *original = std::getenv("BLENDITY_PREFS_DIR");
    const std::string prefs = original ? original : "";
    set_env("BLENDITY_PREFS_DIR", fs::join(test_dir(), "report-history"));
    const auto root = diagnostics::directory();
    CHECK(fs::make_dirs(root));
    const auto report = fs::join(root, "123-456.report");
    const auto marker = fs::join(root, "123-456.new");
    const auto scene = fs::join(root, "scene.blendity");
    const auto backup = fs::join(root, "scene.bak");
    CHECK(fs::write_file(report, "Blendity report 1\nSession: 123-456\nOutcome: Unexpected exit\n"));
    CHECK(fs::write_file(marker, ""));
    CHECK(fs::write_file(fs::join(root, "123-457.report"), "Blendity report 1\nSession: 123-457\n"));
    CHECK(fs::write_file(scene, "scene"));
    CHECK(fs::write_file(backup, "backup"));
    reports::History history;
    history.load();
    CHECK(history.days == 30);
    CHECK(history.records.size() == 1);
    if (history.records.size() == 1) {
      auto &r = history.records.front();
      CHECK(r.fresh && reports::pending());
      {
        auto lease = diagnostics::claim_history();
        CHECK(lease && !history.pin(r));
      }
      CHECK(history.pin(r));
      CHECK(history.dismiss(r));
      CHECK(!reports::pending());
      history.load();
      CHECK(history.records.size() == 1 && history.records.front().pinned);
      if (!history.records.empty()) CHECK(history.erase(history.records.front()));
    }
    std::string bytes;
    CHECK(fs::read_file(scene, bytes) && bytes == "scene");
    CHECK(fs::read_file(backup, bytes) && bytes == "backup");
    set_env("BLENDITY_PREFS_DIR", prefs);
  });
}
