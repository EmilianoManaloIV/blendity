// SPDX-License-Identifier: GPL-2.0-or-later
// 1544: the old operation that absorbs pieces and merges shared faces is now explicit (--merge).
// These tests cover that operation, including removal of the former owners. Editable joins use test_blockout_sections.
#include "../test_common.h"

#include "../../src/editor/vg124/remap.h"
#include "../../src/scene/blockout_object.h"

namespace {
using namespace bl::vg124;

Member member_at(MemberId id, const GameObject &owner, Shape shape = Shape::Box) {
  Member member;
  member.id = id;
  member.owner = owner.id;
  member.shape = shape;
  member.local = Mat4::translate({0.5f, -0.25f, 1.0f}) * Mat4::rotate(Quat::euler({22, -15, 37}));
  member.half_extents = {0.25f, 0.5f, 2.0f};
  member.label = "Room volume";
  member.provenance = "fixture:source";
  if (shape == Shape::Convex)
    member.vertices = {{0, 0, 0}, {1, 0, 0}, {0, 2, 0}, {0, 0, 3}};
  if (shape == Shape::TriggerPart) member.part = 47;
  return member;
}

Group group_with(GroupId id, std::vector<MemberId> members) {
  Group group;
  group.id = id;
  group.label = "Room " + std::to_string(id);
  group.members = std::move(members);
  return group;
}

void check_frame(const Mat4 &actual, const Mat4 &expected) {
  for (int i = 0; i < 16; ++i) CHECK_NEAR(actual.m[i], expected.m[i], 1e-4f);
}

void check_payload(const Member &actual, const Member &expected) {
  CHECK(actual.id == expected.id);
  CHECK(actual.label == expected.label);
  CHECK(actual.shape == expected.shape);
  CHECK(actual.enabled == expected.enabled);
  CHECK(actual.part == expected.part);
  CHECK(actual.source_revision == expected.source_revision);
  CHECK(length(actual.half_extents - expected.half_extents) == 0);
  CHECK(actual.vertices.size() == expected.vertices.size());
  for (size_t i = 0; i < std::min(actual.vertices.size(), expected.vertices.size()); ++i)
    CHECK(length(actual.vertices[i] - expected.vertices[i]) == 0);
}

const Member *check_owner(const Scene &scene, MemberId id, OwnerId owner) {
  const Member *member = find_member(scene.volume_groups, id);
  CHECK(member && member->owner == owner);
  return member;
}

void check_world(const Scene &scene, const Member &original, OwnerId owner, const Mat4 &world) {
  const Member *member = check_owner(scene, original.id, owner);
  const GameObject *object = scene.find(owner);
  CHECK(object != nullptr);
  if (!member || !object) return;
  check_payload(*member, original);
  check_frame(object->world_matrix() * member->local, world);
}

size_t log_position() {
  std::vector<LogEntry> entries;
  return Log::fetch((size_t)1 << 40, entries);
}

bool needs_repair(size_t since, MemberId id) {
  std::vector<LogEntry> entries;
  Log::fetch(since, entries);
  const auto member = std::to_string(id);
  return std::any_of(entries.begin(), entries.end(), [&](const LogEntry &entry) {
    return entry.level == LogLevel::Warning && entry.text.find("repair") != std::string::npos &&
           entry.text.find(member) != std::string::npos;
  });
}

GameObject *blockout_box(Scene &scene, const std::string &name, GameObject *parent = nullptr) {
  GameObject *root = scene.create(name, parent);
  root->add<Blockout>();
  root->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
  root->add<MeshRenderer>();
  scene.create(name + "Piece", root)->add<BlockoutPiece>()->size = {2, 2, 2};
  return root;
}

void rebuild(Editor &editor) {
  editor.command("blockout rebuild");
  editor.command("blockout wait");
}
} // namespace

void run_vg124_1033_tests() {
  test("Volume Groups: a mirrored Blockout keeps room volumes through Bake, Unbake and rebake", [] {
    Editor editor;
    editor.init_headless(800, 600);
    Scene &scene = editor.scene();
    GameObject *parent = scene.create("VolumeParent");
    parent->set_local_position({2, 3, 4});
    parent->set_local_rotation(Quat::euler({10, 35, -20}));
    parent->set_local_scale({-2, 1.5f, 0.75f});
    GameObject *root = blockout_box(scene, "VolumeBlockout", parent);
    root->set_local_rotation(Quat::euler({-13, 20, 10}));
    GameObject *piece = root->children.front();
    piece->set_local_position({1, -0.3f, 2});
    piece->set_local_rotation(Quat::euler({0, 25, 0}));

    const Member box = member_at(101, *piece);
    Member convex = member_at(102, *piece, Shape::Convex);
    convex.enabled = false;
    const Member native = member_at(103, *root);
    const Mat4 box_world = piece->world_matrix() * box.local;
    const Mat4 convex_world = piece->world_matrix() * convex.local;
    const Mat4 native_world = root->world_matrix() * native.local;
    const Group first = group_with(21, {103, 101, 102});
    Group second = group_with(22, {102, 101});
    second.enabled = false;
    scene.volume_groups = {{box, convex, native}, {first, second}, 9};
    editor.select_for_test(root->id, false);
    rebuild(editor);
    editor.mark_changed_for_test("Volume fixture");

    editor.command("blockout bake");
    CHECK(root->get<BlockoutBaked>() != nullptr);
    if (!root->get<BlockoutBaked>()) return;
    const GameObject *holder = blockout_pieces_holder(*root);
    CHECK(holder && !holder->active && piece->parent == holder);
    check_world(scene, box, root->id, box_world);
    check_world(scene, convex, root->id, convex_world);
    check_world(scene, native, root->id, native_world);

    editor.command("blockout unbake");
    CHECK(root->get<Blockout>() && !root->get<BlockoutBaked>() && piece->parent == root);
    check_world(scene, box, piece->id, box_world);
    check_world(scene, convex, piece->id, convex_world);
    const Member *restored = find_member(scene.volume_groups, box.id);
    CHECK(restored && restored->provenance == box.provenance);
    const Member *native_member = find_member(scene.volume_groups, native.id);
    CHECK(native_member && native_member->owner == root->id && native_member->provenance == native.provenance);

    editor.command("blockout bake");
    CHECK(root->get<BlockoutBaked>() != nullptr);
    check_world(scene, box, root->id, box_world);
    check_world(scene, convex, root->id, convex_world);
    CHECK(scene.volume_groups.groups.size() == 2);
    const Group *group_first = find_group(scene.volume_groups, first.id);
    const Group *group_second = find_group(scene.volume_groups, second.id);
    CHECK(group_first && group_first->members == first.members && group_first->enabled);
    CHECK(group_second && group_second->members == second.members && !group_second->enabled);

    const auto copies = scene.duplicate_many({root});
    CHECK(copies.size() == 1);
    if (copies.size() != 1) return;
    GameObject *copy = copies.front();
    const GameObject *copy_holder = blockout_pieces_holder(*copy);
    CHECK(copy_holder && copy_holder != blockout_pieces_holder(*root) && copy_holder->children.size() == 1);
    if (!copy_holder || copy_holder->children.size() != 1) return;
    const OwnerId copied_piece = copy_holder->children.front()->id;
    CHECK(copied_piece != piece->id);
    auto cloned = std::find_if(scene.volume_groups.members.begin(), scene.volume_groups.members.end(),
                               [&](const Member &member) { return member.owner == copy->id && member.shape == Shape::Convex; });
    CHECK(cloned != scene.volume_groups.members.end());
    if (cloned == scene.volume_groups.members.end()) return;
    const Member cloned_before = *cloned;
    CHECK(cloned_before.id != convex.id);

    editor.select_for_test(copy->id, false);
    editor.command("blockout unbake");
    CHECK(copy->get<Blockout>() && !copy->get<BlockoutBaked>());
    check_world(scene, cloned_before, copied_piece, convex_world);
    const Member *copied = find_member(scene.volume_groups, cloned_before.id);
    CHECK(copied && copied->provenance == convex.provenance);
    check_world(scene, convex, root->id, convex_world);
  });

  test("Volume Groups: Join Blockouts keeps root and surviving-piece volumes in world space", [] {
    Editor editor;
    editor.init_headless(800, 600);
    Scene &scene = editor.scene();
    GameObject *parent = scene.create("VolumeJoinParent");
    parent->set_local_rotation(Quat::euler({15, -45, 5}));
    parent->set_local_scale({-1, 2, 1});
    GameObject *left = blockout_box(scene, "VolumeLeft", parent);
    GameObject *right = blockout_box(scene, "VolumeRight", parent);
    right->set_local_position({4, 0, 0});
    right->set_local_rotation(Quat::euler({0, 10, 0}));
    right->set_local_scale({2, 1, 0.5f});
    GameObject *piece = right->children.front();
    piece->set_local_position({0.5f, -0.4f, 1});
    const OwnerId removed = right->id;
    const OwnerId piece_id = piece->id;
    const Member root_volume = member_at(201, *right);
    const Member piece_volume = member_at(202, *piece, Shape::Convex);
    const Mat4 root_world = right->world_matrix() * root_volume.local;
    const Mat4 piece_world = piece->world_matrix() * piece_volume.local;
    scene.volume_groups = {{root_volume, piece_volume}, {group_with(23, {202, 201})}, 4};

    editor.select_for_test(left->id, false);
    rebuild(editor);
    editor.command("blockout join --merge VolumeLeft VolumeRight");
    CHECK(scene.find(removed) == nullptr);
    const GameObject *surviving_piece = scene.find(piece_id);
    CHECK(surviving_piece && surviving_piece->parent == left);
    check_world(scene, root_volume, left->id, root_world);
    check_world(scene, piece_volume, piece_id, piece_world);
    const Group *group = find_group(scene.volume_groups, 23);
    CHECK((group && group->members == std::vector<MemberId>{202, 201}));
  });

  test("Volume Groups: an ordinary mesh join remaps analytics and leaves lost trigger identity repairable", [] {
    Editor editor;
    editor.init_headless(800, 600);
    Scene &scene = editor.scene();
    GameObject *parent = scene.create("MeshVolumeParent");
    parent->set_local_position({4, 3, 2});
    parent->set_local_scale({-2, 1, 0.5f});
    parent->set_local_rotation(Quat::euler({25, 30, 35}));
    GameObject *kept = scene.create("MeshVolumeKept", parent);
    kept->add<MeshFilter>()->mesh = primitives::cube();
    kept->set_local_rotation(Quat::euler({-5, -15, -20}));
    GameObject *lost = scene.create("MeshVolumeLost");
    lost->add<MeshFilter>()->mesh = primitives::cube();
    lost->set_local_position({-2, 5, -3});
    lost->set_local_rotation(Quat::euler({15, 30, 45}));
    const OwnerId lost_id = lost->id;
    const Member source = member_at(301, *lost);
    const Member trigger = member_at(302, *lost, Shape::TriggerPart);
    const Member kept_trigger = member_at(303, *kept, Shape::TriggerPart);
    const Mat4 source_world = lost->world_matrix() * source.local;
    scene.volume_groups = {{source, trigger, kept_trigger}, {group_with(24, {301, 302, 303})}, 8};

    editor.select_for_test(lost->id, false);
    editor.select_for_test(kept->id, true);
    const size_t mark = log_position();
    editor.command("join");
    CHECK(scene.find(lost_id) == nullptr);
    CHECK(kept->get<MeshFilter>()->mesh->face_count() == 12);
    check_world(scene, source, kept->id, source_world);
    const Member *unresolved = check_owner(scene, trigger.id, lost_id);
    CHECK(unresolved && unresolved->part == trigger.part && unresolved->shape == trigger.shape);
    const Member *survivor = check_owner(scene, kept_trigger.id, kept->id);
    CHECK(survivor && survivor->part == kept_trigger.part && survivor->shape == kept_trigger.shape);
    CHECK(needs_repair(mark, trigger.id));
    const Group *group = find_group(scene.volume_groups, 24);
    CHECK((group && group->members == std::vector<MemberId>{301, 302, 303}));
  });

  test("Volume Groups: a refused Blockout join leaves volume membership and geometry unchanged", [] {
    Editor editor;
    editor.init_headless(800, 600);
    Scene &scene = editor.scene();
    GameObject *live = blockout_box(scene, "LiveVolumeBlockout");
    GameObject *baked = scene.create("AlreadyBaked");
    baked->add<BlockoutBaked>();
    baked->add<MeshFilter>()->mesh = primitives::cube();
    const auto revision = 17u;
    const Member volume = member_at(401, *baked);
    scene.volume_groups = {{volume}, {group_with(25, {401})}, revision};
    editor.select_for_test(live->id, false);
    rebuild(editor);
    const auto previous_mesh = live->get<MeshFilter>()->mesh;
    const auto previous_baked_mesh = baked->get<MeshFilter>()->mesh;
    const auto depth = editor.undo_depth_for_test();
    const OwnerId baked_id = baked->id;
    editor.command("blockout join --merge LiveVolumeBlockout AlreadyBaked");
    const GameObject *unchanged = scene.find(baked_id);
    CHECK(unchanged && unchanged == baked && unchanged->get<BlockoutBaked>());
    CHECK(live->get<MeshFilter>()->mesh == previous_mesh);
    CHECK(unchanged && unchanged->get<MeshFilter>() && unchanged->get<MeshFilter>()->mesh == previous_baked_mesh);
    CHECK(editor.undo_depth_for_test() == depth);
    CHECK(scene.volume_groups.revision == revision);
    const Member *still = check_owner(scene, volume.id, baked_id);
    if (still) {
      check_frame(still->local, volume.local);
      CHECK(still->provenance == volume.provenance);
    }
    const Group *group = find_group(scene.volume_groups, 25);
    CHECK((group && group->members == std::vector<MemberId>{401}));
  });

  test("Volume Groups: a deleted bake source keeps its membership and prompts for repair", [] {
    Scene scene;
    GameObject *owner = scene.create("Baked");
    GameObject *piece = scene.create("Original piece", owner);
    const Member volume = member_at(501, *piece);
    scene.volume_groups = {{volume}, {group_with(26, {501})}, 3};
    const VolumeRemap bake(scene, {piece});
    GameObject *holder = scene.create(kBlockoutPiecesName, owner);
    owner->add<BlockoutBaked>()->pieces_id = std::to_string(holder->id);
    holder->active = false;
    scene.set_parent(piece, holder, -1, false);
    bake.apply(scene, *owner, true);
    const Member *baked = check_owner(scene, volume.id, owner->id);
    if (!baked) return;
    const Member saved = *baked;
    scene.destroy(piece);

    const auto mark = log_position();
    const auto revision = scene.volume_groups.revision;
    restore_baked_volumes(scene, *owner);
    CHECK(needs_repair(mark, volume.id));
    CHECK(scene.volume_groups.revision == revision);
    const Member *retained = check_owner(scene, saved.id, owner->id);
    if (retained) {
      check_payload(*retained, saved);
      check_frame(retained->local, saved.local);
      CHECK(retained->provenance == saved.provenance);
    }
    const Group *group = find_group(scene.volume_groups, 26);
    CHECK((group && group->members == std::vector<MemberId>{501}));
  });

  test("Volume Groups: legacy empty data and unreadable remap inputs do not mutate volume data", [] {
    Scene scene;
    GameObject *destination = scene.create("Remap destination");
    GameObject *source = scene.create("Remap source");
    VolumeRemap(scene, {source}).apply(scene, *destination);
    restore_baked_volumes(scene, *destination);
    CHECK(scene.volume_groups.members.empty() && scene.volume_groups.groups.empty());
    CHECK(scene.volume_groups.revision == 0);

    const Member volume = member_at(601, *source);
    scene.volume_groups = {{volume}, {group_with(27, {601})}, 6};
    const VolumeRemap captured(scene, {source});
    scene.destroy(source);
    destination->set_local_scale({1, 0, 1});
    const auto mark = log_position();
    captured.apply(scene, *destination);
    CHECK(needs_repair(mark, volume.id));
    CHECK(scene.volume_groups.revision == 6);
    const Member *unresolved = check_owner(scene, volume.id, volume.owner);
    if (unresolved) check_frame(unresolved->local, volume.local);
    const Group *group = find_group(scene.volume_groups, 27);
    CHECK((group && group->members == std::vector<MemberId>{601}));
  });

  test("Volume Groups: a mesh join keeps a child's volumes inactive when its hidden parent is removed", [] {
    Editor editor;
    editor.init_headless(800, 600);
    Scene &scene = editor.scene();
    GameObject *destination = scene.create("ActiveMesh");
    destination->add<MeshFilter>()->mesh = primitives::cube();
    GameObject *source = scene.create("InactiveMesh");
    source->active = false;
    source->add<MeshFilter>()->mesh = primitives::cube();
    GameObject *child = scene.create("VolumeChild", source);
    CHECK(child->active && !child->active_in_hierarchy());
    const OwnerId source_id = source->id;
    const OwnerId child_id = child->id;
    const Member box = member_at(701, *child);
    const Member trigger = member_at(702, *child, Shape::TriggerPart);
    const Mat4 world = child->world_matrix() * box.local;
    scene.volume_groups = {{box, trigger}, {group_with(28, {701, 702})}, 4};
    editor.select_for_test(source_id, false);
    editor.select_for_test(destination->id, true);

    editor.command("join");
    CHECK(scene.find(source_id) == nullptr);
    const GameObject *survivor = scene.find(child_id);
    CHECK(survivor && survivor->parent == destination && survivor->active_in_hierarchy());
    Member disabled_box = box;
    disabled_box.enabled = false;
    check_world(scene, disabled_box, child_id, world);
    const Member *inactive_trigger = check_owner(scene, trigger.id, child_id);
    CHECK(inactive_trigger && !inactive_trigger->enabled && inactive_trigger->part == trigger.part &&
          inactive_trigger->shape == trigger.shape);
    const Group *group = find_group(scene.volume_groups, 28);
    CHECK((group && group->members == std::vector<MemberId>{701, 702}));
  });

  test("Volume Groups: a rotated door leaf keeps its volume when Bake detaches it and Unbake returns it", [] {
    Scene scene;
    GameObject *owner = scene.create("DoorBlockout");
    owner->set_local_position({2, 3, -1});
    owner->set_local_rotation(Quat::euler({-5, 25, 18}));
    GameObject *door = scene.create("ScaledDoor", owner);
    door->add<BlockoutPiece>();
    door->set_local_scale({2.5f, 0.5f, 1.25f});
    GameObject *leaf = scene.create("RotatedLeaf", door);
    leaf->add<BlockoutLeaf>();
    leaf->set_local_position({1, 0, -0.35f});
    leaf->set_local_rotation(Quat::euler({15, 35, 25}));
    const Member volume = member_at(801, *leaf, Shape::Convex);
    const Mat4 world = leaf->world_matrix() * volume.local;
    scene.volume_groups = {{volume}, {group_with(29, {801})}, 6};

    const VolumeRemap bake(scene, {door});
    const Mat4 leaf_frame = leaf->world_matrix();
    scene.set_parent(leaf, owner, -1, true);
    CHECK(length(leaf->world_matrix().column(0) - leaf_frame.column(0)) +
          length(leaf->world_matrix().column(1) - leaf_frame.column(1)) > 0.01f);
    GameObject *holder = scene.create(kBlockoutPiecesName, owner);
    owner->add<BlockoutBaked>()->pieces_id = std::to_string(holder->id);
    scene.set_parent(door, holder, -1, false);
    holder->active = false;
    bake.apply(scene, *owner, true);
    CHECK(leaf->parent == owner && leaf->active_in_hierarchy());
    check_world(scene, volume, leaf->id, world);

    const VolumeRemap unbake(scene, {leaf});
    restore_baked_volumes(scene, *owner);
    scene.set_parent(door, owner, -1, false);
    scene.destroy(holder);
    scene.set_parent(leaf, door, -1, true);
    unbake.apply(scene, *owner);
    CHECK(leaf->parent == door && leaf->active_in_hierarchy());
    check_world(scene, volume, leaf->id, world);
    const Member *restored = find_member(scene.volume_groups, volume.id);
    CHECK(restored && restored->provenance == volume.provenance);
  });
}
