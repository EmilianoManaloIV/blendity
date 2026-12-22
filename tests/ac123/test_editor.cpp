// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"

namespace {
uint64_t add_cube(Editor &ed) {
  ed.command("create Cube");
  ed.step_frame_headless();
  auto *cube = ed.selected_object();
  CHECK(cube && cube->get<MeshFilter>());
  return cube ? cube->id : 0;
}

CompoundColliderComponent *saved(Editor &ed, uint64_t id) {
  auto *g = ed.scene().find(id);
  return g ? g->get<CompoundColliderComponent>() : nullptr;
}

void finish(Editor &ed) {
  auto &c = ed.auto_colliders();
  // Pump normal frames, including job delivery. Guard a stuck job without measuring speed.
  for (int i = 0; i < 1000 && c.busy(); ++i) ed.step_frame_headless();
  CHECK(!c.busy());
}

bool ready(Editor &ed, uint64_t id) {
  auto &c = ed.auto_colliders();
  CHECK(c.preview(ed, id));
  finish(ed);
  CHECK(c.pending(id) && !c.pending(id)->parts.empty());
  return c.pending(id) != nullptr;
}
}  // namespace

void run_ac123_editor_tests() {
  test("0959: Preview changes nothing, Apply and replacement each take one Undo", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed), other = add_cube(ed);
    const auto depth = ed.undo_depth_for_test();
    if (!ready(ed, id)) return;
    CHECK(!saved(ed, id) && !saved(ed, other));
    CHECK(ed.undo_depth_for_test() == depth);
    CHECK(c.apply(ed));
    CHECK(!c.pending(id) && !c.apply(ed));
    CHECK(ed.undo_depth_for_test() == depth + 1);
    CHECK(saved(ed, id) && !saved(ed, id)->data.empty() && !saved(ed, other));
    if (!saved(ed, id)) return;
    const auto initial = saved(ed, id)->data;
    c.options.limit = 31;  // Change the saved settings without consuming the profile excess tolerance.
    if (!ready(ed, id)) return;
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    c.scene_limit = 0;
    CHECK(!c.apply(ed));
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    CHECK(ed.undo_depth_for_test() == depth + 1);
    c.scene_limit = c.pending(id) ? c.pending(id)->parts.size() : 0;
    CHECK(c.apply(ed));  // Count the replacement once, without the previous parts.
    CHECK(ed.undo_depth_for_test() == depth + 2);
    CHECK(saved(ed, id) && saved(ed, id)->data != initial);
    ed.command("undo");
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    if (!ready(ed, id)) return;
    ed.command("undo");
    CHECK(!c.pending(id) && !saved(ed, id));
    CHECK(ed.scene().find(other) && !saved(ed, other));
    CHECK(c.preview(ed, id));
    ed.command("redo");
    finish(ed);
    CHECK(!c.pending(id) && saved(ed, id) && saved(ed, id)->data == initial);
  });

  test("0959: newer requests supersede old fits and Cancel discards in-flight work", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto a = add_cube(ed), b = add_cube(ed);
    CHECK(c.preview(ed, a));
    if (!ready(ed, b)) return;
    CHECK(!c.pending(a) && c.overlay.owner == b);
    auto part = c.pending(b)->parts.front();
    part.material = "Stone";
    CHECK(c.edit(part));
    ac123::PartEdit exclude;
    exclude.action = ac123::PartAction::ToggleFace;
    exclude.other = 1;
    CHECK(!c.gesture(0, exclude));
    CHECK(!c.busy() && c.pending(b) && c.pending(b)->parts.front().material == "Stone");
    CHECK(c.status.find("Split excluded faces") != std::string::npos);
    c.cancel();
    CHECK(!c.pending(b) && c.overlay.samples.empty() && !c.apply(ed));
    CHECK(c.preview(ed, a));
    c.cancel();
    ed.step_frame_headless();
    CHECK(!c.busy() && !c.pending(a) && !c.apply(ed));
    CHECK(!saved(ed, a) && !saved(ed, b));
    CHECK(!c.preview(ed, 0));
    if (!ready(ed, b)) return;
    ed.scene().find(b)->add<ColliderComponent>();
    CHECK(!c.apply(ed) && !saved(ed, b));
    CHECK(!c.preview(ed, b));
  });

  test("0959: F9 adjustments invalidate manual previews and auto refit follows the latest edit", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto id = add_cube(ed);
    ed.command("fsel facing 0 1 0");
    ed.command("editop extrude");
    ed.step_frame_headless();
    CHECK(ed.last_op_valid_for_test());
    if (!ready(ed, id)) return;
    const auto first = c.overlay.source;
    platform::Event key{};
    key.type = platform::EventType::KeyDown;
    key.key = platform::KEY_F9;
    ed.step_frame_headless({key});
    key.type = platform::EventType::KeyUp;
    ed.step_frame_headless({key});
    ed.command("redo amount 1");  // Same run_last_op(false) as the F9 amount field.
    CHECK(!c.apply(ed));
    ed.step_frame_headless();
    CHECK(!c.pending(id) && !c.busy());
    if (!ready(ed, id)) return;
    const auto second = c.overlay.source;
    CHECK(first != second);
    c.auto_refit = true;
    ed.command("redo amount 2");
    ed.step_frame_headless();
    CHECK(!c.pending(id));
    ed.command("redo amount 3");
    for (int i = 0; i < 1000 && !c.pending(id); ++i) ed.step_frame_headless();
    CHECK_NEAR(ed.last_op_amount_for_test(), 3.0f, 1e-5f);
    CHECK(c.pending(id) && c.overlay.source != second && !saved(ed, id));
    const auto latest = c.overlay.source;
    if (ready(ed, id)) CHECK(c.overlay.source == latest);
  });

  test("0959: refitting an applied collider leaves the saved parts in place until Apply", [] {
    Editor ed;
    ed.init_headless(800, 500);
    const auto id = add_cube(ed);
    auto &c = ed.auto_colliders();
    c.auto_refit = true;
    if (!ready(ed, id)) return;
    const auto first = c.overlay.source;
    CHECK(c.apply(ed));
    if (!saved(ed, id)) return;
    const auto initial = saved(ed, id)->data;
    ed.step_frame_headless();
    CHECK(!c.busy() && !c.pending(id));
    auto &mesh = ed.scene().find(id)->get<MeshFilter>()->mesh;
    mesh_make_mutable(mesh);
    for (auto &p : mesh->positions) p.x *= 2;
    mesh->touch();
    ed.commit_change("Stretch the box");
    for (int i = 0; i < 1000 && !c.pending(id); ++i) ed.step_frame_headless();
    CHECK(c.pending(id) && c.overlay.source != first);
    CHECK(saved(ed, id) && saved(ed, id)->data == initial);
    c.cancel();
    ed.step_frame_headless();
    CHECK(!c.pending(id) && !c.busy() && !c.apply(ed));
  });

  test("0959: new scenes and independent scratch projects cannot inherit an old preview", [] {
    const auto base = test_run_dir(test_dir(), test_run_stamp(), 959);
    const char *env = std::getenv("BLENDITY_PROJECT");
    struct RestoreProject {
      std::string project, assets;
      ~RestoreProject() {
        if (project.empty()) clear_env("BLENDITY_PROJECT");
        else set_env("BLENDITY_PROJECT", project);
        set_asset_root(assets);
      }
    } restore{env ? env : "", asset_root()};
    uint64_t previous = 0;
    for (const char *folder : {"one", "two"}) {
      const auto root = fs::join(base, folder);
      CHECK(fs::make_dirs(fs::join(root, "Assets")));
      set_env("BLENDITY_PROJECT", root);
      Editor ed;
      ed.init_headless(800, 500);
      auto &c = ed.auto_colliders();
      ed.command("newscene");
      const auto id = add_cube(ed);
      CHECK(!previous || id == previous);
      CHECK(!c.busy() && !c.pending(id) && !c.apply(ed));
      previous = id;
      if (!ready(ed, id)) break;
      ed.command("newscene");
      CHECK(add_cube(ed) == id);
      CHECK(!c.pending(id) && !c.apply(ed) && !saved(ed, id));
      CHECK(c.preview(ed, id));
      ed.command("newscene");
      ed.step_frame_headless();
      CHECK(!c.busy() && !c.pending(id));
      CHECK(c.preview(ed, add_cube(ed)));  // Close the editor with a fit outstanding.
    }
  });

  test("0959: batch refusal is atomic and one Undo removes only the chosen sets", [] {
    Editor ed;
    ed.init_headless(800, 500);
    auto &c = ed.auto_colliders();
    const auto a = add_cube(ed), b = add_cube(ed), other = add_cube(ed);
    const auto depth = ed.undo_depth_for_test();
    CHECK(c.preview_batch(ed, {b, a, other, b}));
    finish(ed);
    CHECK(c.batch.rows().size() == 3);
    CHECK(!c.apply_batch(ed));
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    c.scene_limit = 1;
    CHECK(!c.apply_batch(ed));
    CHECK(ed.undo_depth_for_test() == depth && !saved(ed, a) && !saved(ed, b));
    c.scene_limit = 4096;
    CHECK(c.apply_batch(ed));
    CHECK(saved(ed, a) && saved(ed, b) && !saved(ed, other));
    CHECK(ed.undo_depth_for_test() == depth + 1);
    ed.command("undo");
    CHECK(!saved(ed, a) && !saved(ed, b) && !saved(ed, other));
    CHECK(ed.scene().find(a) && ed.scene().find(b) && ed.scene().find(other));
    CHECK(c.preview_batch(ed, {a, b}));
    finish(ed);
    CHECK(c.batch.choose(a, true) && c.batch.choose(b, true));
    ed.scene().find(b)->add<ColliderComponent>();
    CHECK(!c.apply_batch(ed));
    CHECK(!saved(ed, a) && !saved(ed, b) && ed.undo_depth_for_test() == depth);
  });
}
