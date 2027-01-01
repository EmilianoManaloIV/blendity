// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/decal_state.h"

namespace {
using namespace platform;
const char *const artwork = "Assets/Textures/WorkflowMark.png";

// Begin with an empty scene and one imported image. Exercise creation, editing,
// placement and persistence through input events in both keymap presets.
struct Artist {
  Editor ed;

  Artist(bool interior) {
    ed.init_headless(1600, 1000);
    ed.set_essentials_for_test(true);
    ed.set_keymap_preset(interior ? "Unity" : "Blender");
    ed.clear_selection_for_test();
    ed.scene().clear();
    ed.record_buttons_for_test(true);
    ed.set_clock_for_test(100);
    // Start the interior view inside the room, facing its far wall.
    SceneCamera camera;
    camera.pivot = {};
    camera.yaw = camera.pitch = 0;
    camera.distance = interior ? 1.6f : 3.0f;
    ed.set_scene_camera_for_test(camera);
    const auto path = resolve_asset_path(artwork);
    fs::make_dirs(fs::parent(path));
    const uint32_t pixels[] = {0xffff0000, 0xff0000ff, 0x8000ff00, 0xffffffff};
    CHECK(write_png(path, pixels, 2, 2, 2, true));
    texture_cache_forget(path);
    settle();
    CHECK(ed.scene().object_count() == 0);
  }

  void step(std::vector<Event> events = {}, int window = 0) {
    ed.set_clock_for_test(ed.clock_for_test() + 0.025);
    if (window) ed.step_window_headless(window, std::move(events));
    else ed.step_frame_headless(std::move(events));
  }

  void settle() {
    step();
    step();
    for (int n = 0; n < 100 && (ed.scene_camera_for_test().animating || ed.eval_jobs_running_for_test() ||
                              ed.blockout_jobs_running_for_test() || ed.file_jobs_running()); ++n)
      step();
  }

  void key(int k, int mods = 0) {
    Event e;
    e.key = k;
    e.mods = mods;
    e.type = EventType::KeyDown;
    step({e});
    e.type = EventType::KeyUp;
    step({e});
  }

  void type(const std::string &s) {
    std::vector<Event> events;
    for (char c : s) {
      Event e;
      e.type = EventType::Text;
      e.codepoint = uint32_t(c);
      events.push_back(e);
    }
    step(events);
  }

  void search(const std::string &action) {
    key(KEY_F3);
    type(action);
    key(KEY_ENTER);
    settle();
  }

  void mouse(EventType type, int x, int y, int window = 0) {
    Event e;
    e.x = x;
    e.y = y;
    e.type = type;
    step({e}, window);
  }

  int panel(WindowKind kind, int width) {
    const int id = ed.open_window_for_test(kind, width, 800);
    auto *w = ed.window_for_test(id);
    CHECK(w);
    if (!w) return 0;
    w->ui.record_buttons = true;
    settle();
    return id;
  }

  bool click(const std::string &label, int window = 0, bool hover = false) {
    const auto &ui = window ? ed.window_for_test(window)->ui : ed.ui_for_test();
    for (int n = 0; n < 12; ++n) {
      auto pos = ui.button_rects.find(label);
      if (pos != ui.button_rects.end() && !pos->second.empty()) {
        const Recti r = pos->second;
        const int x = r.x + r.w / 2, y = r.y + r.h / 2;
        Recti clip;
        for (const auto &c : ui.controls)
          if (c.r.x == r.x && c.r.y == r.y && c.r.w == r.w && c.r.h == r.h) clip = c.clip;
        if (!clip.empty() && (r.y < clip.y || r.bottom() > clip.bottom())) {
          Event wheel;
          wheel.x = clip.x + clip.w / 2;
          wheel.y = clip.y + clip.h / 2;
          wheel.type = EventType::Wheel;
          wheel.wheel_y = (wheel.y - y) / (3.0f * ui.row_h());
          mouse(EventType::MouseMove, wheel.x, wheel.y, window);
          step({wheel}, window);
          continue;
        }
        mouse(EventType::MouseMove, x, y, window);
        if (!hover) {
          mouse(EventType::MouseDown, x, y, window);
          mouse(EventType::MouseUp, x, y, window);
        }
        settle();
        return true;
      }
      step({}, window);
    }
    std::printf("  Missing control %s in window %d\n", label.c_str(), window);
    CHECK(false);
    return false;
  }

  bool place(bool keyboard) {
    const int textures = panel(WindowKind::Textures, 520);
    if (!textures || !click("New", textures) || !click("submenu:Decal from Assets", textures, true) ||
        !click(std::string("menu:") + artwork, textures)) return false;
    int x = 0, y = 0;
    if (!ed.project_to_window({0.1f, 0.1f, 0}, x, y)) {
      CHECK(false);
      return false;
    }
    mouse(EventType::MouseMove, x, y);
    if (keyboard) key(KEY_ENTER);
    else {
      mouse(EventType::MouseDown, x, y);
      mouse(EventType::MouseUp, x, y);
    }
    settle();
    const auto *g = ed.active_object_for_test();
    CHECK(g && g->get<SurfaceDecal>());
    return g && g->get<SurfaceDecal>();
  }

  bool reopen(const std::string &name) {
    key(KEY_S, MOD_CTRL);
    settle();
    key(KEY_A, MOD_CTRL);
    type(name);
    key(KEY_ENTER);
    settle();
    if (ed.scene().path.empty() && ed.ui_for_test().button_rects.count("Replace")) click("Replace");
    const auto path = ed.scene().path;
    CHECK(!path.empty() && fs::exists(path) && fs::stem(path) == name);
    if (path.empty()) return false;
    key(KEY_N, MOD_CTRL);
    settle();
    CHECK(ed.scene().path.empty());
    key(KEY_O, MOD_CTRL);
    settle();
    if (!click("menu:Assets/Scenes/" + name + ".scene")) return false;
    CHECK(ed.scene().path == path);
    return ed.scene().path == path;
  }
};

void workflow(bool interior) {
  Artist a(interior);
  auto &ed = a.ed;
  if (interior) {
    if (!a.click("menubar:GameObject") || !a.click("submenu:Blockout", 0, true) ||
        !a.click("menu:Room (Box)")) return;
  } else {
    if (!a.click("menubar:GameObject") || !a.click("submenu:3D Object", 0, true) || !a.click("menu:Sphere")) return;
  }
  auto *host = ed.scene().find_by_name(interior ? "Blockout" : "Sphere");
  CHECK(host && host->mesh_filter() && host->mesh_filter()->mesh && host->mesh_filter()->mesh->face_count());
  if (!host || !host->mesh_filter() || !host->mesh_filter()->mesh) return;
  const auto host_id = host->id;
  if (interior) {
    auto *piece = ed.active_object_for_test();
    CHECK(piece && piece->get<BlockoutPiece>() && piece->get<BlockoutPiece>()->room);
  } else {
    a.search("Sculpt Mode On / Off");
    CHECK(ed.sculpt_for_test());
    if (!ed.sculpt_for_test()) return;
    const auto before = host->mesh_filter()->mesh->positions;
    int x = 0, y = 0;
    CHECK(ed.project_to_window(host->world_position(), x, y));
    a.mouse(EventType::MouseMove, x, y);
    a.mouse(EventType::MouseDown, x, y);
    for (int dx = 4; dx <= 16; dx += 4) a.mouse(EventType::MouseMove, x + dx, y);
    a.mouse(EventType::MouseUp, x + 16, y);
    a.settle();
    CHECK(host->mesh_filter()->mesh->positions != before);
    a.key(KEY_ESCAPE);
    CHECK(!ed.sculpt_for_test());
    const int uv = a.panel(WindowKind::UVEditor, 480);
    const auto old_uvs = host->mesh_filter()->mesh->uvs;
    if (!uv || !a.click("Smart UV", uv)) return;
    const auto &mesh = *host->mesh_filter()->mesh;
    CHECK(mesh.has_uvs());
    CHECK(old_uvs.size() != mesh.uvs.size() || !std::equal(old_uvs.begin(), old_uvs.end(), mesh.uvs.begin(),
                                                         [](Vec2 p, Vec2 q) { return p.x == q.x && p.y == q.y; }));
    const int inspector = a.panel(WindowKind::Inspector, 480);
    if (!inspector || !a.click("Add Modifier", inspector) || !a.click("menu:Subdivision Surface", inspector)) return;
    CHECK(host->get<SubdivisionSurface>());
  }
  a.search("Create Directional Light");
  auto *light = ed.active_object_for_test();
  CHECK(light && light->get<Light>());
  if (!light || !light->get<Light>()) return;
  const auto light_id = light->id;
  if (!a.place(interior)) return;
  auto *mark = ed.active_object_for_test();
  const auto mark_id = mark->id;
  auto *decal = mark->get<SurfaceDecal>();
  CHECK(decal->targets == std::to_string(host_id) && decal->maps[0].path == artwork);
  CHECK(mark->mesh_filter() && mark->mesh_filter()->mesh && mark->mesh_filter()->mesh->face_count());
  const auto anchor = decal->anchor;
  const auto position = mark->world_position();
  if (!a.reopen(interior ? "WorkflowRoom" : "WorkflowSphere")) return;
  host = ed.scene().find(host_id);
  light = ed.scene().find(light_id);
  mark = ed.scene().find(mark_id);
  CHECK(host && (interior ? host->get<Blockout>() != nullptr : host->get<SubdivisionSurface>() != nullptr));
  CHECK(light && light->get<Light>());
  decal = mark ? mark->get<SurfaceDecal>() : nullptr;
  CHECK(decal && decal->maps[0].path == artwork && decal->targets == std::to_string(host_id) &&
        decal->anchor == anchor && length(mark->world_position() - position) < 0.001f);
  CHECK(mark && mark->mesh_filter() && mark->mesh_filter()->mesh && mark->mesh_filter()->mesh->face_count());
}
}  // namespace

void run_decal_workflow_tests() {
  test("1647 Unity: create and light a room, place a decal with Enter and reopen the scene", [] { workflow(true); });
  test("1647 Blender: sculpt, unwrap and subdivide a sphere, light it, place a decal and reopen", [] { workflow(false); });
}
