// SPDX-License-Identifier: GPL-2.0-or-later
// Blendity entry point.
//
//   Blendity                       choose a project
//   Blendity --scene file.scene    open a scene (or Blendity file.scene: a double-clicked file, with its project)
//   Blendity --layout Learning     start with a layout preset
//   Blendity --scale 1.5           force a UI scale
//   Blendity --hci-log study.log   append toasts, fixes, hints, undo steps and layouts to a file (the HCI study)
//   Blendity --headless-screenshot out.png [--size 1600x900] [--cmd "console command"]...  [--click X Y]...
//       renders the editor without a window (CI, docs, visual tests)
#include "../core/core.h"
#include "../core/diagnostic_events.h"
#include "../core/launch.h"
#include "../editor/editor.h"
#include "mansion_capture.h"
#include "startup_route.h"
#include "../render/gpu_device.h"
#include "../render/gpu_raster.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

using namespace bl;

static int headless(int argc, char **argv) {
  std::string out;
  int w = 1600, h = 900, frames = 3;
  int hover_x = -100, hover_y = -100;
  std::vector<std::string> cmds;
  std::vector<std::tuple<int, int, int, int>> clicks;  // --click / --rclick / --altclick / --ctrlaltclick X Y, after the commands
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--headless-screenshot" && i + 1 < argc) out = argv[++i];
    else if (a == "--size" && i + 1 < argc) std::sscanf(argv[++i], "%dx%d", &w, &h);
    else if (a == "--cmd" && i + 1 < argc) cmds.push_back(argv[++i]);
    else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
    else if (a == "--hover" && i + 2 < argc) {  // where the mouse rests at the end (tool previews)
      hover_x = std::atoi(argv[++i]);
      hover_y = std::atoi(argv[++i]);
    }
    else if ((a == "--click" || a == "--rclick" || a == "--altclick" || a == "--ctrlaltclick") && i + 2 < argc) {
      int x = std::atoi(argv[++i]);
      const int mods = a == "--altclick" ? platform::MOD_ALT : a == "--ctrlaltclick" ? (platform::MOD_ALT | platform::MOD_CTRL) : 0;
      clicks.push_back({x, std::atoi(argv[++i]), a == "--rclick" ? 1 : 0, mods});
    }
  }
  Editor ed;
  ed.init_headless(w, h);
  ed.set_async_jobs_for_test(true);  // (round 412: renders and bakes on workers, as the windowed editor runs them - `perf wait` steps frames until they land)
  /* Park the virtual mouse outside the window so nothing is hovered. */
  platform::Event park;
  park.type = platform::EventType::MouseMove;
  park.x = -100;
  park.y = -100;
  ed.step_frame_headless({park});
  for (int i = 0; i < 100000 && ed.file_jobs_running(); i++) ed.step_frame_headless();  // (round 414: the startup's own open of the last scene lands before the first line, not after it)
  for (auto &c : cmds) {
    ed.command(c);
    for (int i = 0; i < 100000 && ed.file_jobs_running(); i++) ed.step_frame_headless();  // (round 413: a save, open, import or export lands before the next line - as the line ran whole before)
  }
  ed.command("blockout wait");  // (round 477, ADR 0129: the picture shows the mesh the Blockouts' pieces make, not one a worker is still on)
  if (const char *run = std::getenv("BLENDITY_MANSION_RUN"))
    return ed.capture_mansion(run) ? 0 : 1;  // Dedicated diagnostic. Exit before processing any more input.
  for (auto [x, y, button, mods] : clicks) {
    platform::Event e;
    e.x = x;
    e.y = y;
    e.button = button;
    e.mods = mods;
    e.type = platform::EventType::MouseMove;
    ed.step_frame_headless({e});
    e.type = platform::EventType::MouseDown;
    ed.step_frame_headless({e});
    e.type = platform::EventType::MouseUp;
    ed.step_frame_headless({e});
  }
  if (hover_x >= 0) {
    platform::Event e;
    e.type = platform::EventType::MouseMove;
    e.x = hover_x;
    e.y = hover_y;
    ed.step_frame_headless({e});
  }
  for (int i = 0; i < frames; i++) ed.step_frame_headless();
  const Image &fb = ed.framebuffer();
  if (!write_png(out, fb.pixels.data(), fb.width, fb.height, fb.width)) {
    std::fprintf(stderr, "could not write %s\n", out.c_str());
    return 1;
  }
  std::printf("wrote %s (%dx%d)\n", out.c_str(), fb.width, fb.height);
  return 0;
}

int main(int argc, char **argv) {
  std::vector<std::string> utf8 = sys::utf8_arguments();  // (Windows: the wide command line; elsewhere empty)
  std::vector<char *> utf8_ptrs;
  for (std::string &a : utf8) utf8_ptrs.push_back(&a[0]);
  if (!utf8_ptrs.empty()) argc = (int)utf8_ptrs.size(), argv = utf8_ptrs.data();
  if (diagnostics::monitor(argc, argv, [] {
        auto editor = std::make_unique<Editor>();
        editor->init_headless(800, 600);
        editor->command("create Cube");
        editor->command("save " + fs::join(std::getenv("BLENDITY_PROJECT"), "Probe.scene"));
      })) return 0;
  /* The dependency-free Blendity hands over to Blendity-full when its libraries load and the user wants them (task
   * 0080); `--probe` is that check, answered by the full build. */
  const auto launcher_dir = launch::take_launcher_dir(argc, argv);
  if (const int code = launch::hand_over(argc, argv, launcher_dir); code >= 0) return code;
  for (int i = 1; i < argc; i++)
    if (std::strcmp(argv[i], "--headless-screenshot") == 0) {
      const int code = headless(argc, argv);
      if (gpu::renderers_opening()) {  // (as below: a GPU or OptiX's kernel compile still inside the driver - round 558)
        std::fflush(nullptr);
        std::_Exit(code);
      }
      return code;
    }
  /* Task 0211: --warm-shaders <dir> - the build compiles the GPU shaders into dist's shaders folder (build.bat app). */
  for (int i = 1; i + 1 < argc; i++) {
    if (std::strcmp(argv[i], "--warm-shaders") != 0) continue;
    std::string report;
    const bool ok = gpu::warm_shaders(argv[i + 1], &report);
    std::printf("%s\n", report.c_str());
    std::fflush(nullptr);
    std::_Exit(ok ? 0 : 1);  // (as the checks below: a GPU's threads may still be inside the driver)
  }
  /* Task 0202: --startup-check - the editor opened and its first frame drawn, then quit (the process timed from outside). */
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--startup-check") != 0) continue;
    Editor *editor = new Editor;  // (never destroyed, as the windowed check's)
    const int result = editor->init(argc, argv) ? editor->startup_check() : 1;
    std::fflush(nullptr);
    std::_Exit(result);
  }
  /* Task 0193: --windowed-check out.png [--frames N] [--command "..."]... - a real window's frames, the window as shown
   * saved; task 0199: console commands run first (a scene to measure: `stress 400 Sphere`, `shading solid`). */
  for (int i = 1; i + 1 < argc; i++) {
    if (std::strcmp(argv[i], "--windowed-check") != 0) continue;
    int frames = 120;
    std::vector<std::string> commands;
    for (int k = 1; k + 1 < argc; k++) {
      if (std::strcmp(argv[k], "--frames") == 0) frames = std::atoi(argv[k + 1]);
      if (std::strcmp(argv[k], "--command") == 0) commands.push_back(argv[k + 1]);
    }
    Editor *editor = new Editor;  // (never destroyed: a check leaves the preferences and the project as they were)
    const int result = editor->init(argc, argv) ? editor->windowed_check(frames, argv[i + 1], commands) : 1;
    std::fflush(nullptr);
    std::_Exit(result);  // (a GPU may still be opening: as below)
  }
  // Checks above run without the interactive picker, including in a Full build.
  diagnostics::recover();
  std::vector<std::string> editor_args;
  const auto action = startup::route({argv, argv + argc}, startup::run_projects, startup::open_target, editor_args);
  if (action == startup::Action::Error) {
    Log::error("Could not open the requested Blendity project or scene");
    return 1;
  }
  if (action != startup::Action::Open) return 0;
  std::vector<char *> editor_argv;
  for (auto &arg : editor_args) editor_argv.push_back(arg.data());
  int code = 0;
  diagnostics::begin();
  {
    Editor editor;
    code = editor.init((int)editor_argv.size(), editor_argv.data()) ? editor.run() : 1;
  }
  diagnostics::finish();
  /* A GPU still opening in the background (task 0037) is inside the driver: running the static destructors (and
   * the driver's own teardown) under it can crash or hang. Everything is saved by now, so leave at once. */
  if (gpu::renderers_opening()) {
    std::fflush(nullptr);
    std::_Exit(code);
  }
  return code;
}
