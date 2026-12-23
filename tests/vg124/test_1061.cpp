// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/runtime.h"

void run_vg124_1061_tests() {
  test("Volume Groups: camera filters follow the sampled camera, restore on exit and survive replay", [] {
    Editor ed;
    ed.viewport_device_for_test(1);
    r34_open(ed);
    ed.command("select Main Camera");
    ed.command("filter add Retro Console");
    auto *main = ed.main_camera_owner_for_test();
    ed.command("create Camera");
    auto *other = ed.selected_object();
    CHECK(main && other && other->camera() && main != other);
    if (!main || !other || main == other) return;
    other->set_local_position({0, 1, -6});
    r34_steps(ed, 5);
    auto game = [&]() { return r34_crop(ed, ed.game_rect_for_test()); };
    auto preview = [&]() { return r34_crop(ed, ed.cam_preview_rect_for_test()); };
    const auto original = game(), inset = preview();
    CHECK(!original.empty() && !inset.empty());
    auto &frames = vg124::volume_runtime(ed.scene()).postfx;
    frames[main->id].exposure = -3;
    r34_steps(ed, 3);
    const auto dim = game();
    CHECK(dim != original && preview() == inset);
    const auto builds = ed.frame_profile_totals().filter_stack_builds;
    r34_steps(ed, 3);
    CHECK(game() == dim && ed.frame_profile_totals().filter_stack_builds == builds);

    frames[main->id] = {};
    frames[other->id].exposure = -3;
    r34_steps(ed, 3);
    CHECK(game() == original && preview() != inset);
    vg124::stop_volumes(ed.scene());
    r34_steps(ed, 3);
    CHECK(game() == original && preview() == inset);
    vg124::volume_runtime(ed.scene()).postfx[main->id].exposure = -3;
    r34_steps(ed, 3);
    CHECK(game() == dim && preview() == inset);
    vg124::stop_volumes(ed.scene());
    r34_steps(ed, 3);
    CHECK(game() == original && preview() == inset);

    auto &session = vg124::volume_runtime(ed.scene());
    const EnvironmentSettings &authored = ed.scene().environment;
    const float strength = authored.strength;
    const bool fog = authored.fog;
    session.eye = main->id;
    auto &world = session.environment_frame.settings;
    world = authored;
    world.strength = 0;
    world.fog = true;
    world.fog_mode = 1;
    world.fog_density = 0.9f;
    r34_steps(ed, 3);
    CHECK(game() != original && preview() == inset);
    CHECK(authored.strength == strength && authored.fog == fog);
    session.eye = other->id;
    r34_steps(ed, 3);
    CHECK(game() == original && preview() != inset);
    vg124::stop_volumes(ed.scene());
    r34_steps(ed, 3);
    CHECK(game() == original && preview() == inset);
  });
}
