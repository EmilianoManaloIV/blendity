// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/integration.h"
#include "../../src/editor/vg124/manifest.h"

void run_vg124_1026_tests() {
  using vg124::EditorPage;
  using vg124::editor_state;

  test("1026: Volume Groups takes focus, follows mouse tabs and releases selection intact on Escape", [] {
    Editor ed;
    ed.init_headless(1280, 800);
    ed.command("create Cube");
    ed.step_frame_headless();
    const auto selection = ed.volume_selection();
    const auto depth = ed.undo_depth_for_test();
    CHECK(!selection.empty());
    const auto names = ed.palette_names_for_test("Volume Groups");
    CHECK(std::find(names.begin(), names.end(), "Volume Groups") != names.end());
    ed.record_buttons_for_test(true);
    ed.command("volume_groups");
    r34_steps(ed, 3);
    auto &state = editor_state(ed);
    CHECK(state.open && state.page == EditorPage::Browser);
    CHECK(ed.ui_for_test().has_focus());
    Recti button{};
    CHECK(ed.button_rect_for_test("Manage", button));
    if (!button.empty()) r34_click(ed, button.x + button.w / 2, button.y + button.h / 2);
    CHECK(state.page == EditorPage::Manage);
    platform::Event escape{};
    escape.type = platform::EventType::KeyDown;
    escape.key = platform::KEY_ESCAPE;
    ed.step_frame_headless({escape});
    CHECK(!state.open);
    CHECK(ed.volume_selection() == selection);
    CHECK(ed.undo_depth_for_test() == depth);
    CHECK(ed.scene().volume_groups.groups.empty());
  });

  test("1026: Empty scenes tolerate missing targets and invalid commands, Play disables edits", [] {
    Editor ed;
    ed.init_headless(1024, 720);
    ed.clear_selection_for_test();
    auto &state = editor_state(ed);
    ed.command("volume_groups unknown");
    ed.command("volume_groups generate extra");
    CHECK(!state.open);
    vg124::open_editor(ed, EditorPage::Inspector, 987654);
    r34_steps(ed, 2);
    CHECK(!state.active);
    ed.command("volume_groups pick");
    CHECK(state.page == EditorPage::Pick);
    ed.command("volume_groups generate");
    CHECK(state.page == EditorPage::Generate);
    CHECK(ed.volume_editable());
    ed.command("play");
    CHECK(!ed.volume_editable());
    ed.command("volume_groups manage");
    ed.step_frame_headless();
    CHECK(state.page == EditorPage::Manage);
    ed.command("volume_groups trace");
    ed.step_frame_headless();
    CHECK(state.page == EditorPage::Trace);
    ed.command("stop");
    ed.command("volume_groups close");
    CHECK(!state.open && ed.volume_editable());
    CHECK(ed.scene().volume_groups.groups.empty());
    CHECK(ed.scene().volume_groups.members.empty());
  });

  test("1026: One Undo removes a group and preserves the Trigger Box and collider overlay", [] {
    Editor ed;
    ed.init_headless(1024, 720);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *cube = ed.selected_object();
    CHECK(cube);
    if (!cube) return;
    const auto id = cube->id;
    std::string report;
    CHECK(ed.set_collision_type(id, CollisionType::Bounds, true, report));
    ed.step_frame_headless();
    CHECK(cube->children.size() == 1);
    if (cube->children.empty()) return;
    const auto trigger = cube->children.front()->id;
    const auto depth = ed.undo_depth_for_test();
    ed.auto_colliders().overlay.mode = ac123::OverlayMode::Collision;
    ed.command("volume_groups overlay");
    CHECK(editor_state(ed).overlay && ed.auto_colliders().overlay.mode == ac123::OverlayMode::Collision);
    vg124::GroupCommand command;
    command.label = "Landing";
    const auto result = vg124::apply_group_command(ed.scene().volume_groups, ed.scene().volume_profiles, command);
    CHECK(result.changed && result.group);
    if (!result.changed) return;
    ed.volume_commit("Create Volume Group");
    vg124::open_editor(ed, EditorPage::Browser, result.group);
    ed.step_frame_headless();
    CHECK(ed.undo_depth_for_test() == depth + 1);
    CHECK(vg124::find_group(ed.scene().volume_groups, result.group));
    ed.command("undo");
    ed.step_frame_headless();
    CHECK(ed.undo_depth_for_test() == depth);
    CHECK(!editor_state(ed).active && ed.scene().volume_groups.groups.empty());
    CHECK(ed.scene().find(trigger) && ed.scene().find(trigger)->parent == ed.scene().find(id));
    ed.command("redo");
    CHECK(vg124::find_group(ed.scene().volume_groups, result.group));
  });

  test("1026: Volume visibility and page are local to each editor", [] {
    auto first = std::make_unique<Editor>();
    first->init_headless(800, 600);
    first->command("volume_groups trace");
    first->command("volume_groups overlay");
    Editor second;
    second.init_headless(800, 600);
    CHECK(editor_state(*first).open && editor_state(*first).overlay);
    CHECK(!editor_state(second).open && !editor_state(second).overlay);
  });

  test("1026: Console exports a quoted volume path and previews without importing", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *cube = ed.selected_object();
    CHECK(cube);
    if (!cube) return;
    vg124::Member box;
    box.id = 21;
    box.owner = cube->id;
    box.shape = vg124::Shape::Box;
    vg124::Group hall;
    hall.id = 31;
    hall.label = "Hall";
    hall.members = {box.id};
    ed.scene().volume_groups = {{box}, {hall}};
    ed.volume_commit("Add Hall");
    const auto path = fs::join(test_dir(), "1026 Hall export.vgmanifest");
    const auto bad = fs::join(test_dir(), "1026 Hall export.txt");
    ed.command("volume_groups manifest_export \"" + path + "\"");
    const auto report = vg124::preview_manifest(path, vg124::manifest_meshes(ed.scene()));
    CHECK(report.valid && report.groups.size() == 1 && report.groups.front().group == hall.id);
    ed.command("volume_groups manifest_export \"" + bad + "\"");
    CHECK(!fs::exists(bad));

    ed.command("undo");
    CHECK(ed.scene().volume_groups.groups.empty());
    const auto before = save_scene_text(ed.scene());
    const auto depth = ed.undo_depth_for_test();
    std::vector<LogEntry> log;
    const auto start = Log::fetch(0, log);
    log.clear();
    ed.command("volume_groups manifest_preview \"" + path + "\"");
    Log::fetch(start, log);
    CHECK(std::any_of(log.begin(), log.end(), [](const LogEntry &line) {
      return line.text.find("Volume manifest valid=yes") != std::string::npos;
    }));
    CHECK(save_scene_text(ed.scene()) == before && ed.undo_depth_for_test() == depth);
  });
}
