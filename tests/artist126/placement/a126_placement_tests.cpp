// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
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
    for (ET type : {ET::MouseMove, ET::MouseDown, ET::MouseUp}) {
      platform::Event event{};
      event.type = type;
      event.x = r.x + r.w / 2;
      event.y = r.y + r.h / 2;
      ed.step_frame_headless({event});
      CHECK(ed.room_tool_stage_for_test() == 0);
    }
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

void test_a126_placement() {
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
  });
}
