// SPDX-License-Identifier: GPL-2.0-or-later
#include "tests/test_common.h"
#include "probe_revision.h"
#include "tools/ll125/live/readback/source.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

using namespace bl;
using namespace std;

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  string dir = string(argv[1]) + "/";
  register_builtin_components();
  research::register_features();
  Editor ed;
  ed.init_headless(1100, 800);
  ed.viewport_device_for_test(1);
  ed.set_render_cache_verify(false);
  auto &scene = ed.scene();
  ifstream file(dir + "input.scene", ios::binary);
  string data((istreambuf_iterator<char>(file)), {}), error;
  ed.select_for_test(0, false);
  if (!load_scene_text(data, scene, error)) {
    cerr << error << endl;
    return 3;
  }
  auto cube = [&](const char *name) {
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    if (!g || !g->mesh_renderer()) exit(4);
    g->name = name;
    return g;
  };
  auto *box = cube("LL1130Box");
  auto *victim = cube("LL1130Delete");
  auto *light = scene.create("LL1130Light")->add<Light>();
  auto *camera = scene.create("LL1130Camera")->add<Camera>();
  light->type = 1;
  light->intensity = 2;
  camera->fov = 55;
  box->set_local_position({1, 0, 0});
  auto &mat = box->mesh_renderer()->main_material();
  mat.base_color = Vec3(.8f, .2f, .1f);
  mat.touch();
  ed.select_for_test(0, false);
  auto &vg = scene.volume_groups;
  if (!source1124::ensure_group(scene, box->id)) return 7;
  const auto victim_id = victim->id;
  int observation = 1;
  ofstream(dir + "revision") << PROBE_REVISION << endl;
  ofstream(dir + "ids") << box->id << " " << victim->id << endl;
  if (!ed.livelink_start(0)) return 5;
  auto *link = ed.livelink_for_test();
  link->set_interval_for_test(0);
  ofstream(dir + "sender.port") << link->port() << endl;
  auto deadline = chrono::steady_clock::now() + chrono::minutes(30);
  int step = 0;
  while (!ifstream(dir + "done")) {
    if (chrono::steady_clock::now() > deadline) return 6;
    if (step < 3 && ifstream(dir + "edit" + to_string(step + 1))) {
      ++step;
      if (step == 1) {
        box->set_local_position({2, 0, 0});
        mat.base_color = Vec3(.1f, .2f, .8f);
        mat.touch();
        light->intensity = 4;
        camera->fov = 65;
        if (!vg.groups.empty()) {
          vg.groups.front().enabled = !vg.groups.front().enabled;
          ++vg.revision;
        }
      }
      if (step == 2) box->set_local_position({3, 0, 0});
      if (step == 3) scene.destroy(victim);
      ofstream(dir + "edited" + to_string(step)) << vg.groups.size() << endl;
    }
    ed.step_frame_headless();
    if (observation <= 5 && (ifstream(dir + "source-read" + to_string(observation)) ||
                             ifstream(dir + "read" + to_string(observation)))) {
      if (!source1124::capture(dir, observation, ed, *box, victim_id, *light, *camera)) return 8;
      ++observation;
    }
    this_thread::sleep_for(chrono::milliseconds(33));
  }
  return observation == 6 ? 0 : 9;
}
