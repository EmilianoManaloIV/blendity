// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/generate.h"
#include "../../src/scene/blockout_object.h"

namespace {
namespace vg = bl::vg124;

GameObject *make_room(Scene &scene, GameObject *owner, const char *name, float x) {
  auto *room = scene.create(name, owner);
  room->set_local_position({x, 2, 2});
  auto *piece = room->add<BlockoutPiece>();
  piece->room = true;
  piece->size = {4, 4, 4};
  return room;
}

struct BakedRooms {
  GameObject *owner, *holder, *a, *b, *c;
  explicit BakedRooms(Scene &scene) {
    owner = scene.create("Archive");
    holder = scene.create(kBlockoutPiecesName, owner);
    a = make_room(scene, holder, "Archive A", 2);
    b = make_room(scene, holder, "Archive B", 7);
    c = make_room(scene, holder, "Archive C", 12);
    auto *live = owner->add<Blockout>();
    live->cell = 0.2f;
    std::vector<blockout::Piece> pieces;
    blockout::Settings settings;
    blockout_snapshot(*owner, pieces, settings);
    auto mesh = std::make_shared<Mesh>();
    CHECK(blockout::build(pieces, settings, *mesh));
    owner->add<MeshFilter>()->mesh = mesh;
    owner->add<MeshRenderer>();
    owner->remove_component(live);
    auto *bake = owner->add<BlockoutBaked>();
    bake->mesh_hash = std::to_string(blockout_mesh_hash(*mesh));
    bake->pieces_id = std::to_string(holder->id);
    holder->active = false;
    owner->set_local_position({20, 0, 0});
  }
};

vg::GenerateRow *room_row(vg::GeneratePreview &preview, vg::Id owner, vg::Id source) {
  auto row = std::find_if(preview.rows.begin(), preview.rows.end(), [&](const auto &entry) {
    return entry.owner == owner && entry.source == source;
  });
  CHECK(row != preview.rows.end());
  return row == preview.rows.end() ? nullptr : &*row;
}

bool click_button(Editor &editor, const char *label) {
  Recti r{};
  const bool found = editor.button_rect_for_test(label, r) && !r.empty();
  CHECK(found);
  if (found) r34_click(editor, r.x + r.w / 2, r.y + r.h / 2);
  return found;
}

}  // namespace

void run_vg124_1035_tests() {
  test("1035: Checked live and baked rooms produce distinct sensors on the original objects", [] {
    Scene scene;
    auto *live = scene.create("Live Blockout");
    auto *block = live->add<Blockout>();
    auto *annex = make_room(scene, live, "Annex", -5);
    auto *authored = annex->get<BlockoutPiece>();
    auto *disabled = make_room(scene, live, "Disabled", -20);
    disabled->get<BlockoutPiece>()->enabled = false;
    BakedRooms archive(scene);
    auto *unverified = create_primitive(scene, "Cube");
    auto *solid = archive.owner->add<ColliderComponent>();
    solid->fit = false;
    solid->size = {15, 5, 5};
    const auto mesh = archive.owner->mesh_filter()->mesh;
    const auto bake_hash = blockout_mesh_hash(*mesh);
    const auto count = scene.objects().size();
    const auto selection = std::vector<vg::Id>{live->id, annex->id, archive.owner->id,
                                              archive.owner->id, unverified->id};
    vg::Profile preset;
    preset.id = 51;
    preset.label = "Quiet archive";
    preset.purpose = "audio";
    preset.fields = {{"gain", 0.25}};
    scene.volume_profiles.profiles = {preset};

    const auto input = vg::capture_generate(scene, selection);
    if (!input) { CHECK(input); return; }
    auto preview = vg::plan_generate(*input);
    CHECK(preview.rows.size() == 5);
    auto *skipped = room_row(preview, archive.owner->id, archive.b->id);
    auto *failed = room_row(preview, unverified->id, unverified->id);
    if (!skipped || !failed) return;
    CHECK(skipped->state == vg::GenerateRowState::Ready && skipped->checked);
    CHECK(failed->state == vg::GenerateRowState::Failed && !failed->checked && !failed->diagnostic.empty());
    const auto reason = failed->diagnostic;
    skipped->checked = false;
    const vg::GenerateOptions options{"audio", preset.id};
    const auto summary = vg::summarize_generate(scene.volume_groups, scene.volume_profiles, preview, options);
    CHECK(summary.changed && summary.before == 0 && summary.after == 3 && summary.applied == 3);
    CHECK(scene.volume_groups.members.empty() && scene.volume_groups.groups.empty());
    CHECK(scene.volume_profiles.profiles.size() == 1);

    const auto result = vg::apply_generate(scene, *input, preview, options);
    CHECK(result.changed && result.before == 0 && result.after == 3 && result.applied == 3);
    CHECK(failed->state == vg::GenerateRowState::Failed && failed->diagnostic == reason);
    CHECK(skipped->state == vg::GenerateRowState::Ready && !skipped->checked);
    CHECK(vg::valid_model(scene.volume_groups));
    CHECK(scene.volume_groups.groups.size() == 3 && scene.volume_groups.members.size() == 3);
    CHECK(scene.volume_profiles.profiles.size() == 1);
    std::set<vg::MemberId> identities;
    std::map<std::string, vg::OwnerId> owners;
    std::map<std::string, float> centers;
    for (const auto &group : scene.volume_groups.groups) {
      CHECK(group.members.size() == 1 && group.profile_keys == std::vector<std::string>{"51"});
      CHECK(group.listeners && !group.actors && !group.cameras);
    }
    for (const auto &member : scene.volume_groups.members) {
      CHECK(member.shape == vg::Shape::Box && member.part == 0 && member.source_revision && !member.provenance.empty());
      identities.insert(member.id);
      owners.emplace(member.label, member.owner);
      centers.emplace(member.label, member.local.translation().x);
    }
    CHECK(identities.size() == 3);
    CHECK((owners == std::map<std::string, vg::OwnerId>{{"Annex", live->id},
          {"Archive A", archive.owner->id}, {"Archive C", archive.owner->id}}));
    CHECK_NEAR(centers["Annex"], -5, 1e-5);
    CHECK_NEAR(centers["Archive A"], 2, 1e-5);
    CHECK_NEAR(centers["Archive C"], 12, 1e-5);
    CHECK(scene.objects().size() == count && live->get<Blockout>() == block);
    CHECK(annex->get<BlockoutPiece>() == authored && authored->room && authored->enabled);
    CHECK(archive.owner->mesh_filter()->mesh == mesh && blockout_mesh_hash(*mesh) == bake_hash);
    CHECK(archive.owner->get<ColliderComponent>() == solid && !solid->fit && solid->size.x == 15);
    CHECK(!archive.holder->active && archive.owner->get<BlockoutBaked>() && !archive.owner->get<Blockout>());

    // Regenerating the same three boxes keeps their IDs and makes no edit.
    const auto before = save_scene_text(scene);
    const auto repeat_input = vg::capture_generate(scene, selection);
    if (!repeat_input) { CHECK(repeat_input); return; }
    auto repeat = vg::plan_generate(*repeat_input);
    auto *repeat_skip = room_row(repeat, archive.owner->id, archive.b->id);
    if (!repeat_skip) return;
    repeat_skip->checked = false;
    CHECK(!vg::apply_generate(scene, *repeat_input, repeat, options).changed);
    CHECK(!before.empty() && save_scene_text(scene) == before);
  });

  test("1035: A combined group retains distinct room members and ignores unchecked rows", [] {
    Scene scene;
    BakedRooms archive(scene);
    const auto input = vg::capture_generate(scene, {archive.owner->id});
    if (!input) { CHECK(input); return; }
    auto preview = vg::plan_generate(*input, vg::PortalMode::Room, {}, nullptr, true);
    auto *skipped = room_row(preview, archive.owner->id, archive.b->id);
    if (!skipped) return;
    skipped->checked = false;
    const auto result = vg::apply_generate(scene, *input, preview);
    CHECK(result.changed && result.applied == 2 && result.before == 0 && result.after == 2);
    const auto &model = scene.volume_groups;
    CHECK(vg::valid_model(model) && model.groups.size() == 1 && model.members.size() == 2);
    if (model.groups.size() != 1 || model.members.size() != 2) return;
    CHECK(model.groups.front().members.size() == 2 && model.members[0].id != model.members[1].id);
    CHECK(model.members[0].provenance != model.members[1].provenance);
    CHECK(scene.volume_profiles.profiles.size() == 1);
    if (!scene.volume_profiles.profiles.empty())
      CHECK(scene.volume_profiles.profiles.front().purpose == "trigger");
  });

  test("1035: Apply rechecks locks and edits made after preview while keeping an unaffected room", [] {
    Scene scene;
    auto *stable = scene.create("Unaffected");
    auto *locked = scene.create("Locked");
    auto *stale = scene.create("Stale");
    for (auto *owner : {stable, locked, stale}) owner->add<Blockout>();
    auto *stable_room = make_room(scene, stable, "Use this room", 2);
    auto *locked_room = make_room(scene, locked, "Keep old sensor", 2);
    auto *stale_room = make_room(scene, stale, "Preview again", 2);
    const auto original = vg::capture_generate(scene, {locked->id});
    if (!original) { CHECK(original); return; }
    auto first = vg::plan_generate(*original);
    CHECK(vg::apply_generate(scene, *original, first).changed);
    if (scene.volume_groups.groups.size() != 1 || scene.volume_groups.members.size() != 1) return;
    const auto old = scene.volume_groups.members.front();
    const auto old_group = scene.volume_groups.groups.front().id;
    locked_room->set_local_position({4, 2, 2});
    const auto input = vg::capture_generate(scene, {locked->id, stale->id, stable->id});
    if (!input) { CHECK(input); return; }
    auto preview = vg::plan_generate(*input);
    auto *locked_row = room_row(preview, locked->id, locked_room->id);
    auto *stale_row = room_row(preview, stale->id, stale_room->id);
    auto *stable_row = room_row(preview, stable->id, stable_room->id);
    if (!locked_row || !stale_row || !stable_row) return;
    CHECK(locked_row->state == vg::GenerateRowState::Ready && stale_row->state == vg::GenerateRowState::Ready);
    scene.volume_groups.groups.front().locked = true;
    stale_room->set_local_position({7, 2, 2});

    const auto result = vg::apply_generate(scene, *input, preview);
    CHECK(result.changed && result.before == 1 && result.after == 2 && result.applied == 1);
    CHECK(locked_row->state == vg::GenerateRowState::Locked && !locked_row->diagnostic.empty());
    CHECK(stale_row->state == vg::GenerateRowState::Stale && !stale_row->diagnostic.empty());
    CHECK(stable_row->state == vg::GenerateRowState::Applied);
    const auto *kept = vg::find_member(scene.volume_groups, old.id);
    const auto *group = vg::find_group(scene.volume_groups, old_group);
    CHECK(kept && kept->local.translation() == old.local.translation() && kept->source_revision == old.source_revision);
    CHECK(group && group->locked && group->members == std::vector<vg::MemberId>{old.id});
    CHECK(std::none_of(scene.volume_groups.members.begin(), scene.volume_groups.members.end(),
                       [&](const auto &member) { return member.owner == stale->id; }));
  });

  test("1035: Deleted live sources retire only after a new preview is checked", [] {
    Scene scene;
    auto *owner = scene.create("Editable rooms");
    owner->add<Blockout>();
    auto *gone = make_room(scene, owner, "Removed room", 2);
    auto *kept = make_room(scene, owner, "Kept room", 7);
    const auto source = gone->id;
    const auto input = vg::capture_generate(scene, {owner->id});
    if (!input) { CHECK(input); return; }
    auto initial = vg::plan_generate(*input);
    CHECK(vg::apply_generate(scene, *input, initial).applied == 2);
    const auto old = std::find_if(scene.volume_groups.members.begin(), scene.volume_groups.members.end(),
                                  [](const auto &member) { return member.label == "Removed room"; });
    CHECK(old != scene.volume_groups.members.end());
    if (old == scene.volume_groups.members.end()) return;
    const auto retired_id = old->id;
    auto old_preview = vg::plan_generate(*input);
    scene.destroy(gone);
    CHECK(!vg::apply_generate(scene, *input, old_preview).changed);
    CHECK(vg::find_member(scene.volume_groups, retired_id));

    const auto fresh = vg::capture_generate(scene, {owner->id});
    if (!fresh) { CHECK(fresh); return; }
    auto preview = vg::plan_generate(*fresh);
    auto *retire = room_row(preview, owner->id, source);
    auto *survivor = room_row(preview, owner->id, kept->id);
    if (!retire || !survivor) return;
    CHECK(retire->retire_deleted && retire->state == vg::GenerateRowState::Ready && !retire->checked);
    survivor->checked = false;
    CHECK(!vg::apply_generate(scene, *fresh, preview).changed);
    CHECK(vg::find_member(scene.volume_groups, retired_id));
    retire->checked = true;
    const auto result = vg::apply_generate(scene, *fresh, preview);
    CHECK(result.changed && result.before == 2 && result.after == 1 && result.applied == 1);
    CHECK(!vg::find_member(scene.volume_groups, retired_id));
    CHECK(scene.volume_groups.members.size() == 1 && scene.volume_groups.members.front().label == "Kept room");
    CHECK(kept->get<BlockoutPiece>() && kept->get<BlockoutPiece>()->room);
  });

  test("1035: A second seed in the same mesh cannot replace the first compartment's sensor", [] {
    Scene scene;
    auto *owner = scene.create("Two enclosed compartments");
    const auto compartment = primitives::cube(4);
    auto mesh = std::make_shared<Mesh>();
    meshops::append_mesh(*mesh, *compartment, Mat4::identity());
    meshops::append_mesh(*mesh, *compartment, Mat4::translate({8, 0, 0}));
    owner->add<MeshFilter>()->mesh = mesh;
    const auto input = vg::capture_generate(scene, {owner->id});
    if (!input) { CHECK(input); return; }

    vg::InferenceRequest seed;
    seed.owner = owner->id;
    seed.seed = {0, 0, 0};
    auto first = vg::plan_generate(*input, vg::PortalMode::Room, {seed});
    auto *first_row = room_row(first, owner->id, owner->id);
    if (!first_row) return;
    CHECK(first_row->state == vg::GenerateRowState::Ready && first_row->members.size() == 1);
    const auto applied = vg::apply_generate(scene, *input, first);
    CHECK(applied.changed && applied.applied == 1 && applied.before == 0 && applied.after == 1);
    auto &model = scene.volume_groups;
    CHECK(model.members.size() == 1 && model.groups.size() == 1);
    if (model.members.size() != 1 || model.groups.size() != 1) return;
    CHECK(model.members.front().local.translation() == Vec3(0, 0, 0));
    CHECK(model.members.front().half_extents == Vec3(2, 2, 2));
    model.members.front().label = "First compartment sensor";
    model.groups.front().priority = 7;
    const auto original = model.members.front();
    const auto original_group = model.groups.front();
    const auto before = save_scene_text(scene);

    auto repeat = vg::plan_generate(*input, vg::PortalMode::Room, {seed});
    const auto repeated = vg::apply_generate(scene, *input, repeat);
    CHECK(!repeated.changed && repeated.before == 1 && repeated.after == 1);
    CHECK(!before.empty() && save_scene_text(scene) == before);

    seed.seed = {8, 0, 0};
    auto different = vg::plan_generate(*input, vg::PortalMode::Room, {seed});
    auto *second_row = room_row(different, owner->id, owner->id);
    if (!second_row) return;
    CHECK(second_row->state == vg::GenerateRowState::Ready && second_row->members.size() == 1);
    if (!second_row->members.empty())
      CHECK(second_row->members.front().local.translation() == Vec3(8, 0, 0));
    const auto rejected = vg::apply_generate(scene, *input, different);
    CHECK(!rejected.changed && rejected.applied == 0 && rejected.before == 1 && rejected.after == 1);
    CHECK(second_row->state == vg::GenerateRowState::Failed && !second_row->diagnostic.empty());
    const auto *sensor = vg::find_member(model, original.id);
    const auto *group = vg::find_group(model, original_group.id);
    CHECK(sensor && sensor->local.translation() == original.local.translation() && sensor->label == original.label);
    CHECK(group && group->members == original_group.members && group->priority == 7);
    CHECK(save_scene_text(scene) == before);
  });

  test("1035: Empty old scenes and missing selections leave scene data unchanged", [] {
    Scene scene;
    std::string error;
    CHECK(load_scene_text("blendity_scene 1\nscene \"Old\"\nobject 42 0 \"Legacy object\" 1\nend\n", scene, error));
    const auto before = save_scene_text(scene);
    for (const auto &selection : std::vector<std::vector<vg::Id>>{{}, {42}, {42, 9009}}) {
      const auto input = vg::capture_generate(scene, selection);
      if (!input) { CHECK(input); continue; }
      auto preview = vg::plan_generate(*input);
      CHECK(std::none_of(preview.rows.begin(), preview.rows.end(), [](const auto &row) { return row.checked; }));
      const auto result = vg::apply_generate(scene, *input, preview);
      CHECK(!result.changed && result.before == 0 && result.after == 0 && result.applied == 0);
      CHECK(scene.volume_profiles.profiles.empty() && scene.volume_groups.groups.empty());
      CHECK(!before.empty() && save_scene_text(scene) == before);
    }
  });

  test("1035: Cancelled previews and previews from another capture cannot create sensors", [] {
    Scene scene;
    auto *owner = scene.create("Rooms");
    owner->add<Blockout>();
    auto *room = make_room(scene, owner, "Room", 2);
    const auto input = vg::capture_generate(scene, {owner->id});
    const auto next = vg::capture_generate(scene, {room->id});
    if (!input || !next) { CHECK(input && next); return; }
    std::atomic<bool> cancel{true};
    auto aborted = vg::plan_generate(*input, vg::PortalMode::Room, {}, &cancel);
    CHECK(aborted.cancelled && aborted.rows.empty());
    CHECK(!vg::apply_generate(scene, *input, aborted).changed);

    auto plan = vg::plan_generate(*input);
    auto *row = room_row(plan, owner->id, room->id);
    if (!row) return;
    CHECK(row->state == vg::GenerateRowState::Ready);
    CHECK(!vg::apply_generate(scene, *next, plan).changed);
    CHECK(row->state == vg::GenerateRowState::Stale);
    CHECK(scene.volume_groups.members.empty() && scene.volume_groups.groups.empty());
    CHECK(scene.volume_profiles.profiles.empty());
  });

  test("1035: Applying checked preview rows in the editor is one Undo and keeps selection and the bake", [] {
    Editor editor;
    editor.init_headless(1280, 800);
    BakedRooms archive(editor.scene());
    const auto archive_id = archive.owner->id;
    const auto holder_id = archive.holder->id;
    const auto hash = blockout_mesh_hash(*archive.owner->mesh_filter()->mesh);
    editor.select_for_test(archive_id, false);
    editor.mark_changed_for_test("Install the baked room fixture");
    editor.record_buttons_for_test(true);
    editor.command("volume_groups generate");
    r34_steps(editor, 2);
    const auto depth = editor.undo_depth_for_test();
    const auto selection = editor.volume_selection();
    CHECK(selection == std::vector<vg::Id>{archive_id});
    if (!click_button(editor, "Preview Selection")) return;
    CHECK(editor.next_wakeup_for_test() > editor.ui_for_test().time);

    Recti skip{};
    for (int i = 0; i < 240 && skip.empty(); ++i) {
      editor.step_frame_headless();
      for (const auto &widget : editor.ui_for_test().controls)
        if (widget.label.rfind("Archive B (", 0) == 0) skip = widget.r;
      std::this_thread::yield();
    }
    CHECK(!skip.empty());
    if (skip.empty()) return;
    CHECK(editor.scene().volume_groups.members.empty() && editor.undo_depth_for_test() == depth);
    r34_click(editor, skip.x + skip.w / 2, skip.y + skip.h / 2);
    CHECK(editor.button_disabled_why_for_test("Apply Checked").empty());
    if (!click_button(editor, "Apply Checked")) return;
    CHECK(editor.undo_depth_for_test() == depth + 1);
    CHECK(editor.volume_selection() == selection);
    std::set<std::string> labels;
    for (const auto &member : editor.scene().volume_groups.members) labels.insert(member.label);
    CHECK(editor.scene().volume_groups.members.size() == 2);
    CHECK((labels == std::set<std::string>{"Archive A", "Archive C"}));

    editor.command("undo");
    editor.step_frame_headless();
    CHECK(editor.undo_depth_for_test() == depth);
    CHECK(editor.scene().volume_groups.members.empty() && editor.scene().volume_groups.groups.empty());
    CHECK(editor.scene().volume_profiles.profiles.empty());
    const auto *owner = editor.scene().find(archive_id);
    const auto *holder = editor.scene().find(holder_id);
    CHECK(owner && owner->get<BlockoutBaked>() && owner->mesh_filter() && owner->mesh_filter()->mesh &&
          blockout_mesh_hash(*owner->mesh_filter()->mesh) == hash);
    CHECK(holder && !holder->active && holder->children.size() == 3);
  });
}
