// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/snapshot.h"
#include "../../src/scene/vg124/save.h"

namespace {
namespace vg = bl::vg124;
constexpr vg::Id high = 18446744073709551614ULL;

void populate_volumes(Scene &scene, vg::OwnerId owner) {
  vg::Member box;
  box.id = high;
  box.owner = owner;
  box.local.m[12] = 1.2345678f;
  box.label = u8"\u6c34 | \"\n";
  box.source_revision = high;
  box.provenance = "vg-bake:" + std::to_string(owner) + ":source";
  vg::Member missing;
  missing.id = 60;
  missing.owner = high;
  missing.shape = vg::Shape::TriggerPart;
  missing.part = high - 1;
  missing.enabled = false;
  vg::Group group;
  group.id = 18;
  group.members = {box.id, missing.id, 1};
  group.label = box.label;
  group.locked = true;
  group.listeners = false;
  group.layer_mask = 0x80000001u;
  group.profile_keys = {"7", "future"};
  vg::Group other = group;
  other.id = 19;
  other.enabled = false;
  other.members = {box.id};
  scene.volume_groups = {{box, missing}, {group, other}, high};
  vg::Profile p;
  p.id = 7;
  p.label = u8"\u6c34";
  p.purpose = "custom";
  p.key = "room";
  p.fields = {{"count", std::int32_t(-3)}, {"gain", 1.234567890123456}, {"flag", true}, {"note", p.label}};
  scene.volume_profiles.profiles = {p};
  scene.volume_profiles.bindings[18]["7"] = {7, false, {{"gain", 0.125}}};
  scene.volume_extensions = {std::string("x\0y", 3), "future|\n\""};
}
}  // namespace

void run_vg124_1014_tests() {
  test("Opening a 1.2.3 scene clears previous volumes without adding metadata", [] {
    Scene s;
    populate_volumes(s, 42);
    std::string why;
    CHECK(load_scene_text("blendity_scene 1\nscene \"Old\"\nobject 42 0 \"Room\" 1\nend\n", s, why));
    CHECK(s.name == "Old" && s.find(42) && s.find(42)->name == "Room");
    CHECK(vg::save_volumes(s).empty());
    const auto text = save_scene_text(s);
    CHECK(!text.empty() && text.find("volume_groups") == std::string::npos);
  });

  test("Reopening keeps renamed owners, duplicate Unicode labels, missing links and typed overrides", [] {
    Scene source, restored;
    auto *room = source.create("Room");
    source.create("Room");
    populate_volumes(source, room->id);
    room->name = "Renamed";
    std::string why;
    const auto text = save_scene_text(source);
    CHECK(!text.empty() && load_scene_text(text, restored, why));
    CHECK(restored.find(room->id) && restored.find(room->id)->name == "Renamed");
    CHECK(vg::save_volumes(restored) == vg::save_volumes(source));
    const auto &m = restored.volume_groups;
    CHECK(m.revision == high && m.groups.size() == 2 && m.members.size() == 2);
    if (m.groups.size() != 2 || m.members.size() != 2) return;
    CHECK(m.members[0].owner == room->id && m.members[0].id == high && m.members[0].source_revision == high);
    CHECK(m.members[0].local.m[12] == 1.2345678f && m.members[0].provenance == source.volume_groups.members[0].provenance);
    CHECK(m.members[1].owner == high && !restored.find(high) && m.members[1].part == high - 1 && !m.members[1].enabled);
    const auto &g = m.groups[0];
    CHECK(g.label == source.volume_groups.groups[0].label && m.groups[1].label == g.label);
    CHECK(g.members == source.volume_groups.groups[0].members && g.profile_keys == source.volume_groups.groups[0].profile_keys);
    CHECK(g.locked && !g.listeners && g.layer_mask == 0x80000001u && !m.groups[1].enabled);
    CHECK(restored.volume_extensions == source.volume_extensions);
    const auto &profiles = restored.volume_profiles.profiles;
    CHECK(profiles.size() == 1 && profiles[0].fields == source.volume_profiles.profiles[0].fields);
    auto &b = restored.volume_profiles.bindings[18]["7"];
    CHECK(!b.enabled && b.profile_id == 7 && b.overrides == source.volume_profiles.bindings[18]["7"].overrides);
  });

  test("Damaged or repeated volume records cannot replace the open scene", [] {
    Scene s;
    s.name = "Keep";
    populate_volumes(s, s.create("Keep")->id);
    const auto payload = vg::save_volumes(s);
    const auto before = save_scene_text(s);
    std::string why;
    const std::string header = "blendity_scene 1\nscene \"Replacement\"\nvolume_groups ";
    for (const std::string &bad : std::vector<std::string>{"", "vg2|end", payload.substr(0, payload.size() - 1),
                                                         payload + "|extra", payload + "\nvolume_groups " + payload}) {
      CHECK(!load_scene_text(header + bad + "\n", s, why));
      CHECK(!why.empty() && save_scene_text(s) == before);
    }
    const std::string objects = "object 42 0 \"A\" 1\nend\nobject 42 0 \"B\" 1\nend\n";
    CHECK(!load_scene_text(header + payload + "\n" + objects, s, why));
    CHECK(!load_scene_text("blendity_scene 1\n" + objects + "volume_groups " + payload + "\n", s, why));
    CHECK(!load_scene_text(header + payload + "\nobject 42junk 0 \"B\" 1\nend\n", s, why));
    CHECK(save_scene_text(s) == before);
    CHECK(!vg::load_volumes("vg1|1|18446744073709551615|end", s, why));
    CHECK(vg::save_volumes(s) == payload);
    s.volume_groups.members[1].id = high;
    CHECK(save_scene_text(s).empty());
    s.volume_groups.members[1].id = 60;
    s.volume_profiles.profiles[0].fields["gain"] = std::numeric_limits<double>::quiet_NaN();
    CHECK(save_scene_text(s).empty());
  });

  test("Duplicating a prefab hierarchy keeps shared volumes independent of the originals", [] {
    Scene s;
    auto *root = s.create("Parent");
    auto *room = s.create("Room", root);
    populate_volumes(s, room->id);
    auto *copy = s.duplicate(root);
    CHECK(copy && copy->children.size() == 1);
    const auto &m = s.volume_groups;
    CHECK(m.members.size() == 3 && m.groups.size() == 4);
    if (!copy || copy->children.empty() || m.members.size() != 3 || m.groups.size() != 4) return;
    const auto &member = m.members.back();
    CHECK(member.owner == copy->children[0]->id && m.members[0].owner == room->id);
    CHECK(member.id != high && member.id != 1 && member.provenance == "vg-bake:" + std::to_string(member.owner) + ":source");
    CHECK(m.groups[2].members == std::vector<vg::Id>{member.id} && m.groups[3].members == m.groups[2].members);
    CHECK(vg::valid_model(m) && s.volume_profiles.profiles.size() == 1);
    CHECK(s.volume_profiles.bindings.count(m.groups[2].id) == 1);
  });

  test("Pasting one owner remaps conflicting profiles and overrides without filling dangling IDs", [] {
    Scene src, dst;
    populate_volumes(src, 42);
    vg::Group dangling;
    dangling.id = 18;
    dangling.members = {2};
    dangling.profile_keys = {"1"};
    dst.volume_groups.groups.push_back(dangling);
    auto p = src.volume_profiles.profiles.front();
    p.key = "other";
    dst.volume_profiles.profiles.push_back(p);
    std::string why;
    const auto before = vg::save_volumes(dst);
    CHECK(!vg::copy_volumes(src, dst, {{42, 0}}, why) && vg::save_volumes(dst) == before);
    CHECK(vg::copy_volumes(src, dst, {{42, 87}}, why));
    const auto &m = dst.volume_groups;
    const auto &profiles = dst.volume_profiles.profiles;
    CHECK(m.members.size() == 1 && m.groups.size() == 3 && profiles.size() == 2);
    if (m.members.size() != 1 || m.groups.size() != 3 || profiles.size() != 2) return;
    CHECK(m.members[0].owner == 87 && m.members[0].id != 2);
    CHECK(profiles[0].key == "other" && profiles[1].key == "room" && profiles[1].id != 7 && profiles[1].id != 1);
    const auto key = std::to_string(profiles[1].id);
    const std::vector<std::string> keys{key, "future"};
    CHECK(m.groups[1].id != 18 && m.groups[1].profile_keys == keys && m.groups[2].profile_keys == keys);
    auto &b = dst.volume_profiles.bindings[m.groups[1].id][key];
    CHECK(!b.enabled && b.profile_id == profiles[1].id && b.overrides == src.volume_profiles.bindings[18]["7"].overrides);
  });

  test("Snapshot import maps duplicate object names by ID and rejects repeated owners atomically", [] {
    Scene src, dst;
    populate_volumes(src, 42);
    const std::string start = R"({"snapshot":1,"model":"rooms.glb","volume_groups":")" + vg::save_volumes(src) +
                              R"(","objects":[{"name":"Room","volume_owner":"42"},{"name":"Room","volume_owner":")";
    Snapshot snapshot;
    std::string why;
    CHECK(read_snapshot(start + R"(43"}]})", snapshot, why));
    CHECK(snapshot.objects.size() == 2 && snapshot.objects[0].volume_owner == 42 && snapshot.objects[1].volume_owner == 43);
    CHECK(!read_snapshot(start + R"(43"}],)", snapshot, why));
    CHECK(!read_snapshot(start + R"(42"}]})", snapshot, why));
    CHECK(!read_snapshot(start + R"(043"}]})", snapshot, why));
    CHECK(!read_snapshot(R"({"snapshot":1,"model":"rooms.glb","volume_groups":"vg1|"})", snapshot, why));
    const auto a = dst.create("Room")->id;
    const auto b = dst.create("Room")->id;
    CHECK(apply_snapshot_volumes(snapshot, dst, {{42, b}, {43, a}}, why));
    CHECK(dst.volume_groups.members.size() == 1 && dst.volume_groups.members[0].owner == b);
  });

  test("Undo and redo restore volume edits, profiles and opaque records together", [] {
    auto editor = std::make_unique<Editor>();
    editor->init_headless(800, 600);
    auto &scene = editor->scene();
    populate_volumes(scene, scene.create("History")->id);
    editor->mark_changed_for_test("Create volumes");
    editor->step_frame_headless();
    const auto before = vg::save_volumes(scene);
    scene.volume_groups.groups[0].label = "Edited";
    scene.volume_profiles.profiles[0].fields["gain"] = 0.5;
    scene.volume_extensions.clear();
    editor->mark_changed_for_test("Edit volumes");
    const auto after = vg::save_volumes(scene);
    CHECK(before != after);
    editor->command("undo");
    CHECK(vg::save_volumes(editor->scene()) == before);
    editor->command("redo");
    CHECK(vg::save_volumes(editor->scene()) == after);
  });
}
