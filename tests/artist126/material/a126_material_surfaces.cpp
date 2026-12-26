// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_surfaces.h"

#ifndef BL_MATERIAL_FOCUSED
#include "../../../src/scene/blockout_object.h"
#endif

namespace {

using bl::artist126::material::valid_blockout_surface;

Mesh seamed_surface() {
  Mesh mesh;
  mesh.positions = {{0, 0, 0}, {2, 0, 0}, {0, 0, 2}, {0, 2, 0}};
  mesh.face_offsets = {0, 3, 6};
  mesh.corner_verts = {0, 2, 1, 0, 1, 3};
  mesh.face_material = {0, 1};
  mesh.uvs = {{0, 0}, {0, -1}, {-1, 0}, {0.25f, 0.5f}, {1.25f, 0.5f}, {0.25f, 1.5f}};
  return mesh;
}

#ifndef BL_MATERIAL_FOCUSED

std::string surface_asset(const char *file, const Vec3 &colour) {
  const std::string path = std::string("Assets/Materials/A126Surface/") + file + ".mat";
  // Editor frames sync material names to filenames. Keep this a surface test across the dialog frames.
  const auto asset = create_material_asset(*make_material(file, colour), path);
  CHECK(asset && asset->asset_path == path && asset->name == file);
  return path;
}

std::string bound_surface(const Mesh &mesh, const MeshRenderer &renderer, size_t face) {
  const auto &material = renderer.material(mesh.face_material[face]);
  return material ? material->asset_path : std::string{};
}

bool same_uv(Vec2 a, Vec2 b) {
  return a.x == b.x && a.y == b.y;
}

void test_room_round_trip() {
  Editor editor;
  editor.init_headless(1500, 1000);
  editor.record_buttons_for_test(true);
  editor.scene().clear();
  editor.clear_selection_for_test();
  auto *object = editor.scene().create("Surface Route");
  const uint64_t object_id = object->id;
  auto *blockout = object->add<Blockout>();
  auto *room = editor.scene().create("Room", object);
  auto *piece = editor.scene().create("Piece", object);
  auto *room_settings = room->add<BlockoutPiece>();
  auto *piece_settings = piece->add<BlockoutPiece>();
  room->set_local_position({0, 1.5f, 0});
  piece->set_local_position({7, 1, 0});
  room_settings->room = true;
  room_settings->size = {4, 3, 4};
  room_settings->wall = room_settings->floor = room_settings->ceiling = 0.25f;
  piece_settings->size = {2, 2, 2};

  const auto parent_paint = surface_asset("Parent", {1, 0, 0});
  const auto room_paint = surface_asset("Room", {0, 1, 0});
  const auto piece_paint = surface_asset("Piece", {0, 0, 1});
  const auto face_paint = surface_asset("Face", {1, 1, 0});
  blockout->material[kClassFloor] = parent_paint;
  blockout->class_scale[kClassFloor] = 2;
  room_settings->material[kClassWalls] = room_paint;
  room_settings->class_scale[kClassWalls] = 4;
  room_settings->texture_offset_u = 0.25f;
  room_settings->texture_offset_v = -0.5f;
  const uint32_t override_side = 0;
  room_settings->face_surfaces.push_back({override_side, face_paint, 8});
  piece_settings->material[kClassSolid] = piece_paint;
  piece_settings->texture_scale = 3;
  editor.command("blockout wait");

  const auto *filter = object->get<MeshFilter>();
  const auto *renderer = object->get<MeshRenderer>();
  CHECK(filter && valid_blockout_surface(filter->mesh.get(), renderer));
  if (!filter || !valid_blockout_surface(filter->mesh.get(), renderer)) return;
  const Mesh live = *filter->mesh;
  const auto &origins = blockout->state.faces;
  CHECK(origins.piece.size() == live.face_count() && origins.side.size() == live.face_count());
  if (origins.piece.size() != live.face_count() || origins.side.size() != live.face_count()) return;

  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(*object, pieces, settings, &notes);
  Mesh reference = live;
  const auto slots = blockout_finish_mesh(reference, origins, pieces, notes.surface);
  CHECK(reference.face_material == live.face_material);
  CHECK(reference.uvs.size() == live.uvs.size());
  CHECK(std::equal(reference.uvs.begin(), reference.uvs.end(), live.uvs.begin(), live.uvs.end(), same_uv));

  std::set<std::string> bindings_seen;
  std::vector<std::string> live_bindings;
  std::map<uint32_t, Vec2> first_uv;
  bool seam = false;
  for (size_t face = 0; face < live.face_count(); ++face) {
    const auto got = bound_surface(live, *renderer, face);
    live_bindings.push_back(got);
    bindings_seen.insert(got);
    const size_t slot = static_cast<size_t>(reference.face_material[face]);
    CHECK(slot < slots.size() && got == slots[slot]);
    const Vec3 n = live.face_normal(face);
    const bool room_face = origins.piece[face] == room->id;
    const bool inside = room_face && origins.side[face] < blockout::kSideShell;
    const uint32_t side = origins.side[face];
    const bool overridden = inside && side == override_side;
    std::string expected;
    if (overridden) expected = face_paint;
    else if (inside && side == 2) expected = parent_paint;
    else if (inside && side != 3) expected = room_paint;
    else if (origins.piece[face] == piece->id) expected = piece_paint;
    CHECK(got == expected);

    const float scale = overridden ? 8 : got == parent_paint ? 2 : got == room_paint ? 4 : got == piece_paint ? 3 : 1;
    for (uint32_t c = live.face_offsets[face]; c < live.face_offsets[face + 1]; ++c) {
      const uint32_t vertex = live.corner_verts[c];
      const Vec3 p = live.positions[vertex];
      const Vec2 uv = live.uvs[c];
      const auto [first, added] = first_uv.emplace(vertex, uv);
      if (!added && !same_uv(first->second, uv)) seam = true;
      if (std::fabs(n.y) > 0.99f) {
        CHECK_NEAR(uv.x, -p.x / scale + (room_face ? 0.25f : 0.0f), 1e-5f);
        CHECK_NEAR(uv.y, -n.y * p.z / scale - (room_face ? 0.5f : 0.0f), 1e-5f);
      } else if (std::fabs(n.y) < 0.01f) {
        CHECK_NEAR(uv.x, (n.z * p.x - n.x * p.z) / scale + (room_face ? 0.25f : 0.0f), 1e-5f);
        CHECK_NEAR(uv.y, p.y / scale - (room_face ? 0.5f : 0.0f), 1e-5f);
      }
    }
  }
  CHECK(seam);
  for (const auto &path : {parent_paint, room_paint, piece_paint, face_paint}) CHECK(bindings_seen.count(path) == 1);

  auto match_live_surface = [&](bool baked) {
    const auto *current = editor.scene().find(object_id);
    CHECK(current && (baked ? current->get<BlockoutBaked>() != nullptr : current->get<Blockout>() != nullptr));
    if (!current) return;
    const auto *current_filter = current->get<MeshFilter>();
    const auto *current_renderer = current->get<MeshRenderer>();
    if (!current_filter || !valid_blockout_surface(current_filter->mesh.get(), current_renderer)) {
      CHECK(false);
      return;
    }
    const Mesh &mesh = *current_filter->mesh;
    CHECK(mesh.face_offsets == live.face_offsets);
    CHECK(mesh.corner_verts == live.corner_verts);
    CHECK(mesh.face_material == live.face_material);
    CHECK(std::equal(mesh.uvs.begin(), mesh.uvs.end(), live.uvs.begin(), live.uvs.end(), same_uv));
    CHECK(mesh.face_count() == live_bindings.size());
    for (size_t face = 0; face < std::min(mesh.face_count(), live_bindings.size()); ++face)
      CHECK(bound_surface(mesh, *current_renderer, face) == live_bindings[face]);
  };

  editor.select_for_test(object_id, false);
  editor.command("blockout bake");
  match_live_surface(true);
  auto *baked_object = editor.scene().find(object_id);
  auto *baked_filter = baked_object ? baked_object->get<MeshFilter>() : nullptr;
  CHECK(baked_filter && baked_filter->mesh && !baked_filter->mesh->uvs.empty());
  if (!baked_filter || !baked_filter->mesh || baked_filter->mesh->uvs.empty()) return;
  Mesh &edited = *mesh_make_mutable(baked_filter->mesh);
  edited.uvs.front().x += 0.375f;
  edited.touch();
  const Vec2 kept_uv = edited.uvs.front();
  CHECK(editor.blockout_baked_edited_for_test(*baked_object));

  editor.select_for_test(object_id, false);
  editor.command("blockout unbake");
  for (int i = 0; i < 3; ++i) editor.step_frame_headless();
  Recti cancel;
  CHECK(editor.unbake_dialog_open_for_test());
  if (editor.button_rect_for_test("unbake:Cancel", cancel)) {
    platform::Event pointer{};
    pointer.x = cancel.x + cancel.w / 2;
    pointer.y = cancel.y + cancel.h / 2;
    for (auto type : {platform::EventType::MouseMove, platform::EventType::MouseDown,
                      platform::EventType::MouseUp}) {
      pointer.type = type;
      editor.step_frame_headless({pointer});
    }
    editor.step_frame_headless();
    CHECK(!editor.unbake_dialog_open_for_test());
    const auto *kept = editor.scene().find(object_id);
    const auto *kept_filter = kept ? kept->get<MeshFilter>() : nullptr;
    CHECK(kept && kept->get<BlockoutBaked>());
    CHECK(kept_filter && kept_filter->mesh && !kept_filter->mesh->uvs.empty() &&
          same_uv(kept_filter->mesh->uvs.front(), kept_uv));
  } else {
    CHECK(false);
    return;
  }

  editor.select_for_test(object_id, false);
  editor.command("blockout unbake force");
  editor.command("blockout wait");
  match_live_surface(false);
}

#endif

}  // namespace

void test_a126_material_surfaces() {
  test("Blockout surface validation preserves seams and rejects incomplete generated attributes", [] {
    const Mesh live = seamed_surface();
    CHECK(valid_blockout_surface(live, 2));
    CHECK(live.corner_verts[0] == live.corner_verts[3] && live.uvs[0].x != live.uvs[3].x);
    CHECK(!valid_blockout_surface(live, 1));
    CHECK(!valid_blockout_surface(nullptr, nullptr));

    Mesh candidate = live;
    candidate.uvs[0].x = kNaN;
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate = live;
    candidate.uvs.pop_back();
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate = live;
    // Inject the actual serialized +Inf bits even when fast math forbids infinity literals.
    const uint32_t infinity_bits = 0x7f800000u;
    std::memcpy(&candidate.uvs.back().y, &infinity_bits, sizeof(infinity_bits));
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate = live;
    candidate.face_offsets[1] = 2;
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate = live;
    candidate.face_material[1] = -1;
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate.face_material.pop_back();
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate.face_material.clear();
    CHECK(valid_blockout_surface(candidate, 0));
    candidate.face_offsets[1] = 7;
    CHECK(!valid_blockout_surface(candidate, 0));
    candidate = live;
    candidate.corner_verts[0] = 99;
    CHECK(!valid_blockout_surface(candidate, 2));
    candidate.face_offsets.clear();
    CHECK(!valid_blockout_surface(candidate, 2));
    CHECK(valid_blockout_surface(live, 2));
  });

#ifndef BL_MATERIAL_FOCUSED
  test("Blockout parent, room, piece and face surfaces survive Bake and Unbake", test_room_round_trip);
#endif
}
