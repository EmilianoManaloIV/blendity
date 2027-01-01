// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/scene/blockout_object.h"
#include "../src/scene/footsteps.h"

namespace {

// Preferences lives in a popup on the main window. Resolve the current
// rectangle after every wheel event, including when rows change height.
Recti button1633_preference(Editor &ed, const std::string &label, int occurrence = 0, const char *kind = "button") {
  for (int attempt = 0; attempt < 80; ++attempt) {
    int index = 0;
    bool scrolled = false;
    for (const auto &c : ed.ui_for_test().controls) {
      if (!c.layer || c.label != label || std::string(c.kind) != kind) continue;
      if (index++ != occurrence) continue;
      if (c.r.y >= c.clip.y && c.r.bottom() <= c.clip.bottom()) return c.r;
      Event wheel;
      wheel.type = EventType::Wheel;
      const auto popup = ed.top_popup_rect_for_test();
      wheel.x = popup.x + popup.w / 2;
      wheel.y = popup.y + popup.h / 2;
      const int distance = c.r.y < c.clip.y ? c.clip.y - c.r.y : c.clip.bottom() - c.r.bottom();
      wheel.wheel_y = std::max(-2.0f, std::min(2.0f, distance / (3.0f * ed.ui_for_test().row_h())));
      Event move = wheel;
      move.type = EventType::MouseMove;
      move.wheel_y = 0;
      ed.step_frame_headless({move});
      ed.step_frame_headless({wheel});
      ed.step_frame_headless();
      scrolled = true;
      break;
    }
    if (!scrolled) break;
  }
  std::printf("  Preference button unavailable: %s\n", label.c_str());
  CHECK(false);
  return {};
}

void button1633_click(Editor &ed, Recti rect) {
  if (rect.empty()) return;
  Event event;
  event.x = rect.x + rect.w / 2;
  event.y = rect.y + rect.h / 2;
  for (const auto type : {EventType::MouseMove, EventType::MouseDown, EventType::MouseUp}) {
    event.type = type;
    ed.step_frame_headless({event});
  }
  ed.step_frame_headless();
  ed.step_frame_headless();
}

void button1633_preferences(Editor &ed) {
  ed.init_headless(1500, 1000);
  ed.set_guides_for_test(false);
  ed.record_buttons_for_test(true);
  ed.command("preferences");
  for (int i = 0; i < 3; ++i) ed.step_frame_headless();
  CHECK(ed.prefs_open_for_test());
}

void button1633_text(Editor &ed, const std::string &hint, const std::string &value) {
  const auto field = button1633_preference(ed, hint, 0, "text");
  if (field.empty()) return;
  button1633_click(ed, field);
  CHECK(!ed.ui_for_test().edit_rect_for_test().empty());
  std::vector<Event> input;
  for (unsigned char c : value) {
    Event event;
    event.type = EventType::Text;
    event.codepoint = c;
    input.push_back(event);
  }
  ed.step_frame_headless(input);
  Event enter;
  enter.type = EventType::KeyDown;
  enter.key = KEY_ENTER;
  ed.step_frame_headless({enter});
  enter.type = EventType::KeyUp;
  ed.step_frame_headless({enter});
}

void button1633_scale(bool parent) {
  Controls p(WindowKind::Inspector, parent ? 320 : 480, parent ? 1.25f : 1.0f);
  p.start("blockout new");
  auto *piece = p.ed.active_object_for_test();
  CHECK(piece && piece->get<BlockoutPiece>());
  if (!piece || !piece->get<BlockoutPiece>()) return;
  auto *root = blockout_of_piece(*piece);
  CHECK(root);
  if (!root) return;
  const auto piece_id = piece->id;
  auto *target = parent ? root : piece;
  const auto target_id = target->id;
  const float before = piece->get<BlockoutPiece>()->size.x;
  target->set_local_scale({2, 1, 1});
  p.ed.select_for_test(target_id, false);
  p.ed.mark_changed_for_test("Scale an older Blockout");
  p.settle();
  const size_t steps = p.ed.undo_steps_for_test();
  p.click(parent ? "Apply Scale to Pieces" : "Apply Scale to Size");
  piece = p.ed.scene().find(piece_id);
  target = p.ed.scene().find(target_id);
  CHECK(piece && target && piece->get<BlockoutPiece>());
  if (!piece || !target || !piece->get<BlockoutPiece>()) return;
  CHECK_NEAR(target->local().scale.x, 1.0f, 0.0001f);
  CHECK_NEAR(piece->get<BlockoutPiece>()->size.x, 2.0f * before, 0.0001f);
  CHECK(p.ed.undo_steps_for_test() == steps + 1);
  p.start("undo");
  target = p.ed.scene().find(target_id);
  piece = p.ed.scene().find(piece_id);
  CHECK(target && piece && piece->get<BlockoutPiece>());
  if (target && piece && piece->get<BlockoutPiece>()) {
    CHECK_NEAR(target->local().scale.x, 2.0f, 0.0001f);
    CHECK_NEAR(piece->get<BlockoutPiece>()->size.x, before, 0.0001f);
  }
}

}  // namespace

void run_controls_1633_buttons() {
  test("1633 Apply Scale to Size and Apply Scale to Pieces preserve the size through undo", [] {
    button1633_scale(false);
    button1633_scale(true);
  });
  test("1633 Turn 90 rotates stairs inside their footprint and undoes in one step", [] {
    Controls p(WindowKind::Inspector, 300, 1.25f);
    p.start("blockout draw stairs add at 0 0 0 normal 0 1 0 size 2 4 1");
    auto *g = p.ed.active_object_for_test();
    CHECK(g && g->get<BlockoutPiece>());
    if (!g || !g->get<BlockoutPiece>()) return;
    const auto id = g->id;
    const auto before = g->world_matrix().dir({0, 0, 1});
    const size_t steps = p.ed.undo_steps_for_test();
    p.click("Turn 90");
    g = p.ed.scene().find(id);
    CHECK(g && g->get<BlockoutPiece>());
    if (!g || !g->get<BlockoutPiece>()) return;
    CHECK_NEAR(dot(before, g->world_matrix().dir({0, 0, 1})), 0.0f, 0.001f);
    CHECK_NEAR(g->get<BlockoutPiece>()->size.x, 4.0f, 0.001f);
    CHECK(p.ed.undo_steps_for_test() == steps + 1);
    p.start("undo");
    g = p.ed.scene().find(id);
    CHECK(g && g->get<BlockoutPiece>());
    if (g && g->get<BlockoutPiece>()) {
      CHECK_NEAR(g->get<BlockoutPiece>()->size.x, 2.0f, 0.001f);
      CHECK_NEAR(length(g->world_matrix().dir({0, 0, 1}) - before), 0.0f, 0.001f);
    }
  });
  test("1633 Sequencer creates a sequence and adds, removes and restores its trigger", [] {
    // Camera cuts reserve space for their path, so the detail row needs 740 px.
    Controls p(WindowKind::Sequencer, 860);
    CHECK(!p.ed.seq_for_test_sequence());
    p.click("Create");
    CHECK(p.ed.seq_for_test_sequence());
    if (!p.ed.seq_for_test_sequence()) return;
    const size_t steps = p.ed.undo_steps_for_test();
    p.click("Add Trigger");
    CHECK(p.ed.seq_for_test_sequence()->triggers.empty());
    CHECK(p.ed.undo_steps_for_test() == steps);
    auto *camera = p.ed.scene().create("Cam1633");
    camera->add<Camera>();
    p.ed.mark_changed_for_test("Add a camera for the cut");
    p.start("seq cut Cam1633 0 12 30");
    CHECK(!p.ed.seq_for_test().selected_name.empty());
    if (p.ed.seq_for_test().selected_name.empty()) return;
    p.start("seq frame 35");
    p.click("Go To");
    CHECK_NEAR(p.ed.seq_for_test().frame, 12.0f, 0.001f);
    p.click("Add Trigger");
    auto seq = p.ed.seq_for_test_sequence();
    CHECK(seq && seq->triggers.size() == 1);
    if (!seq || seq->triggers.size() != 1) return;
    CHECK(seq->triggers.front().instance == p.ed.seq_for_test().selected_name);
    p.click("x");
    CHECK(p.ed.seq_for_test_sequence()->triggers.empty());
    p.start("undo");
    CHECK(p.ed.seq_for_test_sequence()->triggers.size() == 1);
  });
  test("1633 Sequencer Go To stays reachable in narrow camera-cut panes", [] {
    for (const int width : {720, 480}) {
      Controls p(WindowKind::Sequencer, width);
      p.click("Create");
      CHECK(p.ed.seq_for_test_sequence());
      if (!p.ed.seq_for_test_sequence()) return;
      p.ed.scene().create("NarrowCamera1633")->add<Camera>();
      p.ed.mark_changed_for_test("Add a camera for the cut");
      p.start("seq cut NarrowCamera1633 0 12 30");
      CHECK(!p.ed.seq_for_test().selected_name.empty());
      p.start("seq frame 35");
      if (p.click("Go To")) CHECK_NEAR(p.ed.seq_for_test().frame, 12.0f, 0.001f);
    }
  });
  test("1633 Avatar refuses Fix Model without a rig and creates the 15 visemes from three keys", [] {
    Controls p(WindowKind::Avatar, 360, 1.25f);
    const size_t steps = p.ed.undo_steps_for_test();
    CHECK(p.ui().disabled_reasons.count("Fix Model") == 1);
    p.click("Fix Model");
    CHECK(p.ed.undo_steps_for_test() == steps);
    for (const char *name : {"AA", "OH", "CH"}) p.start(std::string("shape add ") + name);
    CHECK(p.mesh() && p.mesh()->shape_keys.size() == 3);
    if (!p.mesh()) return;
    p.click("Create Visemes (AA, OH, CH)");
    size_t made = 0;
    for (const auto &key : p.mesh()->shape_keys) made += key.name.find("vrc.v_") == 0;
    CHECK(made == 15);
    p.start("undo");
    CHECK(p.mesh() && p.mesh()->shape_keys.size() == 3);
  });
  test("1633 A focused layout can show all tools and return to its own stage", [] {
    Controls p(WindowKind::Tools, 310, 1.25f);
    p.start("layout Blocking Out");
    CHECK(!p.ed.shows(Editor::FocusEdit));
    std::string label;
    for (const auto &control : p.ui().controls)
      if (control.label.find("more for other stages: Show All Tools") != std::string::npos) label = control.label;
    CHECK(!label.empty());
    if (label.empty()) return;
    p.click(label);
    CHECK(p.ed.show_all_tools() && p.ed.shows(Editor::FocusEdit));
    p.click("Showing all tools: only this stage's");
    CHECK(!p.ed.show_all_tools() && !p.ed.shows(Editor::FocusEdit));
  });
  test("1633 Preferences applies each built-in UI layout and its keymap", [] {
    Editor ed;
    button1633_preferences(ed);
    button1633_click(ed, button1633_preference(ed, "Blender-like"));
    CHECK(ed.workspace_name() == "2 by 3");
    CHECK(ed.ui_file_text_for_test().find("keymap_preset=Blender") != std::string::npos);
    if (!ed.prefs_open_for_test()) ed.command("preferences");
    ed.step_frame_headless();
    button1633_click(ed, button1633_preference(ed, "ZBrush-like"));
    CHECK(ed.workspace_name() == "Tall");
    CHECK(ed.ui_file_text_for_test().find("keymap_preset=Unity") != std::string::npos);
  });
  test("1633 Show Tabs restores the controls in a render-only window", [] {
    Controls p(WindowKind::Render, 480);
    Image image;
    image.resize(80, 45);
    p.ed.set_render_image_for_test(image);
    p.start("window renderonly on");
    CHECK(p.ed.window_for_test(p.id)->render_only);
    p.mouse(EventType::MouseMove, 40, 6);
    p.click("Show Tabs");
    CHECK(!p.ed.window_for_test(p.id)->render_only);
    CHECK(p.ui().button_rects.count("Show Tabs") == 0);
  });
  test("1633 Got it dismisses the active layout guide on later visits", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    ed.record_buttons_for_test(true);
    ed.set_guides_for_test(true);
    ed.command("layout Blocking Out");
    ed.step_frame_headless();
    ed.step_frame_headless();
    Recti button{};
    CHECK(ed.button_rect_for_test("Got it", button));
    if (button.empty()) return;
    button1633_click(ed, button);
    CHECK(ed.guide_seen_for_test("Blocking Out"));
    ed.command("layout Default");
    ed.command("layout Blocking Out");
    ed.step_frame_headless();
    CHECK(ed.layout_guide_hidden_for_test());
    CHECK(!ed.button_rect_for_test("Got it", button));
  });
  test("1633 Console Collapse combines repeated messages and Clear removes the log", [] {
    Controls p(WindowKind::Console, 600);
    Log::clear();
    Log::info("First message");
    Log::info("First message");
    Log::info("Second message");
    p.settle();
    // Console messages are canvas labels, not controls. Compare the message
    // area only, below the button bar, so hover color cannot pass the test.
    const auto button = p.visible("Collapse");
    auto rows = [&]() {
      const auto &fb = p.ed.window_for_test(p.id)->fb;
      const size_t first = static_cast<size_t>(button.bottom() + 4) * fb.width;
      const size_t end = first + static_cast<size_t>(p.ui().row_h() * 3) * fb.width;
      return std::vector<uint32_t>(fb.pixels.begin() + first, fb.pixels.begin() + end);
    };
    const auto before = rows();
    p.click("Collapse");
    const auto collapsed = rows();
    CHECK(before != collapsed);
    p.click("Collapse");
    CHECK(rows() == before);
    const size_t generation = Log::generation();
    p.click("Clear");
    CHECK(Log::generation() > generation);
    CHECK(rows() != before && rows() != collapsed);
  });
  test("1633 Fit the hand controls to the FK pose, then switch IK and FK without a jump", [] {
    Controls p(WindowKind::Inspector);
    p.start("rig humanoid");
    p.start("autopose fk larm");
    p.start("select LeftLowerArm");
    auto &scene = p.ed.scene();
    auto *arm = scene.find_by_name("LeftLowerArm");
    auto *hand = scene.find_by_name("LeftHand");
    auto *target = scene.find_by_name("LeftHandIK");
    CHECK(arm && arm->get<IKConstraint>() && hand && target);
    if (!arm || !arm->get<IKConstraint>() || !hand || !target) return;
    const Vec3 pose = hand->world_position();
    target->set_world_position(pose + Vec3(0.1f, -0.2f, 0.15f));
    p.ed.mark_changed_for_test("Move a handle");
    p.settle();
    p.click("Match Handles");
    CHECK_NEAR(length(target->world_position() - pose), 0.0f, 0.0001f);
    CHECK_NEAR(arm->get<IKConstraint>()->weight, 0.0f, 0.0001f);
    p.click("Switch to IK");
    CHECK_NEAR(arm->get<IKConstraint>()->weight, 1.0f, 0.0001f);
    CHECK_NEAR(length(hand->world_position() - pose), 0.0f, 0.001f);
    p.click("Switch to FK");
    CHECK_NEAR(arm->get<IKConstraint>()->weight, 0.0f, 0.0001f);
    CHECK_NEAR(length(hand->world_position() - pose), 0.0f, 0.001f);
  });
  test("1633 Rigging generates a cycle and updates footprints from a path", [] {
    Controls p(WindowKind::Rigging);
    p.start("assist on walk");
    p.start("assist on footsteps");
    p.start("rig humanoid");
    auto *rig = p.ed.active_object_for_test();
    CHECK(rig);
    if (!rig) return;
    const auto id = rig->id;
    p.click("Generate into the Clip");
    auto clip = p.ed.anim_clip_for_test();
    CHECK(clip && !clip->tracks.empty());
    p.start("create Curve: Path");
    auto *path = p.ed.active_object_for_test();
    CHECK(path && path->curve());
    if (!path || !path->curve()) return;
    p.ed.select_for_test(id, false);
    p.settle();
    p.click("Walk Along Path");
    auto prints = [&]() {
      std::vector<GameObject *> result;
      for (const auto &object : p.ed.scene().objects())
        if (object->get<Footprint>()) result.push_back(object.get());
      return result;
    };
    auto marks = prints();
    CHECK(marks.size() >= 3);
    if (marks.size() < 3) return;
    const Vec3 moved = marks[1]->world_position() + Vec3(0.1f, 0, 0);
    marks[1]->set_world_position(moved);
    p.ed.mark_changed_for_test("Move a footprint");
    p.settle();
    const size_t steps = p.ed.undo_steps_for_test();
    p.click("Update");
    CHECK(p.ed.undo_steps_for_test() == steps + 1);
    p.click("Re-plan");
    CHECK(p.ed.undo_steps_for_test() == steps + 2);
    bool kept = false;
    for (auto *mark : prints()) kept |= length(mark->world_position() - moved) < 0.001f;
    CHECK(kept);
    p.start("assist off footsteps");
  });
  test("1633 Preferences reorders wheel commands and resets a customized wheel", [] {
    Editor ed;
    button1633_preferences(ed);
    const auto original = ed.wheel_set_for_test("object");
    CHECK(original.size() >= 2);
    if (original.size() < 2) return;
    button1633_click(ed, button1633_preference(ed, "Down"));
    auto changed = ed.wheel_set_for_test("object");
    CHECK(changed.size() == original.size() && changed.front().label == original[1].label);
    button1633_click(ed, button1633_preference(ed, "Up", 1));
    CHECK(ed.wheel_set_for_test("object").front().label == original.front().label);
    button1633_click(ed, button1633_preference(ed, "Down"));
    const auto original_text = ed.wheel_prefs_text_for_test();
    button1633_click(ed, button1633_preference(ed, "Reset"));
    CHECK(ed.wheel_prefs_text_for_test() != original_text);
    CHECK(ed.wheel_set_for_test("object").front().label == original.front().label);
    if (original.size() >= 8) ed.command("wheel remove object " + original.back().label);
    ed.step_frame_headless();
    button1633_text(ed, "a command's name, or a console line", "Ring1633");
    button1633_click(ed, button1633_preference(ed, "New Ring"));
    bool found = false;
    for (const auto &slice : ed.wheel_set_for_test("object"))
      found |= slice.is_ring && slice.label == "Ring1633" && !slice.ring.empty();
    CHECK(found);
  });
  test("1633 Preferences loads a saved UI file after changing the workspace", [] {
    Editor ed;
    button1633_preferences(ed);
    const auto file = fs::join(test_dir(), "Controls1633.blendity-ui");
    CHECK(fs::write_file(file, "workspace=Tall\nkeymap_preset=Unity\n"));
    ed.command("ui load blender");
    ed.step_frame_headless();
    CHECK(ed.workspace_name() == "2 by 3");
    if (!ed.prefs_open_for_test()) ed.command("preferences");
    ed.step_frame_headless();
    button1633_text(ed, "a path for <name>.blendity-ui", file);
    button1633_click(ed, button1633_preference(ed, "Load"));
    CHECK(ed.workspace_name() == "Tall");
    CHECK(ed.ui_file_text_for_test().find("keymap_preset=Unity") != std::string::npos);
  });
  test("1633 Avatar checklist fixes an offset root and Fix Model normalizes a bone name", [] {
    Controls p(WindowKind::Avatar, 480);
    p.start("rig humanoid");
    auto *rig = p.ed.active_object_for_test();
    auto *hips = p.ed.scene().find_by_name("Hips");
    CHECK(rig && hips && rig->get<Armature>());
    if (!rig || !hips || !rig->get<Armature>()) return;
    const auto id = rig->id;
    rig->set_world_position({2, 0, 0});
    p.ed.mark_changed_for_test("Offset a rig");
    // The checklist caches checks for half a second when the rig is unchanged.
    p.ed.set_clock_for_test(p.ed.clock_for_test() + 1.0);
    p.settle();
    const std::string key = "shown:avatar At the origin not";
    auto row = p.ui().button_rects.find(key);
    CHECK(row != p.ui().button_rects.end());
    if (row == p.ui().button_rects.end()) return;
    // The checklist can have several Fix buttons. Match the row rather
    // than the last button with that label.
    bool clicked = false;
    for (int attempt = 0; attempt < 8; ++attempt) {
      const auto current = p.ui().button_rects.find(key);
      if (current == p.ui().button_rects.end()) break;
      const int y = current->second.y;
      Recti fix{}, clip{};
      for (const auto &c : p.ui().controls) {
        if (c.label == "Fix" && c.r.y == y) fix = c.r;
        if (c.label == "Fix" && c.r.y == y) clip = c.clip;
      }
      CHECK(!fix.empty() && !clip.empty());
      if (fix.empty() || clip.empty()) break;
      if (fix.y >= clip.y && fix.bottom() <= clip.bottom()) {
        p.press(fix);
        p.settle();
        clicked = true;
        break;
      }
      Event wheel;
      wheel.type = EventType::Wheel;
      wheel.x = clip.x + clip.w / 2;
      wheel.y = clip.y + clip.h / 2;
      wheel.wheel_y = (wheel.y - fix.y - fix.h / 2) / (3.0f * p.ui().row_h());
      p.mouse(EventType::MouseMove, wheel.x, wheel.y);
      p.step({wheel});
      p.settle();
    }
    CHECK(clicked);
    rig = p.ed.scene().find(id);
    CHECK(rig && length(rig->world_position()) < 0.001f);
    hips = p.ed.scene().find_by_name("Hips");
    CHECK(hips);
    if (!hips) return;
    hips->name = "mixamorig:Hips";
    p.ed.mark_changed_for_test("Rename imported bone");
    p.settle();
    p.click("Fix Model");
    CHECK(p.ed.scene().find_by_name("Hips"));
    p.start("undo");
    CHECK(p.ed.scene().find_by_name("mixamorig:Hips"));
  });
  test("1633 Profiler Spawn creates one grid and one undo step", [] {
    Controls p(WindowKind::Profiler, 610);
    const auto before = p.ed.scene().object_count();
    const auto depth = p.ed.undo_steps_for_test();
    p.click("Spawn");
    auto *root = p.ed.active_object_for_test();
    CHECK(root && root->name.find("Stress Test") == 0);
    if (!root) return;
    CHECK(!root->children.empty());
    CHECK(p.ed.scene().object_count() == before + 1 + root->children.size());
    CHECK(p.ed.undo_steps_for_test() == depth + 1);
    p.start("undo");
    CHECK(p.ed.scene().object_count() == before);
  });
  test("1633 Profiler Decimate to Good applies a modifier when the build supports it", [] {
    Controls p(WindowKind::Profiler, 610);
    p.start("create Sphere");
    p.start("subdivide 2");
    p.start("budget quest");
    auto *g = p.ed.active_object_for_test();
    CHECK(g && !g->get<DecimateModifier>());
    if (!g) return;
    const auto id = g->id;
    const auto steps = p.ed.undo_steps_for_test();
    const bool disabled = p.ui().disabled_reasons.count("Decimate to Good") != 0;
    p.click("Decimate to Good");
    g = p.ed.scene().find(id);
    CHECK(g);
    if (!g) return;
    if (disabled) {
      CHECK(!g->get<DecimateModifier>() && p.ed.undo_steps_for_test() == steps);
      return;
    }
    CHECK(g->get<DecimateModifier>() && g->get<DecimateModifier>()->ratio < 1.0f);
    CHECK(p.ed.undo_steps_for_test() == steps + 1);
    p.start("undo");
    g = p.ed.scene().find(id);
    CHECK(g && !g->get<DecimateModifier>());
  });
  test("1633 Profiler Benchmark opens a report for the current scene", [] {
    Controls p(WindowKind::Profiler, 610);
    p.click("Benchmark");
    CHECK(p.ed.report_open_for_test());
    CHECK(!p.ed.report_lines_for_test().empty());
  });
  test("1633 Keep Low on first run saves the minimum machine setting", [] {
    set_env("BLENDITY_MIN_SPEC", "1");
    Editor ed;
    ed.init_headless(1280, 720);
    ed.record_buttons_for_test(true);
    const auto prefs = fs::join(test_dir(), "Controls1633Low.txt");
    std::remove(prefs.c_str());
    ed.prefs_for_test(prefs);
    ed.load_prefs_for_test();
    set_env("BLENDITY_MIN_SPEC", "0");
    CHECK(ed.first_run_dialog_for_test() && ed.quality_tier() == 0);
    ed.step_frame_headless();
    ed.step_frame_headless();
    button1633_click(ed, button1633_preference(ed, "Keep Low"));
    CHECK(!ed.first_run_dialog_for_test() && ed.quality_tier() == 0);
    std::string saved;
    CHECK(fs::read_file(prefs, saved) && saved.find("quality_tier=0") != std::string::npos);
  });
  test("1633 Not now dismisses an update without skipping that version", [] {
    Editor ed;
    ed.init_headless(1280, 720);
    ed.record_buttons_for_test(true);
    const auto skip = ed.update_skip_for_test();
    ed.show_update_for_test(R"([{"tag_name":"v9.0","body":"Release notes"}])", "v9.0");
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK(ed.dialog_open_for_test());
    button1633_click(ed, button1633_preference(ed, "Not now"));
    CHECK(!ed.dialog_open_for_test() && ed.update_skip_for_test() == skip);
  });
  test("1633 OK dismisses the unavailable renderer notice", [] {
    Editor ed;
    ed.init_headless(1280, 720);
    ed.record_buttons_for_test(true);
    moonray::Install unavailable;
    unavailable.problem = "No supported rendering backend";
    ed.moonray_set_for_test(unavailable);
    ed.moonray_offer_pending_for_test(true);
    ed.step_frame_headless();
    ed.step_frame_headless();
    CHECK(ed.dialog_open_for_test());
    button1633_click(ed, button1633_preference(ed, "OK"));
    CHECK(!ed.dialog_open_for_test() && !ed.moonray_for_test().ready());
  });
}
