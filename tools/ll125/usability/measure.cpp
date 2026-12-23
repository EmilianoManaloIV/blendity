// SPDX-License-Identifier: GPL-2.0-or-later
// One isolated editor per invocation. run.py supplies the working directory.
#include "../../../src/editor/editor.h"
#include "../../../src/core/net_server.h"
#include "../../../src/research/research.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace bl;
using namespace bl::platform;

void verify(bool ok, const std::string &why) {
  if (!ok) throw std::runtime_error(why);
}

const char *action(const Event &e) {
  switch (e.type) {
    case EventType::MouseMove: return "move";
    case EventType::MouseDown: return "down";
    case EventType::MouseUp: return "up";
    case EventType::Wheel: return "wheel";
    case EventType::KeyUp: return "release";
    case EventType::KeyDown:
      if (e.key == KEY_ESCAPE) return "escape";
      if (e.key == KEY_F6) return "focus";
      if (e.key == KEY_TAB) return e.mods & MOD_SHIFT ? "back" : "tab";
      if (e.key == KEY_ENTER) return "enter";
      return "other";
    default: return "idle";
  }
}

struct Journey {
  Editor ed;
  EditorWindow *window = nullptr;
  std::ofstream log{"events.tsv"};
  std::vector<uint64_t> selection;
  size_t undo = 0;
  bool keyboard = false;
  std::string report;
  int frame = 0;

  void step(Event e = {}) {
    ed.step_window_headless(window->id, e.type == EventType::Invalid ? std::vector<Event>{} : std::vector<Event>{e});
    ++frame;
    const Recti f = window->ui.focus_rect();
    log << frame << '\t' << action(e) << '\t' << e.key << '\t' << e.mods << '\t'
        << e.x << '\t' << e.y << '\t' << e.wheel_y << '\t'
        << f.x << '\t' << f.y << '\t' << f.w << '\t' << f.h << '\t' << ed.undo_steps_for_test() << '\n';
    verify(ed.volume_selection() == selection && ed.undo_steps_for_test() == undo, "selection or undo drift");
  }

  void key(int code, int mods = 0) {
    Event e{};
    e.type = EventType::KeyDown;
    e.key = code;
    e.mods = mods;
    step(e);
    e.type = EventType::KeyUp;
    step(e);
    step();
  }

  Recti find(const std::string &name) const {
    const auto &buttons = window->ui.button_rects;
    auto it = buttons.find(name);
    return it == buttons.end() ? Recti{} : it->second;
  }

  bool visible(Recti r) const {
    return !r.empty() && r.intersect(ed.window_rect_for_test(WindowKind::LiveLink)) == r;
  }

  void capture(const std::string &name) {
    const Image &im = window->fb;
    verify(write_png(name + ".png", im.pixels.data(), im.width, im.height, im.width), "PNG write");
    auto gray = im.pixels;
    for (auto &p : gray) {
      const auto y = (54 * ((p >> 16) & 255) + 183 * ((p >> 8) & 255) + 19 * (p & 255)) >> 8;
      p = 0xff000000u | y * 0x010101u;
    }
    verify(write_png(name + "-gray.png", gray.data(), im.width, im.height, im.width), "gray PNG write");
  }

  void activate(const std::string &name, const std::string &shot, bool back = false) {
    log << "seek\t" << name << std::endl;
    if (keyboard && window->ui.focus_rect().empty()) key(KEY_F6);
    for (int i = 0; i < 120; ++i) {
      const Recti r = find(name);
      verify(!r.empty(), "missing control " + name);
      const Recti f = window->ui.focus_rect();
      if (keyboard && (f.x != r.x || f.y != r.y || f.w != r.w || f.h != r.h)) {
        key(KEY_TAB, back ? MOD_SHIFT : 0);
        continue;
      }
      Event e{};
      e.x = r.x + r.w / 2;
      e.y = r.y + r.h / 2;
      if (!visible(r)) {
        if (keyboard) {
          step();
          continue;
        }
        e.type = EventType::MouseMove;
        e.y = window->fb.height / 2;
        step(e);
        e.type = EventType::Wheel;
        e.wheel_y = r.y < ed.window_rect_for_test(WindowKind::LiveLink).y ? 1.f : -1.f;
        step(e);
        step();
        continue;
      }
      log << "target\t" << shot << '\t' << frame << '\t' << r.x << '\t' << r.y << '\t' << r.w << '\t' << r.h << std::endl;
      capture(shot);
      if (keyboard) key(KEY_ENTER);
      else {
        for (auto type : {EventType::MouseMove, EventType::MouseDown, EventType::MouseUp}) {
          e.type = type;
          step(e);
        }
        step();
      }
      return;
    }
    throw std::runtime_error("clipped or unreachable " + name);
  }

  void join(net::LineClient &peer, const std::string &hello, const std::string &label) {
    verify(peer.connect(ed.livelink_for_test()->port()) && peer.send(hello), "loopback hello");
    for (int i = 0; i < 100 && find(label).empty(); ++i) step();
    verify(!find(label).empty(), "missing peer " + label);
    log << "observed\t" << label << std::endl;
  }

  void run(std::string theme, int dpi, int width, bool keys) {
    keyboard = keys;
    ed.init_headless(800, 640);
    ed.livelink_stop();
    ed.command("theme " + theme);
    ed.command("create Cube");
    ed.command("save Assets/Scenes/Journey.scene");
    verify(!ed.scene().path.empty(), "scratch fixture save");
    ed.step_frame_headless();
    verify(ed.theme_name_for_test() == theme, "theme");
    selection = ed.volume_selection();
    undo = ed.undo_steps_for_test();
    verify(!selection.empty() && undo, "fixture edit");
    ed.set_ui_scale_for_test(dpi / 100.f);
    const int id = ed.open_window_for_test(WindowKind::LiveLink, width * dpi / 100, 6 * dpi);
    verify(id > 0, "detached window");
    window = ed.window_for_test(id);
    verify(window != nullptr, "Live Link dock");

    window->ui.record_buttons = true;
    window->ui.clipboard_set = [this](const std::string &value) { report = value; };
    verify(ed.livelink_start(0), "ephemeral listener");
    step();
    step();
    verify(window->ui.px(100) == dpi, "scale");
    log << "case\t" << theme << '\t' << dpi << '\t' << width << '\t' << (keys ? "keyboard" : "pointer") << std::endl;
    net::LineClient old, fresh;
    const std::string legacy = "livelink:client Unity 6000 (bridge 1.2.4)";
    join(old, R"({"t":"client","app":"Unity 6000","bridge":"1.2.4"})", legacy);
    activate("livelink:peer:godot", "godot");
    verify(!find("livelink:selected:godot").empty(), "Godot selection");
    activate("livelink:peer:unity", "unity", true);
    verify(!find("livelink:selected:unity").empty() && !find(legacy).empty(), "legacy selection");
    activate("Enable identity", "identity");
    verify(find("Enable identity").empty(), "identity unavailable");
    activate("livelink:reconnect", "reconnect", true);
    verify(ed.livelink_for_test()->running() && find(legacy).empty(), "legacy still connected");
    join(fresh, R"({"t":"client","app":"Unity 6001","bridge":"1.2.5","ll125":"1|unity-a|ready|lights=1"})",
         "livelink:client Unity 6001 (bridge 1.2.5)");
    verify(find(legacy).empty(), "stale peer");
    for (int i = 0; i < 100 && find("Copy diagnostics").empty(); ++i) step();
    activate("Copy diagnostics", "diagnostics");
    verify(report.find("Live Link compatibility v1\n1. ") == 0, "no diagnostic rows");
    std::ofstream("diagnostics.txt") << report;
    report.clear();
    activate("Bake scene...", "preflight");
    verify(!find("Start bake").empty(), "no explicit bake confirmation");
    activate("Keep current", "decline");
    verify(!ed.baking_for_test() && !find("Bake scene...").empty() && find("Start bake").empty(),
           "preflight dismissal started work");
    activate("Compare captures", "compare");
    activate("Zoom +", "zoom");
    activate("Reset", "reset");
    activate("Copy JSON report", "export", true);
    verify(!report.empty(), "comparison report");
    std::ofstream("views.json") << report;
    if (keyboard) {
      key(KEY_ESCAPE);
      verify(window->ui.focus_rect().empty(), "Escape trapped");
      key(KEY_F6);
      verify(!window->ui.focus_rect().empty(), "focus recovery");
    }
    capture("recovered");
    ed.livelink_stop();
    // Prove the preserved undo entry still refers to the fixture edit.
    const auto cube = selection.back();
    ed.command("undo");
    verify(!ed.scene().find(cube) && ed.undo_steps_for_test() + 1 == undo, "undo fixture");
    log << "undo\t" << cube << std::endl;
    ed.command("redo");
    verify(ed.scene().find(cube) && ed.undo_steps_for_test() == undo, "redo fixture");
    log << "redo\t" << cube << std::endl;
    ed.command("save Assets/Scenes/Journey.scene");
    const auto path = ed.scene().path;
    verify(!path.empty(), "save scratch scene");
    auto offline = std::make_unique<Editor>();
    offline->init_headless(800, 640);
    verify(offline->open_scene_for_test(path) && offline->scene().find(cube) &&
           (!offline->livelink_for_test() || !offline->livelink_for_test()->running()), "offline reopen");
    log << "offline\t" << cube << std::endl;
    log << "complete\t" << frame << std::endl;
    verify(bool(log), "event log");
  }
};
}  // namespace

int main(int argc, char **argv) {
  try {
    verify(argc == 5 && std::getenv("BLENDITY_JOURNEY_SCRATCH"), "use run.py");
    bl::register_builtin_components();
    bl::research::register_features();
    auto journey = std::make_unique<Journey>();
    try {
      journey->run(argv[1], std::stoi(argv[2]), std::stoi(argv[3]), std::string(argv[4]) == "keyboard");
    } catch (...) {
      if (journey->window) journey->capture("failure");
      throw;
    }
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << std::endl;
    return 1;
  }
}
