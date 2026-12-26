// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/core/project_files.h"
#include "../../../src/editor/artist126/settings/a126_settings_store.h"
#include "../../../src/editor/artist126/placement/a126_placement_mode.h"

namespace {

struct PlacementProject {
  std::string root = asset_root();
  std::string project = std::getenv("BLENDITY_PROJECT") ? std::getenv("BLENDITY_PROJECT") : "";
  ~PlacementProject() {
    set_env("BLENDITY_PROJECT", project);
    set_asset_root(root);
  }
};

using bl::artist126::settings::Scope;
using bl::artist126::settings::Store;

void click_placement(Editor &ed, Recti r, const char *expected) {
  using ET = platform::EventType;
  for (ET type : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) {
    platform::Event event{};
    event.type = type;
    event.x = r.x + r.w / 2;
    event.y = r.y + r.h / 2;
    ed.step_frame_headless({event});
    CHECK(ed.room_tool_stage_for_test() == 0);
  }
  CHECK(ed.room_tool_label_for_test() == expected);
}

void visit_placement(const std::string &path, const char *expected, const char *choose) {
  set_env("BLENDITY_PROJECT", path);
  Editor ed;
  ed.init_headless(1366, 768);
  ed.ui_mut_for_test().record_buttons = true;
  ed.command("tool room");
  ed.step_frame_headless();
  ed.step_frame_headless();
  CHECK(ed.room_tool_label_for_test() == expected);
  const auto objects = ed.scene().object_count();
  using ET = platform::EventType;
  for (const char *label : {"Free", "Blockout", "Editor"}) {
    Recti r{};
    const bool found = ed.button_rect_for_test(label, r);
    CHECK(found);
    if (!found || !choose || std::string(label) != choose) continue;
    click_placement(ed, r, choose);
    ed.step_frame_headless();
    CHECK(ed.room_tool_label_for_test() == choose);
  }
  ed.command("blockout roomopt placement invalid");
  ed.step_frame_headless();
  CHECK(ed.room_tool_label_for_test() == (choose ? choose : expected));
  platform::Event escape{};
  escape.type = ET::KeyDown;
  escape.key = platform::KEY_ESCAPE;
  ed.step_frame_headless({escape});
  CHECK(!ed.room_tool_active_for_test());
  CHECK(ed.scene().object_count() == objects);
}

}  // namespace

void test_a126_placement_snap();

void test_a126_placement() {
  test_a126_placement_snap();
  test("Placement choices keep their project keys and unknown values fall back to Blockout", [] {
    namespace placement = bl::artist126::placement;
    CHECK(placement::mode("") == placement::Mode::Blockout);
    CHECK(placement::mode("unknown") == placement::Mode::Blockout);
    CHECK(placement::mode("free") == placement::Mode::Free);
    CHECK(placement::mode("editor") == placement::Mode::Editor);
    CHECK(placement::mode("blockout") == placement::Mode::Blockout);
    for (const auto &choice : placement::choices) CHECK(placement::mode(choice.key) == choice.id);
  });
  test("Draw Piece remembers viewport placement per project without starting a footprint", [] {
    PlacementProject restore;
    const auto base = fs::join(test_dir(), "placement-" + std::to_string(test_run_stamp()));
    visit_placement(base + "-a", "Blockout", "Free");
    visit_placement(base + "-b", "Blockout", "Editor");
    visit_placement(base + "-a", "Free", "Blockout");
    visit_placement(base + "-b", "Editor", nullptr);
    visit_placement(base + "-a", "Blockout", nullptr);
  });
  test("Free, Ctrl and Editor with snaps off keep the same off-grid footprint and Esc cancels it", [] {
    PlacementProject restore;
    set_env("BLENDITY_PROJECT", fs::join(test_dir(), "drag-" + std::to_string(test_run_stamp())));
    Editor ed;
    ed.init_headless(1600, 1000);
    std::vector<GameObject *> roots;
    ed.scene().for_each([&](GameObject &g) { if (!g.parent) roots.push_back(&g); });
    ed.scene().destroy(roots);
    ed.clear_selection_for_test();
    ed.command("camera 10 70 14 0 0 0");
    ed.step_frame_headless();
    ed.step_frame_headless();
    int ax = 0, ay = 0, bx = 0, by = 0;
    CHECK(ed.project_to_window({-2, 0, -1}, ax, ay));
    CHECK(ed.project_to_window({2.09f, 0, 1}, bx, by));
    using ET = platform::EventType;
    auto drag = [&](const char *mode, int mods) {
      ed.command(std::string("blockout roomopt placement ") + mode);
      ed.command("tool room");
      ed.step_frame_headless();
      auto send = [&](ET type, int x, int y) {
        platform::Event e{};
        e.type = type, e.x = x, e.y = y, e.mods = mods;
        ed.step_frame_headless({e});
      };
      send(ET::MouseMove, ax, ay);
      send(ET::MouseDown, ax, ay);
      send(ET::MouseMove, bx, by);
      CHECK(ed.room_tool_stage_for_test() == 1);
      const float width = ed.room_tool_preview_for_test().size.x;
      send(ET::MouseUp, bx, by);
      platform::Event esc{};
      esc.type = ET::KeyDown, esc.key = platform::KEY_ESCAPE;
      ed.step_frame_headless({esc});
      esc.type = ET::KeyUp;
      ed.step_frame_headless({esc});
      CHECK(!ed.room_tool_active_for_test() && ed.scene().object_count() == 0);
      return width;
    };
    const float raw = drag("free", 0);
    CHECK_NEAR(raw, 4.09f, 0.04f);
    CHECK_NEAR(drag("editor", 0), raw, 1e-4f);
    CHECK_NEAR(drag("blockout", platform::MOD_CTRL), raw, 1e-4f);
    CHECK_NEAR(drag("blockout", 0), 4.0f, 1e-4f);
  });
  test("Draw Piece saves and reloads all three placement choices as project settings", [] {
    for (const char *key : {"free", "blockout", "editor"}) {
      Store settings;
      CHECK(settings.set(Scope::Project, "", "placement", key));
      Store reopened;
      CHECK(reopened.load(settings.save()));
      CHECK(reopened.has_override(Scope::Project, "", "placement"));
      CHECK(reopened.get(Scope::Project, "", "placement") == key);
    }
  });
  test("Draw Piece keeps the current placement and preserves another editor's newer settings", [] {
    PlacementProject restore;
    const auto path = fs::join(test_dir(), "placement-stale-" + std::to_string(test_run_stamp()));
    set_env("BLENDITY_PROJECT", path);
    Editor ed;
    ed.init_headless(1366, 768);
    ed.ui_mut_for_test().record_buttons = true;
    ed.command("blockout roomopt placement free");
    ed.command("tool room");
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK(ed.room_tool_label_for_test() == "Free");

    std::string previous;
    CHECK(project_files::read_artist_settings(path, previous));
    Store external;
    CHECK(external.load(previous));
    CHECK(external.get(Scope::Project, "", "placement") == "free");
    CHECK(external.set(Scope::Project, "", "placement", "editor"));
    CHECK(external.set(Scope::Project, "", "retention_days", "14"));
    const auto newer = external.save();
    CHECK(project_files::save_artist_settings(path, previous, newer));

    Recti r{};
    const bool found = ed.button_rect_for_test("Blockout", r);
    CHECK(found);
    if (found) click_placement(ed, r, "Free");
    ed.step_frame_headless();
    CHECK(ed.room_tool_label_for_test() == "Free");
    std::string after;
    CHECK(project_files::read_artist_settings(path, after));
    CHECK(after == newer);
  });
}
