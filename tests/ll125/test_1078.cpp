// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_dirty.h"

void run_ll125_1078_tests() {
  test("Indirect lighting: burst settles once, cancel holds until the next revision", [] {
    ll125::RebakeTimer timer;
    CHECK(!ll125::lighting_current(0, 0));
    for (uint64_t i = 1; i <= 101; ++i) CHECK(!timer.poll(i, (i - 1) * 0.01));
    CHECK(!timer.poll(101, 1.99));
    CHECK(timer.poll(101, 2.0));
    CHECK(!timer.poll(101, 10.0));
    CHECK(!timer.poll(102, 11.0));
    timer.cancel(102);
    CHECK(!timer.poll(102, 15.0));
    CHECK(!timer.poll(103, 16.0));
    CHECK(timer.poll(103, 17.0));
  });

  test("Indirect lighting: a remote emitter supersedes a staged bake and recovery uses the latest scene", [] {
    Editor ed;
    r36_editor_scene(ed);
    auto *sign = r35_add(ed, "Cube", "Other room", {12, 1, 0}, {1, 1, 1}, Vec3(1));
    auto material = sign->get<MeshRenderer>()->materials.front();
    material->emission = Vec3(1);
    material->emission_strength = 1;
    material->touch();
    ed.commit_change("light sign");
    r35_bake(ed);
    const auto original = ed.lighting_data_for_test().scene_key;
    CHECK(ll125::lighting_current(original, ed.lightmap_scene_key_for_test()));
    material->emission_strength = 2;
    material->touch();
    ed.commit_change("brighten sign");
    CHECK(ed.lighting_out_of_date_for_test());
    ed.command("bake start");
    CHECK(ed.baking_for_test());
    material->emission_strength = 3;
    material->touch();
    ed.commit_change("edit during bake");
    r34_steps(ed, 4);
    CHECK(!ed.baking_for_test());
    CHECK(ed.lighting_data_for_test().scene_key == original);
    CHECK(ed.lighting_out_of_date_for_test());
    r35_bake(ed);
    CHECK(!ed.lighting_out_of_date_for_test());
    CHECK(ed.lighting_data_for_test().scene_key != original);
  });

  test("Indirect lighting: cancellation holds until directional output is requested", [] {
    Editor ed;
    r36_editor_scene(ed);
    auto &settings = ed.scene().lighting;
    settings.directional_mode = 0;
    settings.update_mode = 1;
    settings.auto_generate = true;
    ed.set_clock_for_test(100);
    r35_bake(ed);
    const auto original = ed.lighting_data_for_test().scene_key;
    ed.scene().environment.strength += 1;
    ed.commit_change("edit sky");
    ed.command("bake start");
    ed.command("bake cancel");
    r34_steps(ed, 3);
    ed.set_clock_for_test(105);
    r34_steps(ed, 3);
    CHECK(ed.lighting_data_for_test().scene_key == original);
    settings.directional_mode = 1;
    ed.commit_change("request directions");
    r34_steps(ed, 2);
    ed.set_clock_for_test(107);
    r34_steps(ed, 4);
    CHECK(!ed.lighting_data_for_test().dir_pages.empty());
    CHECK(!ed.lighting_out_of_date_for_test());
  });

  test("Indirect lighting: realtime sun steers the sky but leaves a constant world alone", [] {
    Editor ed;
    r35_open(ed);
    r35_sun_mode(ed, 0);
    auto *sun = ed.scene().find_by_name("Directional Light");
    const auto flat = ed.lightmap_scene_key_for_test();
    sun->set_local_euler({20, 60, 0});
    CHECK(ed.lightmap_scene_key_for_test() == flat);
    ed.scene().environment.mode = 1;
    const auto sky = ed.lightmap_scene_key_for_test();
    CHECK(sky != flat);
    sun->set_local_euler({40, 60, 0});
    CHECK(ed.lightmap_scene_key_for_test() != sky);
  });
}
