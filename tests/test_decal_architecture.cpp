// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/blockout_compound.h"
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/decal_projection.h"
#include "../src/scene/decal_state.h"
#include "../src/render/lightmapper.h"


namespace {

// B1-B4. Measure coverage at known points in the wall plane and through its
// openings. A mesh count alone can pass even when an entire doorway is filled.
constexpr const char *image_path = "Assets/Textures/ArchitectureSign.png";

void start_architecture(Editor &ed) {
  ed.init_headless(1100, 760);
  ed.clear_selection_for_test();
  ed.scene().clear();
  const auto path = resolve_asset_path(image_path);
  fs::make_dirs(fs::parent(path));
  std::vector<uint32_t> pixels(32 * 32, 0xffff2000u);
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 8; ++x) pixels[y * 32 + x] = 0xff2020ffu;
  CHECK(write_png(path, pixels.data(), 32, 32, 32, true));
  texture_cache_forget(path);
}

GameObject *panel(Scene &scene, const char *name, Vec3 center, float width, float height, bool tiled = false) {
  auto *g = scene.create(name);
  auto m = std::make_shared<Mesh>();
  const float x = width / 2, y = height / 2;
  m->positions = {{-x, -y, 0}, {x, -y, 0}, {x, y, 0}, {-x, y, 0}};
  const uint32_t corners[] = {0, 1, 2, 3};
  const float u = tiled ? 2.f : 1.f;
  const Vec2 uv[] = {{0, 0}, {u, 0}, {u, 1}, {0, 1}};
  m->add_face(corners, 4, uv, 0);
  g->set_world_position(center);
  g->add<MeshFilter>()->mesh = m;
  g->add<MeshRenderer>()->materials = {make_material(name, {0.3f, 0.3f, 0.3f})};
  return g;
}

GameObject *sign(Editor &ed, const std::vector<GameObject *> &hosts, Vec3 at, Quat rotation, float w, float h) {
  auto *g = ed.scene().create("Directional sign");
  auto *d = g->add<SurfaceDecal>();
  d->maps[0].path = image_path;
  d->mode = 0;
  d->reach = hosts.size() > 1 ? 1 : 0;
  d->width = w;
  d->height = h;
  d->depth = 1.6f;
  d->angle = 15;
  d->resolution = 128;
  for (auto *host : hosts) d->targets += std::to_string(host->id) + " ";
  g->set_world_position(at);
  g->set_world_rotation(rotation);
  ed.select_object(g->id);
  ed.volume_commit("Place the sign");
  ed.command("decal bake");
  return g;
}

const Mesh *overlay(const GameObject &g) {
  auto *mf = g.mesh_filter();
  return mf && mf->mesh && g.mesh_renderer() && g.mesh_renderer()->enabled ? mf->mesh.get() : nullptr;
}

float coverage(const Mesh &mesh, int axis, float plane) {
  float area = 0;
  for (size_t f = 0; f < mesh.face_count(); ++f) {
    if (mesh.face_size(f) != 3) continue;
    const auto *v = mesh.face_verts(f);
    const Vec3 a = mesh.positions[v[0]], b = mesh.positions[v[1]], c = mesh.positions[v[2]];
    if (std::fabs(a[axis] - plane) > .01f || std::fabs(b[axis] - plane) > .01f ||
        std::fabs(c[axis] - plane) > .01f) continue;
    area += length(cross(b - a, c - a)) * .5f;
  }
  std::printf("  coverage axis %d plane %.2f = %.4f\n",axis,plane,area);
  return area;
}

bool sample_red(const GameObject &host, float u, float v) {
  const auto &map = host.mesh_renderer()->main_material().base_map;
  Bitmap bmp;
  std::string error;
  if (map.empty() || !load_image(resolve_asset_path(map.path), bmp, error) || bmp.rgba8.empty()) return false;
  const size_t base = 4 * (size_t((1 - v) * bmp.height) * bmp.width + size_t(u * bmp.width));
  if (base + 2 < bmp.rgba8.size()) std::printf("  sample %.2f %.2f = %d,%d,%d\n", u,v,bmp.rgba8[base],bmp.rgba8[base+1],bmp.rgba8[base+2]);
  return base + 2 < bmp.rgba8.size() && bmp.rgba8[base] > 230 && bmp.rgba8[base + 1] < 60;
}

void mixed_policy_test() {
  Editor ed;
  start_architecture(ed);
  auto &scene = ed.scene();
  auto *front = panel(scene, "Tiled partition", {-1, 0, 0}, 2, 2, true);
  auto *rear = panel(scene, "Back panel", {0, 0, -.4f}, 4, 2);
  auto *other = panel(scene, "Neighbor", {6, 0, 0}, 2, 2);
  auto original = rear->mesh_renderer()->materials.front();
  other->mesh_renderer()->materials.front() = original;
  auto *g = sign(ed, {front, rear}, {}, {}, 4, 2);
  const auto id = g->id, front_id = front->id, rear_id = rear->id;
  auto *d = g->get<SurfaceDecal>();
  CHECK(overlay(*g));
  if (!overlay(*g)) return;
  CHECK_NEAR(coverage(*overlay(*g), 2, 0), 4, .001f);
  CHECK_NEAR(coverage(*overlay(*g), 2, -.4f), 4, .001f);
  ed.command("decal policy pause");
  ed.command("decal uv");
  CHECK(d->policy == 1);
  CHECK(!d->status.empty());
  CHECK(rear->mesh_renderer()->materials.front() == original);
  CHECK(front->mesh_renderer()->main_material().base_map.empty());
  ed.command("decal policy skip");
  CHECK(d->policy == 2);
  CHECK(!d->status.empty());
  CHECK(front->mesh_renderer()->main_material().base_map.empty());
  CHECK(rear->mesh_renderer()->materials.front() != original);
  CHECK(!sample_red(*rear, .4f, .5f));
  // The image changes color at 75% of the wall. Sample inside the red region.
  CHECK(sample_red(*rear, .65f, .5f));
  CHECK(other->mesh_renderer()->materials.front() == original);
  const auto published = rear->mesh_renderer()->materials;
  ed.command("decal policy preview");
  ed.command("save PendingReview");
  CHECK(rear->mesh_renderer()->materials == published);
  CHECK(sample_red(*rear, .65f, .5f));
  CHECK(d->policy == 0 && d->needs_approval && !d->fallback_approved);
  CHECK(d->fallback_preview && d->fallback_preview->has_uvs());
  if (d->fallback_preview) CHECK_NEAR(coverage(*d->fallback_preview, 2, 0), 4, .001f);
  ed.command("decal approve");
  CHECK(d->fallback_approved && !d->needs_approval);
  CHECK(overlay(*g));
  if (overlay(*g)) {
    CHECK_NEAR(coverage(*overlay(*g), 2, 0), 4, .001f);
    CHECK_NEAR(coverage(*overlay(*g), 2, -.4f), 0, .001f);
  }
  CHECK(!sample_red(*rear, .4f, .5f));
  // The image changes color at 75% of the wall. Sample inside the red region.
  CHECK(sample_red(*rear, .65f, .5f));
  ed.command("save SignPolicies");
  ed.command("open SignPolicies");
  ed.step_frame_headless();
  g = ed.scene().find(id);
  rear = ed.scene().find(rear_id);
  front = ed.scene().find(front_id);
  CHECK(g && rear && front && g->get<SurfaceDecal>());
  if (!g || !rear || !front || !g->get<SurfaceDecal>()) return;
  d = g->get<SurfaceDecal>();
  CHECK(d->policy == 0 && d->fallback_approved);
  CHECK(overlay(*g) && sample_red(*rear, .65f, .5f));
  ed.select_object(id);
  ed.command("decal exclude \"Tiled partition\"");
  ed.command("decal bake");
  CHECK(sample_red(*rear, .4f, .5f));
  CHECK(front->mesh_renderer()->main_material().base_map.empty());
}

void split_wall_test() {
  Editor ed;
  start_architecture(ed);
  auto *front = panel(ed.scene(), "Hinged screen", {}, 2, 2);
  auto *rear = panel(ed.scene(), "Back panel", {0, 0, -.3f}, 2, 2);
  auto *g = sign(ed, {front, rear}, {}, {}, 2, 2);
  const auto id = g->id;
  auto half = std::make_shared<Mesh>();
  // A partition split leaves two disconnected panels and a 0.5 m opening.
  for (int side : {-1, 1}) {
    const float x = .625f * side;
    const uint32_t base = uint32_t(half->positions.size());
    half->positions.insert(half->positions.end(), {{x - .375f, -1, 0}, {x + .375f, -1, 0},
                                                   {x + .375f, 1, 0}, {x - .375f, 1, 0}});
    const uint32_t corners[] = {base, base + 1, base + 2, base + 3};
    const float u = x * .5f + .5f;
    const Vec2 uv[] = {{u - .1875f, 0}, {u + .1875f, 0}, {u + .1875f, 1}, {u - .1875f, 1}};
    half->add_face(corners, 4, uv, 0);
  }
  front->mesh_filter()->mesh = half;
  ed.volume_commit("Split the partition");
  ed.command("save SplitScreen");
  CHECK(overlay(*g));
  if (!overlay(*g)) return;
  CHECK_NEAR(coverage(*overlay(*g), 2, 0), 3, .001f);
  CHECK_NEAR(coverage(*overlay(*g), 2, -.3f), 1, .001f);
  front->set_world_position({3, 0, 0});
  ed.volume_commit("Move the screen clear");
  ed.command("save SplitScreen");
  CHECK(overlay(*g));
  if (!overlay(*g)) return;
  CHECK_NEAR(coverage(*overlay(*g), 2, 0), 0, .001f);
  CHECK_NEAR(coverage(*overlay(*g), 2, -.3f), 4, .001f);
  ed.command("undo");
  ed.step_frame_headless();
  ed.command("save RestoredScreen");
  g = ed.scene().find(id);
  CHECK(g && overlay(*g));
  if (g && overlay(*g)) CHECK_NEAR(coverage(*overlay(*g), 2, -.3f), 1, .001f);
}

void partition_test() {
  Editor ed;
  start_architecture(ed);
  auto &scene = ed.scene();
  auto *face = panel(scene, "Partition", {0, 0, 0}, 2, 2);
  auto *rear = panel(scene, "Rear", {0, 0, -.4f}, 2, 2);
  face->set_local_scale({-1, 1, 1});
  auto *g = sign(ed, {face, rear}, {}, {}, 2, 2);
  auto check = [&](float near, float far) {
    const auto *m = overlay(*g);
    CHECK(m != nullptr);
    if (!m) return;
    CHECK_NEAR(coverage(*m, 2, 0), near, .001f);
    CHECK_NEAR(coverage(*m, 2, -.4f), far, .001f);
  };
  check(4, 0);
  ed.command("decal first off");
  check(4, 4);
  ed.command("decal depth 0.4");
  check(4, 0);
  ed.command("decal depth 1.6");
  ed.command("decal first on");
  ed.command("decal exclude Partition");
  check(0, 4);
  ed.command("decal exclude none");
  face->set_local_rotation(Quat::axis_angle({0, 1, 0}, kPi));
  ed.command("decal bake");
  check(0, 4);
  ed.command("decal backfaces on");
  check(4, 0);
  face->mesh_filter()->mesh->set_face_hidden(0, true);
  face->mesh_filter()->mesh->touch();
  ed.command("decal bake");
  check(0, 4);
}

GameObject *add_piece(Editor &ed, const std::string &line) {
  ed.command("blockout add " + line);
  auto *g = ed.active_object_for_test();
  CHECK(g && g->get<BlockoutPiece>());
  return g && g->get<BlockoutPiece>() ? g : nullptr;
}

GameObject *room_at(Editor &ed, Vec3 at) {
  ed.clear_selection_for_test();
  auto *room = add_piece(ed, "room box 4 3 4");
  if (!room) return nullptr;
  auto *owner = blockout_of_piece(*room);
  CHECK(owner && owner->get<Blockout>());
  if (!owner) return nullptr;
  owner->set_world_position(at);
  room->set_local_position({});
  ed.command("blockout wait");
  return owner;
}

void doorway_test() {
  Editor ed;
  start_architecture(ed);
  auto *room = room_at(ed, {});
  if (!room) return;
  auto *shell = ed.active_object_for_test();
  auto *door = add_piece(ed, "door 1 2.1");
  if (!door) return;
  ed.select_object(shell->id);
  auto *window = add_piece(ed, "window 0.8 1.9 0.9");
  if (!window) return;
  // The editor already slides a new window clear of the door. Place it at
  // the fixture's intended centre instead of offsetting that automatic choice.
  Vec3 centre = window->local().position;
  centre.z = 1.25f;
  window->set_local_position(centre);
  ed.command("blockout wait");
  CHECK_NEAR(door->world_position().z, 0, .001f);
  CHECK_NEAR(window->world_position().z, 1.25f, .001f);
  auto *rear = panel(ed.scene(), "Inside", {-1.7f, 0, 0}, 4, 3);
  const Quat outward = Quat::axis_angle({0, 1, 0}, -kPi * .5f);
  rear->set_world_rotation(outward);
  auto *g = sign(ed, {room, rear}, {-2.2f, 0, 0}, outward, 3.8f, 2.4f);
  auto *m = overlay(*g);
  CHECK(m && m->has_uvs());
  if (!m) return;
  // Overlay positions are in projector space. Its local Z points toward world -X.
  // The sign spans y = -1.2 to 1.2. The door ends at 0.6 m and the
  // window spans -0.6 to 0.4 m. Only those apertures expose the rear panel.
  const float open = 1.8f + .8f;
  std::printf("  door %.3f %.3f %.3f window %.3f %.3f %.3f\n",door->world_position().x,door->world_position().y,door->world_position().z,window->world_position().x,window->world_position().y,window->world_position().z);
  CHECK_NEAR(coverage(*m, 2, -.5f), open, .02f);
  CHECK_NEAR(coverage(*m, 2, 0), 3.8f * 2.4f - open, .02f);
  const auto room_id = room->id, sign_id = g->id, door_id = door->id;
  auto *source = room->get<Blockout>();
  CHECK(source && source->state.faces.piece.size() == room->evaluated_mesh()->face_count());
  auto &ids = source->state.faces.piece;
  CHECK(std::count(ids.begin(), ids.end(), door_id) >= 3);
  CHECK(std::count(ids.begin(), ids.end(), window->id) >= 4);
  ed.select_object(door_id);
  ed.command("blockout handle width 0.2");
  ed.command("blockout wait");
  ed.command("save SignDoor");
  m = overlay(*g);
  CHECK(m);
  if (m) {
    CHECK_NEAR(coverage(*m, 2, -.5f), open + .72f, .02f);
    CHECK_NEAR(coverage(*m, 2, 0), 3.8f * 2.4f - (open + .72f), .02f);
  }
  ed.command("open SignDoor");
  ed.step_frame_headless();
  g = ed.scene().find(sign_id);
  room = ed.scene().find(room_id);
  CHECK(g && room && ed.scene().find(door_id));
  if (!g || !room) return;
  CHECK(overlay(*g));
  if (overlay(*g)) CHECK_NEAR(coverage(*overlay(*g), 2, -.5f), open + .72f, .02f);
  ed.select_object(room_id);
  ed.command("delete");
  ed.step_frame_headless();
  ed.command("save SignDoorDeleted");
  g = ed.scene().find(sign_id);
  CHECK(g && overlay(*g));
  if (g && overlay(*g)) CHECK_NEAR(coverage(*overlay(*g), 2, -.5f), 3.8f * 2.4f, .02f);
  ed.command("undo");
  ed.step_frame_headless();
  ed.command("blockout wait");
  ed.command("save SignDoorRestored");
  g = ed.scene().find(sign_id);
  CHECK(ed.scene().find(room_id) && g && overlay(*g));
  if (g && overlay(*g)) CHECK_NEAR(coverage(*overlay(*g), 2, -.5f), open + .72f, .02f);
}

void curved_wall_test() {
  Editor ed;
  start_architecture(ed);
  auto *room = room_at(ed, {});
  if (!room) return;
  auto *shell = ed.active_object_for_test();
  auto *door = add_piece(ed, "door 1 2.1");
  if (!door) return;
  ed.select_object(shell->id);
  auto *column = add_piece(ed, "cylinder 0.5 2.6");
  if (!column) return;
  column->set_local_position({-2.2f, 0, 1.5f});
  ed.command("blockout wait");
  auto *rear = panel(ed.scene(), "Rear wall", {-1.7f, 0, 0}, 4, 3);
  const Quat outward = Quat::axis_angle({0, 1, 0}, -kPi * .5f);
  rear->set_world_rotation(outward);
  auto *g = sign(ed, {room, rear}, {-2.2f, 0, 0}, outward, 3.8f, 2.4f);
  ed.command("decal angle 70");
  const auto *mesh = overlay(*g);
  CHECK(mesh && mesh->has_uvs());
  if (!mesh) return;
  bool curve = false;
  for (size_t i = 0; i < mesh->corner_count(); ++i) {
    const auto &p = mesh->positions[mesh->corner_verts[i]];
    const auto &uv = mesh->uvs[i];
    CHECK(uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1);
    if (p.z > .05f && p.x > 1) curve = true;
  }
  CHECK(curve);
  CHECK_NEAR(coverage(*mesh, 2, -.5f), 1.8f, .02f);
  const auto host = room->evaluated_mesh()->positions;
  ed.command("decal policy preview");
  ed.command("decal uv");
  const auto *d = g->get<SurfaceDecal>();
  CHECK(d && d->needs_approval && d->fallback_preview);
  CHECK(rear->mesh_renderer()->main_material().base_map.empty());
  ed.command("decal approve");
  CHECK(overlay(*g));
  if (overlay(*g)) CHECK_NEAR(coverage(*overlay(*g), 2, -.5f), 0, .001f);
  CHECK(!rear->mesh_renderer()->main_material().base_map.empty());
  CHECK(room->evaluated_mesh()->positions == host);
}

void joined_architecture_test() {
  Editor ed;
  start_architecture(ed);
  auto *main = room_at(ed, {});
  if (!main) return;
  auto *door = add_piece(ed, "door");
  if (!door) return;
  const auto opening = door->id;
  auto *other = room_at(ed, {8, 0, 0});
  if (!other) return;
  auto *shell = ed.active_object_for_test();
  for (const char *line : {"column 0.2 2.6", "beam", "stairs l 1 3 2 8", "hemisphere 1.5"}) {
    ed.select_object(shell->id);
    auto *part = add_piece(ed, line);
    if (!part) return;
    part->set_local_position({0, 0, float(other->children.size()) * 5});
  }
  ed.command("blockout wait");
  auto *floor = ed.scene().create("Floor");
  ed.scene().set_parent(main, floor);
  ed.scene().set_parent(other, floor);
  std::string error;
  auto *joined = blockout_compound(ed.scene(), {main->id, other->id}, "Joined gallery", error);
  CHECK(joined);
  if (!joined) return;
  ed.command("blockout wait");
  CHECK(main->evaluated_mesh() && other->evaluated_mesh());
  if (!main->evaluated_mesh() || !other->evaluated_mesh()) return;
  const Mesh before = *main->evaluated_mesh();
  const auto transform = main->world_matrix();
  const auto other_faces = other->evaluated_mesh()->face_count();
  auto *editable = blockout_pair::convert(ed.scene(), *main);
  CHECK(editable && editable->evaluated_mesh() && editable->mesh_renderer());
  if (!editable || !editable->evaluated_mesh() || !editable->mesh_renderer()) return;
  const auto materials = editable->mesh_renderer()->materials;
  const auto lighting = editable->mesh_renderer()->generate_lightmap_uvs;
  const auto uv2 = lightmap_uvs(*editable->evaluated_mesh(), true, 256, 2);
  CHECK(uv2.size() == before.corner_count());
  const auto *piece = ed.scene().find(opening)->get<BlockoutPiece>();
  CHECK(piece);
  if (!piece) return;
  std::vector<BlockoutHandle> handles;
  blockout_handles(*piece, {-1, 0, 0}, nullptr, handles);
  CHECK(blockout_handle_named(handles, "width"));
  auto *g = sign(ed, {editable, other}, {-2.2f, 0, 0}, Quat::axis_angle({0, 1, 0}, -kPi * .5f), 3.8f, 2.4f);
  CHECK(overlay(*g) && overlay(*g)->face_count());
  ed.command("decal uv");
  ed.command("decal policy skip");
  ed.command("decal wrap");
  ed.command("decal size 2 1");
  ed.command("save JoinedGallery");
  const auto *after = editable->evaluated_mesh();
  CHECK(after && after->positions == before.positions && after->corner_verts == before.corner_verts);
  CHECK(after && after->face_offsets == before.face_offsets && after->face_material == before.face_material);
  CHECK(after && after->uvs.size() == before.uvs.size());
  if (after && after->uvs.size() == before.uvs.size())
    for (size_t i = 0; i < before.uvs.size(); ++i) CHECK(length(after->uvs[i] - before.uvs[i]) < 1e-6f);
  CHECK(editable->mesh_renderer()->materials == materials);
  CHECK(editable->mesh_renderer()->generate_lightmap_uvs == lighting);
  if (after) {
    const auto current = lightmap_uvs(*after, true, 256, 2);
    CHECK(current.size() == uv2.size());
    if (current.size() == uv2.size())
      for (size_t i = 0; i < uv2.size(); ++i) CHECK(length(current[i] - uv2[i]) < 1e-6f);
  }
  CHECK(length(editable->world_matrix().point({1, 2, 3}) - transform.point({1, 2, 3})) < 1e-5f);
  CHECK(other->evaluated_mesh()->face_count() == other_faces);
  CHECK(ed.scene().find(opening)->get<BlockoutPiece>()->width == .9f);
  Scene restored;
  CHECK(load_scene_text(save_scene_text(ed.scene()), restored, error));
  auto *copy = restored.find(opening);
  CHECK(copy && copy->get<BlockoutPiece>() && copy->get<BlockoutPiece>()->opening == 1);
}

}  // namespace

void run_decal_architecture_tests() {
  test("1645 An incompatible partition still occludes UV projection and fallback requires approval", mixed_policy_test);
  test("1645 Mirrored thin partitions honor first hit, depth, backfaces, exclusion and hidden faces", partition_test);
  test("1645 Splitting and moving a partition changes exposed area and undo restores it", split_wall_test);
  test("1645 A curved facade and cut doorway share a sign without painting the hidden wall", curved_wall_test);
  test("1645 A sign spans a real doorway and window through resize, save, deletion and undo", doorway_test);
  test("1645 Joined and converted architecture keeps its handles, materials and geometry after decal edits",
       joined_architecture_test);
}
