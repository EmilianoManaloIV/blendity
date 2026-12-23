// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/blockout_object.h"
#include "../../src/scene/vg124/sources.h"

void run_vg124_1027_tests() {
  using namespace bl::vg124;
  test("volume sources: selecting the folder and room twice keeps one air box and its openings", [] {
    Scene scene;
    auto *folder = scene.create("Building");
    folder->set_local_position({10, 0, 0});
    auto *owner = scene.create("Lobby", folder);
    auto *live = owner->add<Blockout>();
    auto *room = scene.create("Room", owner);
    room->set_local_position({2, 2, 2});
    auto *air = room->add<BlockoutPiece>();
    air->room = true;
    air->size = {4, 4, 4};
    auto *door = scene.create("Entrance", owner)->add<BlockoutPiece>();
    door->opening = 1;
    auto *window = scene.create("Window", owner)->add<BlockoutPiece>();
    window->opening = 2;
    window->sill = 1;
    window->head = 2;
    scene.create("Column", owner)->add<BlockoutPiece>();
    scene.create("Ignored", owner)->add<BlockoutPiece>()->enabled = false;
    const auto snapshot = capture_sources(scene, {room->id, folder->id, owner->id, room->id});
    CHECK(snapshot && snapshot.pieces.size() == 4 && snapshot.meshes.empty());
    if (snapshot.pieces.size() != 4) return;
    const auto &first = snapshot.pieces.front();
    CHECK(first.owner == owner->id && first.source == room->id);
    CHECK((first.path == std::vector<Id>{folder->id, owner->id, room->id}));
    CHECK(first.piece.room && first.piece.size.x == 4);
    CHECK((first.world * first.piece.to_blockout).translation().x == 12);
    CHECK(snapshot.pieces[1].opening == 1 && snapshot.pieces[1].piece.op == blockout::Op::Subtract);
    CHECK(snapshot.pieces[2].opening == 2 && snapshot.pieces[2].piece.to_blockout.translation().y == 1.5f);
    CHECK(!snapshot.pieces[3].piece.room && snapshot.pieces[3].piece.op == blockout::Op::Add);
    CHECK(sources_current(scene, snapshot));
    air->size.x = 6;
    CHECK(first.piece.size.x == 4 && !sources_current(scene, snapshot));
    auto *other = scene.create("Other room", owner)->add<BlockoutPiece>();
    other->room = true;
    door->open_amount = 0.5f;
    const auto direct = capture_sources(scene, {room->id});
    CHECK(direct && direct.pieces.size() == 4 && direct.pieces.front().owner == owner->id);
    CHECK(direct.pieces.size() > 1 && direct.pieces[1].door_open == 0.5f);
    CHECK(sources_current(scene, direct));
    door->open_amount = 1;
    CHECK(!sources_current(scene, direct));
    other->walls = 1;
    CHECK(!capture_sources(scene, {room->id}));
    CHECK(capture_sources(scene, {owner->id}).pieces.size() == 5);
    live->enabled = false;
    CHECK(!capture_sources(scene, {room->id}));
    live->enabled = true;
    folder->active = false;
    CHECK(!capture_sources(scene, {owner->id}));
  });

  test("volume sources: a baked building keeps its own identity while construction stays hidden", [] {
    Scene scene;
    auto *building = create_primitive(scene, "Cube");
    auto *baked = building->add<BlockoutBaked>();
    auto *holder = scene.create("Renamed", building);
    baked->pieces_id = std::to_string(holder->id);
    holder->active = false;
    scene.create("Retained", holder)->add<BlockoutPiece>()->room = true;
    auto &mesh = building->mesh_filter()->mesh;
    const auto snapshot = capture_sources(scene, {building->id, holder->id});
    CHECK(snapshot && snapshot.meshes.size() == 1 && snapshot.pieces.empty());
    if (snapshot.meshes.size() != 1) return;
    const auto &item = snapshot.meshes.front();
    CHECK(item.baked && item.owner == building->id && !holder->active);
    CHECK(item.mesh && !item.mesh->positions.empty());
    if (!item.mesh || item.mesh->positions.empty()) return;
    const float x = item.mesh->positions.front().x;
    mesh_make_mutable(mesh);
    mesh->positions.front().x += 1;
    mesh->touch();
    CHECK(item.mesh->positions.front().x == x);
    CHECK(!sources_current(scene, snapshot));
    CHECK(!holder->active && !building->get<Blockout>());
  });

  test("volume sources: modifier changes, ancestor motion and deletion retire old previews", [] {
    Scene scene;
    auto *folder = scene.create("Floor");
    auto *cube = create_primitive(scene, "Cube", folder);
    auto *array = cube->add<ArrayModifier>();
    array->count = 2;
    const auto snapshot = capture_sources(scene, {cube->id, folder->id});
    CHECK(snapshot && snapshot.meshes.size() == 1 && sources_current(scene, snapshot));
    if (snapshot.meshes.size() != 1 || !snapshot.meshes.front().mesh) return;
    CHECK(snapshot.meshes.front().mesh->positions.size() == 2 * cube->mesh_filter()->mesh->positions.size());
    array->count = 3;
    CHECK(!sources_current(scene, snapshot));
    const auto moved = capture_sources(scene, {cube->id});
    CHECK(moved && sources_current(scene, moved));
    folder->set_local_position({0, 5, 0});
    CHECK(!sources_current(scene, moved));
    const auto last = capture_sources(scene, {cube->id});
    CHECK(last && sources_current(scene, last));
    scene.destroy(cube);
    CHECK(!sources_current(scene, last));
  });

  test("volume sources: invalid or cancelled selection never returns partial geometry", [] {
    Scene scene;
    auto *owner = scene.create("Rooms");
    owner->add<Blockout>();
    auto *room = scene.create("Room", owner)->add<BlockoutPiece>();
    room->room = true;
    CHECK(!capture_sources(scene, {}));
    const auto missing = capture_sources(scene, {owner->id, 0});
    CHECK(!missing && missing.pieces.empty() && !missing.error.empty());
    std::atomic<bool> cancel{true};
    CHECK(!capture_sources(scene, {owner->id}, &cancel));
    room->size.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!capture_sources(scene, {owner->id}));
    room->size.x = 1;
    room->shape = static_cast<int>(blockout::Shape::Cylinder);
    room->radius = std::numeric_limits<float>::quiet_NaN();
    CHECK(!capture_sources(scene, {owner->id}));
    CHECK(scene.objects().size() == 2 && room->enabled && room->room);
    room->radius = 1;
    auto *cube = create_primitive(scene, "Cube");
    auto *operand = scene.create("Obstruction", owner)->add<BlockoutPiece>();
    operand->shape = static_cast<int>(blockout::Shape::Mesh);
    operand->mesh_object = cube->name;
    const auto valid = capture_sources(scene, {owner->id});
    CHECK(valid && valid.pieces.size() == 2);
    auto &mesh = cube->mesh_filter()->mesh;
    mesh_make_mutable(mesh);
    mesh->positions.front().x = std::numeric_limits<float>::quiet_NaN();
    mesh->touch();
    const auto broken = capture_sources(scene, {owner->id});
    CHECK(!broken && broken.pieces.empty() && !sources_current(scene, valid));
  });
}
