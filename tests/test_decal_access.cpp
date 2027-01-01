// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/decal_state.h"

namespace {
using namespace platform;
const char *const image = "Assets/Textures/Access.png";

struct DecalAccess {
  Editor ed;
  int panel = 0;

  DecalAccess(const char *preset, int width, float scale, const char *theme) {
    ed.init_headless(1400, 900);
    ed.set_guides_for_test(false);
    ed.set_essentials_for_test(true);
    ed.set_theme(theme, false);
    ed.set_ui_scale_for_test(scale);
    ed.set_keymap_preset(preset);
    ed.record_buttons_for_test(true);
    ed.clear_selection_for_test();
    ed.scene().clear();
    // Fixture camera only. All placement and Inspector changes use events.
    ed.command("camera 0 0 4 0 0 0");
    auto path = resolve_asset_path(image);
    fs::make_dirs(fs::parent(path));
    const uint32_t pixels[] = {0xff00ff00, 0, 0x80ff0000, 0xffffffff};
    CHECK(write_png(path, pixels, 2, 2, 2, true));
    texture_cache_forget(path);
    panel = ed.open_window_for_test(WindowKind::Inspector, width, 750);
    CHECK(ed.window_for_test(panel));
    if (auto *w = ed.window_for_test(panel)) w->ui.record_buttons = true;
  }

  GameObject *wall(const std::string &name, float x, bool tiled = false) {
    auto *g = ed.scene().create(name);
    auto m = std::make_shared<Mesh>();
    m->positions = {{-1, -1, 0}, {-1, 1, 0}, {1, 1, 0}, {1, -1, 0}};
    const uint32_t corners[] = {0, 1, 2, 3};
    const float s = tiled ? 2.0f : 1.0f;
    const Vec2 uv[] = {{0, 0}, {0, s}, {s, s}, {s, 0}};
    m->add_face(corners, 4, uv, 0);
    g->add<MeshFilter>()->mesh = m;
    g->add<MeshRenderer>()->materials = {make_material(name, {0.5f, 0.5f, 0.5f})};
    g->set_local_position({x, 0, 0});
    ed.select_object(g->id);
    ed.volume_commit("Create wall");
    settle();
    return g;
  }

  void step(int id, std::vector<Event> events = {}) {
    if (id) ed.step_window_headless(id, std::move(events));
    else ed.step_frame_headless(std::move(events));
  }

  void settle() {
    for (int i = 0; i < 2; ++i) {
      step(0);
      step(panel);
    }
  }

  void key(int id, int k) {
    Event e;
    e.key = k;
    e.type = EventType::KeyDown;
    step(id, {e});
    e.type = EventType::KeyUp;
    step(id, {e});
  }

  void point(int id, Recti r, bool click = true) {
    Event e;
    e.x = r.x + r.w / 2;
    e.y = r.y + r.h / 2;
    e.type = EventType::MouseMove;
    step(id, {e});
    if (click) {
      e.type = EventType::MouseDown;
      step(id, {e});
      e.type = EventType::MouseUp;
      step(id, {e});
    }
    step(id);
    step(id);
  }

  Recti visible(int id, const std::string &label, const char *kind = "") {
    const auto &u = id ? ed.window_for_test(id)->ui : ed.ui_for_test();
    for (int n = 0; n < 12; ++n) {
      for (const auto &c : u.controls) {
        if (c.label != label || (*kind && std::string(c.kind) != kind) || c.clip.empty()) continue;
        if (c.r.x < c.clip.x || c.r.right() > c.clip.right()) break;
        if (c.r.y >= c.clip.y && c.r.bottom() <= c.clip.bottom()) return c.r;
        Event e;
        e.type = EventType::MouseMove;
        e.x = c.clip.x + c.clip.w / 2;
        e.y = c.clip.y + c.clip.h / 2;
        e.wheel_y = (e.y - c.r.y - c.r.h / 2) / (3.0f * u.row_h());
        step(id, {e});
        e.type = EventType::Wheel;
        step(id, {e});
        break;
      }
      step(id);
    }
    std::printf("  Unreachable control %s in panel %d\n", label.c_str(), id);
    CHECK(false);
    return {};
  }

  bool click(int id, const std::string &label, const char *kind = "") {
    Recti r = visible(id, label, kind);
    if (r.empty()) return false;
    point(id, r);
    settle();
    return true;
  }

  bool toggle(const std::string &label) {
    return click(panel, label, "checkbox");
  }

  bool aim(float x, bool keyboard) {
    int px, py;
    if (!ed.project_to_window({x, 0.15f, 0}, px, py)) return false;
    point(0, {px, py, 1, 1}, !keyboard);
    if (keyboard) key(0, KEY_ENTER);
    settle();
    auto *g = ed.active_object_for_test();
    return g && g->get<SurfaceDecal>();
  }
};

void image_plane(const char *preset, int width, float scale, const char *theme) {
  DecalAccess p(preset, width, scale, theme);
  auto *host = p.wall("Wall", 0, true);
  auto *plane = p.wall("Image Plane", 3);
  plane->mesh_renderer()->main_material().base_map.path = image;
  p.settle();
  const auto count = p.ed.scene().object_count();
  if (!p.click(p.panel, "Decal from Image Plane")) return;
  p.key(0, KEY_ESCAPE);
  p.settle();
  CHECK(p.ed.scene().object_count() == count);
  if (!p.click(p.panel, "Decal from Image Plane")) return;
  CHECK(p.aim(0.2f, true));
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  if (!d) return;
  CHECK(d->targets == std::to_string(host->id));
  CHECK(d->maps[0].path == image);
  CHECK(p.click(p.panel, "Project to UV"));
  CHECK(d->needs_approval && d->fallback_preview);
  CHECK(!d->fallback_approved);
  CHECK(!d->status.empty() && d->status.find("Wall") != std::string::npos);
  CHECK(p.click(p.panel, "Approve fallback"));
  CHECK(d->fallback_approved && !d->needs_approval);
  CHECK(p.click(p.panel, "Pick Surface"));
  CHECK(p.aim(-0.2f, false));
  CHECK(!d->fallback_approved && d->needs_approval);
  CHECK(p.click(p.panel, "Generate UVs"));
  CHECK(d->generate && !d->needs_approval);
  CHECK(p.click(p.panel, "Bake"));
  CHECK(!host->mesh_renderer()->main_material().base_map.empty());
  CHECK(p.click(p.panel, "Wrapped Mesh"));
  CHECK(p.click(p.panel, "Freeze"));
  CHECK(d->frozen);
  CHECK(p.click(p.panel, "Auto Conform"));
  CHECK(!d->frozen);
}

// Use the actual Textures library menu, including its nested list. The
// native file picker intentionally reports unavailable in a headless editor.
void asset_placement() {
  DecalAccess p("Unity", 480, 1, "Dark");
  auto *host = p.wall("Wall", 0);
  const int textures = p.ed.open_window_for_test(WindowKind::Textures, 520, 620);
  auto *window = p.ed.window_for_test(textures);
  CHECK(window != nullptr);
  if (!window) return;
  window->ui.record_buttons = true;
  p.step(textures);
  p.step(textures);
  if (!p.click(textures, "New")) return;
  const Recti menu = p.visible(textures, "Decal from Assets", "submenu");
  if (menu.empty()) return;
  p.point(textures, menu, false);
  if (!p.click(textures, image, "menu")) return;
  CHECK(p.aim(0.1f, false));
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  CHECK(d && d->maps[0].path == image && d->targets == std::to_string(host->id));
}

void keyboard_picker() {
  DecalAccess p("Blender", 480, 1.25f, "High Contrast");
  auto *host = p.wall("Wall", 0);
  p.ed.command("decal add Assets/Textures/Access.png");
  p.settle();
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  CHECK(d && d->targets == std::to_string(host->id));
  if (!d) return;
  auto &u = p.ed.window_for_test(p.panel)->ui;
  const auto field = p.visible(p.panel, "Image", "texture");
  if (field.empty()) return;
  auto focused = [&] {
    auto r = u.focus_rect_for_test();
    for (const auto &c : u.controls) {
      if (c.layer == 0 && c.label == "Image" && c.tab_stop && c.r.x == r.x && c.r.y == r.y && c.r.w == r.w)
        return true;
    }
    return false;
  };
  p.point(p.panel, field, false);
  p.key(p.panel, KEY_F6);
  for (int i = 0; i < 100 && !focused(); ++i) p.key(p.panel, KEY_TAB);
  CHECK(focused());
  if (!focused()) return;
  p.key(p.panel, KEY_ENTER);
  CHECK(u.any_popup_open());
  p.key(p.panel, KEY_ESCAPE);
  CHECK(!u.any_popup_open());
  CHECK(focused());
  CHECK(d->maps[0].path == image);
  p.key(p.panel, KEY_SPACE);
  CHECK(u.any_popup_open());
  p.key(p.panel, KEY_ENTER);
  p.settle();
  CHECK(d->maps[0].empty());
}

void policy_controls() {
  DecalAccess p("Unity", 480, 1.25f, "Dark");
  p.wall("Tiled", 0, true);
  p.ed.command("decal add Assets/Textures/Access.png");
  p.settle();
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  CHECK(d);
  if (!d) return;
  if (!p.click(p.panel, "Project to UV")) return;
  // Inspector edits debounce projection for 100 ms. Drive the editor clock
  // past that interval instead of depending on the frame rate of the test machine.
  p.ed.set_clock_for_test(1);
  if (!p.click(p.panel, "Preview fallback", "combo")) return;
  if (!p.click(p.panel, "Pause placement", "menu")) return;
  p.ed.set_clock_for_test(2);
  p.settle();
  CHECK(d->policy == 1 && !d->needs_approval);
  if (!p.click(p.panel, "Pause placement", "combo")) return;
  if (!p.click(p.panel, "Skip incompatible", "menu")) return;
  p.ed.set_clock_for_test(3);
  p.settle();
  CHECK(d->policy == 2 && !d->needs_approval);
  if (!p.click(p.panel, "Decal Channels", "foldout")) return;
  const char *const names[] = {"Use Color", "Use Opacity", "Use Normal", "Use Roughness",
                               "Use Metallic", "Use Occlusion", "Use Height", "Use Emission"};
  for (int i = 0; i < 8; ++i) {
    CHECK(p.toggle(names[i]));
    CHECK(!d->channels[i]);
  }
  CHECK(p.toggle("Use Color"));
  CHECK(d->channels[0]);
  if (!p.click(p.panel, "Decal Channels", "foldout")) return;
  if (!p.click(p.panel, "Decal Advanced", "foldout")) return;
  CHECK(p.toggle("First Surface"));
  CHECK(!d->first);
  CHECK(p.toggle("Include Backfaces"));
  CHECK(d->backfaces);
  CHECK(p.toggle("Shared Material"));
  CHECK(d->shared);
}

void check_placement(const GameObject &g, const Mat4 &before) {
  const Mat4 after = g.world_matrix();
  for (int i = 0; i < 16; ++i) CHECK_NEAR(after.m[i], before.m[i], 0.00001f);
}

struct VisibleWrap {
  MeshPtr mesh;
  Mat4 world;
  std::vector<Vec3> positions, normals;
  std::vector<uint32_t> face_offsets, corners;
  std::vector<Vec2> uvs;

  explicit VisibleWrap(const GameObject &g)
      : mesh(g.mesh_filter()->mesh), world(g.world_matrix()), positions(mesh->positions),
        normals(mesh->custom_normals), face_offsets(mesh->face_offsets), corners(mesh->corner_verts),
        uvs(mesh->uvs) {}

  void check(const GameObject &g) const {
    const auto *current = g.evaluated_mesh();
    CHECK(current && g.mesh_renderer()->enabled && current != mesh.get());
    if (!current) return;
    CHECK(mesh->positions == positions && mesh->custom_normals == normals);
    CHECK(mesh->face_offsets == face_offsets && mesh->corner_verts == corners);
    CHECK(current->face_offsets == face_offsets && current->corner_verts == corners);
    CHECK(!uvs.empty() && mesh->uvs.size() == uvs.size() && current->uvs.size() == uvs.size());
    CHECK(current->positions.size() == positions.size());
    CHECK(!normals.empty() && current->custom_normals.size() == normals.size());
    if (current->positions.size() != positions.size() || current->custom_normals.size() != normals.size() ||
        current->uvs.size() != uvs.size() || mesh->uvs.size() != uvs.size()) return;
    const Mat4 after = g.world_matrix();
    const Mat4 old_normals = world.inverse().transposed(), new_normals = after.inverse().transposed();
    float drift = 0, shading = 0;
    for (size_t i = 0; i < positions.size(); ++i)
      drift = std::max(drift, length(after.point(current->positions[i]) - world.point(positions[i])));
    for (size_t i = 0; i < normals.size(); ++i)
      shading = std::max(shading, length(normalize(new_normals.dir(current->custom_normals[i])) -
                                         normalize(old_normals.dir(normals[i]))));
    CHECK(drift < 0.00001f && shading < 0.00001f);
    for (size_t i = 0; i < uvs.size(); ++i)
      CHECK(length(uvs[i] - mesh->uvs[i]) == 0 && length(uvs[i] - current->uvs[i]) == 0);
  }
};

void projection_switch() {
  DecalAccess p("Unity", 480, 1, "Dark");
  p.ed.set_clock_for_test(1);
  const Vec3 centers[] = {{-2, 0, 0}, {2, 0, 0}};
  const Vec3 sides[] = {normalize({0.5f, 0.2f, 1}), normalize({-0.5f, 0.2f, 1})};
  uint64_t ids[2];
  for (int i = 0; i < 2; ++i) {
    auto *host = p.wall(i ? "East" : "West", centers[i].x + (i ? 4 : -4));
    host->mesh_filter()->mesh = primitives::uv_sphere(1);
    p.ed.command("decal add Assets/Textures/Access.png");
    auto *g = p.ed.active_object_for_test();
    auto *d = g ? g->get<SurfaceDecal>() : nullptr;
    CHECK(d);
    if (!d) return;
    ids[i] = g->id;
    p.ed.command("decal mode conform");
    g->set_world_position(host->world_position() + sides[i]);
    g->set_world_rotation(Quat::euler({-10, i ? -27.0f : 27.0f, 0}));
    p.ed.command("decal size 0.6 0.4");
    CHECK(!d->anchor.empty() && g->evaluated_mesh() && g->evaluated_mesh()->face_count());
    // The visible patch follows the host, while the authored transform stays behind.
    host->set_world_position(centers[i]);
    p.ed.volume_commit("Move target");
    p.ed.set_clock_for_test(1.2 + i);
    p.settle();
    p.ed.set_clock_for_test(1.4 + i);
    p.settle();
    CHECK(dot(g->world_bounds().center() - centers[i], sides[i]) > 0.8f);
    if (i) p.ed.command("decal freeze");
    d->fallback_approved = true;
    p.ed.volume_commit("Prepare surface mark");
  }
  p.ed.select_object(ids[0]);
  p.ed.select_object_add(ids[1]);
  p.settle();
  auto check = [&](int mode, bool original) {
    for (int i = 0; i < 2; ++i) {
      auto *g = p.ed.scene().find(ids[i]);
      auto *d = g ? g->get<SurfaceDecal>() : nullptr;
      CHECK(d && d->mode == mode);
      if (!d) continue;
      CHECK(d->frozen == (original && i == 1) && d->fallback_approved == original);
      CHECK(d->width == 0.6f && d->height == 0.4f && d->depth == 0.5f);
      CHECK(d->anchor.empty() == (mode == 3));
      Vec3 position = mode == 3 ? centers[i] : centers[i] + sides[i];
      if (original) position.x += i ? 4 : -4;
      CHECK(length(g->world_position() - position) < 0.03f);
      CHECK(dot(g->world_rotation().rotate({0, 0, 1}), sides[i]) > 0.96f);
      const auto *mesh = g->evaluated_mesh();
      CHECK(mesh && mesh->face_count() && g->mesh_renderer() && g->mesh_renderer()->enabled);
      if (mesh && mesh->face_count())
        CHECK(dot(g->world_bounds().center() - centers[i], sides[i]) > 0.8f);
    }
  };
  auto switch_projection = [&](const char *from, const char *to, double refresh_time) {
    if (!p.click(p.panel, from, "combo")) return false;
    std::vector<VisibleWrap> wraps;
    for (auto id : ids) {
      auto *g = p.ed.scene().find(id);
      CHECK(g && g->mesh_filter() && g->mesh_filter()->mesh);
      if (!g || !g->mesh_filter() || !g->mesh_filter()->mesh) return false;
      wraps.emplace_back(*g);
    }
    if (!p.click(p.panel, to, "menu")) return false;
    // Leave the clock at the edit time so the deferred preview has not replaced the old patch.
    MeshPtr pending[2];
    for (int i = 0; i < 2; ++i) {
      auto *g = p.ed.scene().find(ids[i]);
      CHECK(g && g->mesh_filter());
      if (!g || !g->mesh_filter()) return false;
      wraps[i].check(*g);
      pending[i] = g->mesh_filter()->mesh;
    }
    // A permanently retained patch can still pass the visible-side bounds check.
    p.ed.set_clock_for_test(refresh_time);
    p.settle();
    for (int i = 0; i < 2; ++i) {
      const auto *g = p.ed.scene().find(ids[i]);
      CHECK(g && g->evaluated_mesh() && g->evaluated_mesh() != pending[i].get());
    }
    return true;
  };
  if (!switch_projection("Surface Conforming", "Spherical", 3)) return;
  check(3, false);
  p.ed.command("undo");
  p.settle();
  check(1, true);
  p.ed.command("redo");
  p.ed.set_clock_for_test(4);
  p.settle();
  check(3, false);
  auto *g = p.ed.scene().find(ids[1]);
  if (!g) return;
  const Mat4 radial = g->world_matrix();
  if (!p.click(p.panel, "Spherical", "combo") || !p.click(p.panel, "Cylindrical", "menu")) return;
  CHECK(g->get<SurfaceDecal>()->mode == 2);
  check_placement(*g, radial);
  if (!switch_projection("Cylindrical", "Surface Conforming", 5)) return;
  check(1, false);
  const Mat4 placed = g->world_matrix();
  if (!p.click(p.panel, "Surface Conforming", "combo") || !p.click(p.panel, "Planar", "menu")) return;
  p.ed.set_clock_for_test(6);
  p.settle();
  CHECK(g->get<SurfaceDecal>()->mode == 0);
  check_placement(*g, placed);
}

void fallback_projection() {
  DecalAccess p("Unity", 480, 1, "Dark");
  p.ed.set_clock_for_test(1);
  auto *host = p.wall("Tiled dome", 0);
  host->mesh_filter()->mesh = primitives::uv_sphere(1);
  host->mesh_renderer()->main_material().tiling.x = 2;
  p.ed.command("decal add Assets/Textures/Access.png");
  p.ed.command("decal mode conform");
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  CHECK(d);
  if (!d) return;
  p.settle();
  if (!p.click(p.panel, "Project to UV")) return;
  CHECK(d->output == 1 && d->needs_approval);
  if (!p.click(p.panel, "Approve fallback")) return;
  CHECK(d->fallback_approved && !d->needs_approval && g->mesh_renderer() && g->mesh_renderer()->enabled);
  CHECK(g->mesh_filter() && g->mesh_filter()->mesh && g->mesh_filter()->mesh->face_count());
  if (!g->mesh_filter() || !g->mesh_filter()->mesh || !g->mesh_filter()->mesh->face_count()) return;
  if (!p.click(p.panel, "Surface Conforming", "combo")) return;
  const VisibleWrap wrap(*g);
  if (!p.click(p.panel, "Spherical", "menu")) return;
  CHECK(d->mode == 3 && d->output == 1 && !d->fallback_approved);
  wrap.check(*g);
  p.ed.set_clock_for_test(2);
  p.settle();
  // Until the new fallback is approved, the previous overlay still draws at its original position.
  CHECK(d->needs_approval && d->fallback_preview && !d->fallback_approved);
  wrap.check(*g);
}

void singular_preview() {
  DecalAccess p("Unity", 480, 1, "Dark");
  p.ed.set_clock_for_test(1);
  auto *host = p.wall("Dome", 0);
  host->mesh_filter()->mesh = primitives::uv_sphere(1);
  p.ed.command("decal add Assets/Textures/Access.png");
  p.ed.command("decal mode conform");
  auto *g = p.ed.active_object_for_test();
  CHECK(g && g->mesh_filter() && g->mesh_filter()->mesh);
  if (!g || !g->mesh_filter() || !g->mesh_filter()->mesh) return;
  p.ed.command("decal freeze");
  g->set_local_scale({0, 1, 1});
  p.ed.volume_commit("Flatten projector");
  p.settle();
  const auto patch = g->mesh_filter()->mesh;
  const auto positions = patch->positions;
  if (!p.click(p.panel, "Surface Conforming", "combo") || !p.click(p.panel, "Spherical", "menu")) return;
  CHECK(g->get<SurfaceDecal>()->mode == 3);
  CHECK(g->mesh_filter()->mesh == patch && patch->positions == positions);
}

void uncertain_projection() {
  DecalAccess p("Unity", 480, 1, "Dark");
  auto *host = p.wall("Wall", 0);
  p.ed.command("decal add Assets/Textures/Access.png");
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  CHECK(d);
  if (!d) return;
  g->set_world_position({0.25f, 0.05f, 0});
  p.ed.command("decal mode conform");
  const auto anchor = d->anchor;
  const Mat4 placed = g->world_matrix();
  CHECK(!anchor.empty() && !d->frozen);
  d->fallback_approved = true;
  // Two disconnected sheets are equally close to the original triangle.
  auto sheets = std::make_shared<Mesh>();
  for (int i = 0; i < 2; ++i) {
    for (Vec3 v : host->mesh_filter()->mesh->positions) sheets->add_vert(v);
    const uint32_t a = 4 * i;
    sheets->add_face({a, a + 1, a + 2, a + 3});
  }
  host->mesh_filter()->mesh = sheets;
  p.ed.volume_commit("Duplicate surface");
  p.settle();
  if (!p.click(p.panel, "Surface Conforming", "combo") || !p.click(p.panel, "Spherical", "menu")) return;
  CHECK(d->mode == 1 && d->anchor == anchor && !d->frozen && d->fallback_approved);
  CHECK(d->status.find("Pick the surface again") != std::string::npos);
  check_placement(*g, placed);
}

void independent_visibility() {
  DecalAccess p("Unity", 320, 1, "Dark");
  p.ed.set_clock_for_test(1);
  auto *floor = p.wall("Floor", -1);
  const auto floor_id = floor->id;
  const auto original = floor->mesh_renderer()->main_material();
  const auto wall_id = p.wall("Wall", 1)->id;
  auto *plane = p.wall("Image Plane", 3);
  const auto plane_id = plane->id;
  plane->mesh_renderer()->main_material().base_map.path = image;
  p.settle();

  auto place = [&](float x, uint64_t target) {
    p.ed.select_object(plane_id);
    p.settle();
    if (!p.click(p.panel, "Decal from Image Plane") || !p.aim(x, false)) return uint64_t(0);
    auto *g = p.ed.active_object_for_test();
    CHECK(g->get<SurfaceDecal>()->targets == std::to_string(target));
    return g->id;
  };
  const auto uv_id = place(-0.55f, floor_id);
  CHECK(uv_id);
  if (!uv_id || !p.click(p.panel, "Project to UV") || !p.click(p.panel, "Bake")) return;
  const auto wrap_id = place(0.55f, wall_id);
  CHECK(wrap_id && wrap_id != uv_id);
  if (!wrap_id || wrap_id == uv_id) return;

  const auto baked = p.ed.scene().find(floor_id)->mesh_renderer()->main_material().base_map.path;
  std::string pixels;
  CHECK(!baked.empty() && fs::read_file(resolve_asset_path(baked), pixels) && !pixels.empty());
  const auto *mesh = p.ed.scene().find(wrap_id)->evaluated_mesh();
  CHECK(mesh && mesh->face_count() && !mesh->uvs.empty());
  if (!mesh || !mesh->face_count()) return;
  const auto positions = mesh->positions;
  const auto uvs = mesh->uvs;
  const auto faces = mesh->face_count();
  const auto count = p.ed.scene().object_count();

  auto check = [&](bool show_uv, bool show_wrap) {
    // Undo can replace every object, including the hosts.
    auto *host = p.ed.scene().find(floor_id);
    auto *uv = p.ed.scene().find(uv_id);
    auto *wrap = p.ed.scene().find(wrap_id);
    CHECK(p.ed.scene().object_count() == count && host && uv && wrap);
    if (!host || !uv || !wrap) return;
    auto *layer = uv->get<SurfaceDecal>();
    auto *overlay = wrap->get<SurfaceDecal>();
    CHECK(layer && layer->output == 1 && layer->visible == show_uv && layer->maps[0].path == image);
    CHECK(overlay && overlay->output == 0 && overlay->visible == show_wrap && overlay->maps[0].path == image);
    const auto &material = host->mesh_renderer()->main_material();
    if (show_uv) {
      std::string current;
      CHECK(!material.base_map.empty() && fs::read_file(resolve_asset_path(material.base_map.path), current));
      CHECK(!current.empty() && current == pixels);
    } else {
      CHECK(material.base_map.empty() && material.name == original.name);
      CHECK(material.base_color == original.base_color);
    }
    CHECK(wrap->mesh_renderer() && wrap->mesh_renderer()->enabled == show_wrap);
    if (!show_wrap) return;
    const auto *patch = wrap->evaluated_mesh();
    CHECK(patch && patch->face_count() == faces && patch->positions == positions && patch->uvs.size() == uvs.size());
    if (!patch || patch->uvs.size() != uvs.size()) return;
    for (size_t i = 0; i < uvs.size(); ++i) CHECK(length(patch->uvs[i] - uvs[i]) == 0);
  };
  auto refresh = [&] {
    // Let the Inspector's 100 ms preview debounce elapse without a wall-clock wait.
    p.ed.set_clock_for_test(p.ed.clock_for_test() + 1);
    p.settle();
  };
  check(true, true);
  p.ed.select_object(uv_id);
  p.settle();
  if (!p.toggle("Visible")) return;
  refresh();
  check(false, true);
  if (!p.toggle("Visible")) return;
  refresh();
  check(true, true);
  p.ed.select_object(wrap_id);
  p.settle();
  if (!p.toggle("Visible")) return;
  refresh();
  check(true, false);
  Recti edit;
  CHECK(p.ed.button_rect_for_test("menubar:Edit", edit));
  if (edit.empty()) return;
  p.point(0, edit);
  Recti undo;
  for (const auto &control : p.ed.ui_for_test().controls)
    if (control.layer && control.label.rfind("Undo ", 0) == 0) undo = control.r;
  CHECK(!undo.empty());
  if (undo.empty()) return;
  p.point(0, undo);
  refresh();
  check(true, true);
}

void policy_command() {
  DecalAccess p("Unity", 480, 1, "Dark");
  auto *host = p.wall("Tiled", 0, true);
  p.ed.command("decal add Assets/Textures/Access.png");
  p.ed.command("decal uv");
  auto *g = p.ed.active_object_for_test();
  auto *d = g ? g->get<SurfaceDecal>() : nullptr;
  CHECK(d && d->needs_approval);
  if (!d) return;
  p.ed.command("decal policy pause");
  CHECK(d->policy == 1 && !d->needs_approval);
  p.ed.command("decal approve");
  CHECK(!d->fallback_approved);
  p.ed.command("decal policy skip");
  CHECK(d->policy == 2 && !d->needs_approval);
  p.ed.command("decal policy invalid");
  CHECK(d->policy == 2);
  p.ed.command("decal policy preview");
  CHECK(d->policy == 0 && d->needs_approval);
  p.ed.command("decal approve");
  CHECK(d->fallback_approved && !d->needs_approval);
  p.ed.command("save AccessPolicy");
  Scene reloaded;
  std::string error;
  CHECK(load_scene(p.ed.scene().path, reloaded, error));
  auto *copy = reloaded.find(g->id);
  auto *saved = copy ? copy->get<SurfaceDecal>() : nullptr;
  CHECK(saved && saved->policy == 0 && saved->fallback_approved && saved->anchor == d->anchor);
  p.ed.command("decal target Tiled");
  CHECK(!d->fallback_approved && d->needs_approval && d->targets == std::to_string(host->id));
}
}  // namespace

void run_decal_access_tests() {
  test("1644 Place and repair an image-plane decal from a narrow Inspector", [] {
    image_plane("Unity", 320, 1, "Dark");
    image_plane("Blender", 480, 1.25f, "Light");
    image_plane("Unity", 720, 1.5f, "High Contrast");
  });
  test("1644 Textures can place an existing asset without the console", asset_placement);
  test("1644 Keyboard access to a decal's image picker restores focus after Escape", keyboard_picker);
  test("1644 UV policy and all channel controls remain reachable in Essentials", policy_controls);
  test("1644 Compatibility and explicit approval survive a scene round trip", policy_command);
  test("1668 Switching projection in the Inspector keeps each decal on its own curved surface", projection_switch);
  test("1669 A flattened projector leaves the old patch intact during a projection switch", singular_preview);
  test("1669 A wrapped UV fallback stays visible pending a new projection and asks for approval", fallback_projection);
  test("1668 An ambiguous surface keeps its original projection and asks for a new pick", uncertain_projection);
  test("1672 Hiding one decal preserves the other and restores the baked image and wrapped mesh", independent_visibility);
  test("1644 Placement hints and fallback diagnostics are readable in every theme", [] {
    for (const auto *name : ui::kThemeNames) {
      auto theme = ui::theme_named(name);
      CHECK(ui::contrast_ratio(theme.text, theme.panel) >= 4.5);
      CHECK(ui::contrast_ratio(theme.text_bright, theme.panel) >= 4.5);
    }
  });
}
