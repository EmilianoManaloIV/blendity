// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#if defined(__linux__)
#include <sys/resource.h>
#include <unistd.h>
#include <csignal>
#include <fstream>
#endif
#include "../src/scene/decal_state.h"
#include "../src/scene/decal_projection.h"
#include "../src/core/json.h"
#include "../src/core/net_server.h"

namespace {
// A user can find the Decal action at narrow widths, cancel and pick a face with
// the mouse, and undo a placement. Both modes keep their source images, respect
// the selected targets and retain other material users. A frozen overlay holds
// its geometry through edits. Unfreezing follows the host. A UV layer takes
// effect on the target, survives save/reload, and removal restores the original.
// A legacy client sees a textured overlay and a UV result on save, then a move
// and removal. No authored image plane or unsaved edit travels to the client.
const char *const mark = "Assets/Textures/mark.png";

std::string decal_image() {
  std::vector<uint32_t> pixels(32 * 32, 0);
  for (int y = 4; y < 28; ++y) {
    for (int x = 4; x < 28; ++x) {
      const uint32_t top = x < 16 ? 0xffff0000u : 0x8000ffffu;
      const uint32_t bottom = x < 16 ? 0xff00ff00u : 0xffff8000u;
      pixels[y * 32 + x] = y < 16 ? top : bottom;
    }
  }
  const auto path = resolve_asset_path(mark);
  fs::make_dirs(fs::parent(path));
  CHECK(write_png(path, pixels.data(), 32, 32, 32, true));
  texture_cache_forget(path);
  std::string bytes;
  CHECK(fs::read_file(path, bytes));
  return bytes;
}

GameObject *decal_wall(Editor &ed, const std::string &name, float x) {
  auto *g = ed.scene().create(name);
  auto m = std::make_shared<Mesh>();
  m->positions = {{-1, -1, 0}, {-1, 1, 0}, {1, 1, 0}, {1, -1, 0}};
  const uint32_t indices[] = {0, 1, 2, 3};
  const Vec2 uv[] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
  m->add_face(indices, 4, uv, 0);
  g->add<MeshFilter>()->mesh = m;
  g->add<MeshRenderer>()->materials = {make_material(name, {0.6f, 0.6f, 0.6f})};
  g->set_local_position({x, 0, 0});
  ed.select_object(g->id);
  ed.volume_commit("Create " + name);
  return g;
}

void decal_start(Editor &ed) {
  ed.init_headless(1200, 800);
  ed.set_essentials_for_test(true);
  ed.clear_selection_for_test();
  ed.scene().clear();
  ed.command("camera 0 0 4 0 0 0");
  ed.record_buttons_for_test(true);
  ed.step_frame_headless();
}

GameObject *decal_add(Editor &ed, GameObject &target) {
  ed.select_object(target.id);
  ed.command(std::string("decal add \"") + mark + "\"");
  ed.step_frame_headless();
  auto *g = ed.active_object_for_test();
  CHECK(g && g->get<SurfaceDecal>());
  return g && g->get<SurfaceDecal>() ? g : nullptr;
}

void decal_click(Editor &ed, int id, Recti r) {
  platform::Event e;
  e.x = r.x + r.w / 2;
  e.y = r.y + r.h / 2;
  for (auto type : {platform::EventType::MouseMove, platform::EventType::MouseDown, platform::EventType::MouseUp}) {
    e.type = type;
    if (id) ed.step_window_headless(id, {e});
    else ed.step_frame_headless({e});
  }
  ed.step_frame_headless();
  ed.step_frame_headless();
}

bool decal_inspector_click(Editor &ed, int id, const std::string &label) {
  auto &ui = ed.window_for_test(id)->ui;
  for (int i = 0; i < 12; ++i) {
    for (const auto &c : ui.controls) {
      if (c.layer || c.label != label || c.clip.empty()) continue;
      if (c.r.x < c.clip.x || c.r.right() > c.clip.right()) return false;
      if (c.r.y >= c.clip.y && c.r.bottom() <= c.clip.bottom()) {
        decal_click(ed, id, c.r);
        return true;
      }
      platform::Event wheel;
      wheel.x = c.clip.x + c.clip.w / 2;
      wheel.y = c.clip.y + c.clip.h / 2;
      wheel.wheel_y = (wheel.y - c.r.y - c.r.h / 2) / (3.0f * ui.row_h());
      wheel.type = platform::EventType::MouseMove;
      ed.step_window_headless(id, {wheel});
      wheel.type = platform::EventType::Wheel;
      ed.step_window_headless(id, {wheel});
      break;
    }
    ed.step_window_headless(id, {});
  }
  std::printf("  Decal control unavailable at this width: %s\n", label.c_str());
  return false;
}

void decal_resolution_test(int width, float scale) {
  Editor ed;
  decal_start(ed);
  ed.set_ui_scale_for_test(scale);
  decal_image();
  auto *decal = decal_add(ed, *decal_wall(ed, "Wall", 0));
  if (!decal) return;
  const auto id = decal->id;
  const int window = ed.open_window_for_test(WindowKind::Inspector, width, 820);
  auto *inspector = ed.window_for_test(window);
  CHECK(inspector);
  if (!inspector) return;
  auto &ui = inspector->ui;
  ui.record_buttons = true;
  ed.step_frame_headless();
  ed.step_frame_headless();
  CHECK(decal_inspector_click(ed, window, "Project to UV"));
  const auto *projected = ed.scene().find(id);
  CHECK(projected && projected->get<SurfaceDecal>() && projected->get<SurfaceDecal>()->output == 1);
  CHECK(decal_inspector_click(ed, window, "Decal Advanced"));
  const auto resolution = [&] {
    auto *object = ed.scene().find(id);
    return object && object->get<SurfaceDecal>() ? object->get<SurfaceDecal>()->resolution : -1;
  };
  const auto field = [&] {
    auto it = ui.button_rects.find("field:Resolution");
    return it == ui.button_rects.end() ? Recti{} : it->second;
  };
  for (int i = 0; i < 12; ++i) {
    const Recti number = field();
    if (!number.empty() && number.y > 0 && number.bottom() + 2 * ui.row_h() < 820) break;
    platform::Event wheel;
    wheel.x = width / 2;
    wheel.y = 410;
    wheel.wheel_y = -2;
    wheel.type = platform::EventType::MouseMove;
    ed.step_window_headless(window, {wheel});
    wheel.type = platform::EventType::Wheel;
    ed.step_window_headless(window, {wheel});
    ed.step_window_headless(window, {});
  }
  const Recti number = field();
  const Recti half = ui.button_rects["/2"], twice = ui.button_rects["x2"];
  Recti preset;
  for (const auto &control : ui.controls) {
    if (!control.layer && std::strcmp(control.kind, "combo") == 0 && control.label == "512") preset = control.r;
  }
  const Recti buttons[] = {number, half, twice, preset};
  for (const Recti &r : buttons) {
    CHECK(!r.empty() && r.x >= 0 && r.right() <= width && r.y >= 0 && r.bottom() <= 820);
    for (const Recti &other : buttons)
      if (&r != &other) CHECK(r.intersect(other).empty());
  }
  if (number.empty() || preset.empty() || half.empty() || twice.empty()) return;
  CHECK(number.w >= ui.font.text_width("4096") + ui.px(2));
  const auto tip = [&](Recti rect) {
    return ui.tooltip_texts[strprintf("%d,%d,%d,%d", rect.x, rect.y, rect.w, rect.h)];
  };
  CHECK(tip(number).find("pixels per side") != std::string::npos);
  CHECK(tip(half).find("minimum 16 pixels") != std::string::npos);
  CHECK(tip(twice).find("maximum 4096 pixels") != std::string::npos);
  CHECK(tip(preset).find("pixels per side") != std::string::npos);
  decal_click(ed, window, half);
  CHECK(resolution() == 256);
  decal_click(ed, window, twice);
  CHECK(resolution() == 512);
  decal_click(ed, window, preset);
  int options = 0;
  for (const auto &control : ui.controls)
    if (control.layer && std::strcmp(control.kind, "menu") == 0) ++options;
  CHECK(options == 9);
  for (int size = 16; size <= 4096; size *= 2)
    CHECK(ui.button_rects.count("menu:" + std::to_string(size)));
  CHECK(ui.button_rects.count("menu:16") && ui.button_rects.count("menu:4096"));
  CHECK(!ui.button_rects.count("menu:8") && !ui.button_rects.count("menu:8192"));
  if (!ui.button_rects.count("menu:128")) return;
  decal_click(ed, window, ui.button_rects.at("menu:128"));
  CHECK(resolution() == 128);
  decal_click(ed, window, field());
  platform::Event entry;
  entry.type = platform::EventType::Text;
  for (char c : std::string("200")) {
    entry.codepoint = c;
    ed.step_window_headless(window, {entry});
  }
  entry.type = platform::EventType::KeyDown;
  entry.key = platform::KEY_ENTER;
  ed.step_window_headless(window, {entry});
  entry.type = platform::EventType::KeyUp;
  ed.step_window_headless(window, {entry});
  CHECK(resolution() == 200);
  decal_click(ed, window, preset);
  CHECK(ui.button_rects.count("menu:16"));
  if (!ui.button_rects.count("menu:16")) return;
  decal_click(ed, window, ui.button_rects.at("menu:16"));
  CHECK(resolution() == 16);
  const auto undo_once = [&] {
    Recti edit;
    CHECK(ed.button_rect_for_test("menubar:Edit", edit));
    if (edit.empty()) return;
    decal_click(ed, 0, edit);
    Recti undo;
    for (const auto &control : ed.ui_for_test().controls)
      if (control.layer && control.label.rfind("Undo ", 0) == 0) undo = control.r;
    CHECK(!undo.empty());
    if (!undo.empty()) decal_click(ed, 0, undo);
  };
  undo_once();
  CHECK(resolution() == 200);
  undo_once();
  CHECK(resolution() == 128);
}

void decal_ui_test(int width,float scale) {
  Editor ed;
  decal_start(ed);
  ed.set_ui_scale_for_test(scale);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  const auto wall_id = wall->id;
  ed.step_frame_headless();
  Recti open, item;
  CHECK(ed.button_rect_for_test("menubar:GameObject", open));
  if (!open.empty()) {
    decal_click(ed, 0, open);
    CHECK(ed.button_rect_for_test("menu:Decal...", item));
    CHECK(!item.empty());
  }
  platform::Event escape;
  escape.type = platform::EventType::KeyDown;
  escape.key = platform::KEY_ESCAPE;
  ed.step_frame_headless({escape});
  escape.type = platform::EventType::KeyUp;
  ed.step_frame_headless({escape});
  const auto count = ed.scene().object_count();
  const std::string place = std::string("decal place \"") + mark + "\"";
  ed.command(place);
  escape.type = platform::EventType::KeyDown;
  ed.step_frame_headless({escape});
  escape.type = platform::EventType::KeyUp;
  ed.step_frame_headless({escape});
  int x = 0, y = 0;
  CHECK(ed.project_to_window({0.3f, 0.2f, 0}, x, y));
  decal_click(ed, 0, {x, y, 1, 1});
  CHECK(ed.scene().object_count() == count);
  ed.command(place);
  ed.step_frame_headless();
  decal_click(ed, 0, {x, y, 1, 1});
  auto *g = ed.active_object_for_test();
  CHECK(g && g->get<SurfaceDecal>());
  if (!g || !g->get<SurfaceDecal>()) return;
  const auto id = g->id;
  CHECK_NEAR(g->world_position().x, 0.3f, 0.03f);
  CHECK_NEAR(g->world_position().y, 0.2f, 0.03f);
  CHECK(!g->get<SurfaceDecal>()->frozen);
  CHECK(g->mesh_filter() && g->mesh_filter()->mesh && g->mesh_filter()->mesh->face_count());
  const int window = ed.open_window_for_test(WindowKind::Inspector, width, 660);
  CHECK(ed.window_for_test(window));
  if (!ed.window_for_test(window)) return;
  ed.window_for_test(window)->ui.record_buttons = true;
  ed.step_frame_headless();
  ed.step_frame_headless();
  CHECK(decal_inspector_click(ed, window, "Freeze"));
  g = ed.scene().find(id);
  CHECK(g && g->get<SurfaceDecal>() && g->get<SurfaceDecal>()->frozen);
  CHECK(decal_inspector_click(ed, window, "Auto Conform"));
  CHECK(decal_inspector_click(ed, window, "Project to UV"));
  g = ed.scene().find(id);
  CHECK(g && g->get<SurfaceDecal>() && g->get<SurfaceDecal>()->output == 1);
  ed.command("undo");
  ed.step_frame_headless();
  g = ed.scene().find(id);
  CHECK(g && g->get<SurfaceDecal>() && g->get<SurfaceDecal>()->output == 0);
  CHECK(ed.scene().find(wall_id));
}

void decal_wrap_test() {
  Editor ed;
  decal_start(ed);
  const auto original = decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  auto *d = g->get<SurfaceDecal>();
  CHECK(d->output == 0 && !d->frozen);
  CHECK(g->mesh_filter() && g->mesh_filter()->mesh && g->mesh_filter()->mesh->face_count());
  CHECK(g->mesh_renderer() && !g->mesh_renderer()->materials.empty());
  if (!g->mesh_filter() || !g->mesh_filter()->mesh || !g->mesh_renderer()) return;
  auto &mat = g->mesh_renderer()->main_material();
  CHECK(mat.surface == int(MaterialSurface::Transparent));
  CHECK(!mat.base_map.empty() && !mat.cast_shadows);
  CHECK(g->mesh_filter()->mesh->uvs.size() == g->mesh_filter()->mesh->corner_count());
  CHECK(!g->get<ColliderComponent>());
  const auto before = g->mesh_filter()->mesh;
  ed.command("decal freeze");
  wall->set_local_position({0, 0, 0.1f});
  ed.volume_commit("Move the wall");
  ed.command("save DecalFreeze");
  CHECK(d->frozen && g->mesh_filter()->mesh == before);
  ed.command("decal auto");
  CHECK(!d->frozen && g->mesh_filter()->mesh != before);
  ed.command("decal size 0.8 0.6");
  ed.command("decal opacity 0.5");
  ed.command("decal map normal Assets/Textures/mark.png");
  ed.command("decal channel normal off");
  CHECK_NEAR(d->width, 0.8f, 0.001f);
  CHECK_NEAR(d->height, 0.6f, 0.001f);
  CHECK_NEAR(d->opacity, 0.5f, 0.001f);
  CHECK(g->mesh_renderer()->main_material().normal_map.empty());
  ed.command("decal channel normal on");
  CHECK(!g->mesh_renderer()->main_material().normal_map.empty());
  ed.command("decal exclude Wall");
  CHECK(!g->mesh_filter() || !g->mesh_filter()->mesh || !g->mesh_filter()->mesh->face_count());
  ed.command("decal target Wall");
  CHECK(d->targets.find(std::to_string(wall->id)) != std::string::npos);
  std::string after;
  CHECK(fs::read_file(resolve_asset_path(mark), after) && after == original);
}

void decal_uv_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  auto *other = decal_wall(ed, "Other", 3);
  const auto source = wall->mesh_renderer()->materials[0];
  other->mesh_renderer()->materials[0] = source;
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  const auto id = g->id, wall_id = wall->id, other_id = other->id;
  ed.command("decal uv");
  ed.command("decal bake");
  CHECK(g->get<SurfaceDecal>()->output == 1);
  CHECK(!g->mesh_filter() || !g->mesh_filter()->mesh || !g->mesh_filter()->mesh->face_count());
  CHECK(wall->mesh_renderer()->materials[0] != source && source->base_map.empty());
  CHECK(other->mesh_renderer()->materials[0] == source);
  const auto path = wall->mesh_renderer()->main_material().base_map.path;
  Bitmap image;
  std::string error;
  CHECK(!path.empty() && load_image(resolve_asset_path(path), image, error));
  if (image.width > 0 && image.height > 0 && !image.rgba8.empty()) {
    const auto pixel = [&](int x, int y) {
      return image.rgba8.data() + 4 * (y * image.width + x);
    };
    auto a = pixel(image.width * 3 / 8, image.height * 3 / 8);
    auto b = pixel(image.width * 5 / 8, image.height * 3 / 8);
    // Check from the visible side of the wall. Native renders revealed
    // that asserting projector-local X instead mirrored the source image.
    CHECK(a[0] > a[1] && b[0] < b[1]);
  }
  ed.command("save DecalUV");
  ed.step_frame_headless();
  Scene loaded;
  CHECK(load_scene(ed.scene().path, loaded, error));
  auto *copy = loaded.find(id);
  CHECK(copy && copy->get<SurfaceDecal>() && copy->get<SurfaceDecal>()->output == 1);
  CHECK(loaded.find(wall_id) && loaded.find(wall_id)->get<DecalBase>());
  ed.command("open DecalUV");
  ed.step_frame_headless();
  ed.select_object(id);
  ed.command("delete");
  ed.step_frame_headless();
  ed.command("save DecalUV");
  wall = ed.scene().find(wall_id);
  other = ed.scene().find(other_id);
  CHECK(!ed.scene().find(id));
  CHECK(wall && other);
  if (!wall || !other) return;
  CHECK(wall->mesh_renderer()->main_material().base_map.empty());
  CHECK(wall->mesh_renderer()->materials[0] == other->mesh_renderer()->materials[0]);
  ed.command("undo");
  ed.step_frame_headless();
  CHECK(ed.scene().find(id) && ed.scene().find(id)->get<SurfaceDecal>());
}
void decal_uv_layout_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  auto source = wall->mesh_filter()->mesh;
  for (auto &p : source->uvs) p = p * 2;
  source->touch();
  ed.volume_commit("Tile the wall");
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("decal uv");
  CHECK(!g->get<SurfaceDecal>()->status.empty());
  CHECK(wall->mesh_filter()->mesh == source);
  CHECK(wall->mesh_renderer()->main_material().base_map.empty());
  ed.command("decal generate");
  CHECK(wall->mesh_filter()->mesh != source);
  CHECK(!wall->mesh_renderer()->main_material().base_map.empty());
  CHECK(source->uvs[2].x == 2);
  ed.command("decal wrap");
  CHECK(wall->mesh_filter()->mesh == source);
  CHECK(wall->mesh_renderer()->main_material().base_map.empty());
}

void decal_stack_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  auto *first = decal_add(ed, *wall);
  if (!first) return;
  ed.command("decal uv");
  const auto original = wall->mesh_renderer()->main_material().base_map.path;
  CHECK(!original.empty());
  auto *second = decal_add(ed, *wall);
  if (!second) return;
  ed.command("decal layer 1");
  ed.command("decal uv");
  ed.command("position 0.4 0 0");
  ed.command("save DecalLayers");
  const auto combined = wall->mesh_renderer()->main_material().base_map.path;
  CHECK(!combined.empty() && combined != original);
  CHECK(fs::remove_file(resolve_asset_path(mark)));
  ed.command("delete");
  ed.command("save DecalLayers");
  CHECK(wall->mesh_renderer()->main_material().base_map.path == original);
  CHECK(ed.scene().find(first->id) == first);
  // Older scenes stored no contributor IDs. Preserve their last bake on load.
  auto *base = wall->get<DecalBase>();
  CHECK(base);
  if (!base) return;
  base->layers.clear();
  const auto id = wall->id;
  const auto survivor = first->id;
  ed.command("save LegacyDecal");
  ed.command("open LegacyDecal");
  ed.select_object(survivor);
  ed.command("decal bake");
  auto *reloaded = ed.scene().find(survivor);
  CHECK(reloaded && reloaded->get<SurfaceDecal>() &&
        reloaded->get<SurfaceDecal>()->status.find("Cannot read") != std::string::npos);
  auto *restored = ed.scene().find(id);
  CHECK(restored && restored->mesh_renderer()->main_material().base_map.path == original);
  decal_image();
}

// A decal owns its derived output. Later artist edits to the host must
// survive deletion, including edits made while generated UVs are active.
void decal_host_edit_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  const auto wall_id = wall->id;
  auto original = wall->mesh_filter()->mesh;
  for (auto &uv : original->uvs) uv = uv * 2;
  original->touch();
  ed.volume_commit("Tile the wall");
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  const auto id = g->id;
  ed.command("decal generate");
  CHECK(wall->mesh_filter()->mesh != original);
  CHECK(!wall->mesh_renderer()->main_material().base_map.empty());
  auto replacement = make_material("Painted wall", {0.2f, 0.4f, 0.7f});
  wall->mesh_renderer()->materials[0] = replacement;
  auto &edited = *mesh_make_mutable(wall->mesh_filter()->mesh);
  edited.positions[0].x -= 0.25f;
  edited.touch();
  ed.volume_commit("Change the paint and move a corner");
  ed.select_object(id);
  ed.command("delete");
  ed.command("save DecalEditedHost");
  wall = ed.scene().find(wall_id);
  CHECK(wall && wall->mesh_filter() && wall->mesh_renderer());
  if (!wall || !wall->mesh_filter() || !wall->mesh_renderer()) return;
  CHECK(wall->mesh_renderer()->materials[0] == replacement);
  CHECK(wall->mesh_renderer()->main_material().base_map.empty());
  auto restored = wall->mesh_filter()->mesh;
  CHECK(restored && restored->positions.size() == 4 && restored->uvs.size() == 4);
  if (!restored || restored->positions.size() != 4 || restored->uvs.size() != 4) return;
  CHECK_NEAR(restored->positions[0].x, -1.25f, 0.0001f);
  CHECK_NEAR(restored->uvs[2].x, 2.0f, 0.0001f);
}

void decal_normal_only_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  const Vec3 color(0.2f, 0.4f, 0.7f);
  wall->mesh_renderer()->main_material().base_color = color;
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("decal map normal Assets/Textures/mark.png");
  ed.command("decal channel color off");
  ed.command("decal wrap");
  ed.command("save DecalNormalOnly");
  CHECK(!g->mesh_filter() || !g->mesh_filter()->mesh || !g->mesh_filter()->mesh->face_count());
  auto &mat = wall->mesh_renderer()->main_material();
  CHECK(mat.base_color == color);
  CHECK(mat.base_map.empty());
  CHECK(!mat.normal_map.empty() && mat.normal_map.non_color);
  Bitmap normal;
  std::string error;
  CHECK(load_image(resolve_asset_path(mat.normal_map.path), normal, error));
  if (normal.rgba8.empty()) return;
  const size_t center = 4 * (size_t(normal.height / 2) * normal.width + normal.width / 2);
  CHECK(center + 2 < normal.rgba8.size());
  if (center + 2 >= normal.rgba8.size()) return;
  CHECK(normal.rgba8[center] != 128 || normal.rgba8[center + 1] != 128);
}

void decal_unhit_slot_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  auto source = wall->mesh_filter()->mesh;
  for (auto &uv : source->uvs) uv = uv * 2;
  // The second quad is behind the projector, with its own material.
  for (auto p : std::vector<Vec3>(source->positions)) {
    p.z += 2;
    source->positions.push_back(p);
  }
  const uint32_t indices[] = {4, 5, 6, 7};
  const Vec2 uv[] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
  source->add_face(indices, 4, uv, 1);
  source->touch();
  auto second = make_material("Back panel", {0.1f, 0.3f, 0.8f});
  wall->mesh_renderer()->materials.push_back(second);
  ed.volume_commit("Add a back panel");
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("decal generate");
  CHECK(wall->mesh_filter()->mesh != source);
  auto &slots = wall->mesh_renderer()->materials;
  CHECK(slots.size() == 2);
  if (slots.size() != 2) return;
  CHECK(!slots[0]->base_map.empty());
  CHECK(slots[1]->base_map.empty());
  CHECK(slots[1]->base_color == second->base_color);
  CHECK(wall->mesh_filter()->mesh->material_of(1) == 1);
}

void decal_roughness_edit_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  const auto wall_id = wall->id;
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("decal uv");
  auto &paint = wall->mesh_renderer()->main_material();
  CHECK(!paint.base_map.empty());
  paint.roughness = 0.27f;
  paint.touch();
  ed.volume_commit("Edit the wall finish");
  ed.select_object(g->id);
  ed.command("position 0.25 0 0");
  ed.command("save DecalRoughness");
  CHECK(!wall->mesh_renderer()->main_material().base_map.empty());
  ed.command("delete");
  ed.command("save");
  auto &restored = wall->mesh_renderer()->main_material();
  CHECK(restored.base_map.empty());
  CHECK_NEAR(restored.roughness, 0.27f, 0.0001f);
  Scene loaded;
  std::string error;
  CHECK(load_scene(ed.scene().path, loaded, error));
  auto *copy = loaded.find(wall_id);
  CHECK(copy && copy->mesh_renderer());
  if (!copy || !copy->mesh_renderer()) return;
  CHECK(copy->mesh_renderer()->main_material().base_map.empty());
  CHECK_NEAR(copy->mesh_renderer()->main_material().roughness, 0.27f, 0.0001f);
}

// A full ring with a single UV seam and no caps or collapsed pole UVs.
// The spherical band and the cylinder share the same unique UV layout.
MeshPtr decal_band(bool sphere) {
  auto m = std::make_shared<Mesh>();
  constexpr int segments = 24, rows = 4;
  for (int y = 0; y <= rows; ++y) {
    const float h = float(y) / rows - 0.5f;
    const float radius = sphere ? std::cos(h) : 1.0f;
    for (int x = 0; x < segments; ++x) {
      const float angle = 2 * kPi * float(x) / segments;
      m->add_vert({radius * std::sin(angle), sphere ? std::sin(h) : h, -radius * std::cos(angle)});
    }
  }
  for (int y = 0; y < rows; ++y) {
    for (int x = 0; x < segments; ++x) {
      const uint32_t a = y * segments + x, b = y * segments + (x + 1) % segments;
      const uint32_t corners[] = {a, a + segments, b + segments, b};
      const float u = float(x) / segments, v = float(y) / rows;
      const float u1 = float(x + 1) / segments, v1 = float(y + 1) / rows;
      const Vec2 uv[] = {{u, v}, {u, v1}, {u1, v1}, {u1, v}};
      m->add_face(corners, 4, uv, 0);
    }
  }
  return m;
}

void check_decal_shading(const Mesh &mesh, const Mat4 &world, const std::vector<decal::Patch> &patches) {
  CHECK(mesh.custom_normals_fit() && mesh.has_uvs());
  const auto &render = mesh.render_mesh();
  const Mat4 normal_to_world = world.inverse().transposed();
  size_t corners = 0;
  for (const auto &patch : patches) corners += patch.mesh.corner_count();
  CHECK(mesh.corner_count() == corners && render.indices.size() == corners && render.tri_corner.size() == corners);
  if (mesh.corner_count() != corners || render.indices.size() != corners || render.tri_corner.size() != corners) return;
  size_t base = 0;
  for (const auto &patch : patches) {
    const auto &source = patch.mesh;
    for (size_t j = 0; j < source.corner_count(); ++j) {
      const size_t index = render.indices[base + j];
      const size_t i = mesh.corner_verts[render.tri_corner[base + j]] - base;
      CHECK(i < source.vert_count() && index < render.normals.size() && index < render.uvs.size());
      if (i >= source.vert_count() || index >= render.normals.size() || index >= render.uvs.size()) return;
      CHECK(length(world.point(render.positions[index]) - source.positions[i]) < 0.0001f);
      const Vec3 normal = normalize(normal_to_world.dir(render.normals[index]));
      CHECK(length(normal - source.custom_normals[i]) < 0.0001f);
      CHECK_NEAR(render.uvs[index].x, 1 - source.uvs[i].x, 0.0001f);
      CHECK_NEAR(render.uvs[index].y, source.uvs[i].y, 0.0001f);
    }
    base += source.corner_count();
  }
}

void capture_shading(Editor &ed, uint64_t id);

void decal_shading_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *smooth = decal_wall(ed, "Dome", 0);
  auto *flat = decal_wall(ed, "Facets", 0);
  auto dome = decal_band(true), facets = decal_band(true);
  dome->custom_normals = dome->positions;
  facets->smooth = false;
  dome->uvs.clear();
  facets->uvs.clear();
  smooth->mesh_filter()->mesh = dome;
  flat->mesh_filter()->mesh = facets;
  flat->set_local_scale({1.1f, 1.1f, 1.1f});
  ed.volume_commit("Prepare curved surfaces without UVs");
  auto *g = decal_add(ed, *smooth);
  if (!g) return;
  ed.command("decal target Dome Facets");
  ed.command("decal mode sphere");
  ed.command("decal first off");
  ed.command("decal depth 2");
  ed.command("decal resolution 64");
  g->set_local_scale({-1.5f, 0.75f, 1.25f});
  ed.command("decal wrap");
  const auto &d = *g->get<SurfaceDecal>();
  const Mat4 world = g->world_matrix();
  const decal::Projector projector{world, d.mode, d.width, d.height, d.depth, d.angle, d.offset, d.first, d.backfaces};
  const auto patches = decal::project(projector, {{dome.get(), smooth->world_matrix(), smooth->id},
                                                  {facets.get(), flat->world_matrix(), flat->id}});
  CHECK(patches.size() == 2);
  if (patches.size() != 2) return;
  bool curved = false;
  for (const auto &patch : patches) {
    const auto &normals = patch.mesh.custom_normals;
    CHECK(patch.mesh.custom_normals_fit() && normals.size() % 3 == 0);
    if (!patch.mesh.custom_normals_fit() || normals.size() % 3) return;
    for (size_t i = 0; i < normals.size(); i += 3) {
      const bool varies = length(normals[i] - normals[i + 1]) > 0.001f ||
                          length(normals[i] - normals[i + 2]) > 0.001f;
      if (patch.id == smooth->id) curved |= varies;
      else CHECK(!varies);
    }
  }
  CHECK(curved);
  auto *filter = g->mesh_filter();
  CHECK(filter && filter->mesh);
  if (filter && filter->mesh) check_decal_shading(*filter->mesh, world, patches);
  ed.command("decal freeze");
  CHECK(d.frozen && filter && filter->mesh && filter->mesh->custom_normals_fit());
  ed.command("decal uv");
  CHECK(d.needs_approval && d.fallback_preview);
  if (d.fallback_preview) check_decal_shading(*d.fallback_preview, Mat4::identity(), patches);
  ed.command("decal approve");
  CHECK(g->mesh_filter() && g->mesh_filter()->mesh);
  if (g->mesh_filter() && g->mesh_filter()->mesh) check_decal_shading(*g->mesh_filter()->mesh, world, patches);
  CHECK(smooth->mesh_renderer()->main_material().base_map.empty());
  capture_shading(ed, g->id);
  CHECK(flat->mesh_renderer()->main_material().base_map.empty());
}

void decal_cli_modes_test() {
  const char *const modes[] = {"planar", "conform", "cylinder", "sphere"};
  for (int i = 0; i < 4; ++i) {
    Editor ed;
    decal_start(ed);
    decal_image();
    auto *target = decal_wall(ed, "Panel", 0);
    if (i == 1) {
      auto &m = *target->mesh_filter()->mesh;
      m.positions[2].z = m.positions[3].z = 0.2f;
      m.touch();
    }
    if (i >= 2) target->mesh_filter()->mesh = decal_band(i == 3);
    ed.volume_commit("Prepare a projection surface");
    auto *g = decal_add(ed, *target);
    if (!g) continue;
    ed.command("decal resolution 64");
    ed.command(std::string("decal mode ") + modes[i]);
    ed.command("decal wrap");
    const auto *d = g->get<SurfaceDecal>();
    CHECK(d->mode == i && d->output == 0);
    auto *filter = g->mesh_filter();
    CHECK(filter && filter->mesh && filter->mesh->face_count() && filter->mesh->has_uvs());
    CHECK(g->mesh_renderer() && !g->mesh_renderer()->main_material().base_map.empty());
    CHECK(target->mesh_renderer()->main_material().base_map.empty());
    ed.command("decal uv");
    CHECK(d->mode == i && d->output == 1);
    CHECK(!g->mesh_filter() || !g->mesh_filter()->mesh || !g->mesh_filter()->mesh->face_count());
    const auto &map = target->mesh_renderer()->main_material().base_map;
    if (map.empty()) std::printf("  %s UV projection: %s\n", modes[i], d->status.c_str());
    CHECK(!map.empty());
    Bitmap result;
    std::string error;
    CHECK(load_image(resolve_asset_path(map.path), result, error));
    CHECK(result.width == 64 && result.height == 64);
    bool painted = false;
    for (size_t k = 0; k + 2 < result.rgba8.size(); k += 4)
      painted |= result.rgba8[k] != result.rgba8[k + 1] || result.rgba8[k + 1] != result.rgba8[k + 2];
    CHECK(painted);
  }
}

void decal_preview_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Preview", 0);
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  auto *d = g->get<SurfaceDecal>();
  ed.set_clock_for_test(1);
  d->resolution = 1024;
  ed.step_frame_headless();
  ed.set_clock_for_test(2);
  ed.step_frame_headless();
  CHECK(d->preview != nullptr);
  // Adding a small decal must not force the existing high-resolution job.
  ed.set_async_jobs_for_test(true);
  ed.select_object(wall->id);
  ed.command("decal add Assets/Textures/mark.png");
  CHECK(d->preview != nullptr);
  ed.set_async_jobs_for_test(false);
  // A superseded preview must never win over a later save.
  d->resolution = 128;
  ed.command("save PreviewRace");
  CHECK(!d->preview);
  Bitmap out;
  std::string error;
  CHECK(load_image(resolve_asset_path(g->mesh_renderer()->main_material().base_map.path), out, error));
  CHECK(out.width == 128 && out.height == 128);
}

void decal_unrelated_edit_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  auto *other = decal_wall(ed, "Other", 3);
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("save DecalUnrelated");
  if (!g->mesh_filter() || !g->mesh_renderer()) return;
  auto mesh = g->mesh_filter()->mesh;
  auto material = g->mesh_renderer()->materials[0];
  ed.select_object(other->id);
  ed.command("position 4 0 0");
  ed.command("save");
  CHECK(g->mesh_filter()->mesh == mesh);
  CHECK(g->mesh_renderer()->materials[0] == material);
}

struct DecalWire {
  std::string bytes;
  std::vector<Json> headers;

  bool has(const char *kind, uint64_t id = 0) const {
    for (const auto &msg : headers)
      if (msg["t"].str == kind && (!id || msg["id"].number() == double(id))) return true;
    return false;
  }

  bool has_image(const char *alpha_mode) const {
    for (const auto &mat : headers) {
      if (mat["t"].str != "material" || mat["gltf"]["alphaMode"].str != alpha_mode) continue;
      const int key = mat["maps"]["Base Map"]["texture"].integer();
      for (const auto &tex : headers)
        if (tex["t"].str == "texture" && key >= 0 && tex["key"].integer() == key) return true;
    }
    return false;
  }

  void capture(const char *filename) const {
    const auto *dir = std::getenv("BLENDITY_DECAL_CAPTURE");
    if (!dir || !*dir) return;
    CHECK(fs::make_dirs(dir));
    CHECK(!bytes.empty() && fs::write_file(fs::join(dir, filename), bytes));
  }
};

DecalWire decal_receive(Editor &ed, net::LineClient &peer, const char *until, uint64_t id = 0) {
  DecalWire out;
  int idle = 0;
  for (int frame = 0; frame < 160; ++frame) {
    ed.step_frame_headless();
    auto *link = ed.livelink_for_test();
    if (!link || !link->running()) break;
    link->wait_meshes_for_test();
    std::string line, bin;
    bool received = false;
    while (peer.read(line, bin, 15)) {
      JsonParser parser{line.data(), line.data() + line.size()};
      out.headers.push_back(parser.value());
      CHECK(parser.ok);
      out.bytes += line + "\n" + bin;
      received = true;
    }
    idle = received ? 0 : idle + 1;
    // A material can arrive before its image. Wait for the actual payload,
    // not a fixed number of idle frames or the end of the object snapshot.
    const bool delivered = !until || (out.has(until, id) && (!id || std::strcmp(until, "transform") != 0 || out.has("texture")));
    if (idle >= 5 && delivered) break;
  }
  return out;
}

void capture_shading(Editor &ed, uint64_t id) {
  const auto *dir = std::getenv("BLENDITY_DECAL_CAPTURE");
  if (!dir || !*dir) return;
  ed.command("save DecalNormals");
  ed.step_frame_headless();
  CHECK(!ed.scene().path.empty());
  auto *g = ed.scene().find(id);
  if (!g || !g->mesh_filter() || !g->mesh_filter()->mesh) { CHECK(false); return; }
  const auto &mesh = *g->mesh_filter()->mesh;
  CHECK(mesh.custom_normals_fit());
  std::string expected;
  for (const auto &n : mesh.custom_normals)
    expected += strprintf("%.9g %.9g %.9g\n", -n.x, n.y, n.z);
  CHECK(fs::make_dirs(dir) && fs::write_file(fs::join(dir, "normals.txt"), expected));
  CHECK(ed.livelink_start(0));
  auto *link = ed.livelink_for_test();
  if (!link || !link->running()) return;
  net::LineClient peer;
  CHECK(peer.connect(link->port()));
  if (!peer.connected()) return;
  const auto initial = decal_receive(ed, peer, "sync_end");
  CHECK(initial.has("sync_end") && initial.has("mesh", id));
  initial.capture("normals.bin");
}

// A shallow barrel and a sculpted panel, with independent contiguous UVs.
void gallery_surface(GameObject &g, bool organic) {
  auto mesh = std::make_shared<Mesh>();
  constexpr uint32_t n = 24;
  for (uint32_t y = 0; y <= n; ++y) {
    for (uint32_t x = 0; x <= n; ++x) {
      float u = float(x) / n, v = float(y) / n;
      float relief = organic ? .16f * std::sin(3.141593f * u) * std::sin(3.141593f * v)
                               + .035f * std::sin(12 * u) * std::sin(10 * v) : .18f * (1 - (2*u-1)*(2*u-1));
      mesh->positions.emplace_back(2*u-1, 2*v-1, -.05f-relief);
      if (!x || !y) continue;
      uint32_t i = y * (n+1) + x;
      const uint32_t corners[] = {i-n-2, i-1, i, i-n-1};
      // Deliberately exercise float roundoff across shared edges.
      const float left = u - 1.f/n, bottom = v - 1.f/n;
      const Vec2 uv[] = {{left,bottom},{left,v},{u,v},{u,bottom}};
      mesh->add_face(corners, 4, uv, 0);
    }
  }
  g.mesh_filter()->mesh = mesh;
}

void run_gallery(bool curved) {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Wall", 0);
  if (curved) gallery_surface(*wall, false);
  auto *overlay = decal_add(ed, *wall);
  if (!overlay) return;
  if (curved) {
    ed.command("decal depth 1");
    CHECK(overlay->mesh_filter() && overlay->mesh_filter()->mesh && overlay->mesh_filter()->mesh->face_count() > 50);
  }
  auto *plaque = decal_wall(ed, "Plaque", 3);
  if (curved) gallery_surface(*plaque, true);
  auto *uv = decal_add(ed, *plaque);
  if (!uv) return;
  ed.command("decal uv");
  if (curved) {
    std::printf("Gallery UV result: %s\n", uv->get<SurfaceDecal>()->status.c_str());
    CHECK(!plaque->mesh_renderer()->main_material().base_map.empty());
  }
  const auto overlay_id = overlay->id, uv_id = uv->id, plaque_id = plaque->id;
  ed.command("save DecalLive");
  ed.step_frame_headless();
  CHECK(!ed.scene().path.empty());
  CHECK(ed.livelink_start(0));
  auto *link = ed.livelink_for_test();
  if (!link || !link->running()) return;
  link->set_interval_for_test(0);
  net::LineClient peer;
  CHECK(peer.connect(link->port()));
  if (!peer.connected()) return;
  const auto initial = decal_receive(ed, peer, "sync_end");
  initial.capture(curved ? "curved-place.bin" : "place.bin");
  CHECK(initial.has("sync_end"));
  CHECK(initial.has("mesh", overlay_id) && initial.has("mesh", plaque_id));
  CHECK(!initial.has("mesh", uv_id));
  CHECK(initial.has_image("BLEND"));
  CHECK(initial.has_image("OPAQUE") || initial.has_image(""));
  ed.command("save");
  const auto unchanged = decal_receive(ed, peer, nullptr);
  CHECK(!unchanged.has("mesh") && !unchanged.has("deform") && !unchanged.has("material") && !unchanged.has("texture"));
  ed.select_object(overlay_id);
  ed.command("position 0.25 0 0");
  ed.select_object(uv_id);
  ed.command("position 3.25 0 0");
  const auto unsaved = decal_receive(ed, peer, nullptr);
  CHECK(!unsaved.has("transform", overlay_id) && !unsaved.has("material") && !unsaved.has("texture"));
  ed.command("save");
  const auto moved = decal_receive(ed, peer, "transform", overlay_id);
  moved.capture(curved ? "curved-move.bin" : "move.bin");
  CHECK(moved.has("transform", overlay_id));
  CHECK(moved.has("material") && moved.has("texture"));
  ed.select_object(overlay_id);
  ed.select_object_add(uv_id);
  ed.command("delete");
  ed.command("save");
  const auto removed = decal_receive(ed, peer, "delete", overlay_id);
  removed.capture(curved ? "curved-remove.bin" : "remove.bin");
  CHECK(removed.has("delete", overlay_id));
  CHECK(removed.has("material") || removed.has("mesh", plaque_id));
  CHECK(plaque->mesh_renderer()->main_material().base_map.empty());
  peer.close();
  ed.livelink_stop();
}
}  // namespace

static void decal_recovery_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Repair", 0);
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("decal uv");
  auto known = wall->mesh_renderer()->materials;
  auto dest = resolve_asset_path(known[0]->base_map.path);
  CHECK(fs::exists(dest));
  auto *other = decal_wall(ed, "Other", 10);
  auto *independent = decal_add(ed, *other);
  if (!independent) return;
  ed.command("decal uv");
  CHECK(!other->mesh_renderer()->main_material().base_map.empty());
  ed.select_object(g->id);
  g->get<SurfaceDecal>()->reach = 2;
  // Adding the independent layer recomposes both materials. Snapshot the
  // published result immediately before loss of the source image.
  known = wall->mesh_renderer()->materials;
  CHECK(resolve_asset_path(known[0]->base_map.path) == dest);
  CHECK(fs::remove_file(resolve_asset_path(mark)));
  ed.command("decal opacity 0.5");
  CHECK(wall->mesh_renderer()->materials == known);
  CHECK(g->get<SurfaceDecal>()->status.find("Cannot read") != std::string::npos);
  ed.select_object(independent->id);
  ed.command("delete");
  ed.select_object(g->id);
  ed.command("decal bake");
  CHECK(other->mesh_renderer()->main_material().base_map.empty());
  CHECK(fs::write_file(resolve_asset_path(mark), "short"));
  ed.command("decal bake");
  CHECK(wall->mesh_renderer()->materials == known);
  decal_image();
  CHECK(fs::write_file(dest, "short"));
  ed.command("decal opacity 1");
  Bitmap repaired;
  std::string error;
  CHECK(load_image(dest, repaired, error));
  CHECK(repaired.width == g->get<SurfaceDecal>()->resolution);
}

#if defined(__linux__)
// Run in a separate process only. Restore both limits before making assertions.
static void decal_limits_test() {
  Editor ed;
  decal_start(ed);
  decal_image();
  auto *wall = decal_wall(ed, "Recovery panel", 0);
  auto *g = decal_add(ed, *wall);
  if (!g) return;
  ed.command("decal uv");
  ed.command("save BeforeFault");
  const auto slots = wall->mesh_renderer()->materials;
  const auto file = ed.scene().path;
  std::string before;
  CHECK(fs::read_file(file, before));
  const auto image = resolve_asset_path(slots[0]->base_map.path);
  std::string original;
  CHECK(fs::read_file(image, original) && !original.empty());
  CHECK(ed.livelink_start(0));
  auto *link = ed.livelink_for_test();
  if (!link || !link->running()) return;
  link->set_interval_for_test(0);
  net::LineClient peer;
  CHECK(peer.connect(link->port()));
  if (!peer.connected()) return;
  CHECK(decal_receive(ed, peer, "sync_end").has("sync_end"));
  auto *d = g->get<SurfaceDecal>();
  const bool memory = std::getenv("BLENDITY_DECAL_MEMORY") != nullptr;
  d->resolution = memory ? 4096 : 1024;
  d->opacity = .377f;
  const auto resource = memory ? RLIMIT_AS : RLIMIT_FSIZE;
  struct rlimit old{}, limited{};
  CHECK(getrlimit(resource, &old) == 0);
  limited = old;
  size_t pages = 0;
  std::ifstream("/proc/self/statm") >> pages;
  CHECK(pages > 0);
  if (!pages) return;
  limited.rlim_cur = memory ? pages * size_t(sysconf(_SC_PAGESIZE)) + 32 * 1024 * 1024 : 64;
  auto prior = std::signal(SIGXFSZ, SIG_IGN);
  if (setrlimit(resource, &limited) != 0) {
    std::signal(SIGXFSZ, prior);
    CHECK(false);
    return;
  }
  ed.command("decal bake");
  const int restored = setrlimit(resource, &old);
  std::signal(SIGXFSZ, prior);
  CHECK(restored == 0);
  std::printf("Fault outcome: %s\n", d->status.c_str());
  CHECK(d->status.find(memory ? "memory" : "write") != std::string::npos);
  CHECK(wall->mesh_renderer()->materials == slots);
  std::string after;
  CHECK(fs::read_file(file, after) && before == after);
  auto outgoing = decal_receive(ed, peer, nullptr);
  CHECK(!outgoing.has("mesh") && !outgoing.has("material") && !outgoing.has("texture") &&
        !outgoing.has("delete") && !outgoing.has("deform"));
  peer.close();
  ed.livelink_stop();
  Scene reopened;
  std::string error;
  CHECK(load_scene(file, reopened, error));
  auto *host = reopened.find(wall->id);
  CHECK(host && host->mesh_renderer()->main_material().base_map.path == slots[0]->base_map.path);
  texture_cache_forget(image);
  Bitmap pixels;
  CHECK(load_image(image, pixels, error));
  std::string retained;
  CHECK(fs::read_file(image, retained) && retained == original);
  d->resolution = 64;
  ed.command("decal bake");
  CHECK(wall->mesh_renderer()->materials != slots);
}
#endif

void run_decal_editor_tests() {
  test("1667 Spherical wraps and fallback previews retain smooth shading and hard edges", decal_shading_test);
#if defined(__linux__)
  if (std::getenv("BLENDITY_DECAL_LIMIT_TEST"))
    test("1649 Failed allocation or interrupted write keeps the saved decal", decal_limits_test);
#endif
  test("1642 missing or truncated images preserve the last material and damaged output is repaired", decal_recovery_test);
  test("decals: an invalid target cannot silently retarget a placed image", [] {
    Editor ed;
    decal_start(ed);
    decal_image();
    auto *wall = decal_wall(ed, "Wall", 0);
    ed.command("decal add Assets/Textures/mark.png");
    auto *obj = ed.active_object_for_test();
    auto *d = obj ? obj->get<SurfaceDecal>() : nullptr;
    CHECK(d && d->targets == std::to_string(wall->id));
    ed.command("decal target NoSuchSurface");
    CHECK(d && d->targets == std::to_string(wall->id));
  });
  test("decals: a roughness edit survives moving and removing a UV layer", decal_roughness_edit_test);
  test("decals: all four projection commands produce both mesh and UV outputs", decal_cli_modes_test);
  test("decals: a newer save supersedes a pending high resolution preview", decal_preview_test);
  test("decals: find the action, cancel, click a surface and use a narrow Inspector", [] {
    decal_ui_test(320,1.0f);
    decal_ui_test(480,1.0f);
    decal_ui_test(720,1.0f);
    decal_ui_test(480,1.25f);
    decal_ui_test(720,1.25f);
  });
  test("decals: transparent wrap follows the target, can freeze and has independent channels", decal_wrap_test);
  test("decals: UV bake preserves shared originals and survives save, reopen, delete and undo", decal_uv_test);
  test("decals: repeated UVs offer a new layout and switching back restores the host", decal_uv_layout_test);
  test("decals: deleting the top layer reveals the original placement", decal_stack_test);
  test("decals: removing a UV layer keeps later paint assignments and vertex edits", decal_host_edit_test);
  test("decals: a normal-only wrap projects onto UVs without changing the host color", decal_normal_only_test);
  test("decals: generating UVs leaves unhit material slots free of the image", decal_unhit_slot_test);
  test("decals: moving an unrelated object keeps the existing decal output", decal_unrelated_edit_test);
  test("decals: a saved legacy Live Link scene delivers, moves and removes both modes", [] { run_gallery(false); });
  test("1649 Curved and sculpted panels transfer on save, move and remove cleanly", [] { run_gallery(true); });
  test("1663 decal resolution supports direct entry and legal presets in a narrow Inspector", [] {
    decal_resolution_test(320, 1.0f);
    decal_resolution_test(480, 1.5f);
    decal_resolution_test(720, 1.0f);
  });
  test("1661 UV decals appear immediately on a rendered surface and disappear after editing its finish", [] {
    Editor ed;
    decal_start(ed);
    decal_image();
    auto *wall = decal_wall(ed, "Wall", 0);
    const auto wall_id = wall->id;
    auto *decal = decal_add(ed, *wall);
    if (!decal) return;
    const auto decal_id = decal->id;
    const int window = ed.open_window_for_test(WindowKind::Inspector, 480, 660);
    CHECK(ed.window_for_test(window));
    if (!ed.window_for_test(window)) return;
    ed.window_for_test(window)->ui.record_buttons = true;
    ed.step_frame_headless();
    ed.step_frame_headless();
    const auto original = wall->mesh_renderer()->materials[0];
    CHECK(!original->textures().base);
    CHECK(decal_inspector_click(ed, window, "Project to UV"));
    CHECK(decal_inspector_click(ed, window, "Bake"));
    wall = ed.scene().find(wall_id);
    CHECK(wall && wall->mesh_renderer());
    if (!wall || !wall->mesh_renderer()) return;
    const auto painted = wall->mesh_renderer()->materials[0];
    const auto preview = painted->textures().base;
    CHECK(preview);
    if (preview) {
      // Texture::sample measures V from the bottom. Image row 3/8 is UV 5/8.
      const auto left = preview->sample({0.375f, 0.625f}, 0);
      const auto right = preview->sample({0.625f, 0.625f}, 0);
      CHECK(left.x > left.y && right.x < right.y);
      const auto green = preview->sample({0.375f, 0.375f}, 0);
      const auto orange = preview->sample({0.625f, 0.375f}, 0);
      CHECK(green.y > green.x && orange.x > orange.y);
    }
    CHECK(!original->textures().base);
    painted->roughness = 0.27f;
    painted->touch();
    ed.volume_commit("Edit the wall finish");
    CHECK(painted->textures().base);
    ed.select_object(decal_id);
    // Advance past the deferred refresh without forcing a save or reload.
    ed.set_clock_for_test(1);
    ed.command("delete");
    ed.step_frame_headless();
    ed.set_clock_for_test(2);
    ed.step_frame_headless();
    wall = ed.scene().find(wall_id);
    CHECK(wall && wall->mesh_renderer());
    if (!wall || !wall->mesh_renderer()) return;
    const auto &restored = wall->mesh_renderer()->main_material();
    CHECK(restored.base_map.empty() && !restored.textures().base);
    CHECK_NEAR(restored.roughness, 0.27f, 0.0001f);
  });

  test("1704: decal commands accept decimal exponents and reject invalid settings without an edit", [] {
    Editor ed;
    decal_start(ed);
    decal_image();
    auto *decal = decal_add(ed, *decal_wall(ed, "Wall", 0));
    if (!decal) return;
    const auto id = decal->id;
    ed.command("decal opacity .25");
    ed.command("decal depth 5e-1");
    ed.command("decal angle 1.2E+2");
    ed.command("decal size 2. 75e-2");
    ed.command("decal layer -1200e-2");
    ed.command("decal resolution .6400e+2");
    const auto check = [&]() {
      auto *object = ed.scene().find(id);
      auto *d = object ? object->get<SurfaceDecal>() : nullptr;
      CHECK(d);
      if (!d) return;
      CHECK(d->opacity == 0.25f && d->depth == 0.5f && d->angle == 120.0f);
      CHECK(d->width == 2.0f && d->height == 0.75f);
      CHECK(d->layer == -12 && d->resolution == 64);
    };
    check();
    ed.command("decal layer 0.000e-1000");
    CHECK(ed.scene().find(id)->get<SurfaceDecal>()->layer == 0);
    ed.command("decal layer -1.2e1");
    ed.command("decal resolution 6.4e1");
    check();
    const auto undo = ed.undo_steps_for_test();
    for (const char *token : {"", " 0.5", "0.5 ", "+0.5", "0x1p-1", "inf", "-Infinity", "NaN",
                              "1e39", "1e-60", "0.5junk", "1e", "0,5", "-0.1", "1.1"}) {
      ed.command(std::string("decal opacity \"") + token + "\"");
      CHECK(ed.undo_steps_for_test() == undo);
      check();
    }
    for (const char *cmd : {"decal size 3 -1", "decal size 3 0.5x", "decal depth 0", "decal angle 181",
                            "decal layer -10001", "decal layer 1.25", "decal layer 1.00000001",
                            "decal layer 1.00000000000000001", "decal layer 100000000000000001e-17",
                            "decal layer -12001e-3", "decal resolution 64.00000000000000001",
                            "decal resolution 15", "decal resolution 4097", "decal resolution 64.5"}) {
      ed.command(cmd);
      CHECK(ed.undo_steps_for_test() == undo);
      check();
    }
  });
}
