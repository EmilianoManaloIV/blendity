// SPDX-License-Identifier: GPL-2.0-or-later
// blendity_tests - dependency-free unit tests (exit code = number of failures). The tests live in
// tests/test_<group>.cpp (task 0177); this file runs them and stands in for MoonRay.
#include "test_common.h"

int g_fail = 0, g_checks = 0;
std::string g_asset_root_at_start;  // the asset root main() set before any test (task 0081)

/* `blendity_tests --fake-moonray -in scene.rdla`: stands in for MoonRay (tasks 0112-0114). It reads the scene's size
 * and its RenderOutput's file name, prints MoonRay's progress, and writes an uncompressed float EXR of one colour
 * (0.5, 0.25, 0.125; alpha 1, or 0 on the left half when the scene hides its background). BLENDITY_FAKE_MOONRAY=slow
 * takes 20 s; =fail exits 3; =progress first writes a checkpoint at half the brightness (its checkpoint_file_name),
 * then prints progress for 1.5 s before the final image. */
static int fake_moonray(int argc, char **argv) {
  std::string in, text;
  for (int i = 2; i + 1 < argc; i++)
    if (std::string(argv[i]) == "-in") in = argv[i + 1];
  if (in.empty() || !fs::read_file(in, text)) {
    std::printf("Error: can't read the scene '%s'\n", in.c_str());
    return 2;
  }
  auto value = [&](const std::string &key) {
    const size_t k = text.find("[\"" + key + "\"] = ");
    if (k == std::string::npos) return std::string();
    const size_t a = k + key.size() + 7;  // (past ["key"] = )
    const size_t b = text.find_first_of(",\n", a);
    std::string v = text.substr(a, b - a);
    if (!v.empty() && v.front() == '"') v = v.substr(1, v.size() - 2);
    std::string plain;  // (Lua's escapes undone: a Windows path's backslashes are written doubled)
    for (size_t i = 0; i < v.size(); i++) plain += v[i] == '\\' && i + 1 < v.size() ? v[++i] : v[i];
    return plain;
  };
  const int w = std::atoi(value("image_width").c_str()), h = std::atoi(value("image_height").c_str());
  const std::string out = value("file_name");
  const char *mode = std::getenv("BLENDITY_FAKE_MOONRAY");
  const std::string m = mode ? mode : "";
  std::printf("Loading Scene File(s): %s\n", in.c_str());
  for (int k = 1; k <= 4; k++) {
    std::printf("  [+] Rendering [%-20s] %.1f%%\r", std::string(k * 5, '=').c_str(), k * 25.0);
    std::fflush(stdout);
    std::this_thread::sleep_for(std::chrono::milliseconds(m == "slow" ? 5000 : 20));
  }
  if (m == "fail") {
    std::printf("\nError: the fake renderer was told to fail\n");
    return 3;
  }
  if (w <= 0 || h <= 0 || out.empty()) return 4;
  const bool hide = text.find("\"force off\"") != std::string::npos;
  auto image = [&](float k) {
    std::vector<float> px((size_t)w * h * 4);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        float *p = &px[((size_t)y * w + x) * 4];
        const float a = hide && x < w / 2 ? 0.0f : 1.0f;
        p[0] = 0.5f * a * k, p[1] = 0.25f * a * k, p[2] = 0.125f * a * k, p[3] = a;
      }
    return test_exr_plain(w, h, px);
  };
  if (m == "progress") {  // (a checkpoint, then the render going on a while: the editor shows the checkpoint meanwhile)
    if (!fs::write_file(value("checkpoint_file_name"), image(0.5f))) return 6;
    for (int k = 0; k < 15; k++) {
      std::printf("  [+] Rendering [%-20s] %.1f%%\r", "==========", 50.0 + k);
      std::fflush(stdout);
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  if (!fs::write_file(out, image(1.0f))) return 5;
  std::printf("\nWrote %s\n", out.c_str());
  return 0;
}

/* The groups, one file each (task 0177): `--group <name>` runs one, `--group a,b,c` several (round 492: CI's
 * sanitizer shards, tools/dev/test_shards.py), `--list-groups` names them. */
void run_modeling_tests();
void run_render_tests();
void run_lighting_tests();
void run_gpu_tests();
void run_assets_tests();
void tests_online_materials();
void run_animation_tests();
void run_physics_tests();
void run_editor_tests();
void run_project_git_status_tests();
void run_project_git_tests();
void run_project_github_tests();
void run_version_control_tests();
void run_livelink_tests();
void run_collab_session_tests();
void run_collab_peer_tests();
void run_collab_worker_tests();
void run_collab_host_capacity_tests();
void run_collab_rendezvous_tests();
void run_collab_host_menu_tests();
void run_collab_identity_tests();
void run_collab_access_tests();
void tests_collab_board();
void run_collab_succession_tests();
void tests_collab_store();
void run_collab_transport_tests();
void test_collab_scene();
void run_input_tests();
void run_sketch_tests();
void run_board_tests();
void run_sculpt_tests();
void run_hci_tests();
void run_vr_tests();
void run_blockout_tests();
void run_blockout_modifiers_tests();
void run_blockout_join_tests();
void run_blockout_piece_modifiers_tests();
void run_splats_tests();
void run_splats_raster_tests();
void run_blockout_opening_modifiers_tests();
void run_runner_tests();
void run_command_capture_tests();
int command_capture_fixture(int argc, char **argv);
void run_splats_trace_tests();
void run_splats_gpu_tests();
#if __has_include("test_source_content.cpp")
void test_source_content();
#endif
#if __has_include("test_source1_model.cpp")
void test_source1_model();
#endif
#if __has_include("test_source1_map.cpp")
void test_source1_map();
#endif
#if __has_include("test_source2_model.cpp")
void test_source2_model();
#endif
#if __has_include("test_source2_map.cpp")
void test_source2_map();
#endif
#if __has_include("test_source_workshop.cpp")
void test_source_workshop();
#endif
struct TestGroup { const char *name; void (*run)(); };
static const TestGroup kTestGroups[] = {
    {"collaboration", [] {
       run_collab_session_tests();
       tests_collab_store();
       run_collab_transport_tests();
       test_collab_scene();
       run_collab_peer_tests();
       run_collab_worker_tests();
       run_collab_host_capacity_tests();
       run_collab_rendezvous_tests();
       run_collab_host_menu_tests();
       run_collab_identity_tests();
       run_collab_access_tests();
       tests_collab_board();
       run_collab_succession_tests();
     }},
    {"modeling", run_modeling_tests},
    {"render", run_render_tests},
    {"lighting", run_lighting_tests},
    {"gpu", run_gpu_tests},
    {"assets", [] { run_assets_tests(); tests_online_materials(); }},
    {"animation", run_animation_tests},
    {"physics", run_physics_tests},
    {"editor", [] {
       run_project_git_status_tests();
       run_project_git_tests();
       run_project_github_tests();
       run_version_control_tests();
       run_editor_tests();
     }},
    {"livelink", run_livelink_tests},
    {"input", run_input_tests},
    {"sketch", run_sketch_tests},
    {"board", run_board_tests},
    {"sculpt", run_sculpt_tests},
    {"hci", run_hci_tests},
    {"vr", run_vr_tests},
    {"blockout", run_blockout_tests},
    {"blockout_modifiers", run_blockout_modifiers_tests},
    {"blockout_join", run_blockout_join_tests},
    {"blockout_piece_modifiers", run_blockout_piece_modifiers_tests},
    {"splats", run_splats_tests},  // (Pass 27: point clouds and Gaussian splats)
    {"splats_raster", run_splats_raster_tests},  // (round 532)
    {"splats_trace", run_splats_trace_tests},
    {"splats_gpu", run_splats_gpu_tests},  // (round 534: Gaussian splats in the card path tracer)
    {"blockout_opening_modifiers", run_blockout_opening_modifiers_tests},
    {"runner", [] { run_runner_tests(); run_command_capture_tests(); }},
#if __has_include("test_source_content.cpp")
    {"source_content", test_source_content},
#endif
#if __has_include("test_source1_model.cpp")
    {"source1_model", test_source1_model},
#endif
#if __has_include("test_source1_map.cpp")
    {"source1_map", test_source1_map},
#endif
#if __has_include("test_source2_model.cpp")
    {"source2_model", test_source2_model},
#endif
#if __has_include("test_source2_map.cpp")
    {"source2_map", test_source2_map},
#endif
#if __has_include("test_source_workshop.cpp")
    {"source_workshop", test_source_workshop},
#endif
#if __has_include("ac123/test_model.cpp")
    {"ac123_model", [] { extern void run_ac123_model_tests(); run_ac123_model_tests(); }},
#endif
#if __has_include("ac123/test_wire.cpp")
    {"ac123_wire", [] { extern void run_ac123_wire_tests(); run_ac123_wire_tests(); }},
#endif
#if __has_include("ac123/test_input.cpp")
    {"ac123_input", [] { extern void run_ac123_input_tests(); run_ac123_input_tests(); }},
#endif
#if __has_include("ac123/test_adaptive.cpp")
    {"ac123_adaptive", [] { extern void run_ac123_adaptive_tests(); run_ac123_adaptive_tests(); }},
#endif
#if __has_include("ac123/test_oriented.cpp")
    {"ac123_oriented", [] { extern void run_ac123_oriented_tests(); run_ac123_oriented_tests(); }},
#endif
#if __has_include("ac123/test_hulls.cpp")
    {"ac123_hulls", [] { extern void run_ac123_hulls_tests(); run_ac123_hulls_tests(); }},
#endif
#if __has_include("ac123/test_voids.cpp")
    {"ac123_voids", [] { extern void run_ac123_voids_tests(); run_ac123_voids_tests(); }},
#endif
#if __has_include("ac123/test_sheets.cpp")
    {"ac123_sheets", [] { extern void run_ac123_sheets_tests(); run_ac123_sheets_tests(); }},
#endif
#if __has_include("ac123/test_stairs.cpp")
    {"ac123_stairs", [] { extern void run_ac123_stairs_tests(); run_ac123_stairs_tests(); }},
#endif
#if __has_include("ac123/test_merge.cpp")
    {"ac123_merge", [] { extern void run_ac123_merge_tests(); run_ac123_merge_tests(); }},
#endif
#if __has_include("ac123/test_metrics.cpp")
    {"ac123_metrics", [] { extern void run_ac123_metrics_tests(); run_ac123_metrics_tests(); }},
#endif
#if __has_include("ac123/test_sweep.cpp")
    {"ac123_sweep", [] { extern void run_ac123_sweep_tests(); run_ac123_sweep_tests(); }},
#endif
#if __has_include("ac123/test_walk.cpp")
    {"ac123_walk", [] { extern void run_ac123_walk_tests(); run_ac123_walk_tests(); }},
#endif
#if __has_include("ac123/test_profiles.cpp")
    {"ac123_profiles", [] { extern void run_ac123_profiles_tests(); run_ac123_profiles_tests(); }},
#endif
#if __has_include("ac123/test_refit.cpp")
    {"ac123_refit", [] { extern void run_ac123_refit_tests(); run_ac123_refit_tests(); }},
#endif
#if __has_include("ac123/test_cache.cpp")
    {"ac123_cache", [] { extern void run_ac123_cache_tests(); run_ac123_cache_tests(); }},
#endif
#if __has_include("ac123/test_jobs.cpp")
    {"ac123_jobs", [] { extern void run_ac123_jobs_tests(); run_ac123_jobs_tests(); }},
#endif
#if __has_include("ac123/test_budget.cpp")
    {"ac123_budget", [] { extern void run_ac123_budget_tests(); run_ac123_budget_tests(); }},
#endif
#if __has_include("ac123/test_save.cpp")
    {"ac123_save", [] { extern void run_ac123_save_tests(); run_ac123_save_tests(); }},
#endif
#if __has_include("ac123/test_physics.cpp")
    {"ac123_physics", [] { extern void run_ac123_physics_tests(); run_ac123_physics_tests(); }},
#endif
#if __has_include("ac123/test_overlay.cpp")
    {"ac123_overlay", [] { extern void run_ac123_overlay_tests(); run_ac123_overlay_tests(); }},
#endif
#if __has_include("ac123/test_parts.cpp")
    {"ac123_parts", [] { extern void run_ac123_parts_tests(); run_ac123_parts_tests(); }},
#endif
#if __has_include("ac123/test_inspector.cpp")
    {"ac123_inspector", [] { extern void run_ac123_inspector_tests(); run_ac123_inspector_tests(); }},
#endif
#if __has_include("ac123/test_batch.cpp")
    {"ac123_batch", [] { extern void run_ac123_batch_tests(); run_ac123_batch_tests(); }},
#endif
#if __has_include("ac123/test_fit.cpp")
    {"ac123_fit", [] { extern void run_ac123_fit_tests(); run_ac123_fit_tests(); }},
#endif
#if __has_include("ac123/test_editor.cpp")
    {"ac123_editor", [] { extern void run_ac123_editor_tests(); run_ac123_editor_tests(); }},
#endif
#if __has_include("ac123/test_export.cpp")
    {"ac123_export", [] { extern void run_ac123_export_tests(); run_ac123_export_tests(); }},
#endif
#if __has_include("ac123/test_sender.cpp")
    {"ac123_sender", [] { extern void run_ac123_sender_tests(); run_ac123_sender_tests(); }},
#endif
#if __has_include("ac123/test_build.cpp")
    {"ac123_build", [] { extern void run_ac123_build_tests(); run_ac123_build_tests(); }},
#endif
#if __has_include("ac123/test_qa.cpp")
    {"ac123_qa", [] { extern void run_ac123_qa_tests(); run_ac123_qa_tests(); }},
#endif
#if __has_include("ac123/test_stress.cpp")
    {"ac123_stress", [] { extern void run_ac123_stress_tests(); run_ac123_stress_tests(); }},
#endif
// Generated from the same numbered files that the test target compiles.
#define VG124_TEST(id) {"vg124_" #id, [] { extern void run_vg124_##id##_tests(); run_vg124_##id##_tests(); }},
#include "vg124_groups.inc"
#undef VG124_TEST
#define LL125_TEST(id) {"ll125_" #id, [] { extern void run_ll125_##id##_tests(); run_ll125_##id##_tests(); }},
#include "ll125_groups.inc"
#undef LL125_TEST
#define A126_TEST(owner) {"a126_" #owner, [] { extern void test_a126_##owner(); test_a126_##owner(); }},
#include "a126_groups.inc"
#undef A126_TEST
};

int ac123_group_count(const char *name) {
  int count = 0;
  for (const TestGroup &group : kTestGroups)
    if (std::string(name) == group.name) ++count;
  return count;
}

/* `--group`'s value as names: "a,b,c" (round 492). False, with the offender in `bad`, when a name is no group or is
 * empty ("a,,b", a trailing comma): a shard that misspells a group must fail, not run less than it says. */
static bool parse_groups(const std::string &list, std::vector<std::string> &names, std::string &bad) {
  std::stringstream in(list);
  std::string name;
  if (!list.empty() && list.back() == ',') return false;  // (bad stays empty: the name after the comma)
  while (std::getline(in, name, ',')) {
    bool known = false;
    for (const TestGroup &g : kTestGroups) known = known || name == g.name;
    if (!known) {
      bad = name;
      return false;
    }
    names.push_back(name);
  }
  return true;
}

int main(int argc, char **argv) {
  if (argc > 1 && std::string(argv[1]) == "--command-capture-fixture") return command_capture_fixture(argc, argv);
  if (argc > 1 && std::string(argv[1]) == "--fake-moonray") return fake_moonray(argc, argv);
  register_builtin_components();
  research::register_features();
  Log::echo_stdout = false;
  set_env("BLENDITY_PROJECT", "");  // the scratch project
  set_env("BLENDITY_TRASH", "");
  /* Round 556 (task 0538): the run's own preferences folder unless the caller chose one. A headless editor reads no
   * preferences, but it made the folder, and its livelink.json and brushes.txt went there: the user's ~/.blendity on
   * Windows when the variable was unset, a relative folder on Linux when a test had emptied it. */
  if (!std::getenv("BLENDITY_PREFS_DIR") || !*std::getenv("BLENDITY_PREFS_DIR")) set_env("BLENDITY_PREFS_DIR", "");
  set_env("BLENDITY_AI_DIR", fs::join(test_dir(), "no_ai"));  // (never the user's AI download: task 0129)
  /* Assets a test makes before any editor exists (clips, materials) go into the scratch project too: with no asset
   * root a relative path is the folder the tests run from - a real project's Assets (task 0081). */
  set_asset_root(std::getenv("BLENDITY_PROJECT"));
  g_asset_root_at_start = asset_root();
  /* GI Device Auto gathers on the CPU here, so a machine with a GPU and CI (without one) run the same
   * code; the GPU's own tests ask for it (task 0018). */
  if (!std::getenv("BLENDITY_GI_DEVICE")) set_env("BLENDITY_GI_DEVICE", "cpu");
  /* The same for OpenImageDenoise's Denoise Device Auto (task 0094). */
  if (!std::getenv("BLENDITY_DENOISE_DEVICE")) set_env("BLENDITY_DENOISE_DEVICE", "cpu");
  /* And Viewport Device Auto draws the views on the CPU (task 0096); the GPU view's own tests ask for it. */
  if (!std::getenv("BLENDITY_VIEWPORT_DEVICE")) set_env("BLENDITY_VIEWPORT_DEVICE", "cpu");
  /* And the path tracer's cards run GPU Compute (task 0170): the OptiX device's tests ask for it by name. */
  if (!std::getenv("BLENDITY_GPU_BACKEND")) set_env("BLENDITY_GPU_BACKEND", "vulkan");
  /* Round 558: OptiX's kernel cache of the tests' own - never the user's (%LOCALAPPDATA%\NVIDIA\OptixCache), one for
   * every test process (OptiX's cache takes several at once) and kept between runs, so a run after the first finds the
   * kernel compiled for its PTX. */
  if (!std::getenv("OPTIX_CACHE_PATH")) {
    const std::string optix_cache = fs::join(fs::temp_dir(), "blendity_tests_optix_cache");
    fs::make_dirs(optix_cache);
    set_env("OPTIX_CACHE_PATH", optix_cache);
  }
  /* Scenes default to Automatic lighting updates here (the behaviour the tests before task 0020 were written
   * for); Manual's own tests ask for it. */
  if (!std::getenv("BLENDITY_LIGHTING_UPDATES")) set_env("BLENDITY_LIGHTING_UPDATES", "automatic");
  /* Round 557: the cards' caches (the compiled kernels, the tracer's and the rasterizer's pipeline caches) in a folder of
   * the test programs' own, never the user's ~/.blendity/cache. One that stays between runs: a folder per run would
   * build every pipeline again (minutes of a card's first open). 557b: one per build - named by the folder the program
   * runs from - so two sessions' test runs (two worktrees, two builds) never share it. */
  if (!std::getenv("BLENDITY_CACHE_DIR"))
    set_env("BLENDITY_CACHE_DIR", fs::join(fs::temp_dir(), strprintf("blendity_test_cache_%016llx", (unsigned long long)std::hash<std::string>{}(fs::executable_dir()))));

  std::string group;
  for (int a = 1; a < argc; a++) {
    if (std::string(argv[a]) == "--group" && a + 1 < argc) group = argv[++a];
    else if (std::string(argv[a]) == "--list-groups") {
      for (const TestGroup &g : kTestGroups) std::printf("%s\n", g.name);
      return 0;
    }
  }
  std::vector<std::string> wanted;  // (empty: every group)
  std::string bad;
  if (!parse_groups(group, wanted, bad)) {
    std::printf("no such group: %s (--list-groups names them)\n", bad.c_str());
    return 2;
  }
  /* The groups run in the table's order whatever order they were named in, each once. */
  for (const TestGroup &g : kTestGroups) {
    if (!wanted.empty() && std::find(wanted.begin(), wanted.end(), g.name) == wanted.end()) continue;
    g.run();
  }

  /* BLENDITY_RENDER_CACHE_VERIFY=1 re-renders every view the render cache would have reused: none may
   * differ from the cached picture. */
  if (std::getenv("BLENDITY_RENDER_CACHE_VERIFY")) {
    std::printf("render cache verify: %llu stale pictures\n", (unsigned long long)Editor::render_cache_mismatches_all());
    CHECK(Editor::render_cache_mismatches_all() == 0);
  }
  std::printf("\n%d checks, %d failed\n", g_checks, g_fail);
  return g_fail;
}
