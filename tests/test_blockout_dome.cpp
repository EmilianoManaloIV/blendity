// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include "../src/scene/blockout_compound.h"
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/colliders.h"
#include "../src/scene/raycast.h"

using namespace bl;

namespace {
using Event = platform::EventType;

bool point_at(Editor &ed, const std::string &key, bool click) {
  Recti r;
  for (int i = 0; i < 4 && !ed.button_rect_for_test(key, r); ++i) ed.step_frame_headless();
  if (!ed.button_rect_for_test(key, r)) return false;
  platform::Event e;
  e.x = r.x + (key == "field:Open Rim" ? 6 : r.w / 2);
  e.y = r.y + r.h / 2;
  e.type = Event::MouseMove;
  ed.step_frame_headless({e});
  if (click) {
    e.type = Event::MouseDown;
    ed.step_frame_headless({e});
    e.type = Event::MouseUp;
    ed.step_frame_headless({e});
  }
  ed.step_frame_headless();
  return true;
}

BlockoutPiece *current_piece(Editor &ed) {
  auto *g = ed.active_object_for_test();
  return g ? g->get<BlockoutPiece>() : nullptr;
}

void check_reloaded(Scene &scene, uint64_t source, uint64_t piece, uint64_t door, size_t faces) {
  auto *root = scene.find(source);
  auto *dome = scene.find(piece);
  auto *opening = scene.find(door);
  CHECK(root && dome && opening);
  if (!root || !dome || !opening) return;
  auto *p = dome->get<BlockoutPiece>();
  CHECK(p && p->is_room() && p->sphere_cut == 90 && p->sphere_height == 3 && !p->sphere_open_rim);
  int leaves = 0;
  for (auto *child : opening->children) {
    const auto *mark = child->get<BlockoutLeaf>();
    if (mark && mark->kind == kPartKindLeaf && mark->made_by == std::to_string(door)) ++leaves;
  }
  CHECK(leaves == 1);
  const auto pair = blockout_pair::resolve(scene, *root);
  CHECK(pair.source == root && pair.mesh && pair.mesh->active_in_hierarchy());
  if (!pair.mesh) return;
  const auto *m = pair.mesh->evaluated_mesh();
  CHECK(m && m->face_count() == faces && m->has_uvs());
  if (!m) return;
  CHECK(std::all_of(m->uvs.begin(), m->uvs.end(), [](Vec2 uv) { return finite_bits(uv.x) && finite_bits(uv.y); }));
  const auto *c = pair.mesh->get<ColliderComponent>();
  CHECK(c && c->enabled && c->shape == int(ColliderShape::Mesh));
  if (c) {
    const auto collision = collider_mesh(*c, *m);
    CHECK(collision && collision->corner_verts == m->corner_verts);
  }
  SceneHit hit;
  CHECK(scene_raycast(scene, pair.mesh->world_position(), {0, -1, 0}, 5, hit) && hit.object == pair.mesh);
  std::vector<std::pair<const Mesh *, Mat4>> shapes;
  scene.for_each([&](GameObject &g) {
    if (blockout_pair::export_owner(scene, g) == root && g.evaluated_mesh())
      shapes.emplace_back(g.evaluated_mesh(), g.world_matrix());
  });
  const auto obj = export_obj(shapes);
  CHECK(shapes.size() == 1 && obj.find("\no ") != std::string::npos && obj.find("\nf ") != std::string::npos);
}
}  // namespace

void tests_blockout_dome() {
  test("blockout dome: the Rooms lesson opens the observatory aperture and removes the rim slab", [] {
    const int rooms = lesson_index("rooms"), snap = lesson_index("blockout-snap");
    CHECK(rooms >= 0 && snap >= 0);
    if (rooms < 0 || snap < 0) return;
    const std::string modes = lesson(snap).body;
    for (const char *mode : {"- Free ", "- Blockout ", "- Editor "}) CHECK(modes.find(mode) != std::string::npos);
    Editor ed;
    ed.init_headless(900, 600);
    ed.clear_selection_for_test();
    std::istringstream body(lesson(rooms).body);
    bool exercise = false, question = false;
    int commands = 0;
    for (std::string line; std::getline(body, line);) {
      if (exercise && line.rfind("# ", 0) == 0) break;
      if (line == "# Try an observatory") exercise = true;
      if (!exercise) continue;
      if (line.rfind("? ", 0) == 0) question = true;
      if (line.rfind("! cmd:", 0) != 0) continue;
      ed.command(line.substr(6, line.find(" | ") - 6));
      ++commands;
    }
    ed.command("blockout wait");
    const auto *p = current_piece(ed);
    CHECK(question && commands == 4);
    CHECK(p && p->is_room() && p->shape == 2 && p->radius == 4 && p->sphere_cut == 75 &&
          p->sphere_opening == 25 && p->sphere_open_rim);
  });

  test("blockout dome: menu and Inspector edits survive Compound, conversion and reload with one exported surface", [] {
    Editor ed;
    ed.init_headless(1800, 1500);
    std::vector<GameObject *> roots;
    ed.scene().for_each([&](GameObject &g) { if (!g.parent) roots.push_back(&g); });
    ed.scene().destroy(roots);
    ed.clear_selection_for_test();
    ed.record_buttons_for_test(true);
    ed.step_frame_headless();
    CHECK(point_at(ed, "menubar:GameObject", true));
    CHECK(point_at(ed, "submenu:Blockout", false));
    CHECK(point_at(ed, "submenu:Architecture", false));
    CHECK(point_at(ed, "menu:Domed Ceiling", true));
    auto *p = current_piece(ed);
    CHECK(p && p->is_room() && p->shape == 2 && p->sphere_open_rim && p->sphere_cut == 90);
    if (!p) return;
    const auto id = ed.active_object_for_test()->id;
    auto *source = blockout_of_piece(*ed.active_object_for_test());
    CHECK(source);
    if (!source) return;
    ed.command("blockout wait");
    const auto light = ed.lightmap_scene_key_for_test();
    CHECK(point_at(ed, "field:Open Rim", true));
    CHECK(current_piece(ed) && !current_piece(ed)->sphere_open_rim);
    ed.command("set BlockoutPiece.SphereHeight 3");
    ed.command("blockout wait");
    CHECK(ed.lightmap_scene_key_for_test() != light);
    source->add<ColliderComponent>()->shape = int(ColliderShape::Mesh);

    ed.clear_selection_for_test();
    ed.command("blockout add room box 4 3 4");
    auto *room = ed.active_object_for_test();
    auto *other = room ? blockout_of_piece(*room) : nullptr;
    CHECK(other);
    if (!other) return;
    other->set_world_position(source->world_position() + Vec3(10, 0, 0));
    ed.command("blockout add door single 1 2.1");
    CHECK(current_piece(ed) && current_piece(ed)->opening == 1);
    if (!current_piece(ed)) return;
    const auto door = ed.active_object_for_test()->id;
    ed.command("blockout wait");
    std::string error;
    auto *group = blockout_compound(ed.scene(), {source->id, other->id}, "Dome and entrance", error);
    CHECK(group && source->parent == group && other->parent == group);
    if (!group) return;
    ed.command("blockout wait");
    auto *editable = blockout_pair::convert(ed.scene(), *source);
    CHECK(editable && editable->evaluated_mesh() && editable->evaluated_mesh()->has_uvs());
    if (!editable || !editable->evaluated_mesh()) return;
    const auto *active = editable->get<ColliderComponent>();
    CHECK(active && active->enabled && active->shape == int(ColliderShape::Mesh));
    CHECK(source->get<ColliderComponent>() && source->get<ColliderComponent>() != active);
    Scene back;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, error));
    check_reloaded(back, source->id, id, door, editable->evaluated_mesh()->face_count());
  });

  test("blockout dome: solid and hollow starts, aperture and orientation stay editable, invalid cuts leave selection intact", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("blockout add hemisphere 2");
    auto *p = current_piece(ed);
    CHECK(p && !p->room && p->sphere_cut == 90 && p->radius == 2);
    ed.command("blockout add room sphere 1");
    p = current_piece(ed);
    CHECK(p && p->is_room() && p->shape == 2 && p->sphere_cut == 180);
    ed.command("blockout add room hemisphere");
    p = current_piece(ed);
    CHECK(p && p->is_room() && p->sphere_cut == 90 && !p->sphere_open_rim);
    ed.command("blockout add observatory 5 3 105");
    p = current_piece(ed);
    CHECK(p && p->is_room() && p->sphere_opening == 15 && p->radius == 5 && !p->sphere_open_rim);
    if (!p) return;
    ed.command("set BlockoutPiece.Inverted 1");
    ed.command("set BlockoutPiece.PoleOpening 20");
    const auto id = ed.active_object_for_test()->id;
    const auto depth = ed.undo_depth_for_test();
    for (auto *bad : {"dome 3 2 181", "room sphere -1", "hemisphere 1oops", "observatory 4 1 0",
                      "dome 1e999", "room hemisphere 0", "observatory 4 3 90 1"}) {
      ed.command(std::string("blockout add ") + bad);
      CHECK(ed.active_object_for_test() && ed.active_object_for_test()->id == id && ed.undo_depth_for_test() == depth);
    }
    Scene back;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()), back, error));
    auto *g = back.find(id);
    auto *saved = g ? g->get<BlockoutPiece>() : nullptr;
    CHECK(saved && saved->sphere_inverted && saved->sphere_cut == 105 && saved->sphere_height == 3 && saved->sphere_opening == 20);
  });

  test("1541: Modeling Tools creates editable spherical pieces with Inspector Essentials enabled", [] {
    Editor ed;
    ed.init_headless(1800, 1500);
    ed.set_essentials_for_test(true);
    ed.command("layout Default");
    ed.command("window Modeling Tools");
    ed.record_buttons_for_test(true);
    for (int n = 0; n < 4; ++n) ed.step_frame_headless();
    struct Start { const char *name; bool room; int cut; bool rim; int opening; };
    for (auto start : {Start{"Add Sphere", false, 180, false, 0}, {"Subtract Sphere", false, 180, false, 0},
                       {"Room (Sphere)", true, 180, false, 0}, {"Hemisphere", false, 90, false, 0},
                       {"Room (Hemisphere)", true, 90, false, 0}, {"Domed Ceiling", true, 90, true, 0},
                       {"Observatory", true, 90, false, 15}}) {
      ed.clear_selection_for_test();
      CHECK(point_at(ed, "Spheres and Domes", true));
      CHECK(point_at(ed, std::string("menu:") + start.name, true));
      ed.command("blockout wait");
      auto *p = current_piece(ed);
      CHECK(p && p->shape == 2 && p->is_room() == start.room && p->sphere_cut == start.cut &&
            p->sphere_open_rim == start.rim && p->sphere_opening == start.opening);
      if (!p) return;
      CHECK(p->operation == (std::string(start.name) == "Subtract Sphere" ? 1 : 0));
      ed.command("window Inspector");
      for (int n = 0; n < 3; ++n) ed.step_frame_headless();
      Recti r;
      for (const char *name : {"Radius", "Rings", "Segments", "Sphere Height", "Cut Angle", "Inverted"})
        CHECK(ed.button_rect_for_test(std::string("field:") + name, r));
      for (const char *name : {"Wall", "Floor", "Open Rim", "Pole Opening"})
        CHECK(ed.button_rect_for_test(std::string("field:") + name, r) == start.room);
      if (start.room) {
        CHECK(point_at(ed, "field:Open Rim", true));
        CHECK(current_piece(ed) && current_piece(ed)->sphere_open_rim != start.rim);
      }
      ed.command("window Modeling Tools");
      for (int n = 0; n < 3; ++n) ed.step_frame_headless();
    }
    ed.clear_selection_for_test();
    CHECK(point_at(ed, "Room Sph", true));
    CHECK(current_piece(ed) && current_piece(ed)->is_room() && current_piece(ed)->sphere_cut == 180);
    for (const char *item : {"Domed Ceiling", "Observatory"}) {
      ed.clear_selection_for_test();
      CHECK(point_at(ed, "tools:architecture", true));
      CHECK(point_at(ed, std::string("menu:") + item, true));
      CHECK(point_at(ed, "tools:architecture_add", true));
      auto *p = current_piece(ed);
      CHECK(p && p->is_room() && p->shape == 2 && p->sphere_cut == 90);
      CHECK(p && (std::string(item) == "Observatory" ? p->sphere_opening == 15 : p->sphere_open_rim));
    }
  });

  test("1541: Spherical creation remains legible at laptop widths and larger UI scales", [] {
    for (float scale : {1.0f, 1.5f}) {
      Editor ed;
      ed.init_headless(1366, 768);
      ed.set_ui_scale_for_test(scale);
      ed.command("layout Default");
      ed.command("window Modeling Tools");
      ed.record_buttons_for_test(true);
      for (int n = 0; n < 4; ++n) ed.step_frame_headless();
      for (const char *label : {"Room Sph", "Spheres and Domes"}) {
        Recti r;
        CHECK(r509_scroll_to(ed, WindowKind::Tools, label, r) && r.w >= ed.text_width_for_test(label) + ed.ui_for_test().px(8));
      }
    }
  });

  test("1580 hemisphere: an equatorial tile follows the arc and the cap remains planar", [] {
    BlockoutPiece dome;
    dome.shape = 2;
    dome.radius = 4;
    dome.sphere_cut = 90;
    dome.segments = 24;
    dome.rings = 12;
    const auto piece = dome.to_piece(1580, Mat4::identity());
    CHECK(piece.mesh);
    if (!piece.mesh) return;
    Mesh mesh = *piece.mesh;
    blockout::Faces faces;
    faces.piece.assign(mesh.face_count(), piece.id);
    for (size_t f = 0; f < mesh.face_count(); ++f) faces.side.push_back((uint32_t)f);
    BlockoutSurface surface;
    auto &notes = surface.pieces.emplace_back();
    notes.id = piece.id;
    notes.texture_scale = 2;
    notes.rotation = 90;
    notes.offset_u = 0.25f;
    notes.offset_v = 0.5f;
    blockout_finish_mesh(mesh, faces, {piece}, surface);
    CHECK(mesh.positions == piece.mesh->positions && mesh.corner_verts == piece.mesh->corner_verts);
    CHECK(mesh.has_uvs() && mesh.face_smooth.size() == mesh.face_count());
    if (!mesh.has_uvs() || mesh.face_smooth.size() != mesh.face_count()) return;
    CHECK(mesh.face_smooth.front() && !mesh.face_smooth.back());
    CHECK(length(mesh.uvs[0] - Vec2(0.25f, 0.5f)) < 1e-6f);
    const auto equator = (uint32_t)(1 + (dome.rings - 1) * dome.segments);
    size_t checks = 0;
    for (size_t f = 0; f < mesh.face_count(); ++f) {
      for (uint32_t c = mesh.face_offsets[f]; c < mesh.face_offsets[f + 1]; ++c) {
        if (mesh.corner_verts[c] != equator) continue;
        CHECK_NEAR(mesh.uvs[c].x, 0.25f, 1e-5f);
        CHECK_NEAR(mesh.uvs[c].y, 0.5f - (mesh.face_smooth[f] ? 3.14159265f : 2.0f), 1e-5f);
        ++checks;
      }
    }
    CHECK(checks == 3);
    notes.mesh_reference = true;
    blockout_finish_mesh(mesh, faces, {piece}, surface);
    CHECK(!mesh.face_smooth.front());
  });

  test("1580 hemisphere: continuous UVs survive conversion and preserve custom edits", [] {
    for (bool room : {false, true}) {
      for (bool inverted : {false, true}) {
        Editor ed;
        ed.init_headless(900, 600);
        ed.clear_selection_for_test();
        ed.command(room ? "blockout add room hemisphere 4" : "blockout add hemisphere 4");
        auto *piece = current_piece(ed);
        CHECK(piece && piece->sphere_cut == 90 && piece->radius == 4);
        if (!piece) continue;
        piece->sphere_inverted = inverted;
        piece->sphere_opening = room && inverted ? 15.0f : 0.0f;
        piece->sphere_height = inverted ? 3.0f : 0.0f;
        piece->texture_scale = 2.0f;
        piece->texture_rotation = 90.0f;
        piece->texture_offset_u = 0.25f;
        piece->texture_offset_v = 0.5f;
        auto *source = blockout_of_piece(*ed.active_object_for_test());
        CHECK(source);
        if (!source) continue;
        ed.command("blockout wait");
        const auto *m = source->evaluated_mesh();
        CHECK(m && m->has_uvs() && m->face_smooth.size() == m->face_count());
        if (!m || !m->has_uvs() || m->face_smooth.size() != m->face_count()) continue;
        std::vector<Vec2> samples(m->vert_count());
        std::vector<bool> seen(m->vert_count());
        size_t shared = 0, flat = 0, mismatches = 0;
        for (size_t f = 0; f < m->face_count(); ++f) {
          if (!m->face_smooth[f]) {
            ++flat;
            continue;
          }
          for (uint32_t c = m->face_offsets[f]; c < m->face_offsets[f + 1]; ++c) {
            const uint32_t v = m->corner_verts[c];
            const Vec2 uv = m->uvs[c];
            CHECK(finite_bits(uv.x) && finite_bits(uv.y));
            if (seen[v]) {
              if (length(uv - samples[v]) >= 1e-5f) {
                if (mismatches++ == 0) {
                  const Vec3 pos = m->positions[v];
                  std::printf("Dome mismatch room=%d inverted=%d face=%zu vertex=%u at (%g,%g,%g) UV (%g,%g) vs (%g,%g)\n",
                              room, inverted, f, v, pos.x, pos.y, pos.z, uv.x, uv.y, samples[v].x, samples[v].y);
                }
              }
              ++shared;
            }
            samples[v] = uv;
            seen[v] = true;
          }
        }
        CHECK(mismatches == 0);
        CHECK(shared > 100 && flat > 0);
        auto *converted = blockout_pair::convert(ed.scene(), *source);
        CHECK(converted && converted->evaluated_mesh());
        if (!converted || !converted->evaluated_mesh()) continue;
        const auto *result = converted->evaluated_mesh();
        CHECK(result->positions == m->positions && result->corner_verts == m->corner_verts);
        CHECK(result->face_smooth == m->face_smooth && result->uvs.size() == m->uvs.size());
        if (result->uvs.size() != m->uvs.size()) continue;
        for (size_t i = 0; i < result->uvs.size(); ++i)
          CHECK(length(result->uvs[i] - m->uvs[i]) < 1e-6f);
        auto *filter = converted->mesh_filter();
        mesh_make_mutable(filter->mesh);
        filter->mesh->uvs[0] = Vec2(0.123f, 0.456f);
        filter->mesh->touch();
        std::string error;
        Scene restored;
        CHECK(load_scene_text(save_scene_text(ed.scene()), restored, error));
        const auto *saved = restored.find(converted->id);
        CHECK(saved && saved->evaluated_mesh() && saved->evaluated_mesh()->has_uvs());
        if (saved && saved->evaluated_mesh() && saved->evaluated_mesh()->has_uvs())
          CHECK(length(saved->evaluated_mesh()->uvs[0] - Vec2(0.123f, 0.456f)) < 1e-5f);
      }
    }
  });

  test("1584 hemisphere: a smooth rim shades close to the horizon and keeps its flat cap after conversion", [] {
    for (bool inverted : {false, true}) {
      Editor ed;
      ed.init_headless(900, 600);
      ed.clear_selection_for_test();
      ed.command("blockout add hemisphere 3.25");
      auto *piece = current_piece(ed);
      CHECK(piece);
      if (!piece) continue;
      piece->sphere_inverted = inverted;
      piece->segments = 24;
      piece->rings = 12;
      auto *source = blockout_of_piece(*ed.active_object_for_test());
      CHECK(source);
      if (!source) continue;
      // The Field solver remeshes a hemisphere on its grid. Test the actual
      // generated profile and its conversion independently of that resampling.
      std::vector<blockout::Piece> pieces;
      blockout::Settings settings;
      BlockoutSnapshotNotes notes;
      blockout_snapshot(*source, pieces, settings, &notes);
      CHECK(pieces.size() == 1 && pieces.front().mesh);
      if (pieces.size() != 1 || !pieces.front().mesh) continue;
      const auto &profile = pieces.front();
      auto *filter = source->mesh_filter();
      auto &state = source->get<Blockout>()->state;
      filter->mesh = mesh_copy_bare(*profile.mesh);
      Mesh &surface = *filter->mesh;
      CHECK(surface.vert_count() == 1 + 24 * 12 && surface.face_count() == 1 + 24 * 12);
      state.faces = {};
      state.faces.piece.assign(surface.face_count(), profile.id);
      for (size_t f = 0; f < surface.face_count(); ++f) state.faces.side.push_back((uint32_t)f);
      blockout_finish_mesh(surface, state.faces, pieces, notes.surface);
      state.hash = state.faces_hash = blockout_snapshot_hash(pieces, settings, &notes);
      state.faces_mesh = &surface;
      state.faces_version = surface.version;
      state.hash_valid = true;
      const Mesh *live = source->evaluated_mesh();
      CHECK(live);
      if (!live) continue;
      auto *converted = blockout_pair::convert(ed.scene(), *source);
      CHECK(converted && converted->evaluated_mesh());
      if (!converted || !converted->evaluated_mesh()) continue;
      const Mesh *result = converted->evaluated_mesh();
      CHECK(result->positions == live->positions && result->corner_verts == live->corner_verts);
      CHECK(result->face_smooth == live->face_smooth);
      for (const Mesh *mesh : {live, result}) {
        const AABB bounds = mesh->bounds();
        Vec3 center = bounds.center();
        center.y = inverted ? bounds.max.y : bounds.min.y;
        const Vec3 cap(0, inverted ? 1.0f : -1.0f, 0);
        std::vector<Vec3> normals;
        const auto &render = mesh->render_mesh();
        CHECK(render.tri_corner.size() == render.indices.size());
        if (render.tri_corner.size() != render.indices.size()) continue;
        normals.resize(mesh->corner_count());
        for (size_t i = 0; i < render.indices.size(); ++i)
          normals.at(render.tri_corner[i]) = render.normals.at(render.indices[i]);
        CHECK(normals.size() == mesh->corner_count());
        if (normals.size() != mesh->corner_count()) continue;
        size_t rim = 0, flat = 0;
        float worst = 0, rim_tilt = 0;
        for (size_t f = 0; f < mesh->face_count(); ++f) {
          for (uint32_t c = mesh->face_offsets[f]; c < mesh->face_offsets[f + 1]; ++c) {
            const Vec3 radial = mesh->positions[mesh->corner_verts[c]] - center;
            CHECK_NEAR(length(radial), 3.25f, 1e-5f);
            if (!mesh->smooth_of(f)) {
              CHECK(dot(normals[c], cap) > 0.99999f);
              ++flat;
              continue;
            }
            worst = std::max(worst, length(normalize(radial) - normals[c]));
            if (std::fabs(radial.y) < 1e-5f) {
              rim_tilt = std::max(rim_tilt, std::fabs(normals[c].y));
              ++rim;
            }
          }
        }
        std::printf("    hemisphere rim vertical component %.5f, worst normal distance %.5f\n", rim_tilt, worst);
        CHECK(rim >= 24 && flat >= 24);
        CHECK(rim_tilt < 0.05f);
        CHECK(worst < 0.065f);
      }
    }
  });


  test("1590 hemisphere: crisp longitude shading stays radial through conversion and reload", [] {
    // The field path resamples an implicit surface and has no source quads.
    if (!blockout::crisp_available()) return;
    auto radial_shading = [](const Mesh &mesh) {
      const auto &render = mesh.render_mesh();
      const Vec3 center = mesh.bounds().center();
      float worst = 0;
      size_t samples = 0, caps = 0;
      for (size_t i = 0; i < render.positions.size(); ++i) {
        Vec3 radius = render.positions[i] - center;
        radius.y = 0;
        Vec3 n = render.normals[i];
        if (n.y < -0.99999f) { ++caps; continue; }
        if (length(radius) < 1e-4f) continue;
        n.y = 0;
        worst = std::max(worst, length(normalize(n) - normalize(radius)));
        ++samples;
      }
      std::printf("    longitude chord error %.7f over %zu samples, %zu cap vertices\n", worst, samples, caps);
      CHECK(samples >= 288 && caps >= 24);
      CHECK(worst < 0.00523f);  // chord of 0.3 degrees
    };
    Editor ed;
    ed.init_headless(900, 600);
    ed.clear_selection_for_test();
    ed.command("blockout add hemisphere 3.25");
    auto *piece = current_piece(ed);
    CHECK(piece);
    if (!piece) return;
    piece->segments = 24;
    piece->rings = 12;
    auto *source = blockout_of_piece(*ed.active_object_for_test());
    ed.command("blockout wait");
    CHECK(source && source->evaluated_mesh());
    if (!source || !source->evaluated_mesh()) return;
    radial_shading(*source->evaluated_mesh());
    auto *converted = blockout_pair::convert(ed.scene(), *source);
    CHECK(converted && converted->evaluated_mesh());
    if (!converted || !converted->evaluated_mesh()) return;
    radial_shading(*converted->evaluated_mesh());
    Scene restored;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()), restored, error));
    auto *saved = restored.find(converted->id);
    CHECK(saved && saved->evaluated_mesh());
    if (saved && saved->evaluated_mesh()) radial_shading(*saved->evaluated_mesh());
  });
}
