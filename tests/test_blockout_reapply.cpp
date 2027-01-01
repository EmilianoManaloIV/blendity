// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include <algorithm>
#include "../src/scene/blockout_object.h"
#include "../src/scene/blockout_pair.h"
#include "../src/scene/blockout_reapply.h"
#include "../src/scene/blockout_protection.h"

namespace {

using blockout_reapply::Result;

struct WindowRoom {
  Scene scene;
  GameObject *source = scene.create("Room");
  Blockout *block = source->add<Blockout>();
  MeshFilter *generated = source->add<MeshFilter>();
  GameObject *editable = nullptr;
  blockout_reapply::Session session;

  // Grow only the back wall. The opening and its reveals stay on the front.
  bool land(float depth, uint64_t window = 2) {
    blockout::Piece room, cut;
    room.id = 1;
    room.room = true;
    room.wall = room.floor = room.ceiling = 0.25f;
    room.size = {4, 3, depth};
    room.to_blockout = Mat4::translate({0, 0, 2 - depth / 2});
    cut.id = window;
    cut.op = blockout::Op::Subtract;
    cut.size = {1, 1, 1};
    cut.to_blockout = Mat4::translate({0, 0, 2});
    blockout::Settings settings;
    settings.path = blockout::Path::Field;
    settings.cell = 0.0625f;
    auto &s = block->state;
    auto m = std::make_shared<Mesh>();
    if (!blockout::build({room, cut}, settings, *m, &s.faces)) return false;
    generated->mesh = m;
    s.hash_valid = true;
    s.faces_hash = ++s.hash;
    s.faces_mesh = m.get();
    s.faces_version = m->version;
    return true;
  }

  MeshPtr &mesh() { return editable->mesh_filter()->mesh; }

  bool bevel() {
    source->add<MeshRenderer>();
    if (!land(4)) return false;
    editable = blockout_pair::convert(scene, *source);
    if (!editable || !session.capture(scene, *source)) return false;
    Mesh &m = *mesh_make_mutable(mesh());
    std::vector<uint8_t> verts(m.vert_count()), faces;
    for (size_t i = 0; i < m.vert_count(); ++i) {
      Vec3 p = m.positions[i];
      if (std::abs(p.z - 2) < 0.001f && std::abs(std::abs(p.x) - 0.5f) < 0.001f &&
          std::abs(std::abs(p.y) - 0.5f) < 0.001f) verts[i] = 1;
    }
    if (std::count(verts.begin(), verts.end(), 1) != 4) return false;
    if (!meshops::bevel_edges(m, verts, faces, 0.04f, 1)) return false;
    m.face_material.resize(m.face_count());
    m.face_material.back() = 3;
    m.touch();
    return m.face_count() > generated->mesh->face_count();
  }
};

bool ready(WindowRoom &room) {
  const bool ok = room.bevel();
  CHECK(ok);
  return ok;
}

}  // namespace

void tests_blockout_reapply() {
  test("1565: identical reopened conversion keeps the cut, modifier, paint and mesh instance without replacement", [] {
    WindowRoom room;
    room.source->add<MeshRenderer>();
    CHECK(room.land(4));
    room.editable = blockout_pair::convert(room.scene, *room.source);
    CHECK(room.editable);
    if (!room.editable) return;
    auto *modifier = room.editable->add<SmoothNormalsModifier>();
    auto paint = std::make_shared<Material>();
    room.editable->mesh_renderer()->materials = {paint};
    const auto original = room.mesh();
    const auto version = original->version;
    CHECK(room.land(4));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Applied);
    CHECK(!room.session.candidate() && room.session.reason().empty());
    CHECK(room.mesh() == original && original->version == version);
    CHECK(room.editable->get<SmoothNormalsModifier>() == modifier);
    CHECK(room.editable->mesh_renderer()->materials.front() == paint);
    CHECK(room.land(5));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Applied);
  });
  test("1565: missing conversion history still protects manual sync, locked boundaries and edited cages", [] {
    WindowRoom room;
    room.source->add<MeshRenderer>();
    CHECK(room.land(4));
    room.editable = blockout_pair::convert(room.scene, *room.source);
    CHECK(room.editable);
    if (!room.editable) return;
    auto &policy = seam::settings(*room.editable);
    auto review = [&]() {
      blockout_reapply::Session fresh;
      const auto prior = room.mesh();
      CHECK(fresh.refresh(room.scene, *room.source) == Result::Conflict);
      CHECK(fresh.candidate() && room.mesh() == prior);
    };
    policy.mode = seam::Manual;
    review();
    policy.mode = seam::Smart;
    policy.locks = "invalid";
    review();
    policy.locks.clear();
    room.mesh()->uvs.push_back({.25f, .5f});
    review();
    room.mesh()->uvs.pop_back();
    room.mesh()->positions.front().x += .01f;
    review();
  });
  test("Blockout resize keeps a manually beveled window frame through repeated room edits", [] {
    WindowRoom room;
    if (!ready(room)) return;
    auto &artist = *room.mesh();
    artist.uvs.assign(artist.corner_verts.size(), Vec2{0.25f, 0.75f});
    artist.uvs.front().x = 0.125f;
    artist.touch();
    const MeshPtr original = room.mesh();
    for (float depth : {5.0f, 6.0f}) {
      CHECK(room.land(depth));
      CHECK(room.session.refresh(room.scene, *room.editable) == Result::Applied);
      CHECK(!room.session.candidate());
      const Mesh &m = *room.mesh();
      CHECK(m.corner_verts == original->corner_verts && m.face_offsets == original->face_offsets);
      CHECK(m.face_material == original->face_material);
      CHECK(m.uvs.size() == original->uvs.size());
      for (size_t i = 0; i < std::min(m.uvs.size(), original->uvs.size()); ++i)
        CHECK(m.uvs[i].x == original->uvs[i].x && m.uvs[i].y == original->uvs[i].y);
      CHECK(m.vert_count() == original->vert_count());
      if (m.vert_count() != original->vert_count()) return;
      size_t moved = 0;
      for (size_t i = 0; i < m.vert_count(); ++i) {
        Vec3 expected = original->positions[i];
        if (expected.z < -1.9f) expected.z -= depth - 4, ++moved;
        CHECK(length(m.positions[i] - expected) < 0.0001f);
      }
      CHECK(moved > 0);
    }
  });
  test("Blockout changed window identity previews a replacement and Cancel keeps the bevel and baseline", [] {
    WindowRoom room;
    if (!ready(room)) return;
    const auto old = room.mesh();
    CHECK(room.land(5, 9));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(room.session.candidate() == room.generated->mesh.get() && !room.session.reason().empty());
    CHECK(room.mesh() == old);
    room.session.cancel();
    CHECK(!room.session.candidate() && room.session.reason().empty());
    CHECK(!room.session.approve(room.scene, *room.source) && room.mesh() == old);
    CHECK(room.land(5));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Applied);
    CHECK(room.mesh()->face_material == old->face_material);
  });
  test("Blockout missing origins require review and only the current preview can replace edits", [] {
    WindowRoom room;
    if (!ready(room)) return;
    CHECK(room.land(5));
    room.block->state.faces.side.clear();
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    // A vertex-only edit can leave topology and mesh identity unchanged.
    ++room.mesh()->deform_version;
    CHECK(!room.session.approve(room.scene, *room.source));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    mesh_make_mutable(room.mesh())->touch();
    const auto edited = room.mesh();
    CHECK(!room.session.approve(room.scene, *room.editable) && room.mesh() == edited);
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(room.land(6, 3));
    CHECK(!room.session.approve(room.scene, *room.source) && room.mesh() == edited);
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(room.session.approve(room.scene, *room.editable));
    CHECK(room.mesh() != edited && room.mesh() != room.generated->mesh);
    CHECK(room.mesh()->face_count() == room.generated->mesh->face_count());
    CHECK(!room.session.approve(room.scene, *room.source));
  });
  test("Blockout resize rejects ambiguous sides and reversed generated loops without losing edits", [] {
    WindowRoom room;
    if (!ready(room)) return;
    const auto artist = room.mesh();
    auto &state = room.block->state;
    CHECK(room.land(5));
    if (state.faces.side.empty()) return;
    state.faces.side.front() = blockout::kSideBlend;
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    room.session.cancel();
    CHECK(room.mesh() == artist);
    CHECK(room.land(5));
    auto &mesh = *room.generated->mesh;
    if (!mesh.face_count()) return;
    std::reverse(mesh.corner_verts.begin(), mesh.corner_verts.begin() + mesh.face_offsets[1]);
    mesh.touch();
    state.faces_version = mesh.version;
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(room.mesh() == artist);
  });
  test("Blockout resize refuses an unrelated mesh even when generated faces still match", [] {
    WindowRoom room;
    if (!ready(room)) return;
    const auto replacement = primitives::cube();
    room.mesh() = replacement;
    CHECK(room.land(5));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(room.mesh() == replacement);
  });
  test("Blockout absent conversion history and stale face tables never silently rebuild", [] {
    WindowRoom room;
    if (!ready(room)) return;
    const auto old = room.mesh();
    blockout_reapply::Session session;
    CHECK(session.refresh(room.scene, *room.source) == Result::Conflict);
    room.generated->mesh->touch();
    CHECK(session.refresh(room.scene, *room.source) == Result::Unavailable);
    CHECK(!session.candidate() && room.mesh() == old);
  });
  test("Blockout missing mesh piece leaves a nonempty result unavailable for conversion or replacement", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("blockout new");
    ed.command("blockout wait");
    auto *piece = ed.selected_object();
    auto *source = piece ? blockout_of_piece(*piece) : nullptr;
    CHECK(source);
    if (!source) return;
    auto *missing = ed.scene().create("Missing operand", source);
    auto *operand = missing->add<BlockoutPiece>();
    operand->shape = (int)blockout::Shape::Mesh;
    operand->mesh_object = "Deleted mesh 1509";
    ed.command("blockout wait");
    auto &s = source->get<Blockout>()->state;
    CHECK(s.status.refusal.empty() && !s.status.skipped.empty() && s.status.faces > 0);
    CHECK(!blockout_pair::convert(ed.scene(), *source));
    CHECK(source->active && !source->blockout_peer);
    missing->active = false;
    ed.command("blockout wait");
    auto *editable = blockout_pair::convert(ed.scene(), *source);
    CHECK(editable);
    if (!editable) return;
    const auto old = editable->mesh_filter()->mesh;
    missing->active = true;
    ed.command("blockout wait");
    CHECK(!s.status.skipped.empty() && s.status.faces > 0);
    CHECK(s.reapply.refresh(ed.scene(), *source) == Result::Unavailable);
    CHECK(!s.reapply.candidate() && !s.reapply.approve(ed.scene(), *source));
    CHECK(editable->mesh_filter()->mesh == old);
  });
  test("Blockout approved rebuild preserves the artist paint and adds new piece paint through reload and undo", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("blockout new");
    ed.command("blockout wait");
    ed.command("blockout convert");
    ed.step_frame_headless();
    auto *editable = ed.selected_object();
    auto *source = editable ? blockout_pair::resolve(ed.scene(), *editable).source : nullptr;
    CHECK(source);
    if (!source) return;
    const uint64_t id = editable->id;
    const size_t old_count = editable->mesh_filter()->mesh->face_count();
    const std::string path = "Assets/Materials/B3NewPiece.mat";
    // The editor renames a material file to its display name at frame end.
    // Keep this preview stable: a rename also changes the piece snapshot.
    CHECK(create_material_asset(*make_material("B3NewPiece", {0, 0, 1}), path) != nullptr);
    editable->mesh_renderer()->materials = {make_material("Artist", {1, 0, 0})};
    auto *extra = ed.scene().create("Blue addition", source);
    extra->set_local_position({10, 0, 0});
    extra->add<BlockoutPiece>()->material[kClassSolid] = path;
    ed.commit_change("Paint and add a separate piece");
    ed.command("blockout wait");
    ed.step_frame_headless();
    auto &review = source->get<Blockout>()->state.reapply;
    CHECK(source->get<Blockout>()->state.reapply.candidate());
    CHECK(extra->get<BlockoutPiece>()->material[kClassSolid] == path);
    CHECK(blockout_pair::complete_surface(*source));
    const auto before = editable->mesh_filter()->mesh;
    const auto shown = source->mesh_filter()->mesh;
    CHECK(review.candidate() == shown.get() && shown && shown->face_count() > old_count);
    ed.command("blockout show rebuild approve");
    CHECK(!review.candidate() && editable->mesh_filter()->mesh != before);
    ed.step_frame_headless();
    ed.step_frame_headless();
    auto check_paint = [&](const Scene &scene) {
      auto *obj = scene.find(id);
      CHECK(obj && obj->mesh_filter() && obj->mesh_filter()->mesh && obj->mesh_renderer());
      if (!obj || !obj->mesh_filter() || !obj->mesh_filter()->mesh || !obj->mesh_renderer()) return;
      const Mesh &m = *obj->mesh_filter()->mesh;
      auto &slots = obj->mesh_renderer()->materials;
      CHECK(m.face_count() > old_count && m.face_material.size() == m.face_count());
      size_t blue = 0, red = 0;
      for (size_t f = 0; f < m.face_material.size() && f < m.face_count(); ++f) {
        const size_t slot = (size_t)m.face_material[f];
        CHECK(slot < slots.size() && slots[slot]);
        if (slot >= slots.size() || !slots[slot]) continue;
        const bool added = m.face_center(f).x > 5;
        CHECK(added ? slots[slot]->base_color.z > 0.99f : slots[slot]->base_color.x > 0.99f);
        if (added) ++blue;
        else ++red;
      }
      CHECK(blue && red);
    };
    check_paint(ed.scene());
    Scene opened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene(), true), opened, error));
    check_paint(opened);
    ed.command("undo");
    ed.step_frame_headless();
    auto *restored = ed.scene().find(id);
    CHECK(restored && restored->mesh_filter()->mesh->face_count() == old_count);
    CHECK(restored && restored->mesh_renderer()->materials.size() == 1);
  });
  test("Blockout approval keeps the artist mesh when a piece moves after preview", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("blockout new");
    ed.command("blockout wait");
    ed.command("blockout convert");
    ed.step_frame_headless();
    auto *editable = ed.selected_object();
    auto *source = editable ? blockout_pair::resolve(ed.scene(), *editable).source : nullptr;
    CHECK(source);
    if (!source) return;
    auto *extra = ed.scene().create("Moving addition", source);
    extra->add<BlockoutPiece>();
    extra->set_local_position({10, 0, 0});
    ed.command("blockout wait");
    auto &review = source->get<Blockout>()->state.reapply;
    const auto shown = source->mesh_filter()->mesh;
    const auto artist = editable->mesh_filter()->mesh;
    CHECK(shown && review.candidate() == shown.get());
    // Approval settles outstanding edits. A replacement that landed in that
    // wait needs its own confirmation, even when only the position changed.
    extra->set_local_position({12, 0, 0});
    ed.command("blockout show rebuild approve");
    CHECK(editable->mesh_filter()->mesh == artist);
    CHECK(review.candidate() && review.candidate() != shown.get());
    CHECK(review.candidate() == source->mesh_filter()->mesh.get());
    ed.command("blockout show rebuild approve");
    CHECK(!review.candidate() && editable->mesh_filter()->mesh != artist);
  });
  test("Blockout rebuilt face slots follow the source material when the artist table has extra paint", [] {
    WindowRoom room;
    if (!ready(room)) return;
    const auto red = make_material("Override", {1, 0, 0});
    const auto spare = make_material("Extra", {0, 1, 0});
    const auto blue = make_material("Added", {0, 0, 1});
    auto &artist = room.editable->mesh_renderer()->materials;
    artist = {red, spare};
    CHECK(room.land(5, 9));
    room.source->mesh_renderer()->materials = {blue, nullptr};
    auto &faces = room.generated->mesh->face_material;
    faces.assign(room.generated->mesh->face_count(), 1);
    faces.front() = 0;
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(room.session.approve(room.scene, *room.source));
    CHECK(artist.size() == 3 && artist[0] == red && artist[1] == spare && artist[2] == blue);
    const auto &mapped = room.mesh()->face_material;
    CHECK(mapped.size() > 1 && mapped.front() == 2 && mapped.back() == 0);
    CHECK(faces.front() == 0 && faces.back() == 1);
    CHECK(room.land(6, 12));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    artist.front() = spare;
    const auto previous = room.mesh();
    CHECK(!room.session.approve(room.scene, *room.source) && room.mesh() == previous);
  });
  test("Blockout approval refuses unresolved slots and partial landings after preview", [] {
    WindowRoom room;
    if (!ready(room)) return;
    const auto old = room.mesh();
    CHECK(room.land(5, 9));
    room.generated->mesh->face_material.assign(room.generated->mesh->face_count(), 7);
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    CHECK(!room.session.approve(room.scene, *room.source));
    CHECK(room.mesh() == old && room.editable->mesh_renderer()->materials.empty());
    CHECK(room.land(6, 9));
    CHECK(room.session.refresh(room.scene, *room.source) == Result::Conflict);
    room.block->state.status.skipped.emplace_back(8, "missing");
    CHECK(!room.session.approve(room.scene, *room.source));
    CHECK(!room.session.candidate() && room.mesh() == old);
  });
}
