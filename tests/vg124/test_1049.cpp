// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/manifest.h"
#include "../../src/scene/ac123/api.h"
#include "../../src/scene/ac123/save.h"

namespace {

using namespace bl::vg124;

void check_invalid_manifest(const ManifestReport &report) {
  CHECK(!report.valid);
  CHECK(report.owners.empty());
  CHECK(report.groups.empty());
  CHECK(!report.issues.empty());
}

bool has_issue(const ManifestReport &report, const std::string &text) {
  return std::any_of(report.issues.begin(), report.issues.end(),
                     [&](const std::string &issue) { return issue.find(text) != issue.npos; });
}

Model two_owner_group(OwnerId first, OwnerId second) {
  Member room;
  room.id = 21;
  room.owner = first;
  room.half_extents = {2, 3, 4};
  Member annex;
  annex.id = 22;
  annex.owner = second;
  Group group;
  group.id = 31;
  group.label = "Hall";
  group.members = {room.id, annex.id};
  return {{room, annex}, {group}};
}

} // namespace

void run_vg124_1049_tests() {
  using namespace bl::vg124;

  test("1049 manifest: renamed native mesh file and repeated object names bind by persistent token", [] {
    Scene source;
    auto *first = source.create("Entrance");
    auto *second = source.create("Hall");
    first->add<MeshFilter>()->mesh = primitives::cube();
    second->add<MeshFilter>()->mesh = first->mesh_filter()->mesh;

    // Save the legacy layout before authoring any groups. Native files preserve mesh IDs.
    const auto original = fs::join(test_dir(), "1049-mesh-original.scene");
    const auto renamed = fs::join(test_dir(), "1049-mesh-renamed.scene");
    const auto companion = fs::join(test_dir(), "1049-native.vgmanifest");
    const bool saved = save_scene(source, original);
    CHECK(saved);
    if (!saved) return;
    std::error_code rename_error;
    std::filesystem::rename(std::filesystem::u8path(original),
                            std::filesystem::u8path(renamed), rename_error);
    CHECK(!rename_error);

    source.volume_groups = two_owner_group(first->id, second->id);
    const auto exported = manifest_meshes(source);
    CHECK(exported.size() == 2);
    CHECK(export_manifest(source, exported, companion));

    Scene imported;
    std::string error;
    const bool loaded = load_scene(renamed, imported, error);
    CHECK(loaded);
    if (!loaded) return;
    auto *entrance = imported.find(first->id);
    auto *hall = imported.find(second->id);
    CHECK(entrance && hall);
    if (!entrance || !hall) return;
    auto *mesh = entrance->mesh_filter();
    CHECK(mesh && mesh->mesh && !mesh->mesh->positions.empty());
    if (!mesh || !mesh->mesh || mesh->mesh->positions.empty()) return;
    CHECK(imported.volume_groups.groups.empty() && imported.volume_groups.members.empty());
    CHECK(imported.volume_profiles.profiles.empty() && imported.volume_profiles.bindings.empty());
    entrance->name = hall->name;
    const auto before = save_scene_text(imported);

    const auto report = preview_manifest(companion, manifest_meshes(imported));
    const std::map<OwnerId, OwnerId> expected{{first->id, entrance->id}, {second->id, hall->id}};
    CHECK(report.valid && report.owners == expected);
    CHECK(report.groups.size() == 1 && report.groups.front().members.size() == 2);
    CHECK(report.issues.empty());
    CHECK(save_scene_text(imported) == before);

    mesh_make_mutable(mesh->mesh)->positions.front().x += 0.25f;
    const auto edited = preview_manifest(companion, manifest_meshes(imported));
    CHECK(edited.valid && !edited.owners.count(first->id) && edited.owners.count(second->id));
    CHECK(has_issue(edited, "changed"));

    imported.destroy(entrance);
    const auto missing = preview_manifest(companion, manifest_meshes(imported));
    CHECK(missing.valid && !missing.owners.count(first->id) && missing.owners.count(second->id));
    CHECK(has_issue(missing, "missing imported"));
  });

  test("1049 manifest: dry run maps reassigned IDs and preserves typed profile requests", [] {
    constexpr Id first = 9007199254740993ULL;
    Model model = two_owner_group(first, 12);
    model.groups.front().profile_keys = {"42", "43", "44", "45"};
    ProfileCatalog profiles;
    profiles.profiles = {
        {42, "Hall", "audio", 1, "hall.audio", {{"gain", 0.25}, {"loop", true}}},
        {43, "Disabled", "audio", 1, "hall.muted", {}},
        {45, "Future", "audio", 2, "hall.future", {}}};
    profiles.bindings[31]["42"] = {42, true, {{"gain", 0.75}, {"loop", false}}};
    profiles.bindings[31]["43"] = {43, false, {}};
    const auto bytes = encode_manifest(model, profiles, {{first, 71, 91}, {12, 72, 92}});
    CHECK(!bytes.empty());

    const std::vector<ManifestObject> imported{{102, 72, 92}, {101, 71, 91}};
    const auto report = inspect_manifest(bytes, imported);
    const std::map<OwnerId, OwnerId> expected{{first, 101}, {12, 102}};
    CHECK(report.valid && report.owners == expected);
    CHECK(report.groups.size() == 1);
    if (report.groups.size() == 1) {
      const auto &group = report.groups.front();
      const std::vector<std::string> keys{"42", "43", "44", "45"};
      CHECK(group.group == 31 && group.settings.profile_keys == keys);
      CHECK(group.members.size() == 2 && group.members.front().owner == first);
      CHECK(group.effects.size() == 1);
      if (group.effects.size() == 1) {
        const auto &effect = group.effects.front();
        const auto gain = effect.fields.find("gain");
        const auto loop = effect.fields.find("loop");
        CHECK(effect.id == 42 && effect.key == "hall.audio");
        CHECK(gain != effect.fields.end() && gain->second == FieldValue(0.75));
        CHECK(loop != effect.fields.end() && loop->second == FieldValue(false));
      }
    }
    CHECK(has_issue(report, "profile 43"));
    CHECK(has_issue(report, "profile 44"));
    CHECK(has_issue(report, "profile 45"));
    CHECK(has_issue(report, "local binding needs validation"));
    CHECK(profiles.profiles.front().fields.at("gain") == FieldValue(0.25));

    auto ambiguous = imported;
    ambiguous.push_back({103, 71, 91});
    const auto duplicate_token = inspect_manifest(bytes, ambiguous);
    CHECK(duplicate_token.valid && !duplicate_token.owners.count(first) &&
          duplicate_token.owners.count(12) && has_issue(duplicate_token, "ambiguous"));
    const auto duplicate_target = inspect_manifest(bytes, {{101, 71, 91}, {101, 72, 92}});
    CHECK(duplicate_target.valid && duplicate_target.owners.empty() &&
          has_issue(duplicate_target, "ambiguous"));
    const auto changed_token = inspect_manifest(bytes, {{101, 73, 91}, {102, 72, 92}});
    CHECK(changed_token.valid && !changed_token.owners.count(first) &&
          changed_token.owners.count(12) && has_issue(changed_token, "missing"));
  });

  test("1049 manifest: export resolves installed trigger source and refuses stale or absent parts", [] {
    Scene scene;
    auto *room = scene.create("Hall");
    auto *sensor = scene.create("Sensor");
    room->add<MeshFilter>()->mesh = primitives::cube();
    auto *filter = sensor->add<MeshFilter>();
    filter->mesh = primitives::cube();

    ac123::FitInput input;
    input.positions = filter->mesh->positions;
    input.face_offsets = filter->mesh->face_offsets;
    input.corner_verts = filter->mesh->corner_verts;
    ac123::Part part;
    part.id = 7;
    part.size = {1, 1, 1};
    part.trigger = true;
    ac123::Compound compound;
    compound.owner = sensor->id;
    compound.source = ac123::geometry_source(input);
    compound.high_water = part.id;
    compound.parts = {part};
    auto *component = sensor->add<CompoundColliderComponent>();
    CHECK(ac123::encode_compound(compound, component->data));
    ac123::Compound installed;
    CHECK(ac123::installed_compound(*sensor, installed) && installed.source == compound.source);

    scene.volume_groups = two_owner_group(room->id, sensor->id);
    auto &member = scene.volume_groups.members.back();
    member.shape = Shape::TriggerPart;
    member.part = part.id;
    const auto path = fs::join(test_dir(), "1049-trigger.vgmanifest");
    const auto objects = manifest_meshes(scene);
    CHECK(export_manifest(scene, objects, path));
    const auto report = preview_manifest(path, objects);
    CHECK(report.valid && report.groups.size() == 1 && report.groups.front().members.size() == 2);
    if (report.groups.size() == 1 && report.groups.front().members.size() == 2) {
      const auto &exported = report.groups.front().members.back();
      CHECK(exported.owner == sensor->id && exported.part == part.id &&
            exported.shape == Shape::TriggerPart && exported.source_revision == compound.source);
    }
    CHECK(member.source_revision == 0);
    CHECK(has_issue(report, "trigger geometry needs validation"));

    std::string good, after;
    CHECK(fs::read_file(path, good));
    member.source_revision = compound.source == 1 ? 2 : 1;
    CHECK(!export_manifest(scene, objects, path));
    member.source_revision = 0;
    member.part = part.id + 1;
    CHECK(!export_manifest(scene, objects, path));
    member.part = part.id;
    component->triggers_enabled = false;
    CHECK(!export_manifest(scene, objects, path));
    CHECK(fs::read_file(path, after) && after == good);
  });

  test("1049 manifest: missing companion and mesh-only files do not claim runtime logic", [] {
    Scene scene;
    auto *obj = scene.create("Hall");
    obj->add<MeshFilter>()->mesh = primitives::cube();
    const auto mesh_path = fs::join(test_dir(), "1049-standalone.obj");
    const auto missing_path = fs::join(test_dir(), "1049-standalone.vgmanifest");
    const auto mesh_text = export_obj({{obj->mesh_filter()->mesh.get(), Mat4::identity()}});
    CHECK(fs::write_file(mesh_path, mesh_text));
    std::string text, error;
    CHECK(fs::read_file(mesh_path, text));
    const auto meshes = import_obj(text, error);
    CHECK(meshes.size() == 1 && meshes.front()->face_count() > 0);
    CHECK(!fs::exists(missing_path));
    check_invalid_manifest(preview_manifest(mesh_path, manifest_meshes(scene)));
    check_invalid_manifest(preview_manifest(missing_path, manifest_meshes(scene)));
    CHECK(scene.volume_groups.groups.empty() && scene.volume_profiles.profiles.empty());
  });

  test("1049 manifest: invalid or incomplete source rejects atomically", [] {
    Model model = two_owner_group(11, 12);
    Group second_group = model.groups.front();
    second_group.id = 32;
    model.groups.push_back(second_group);
    const std::vector<ManifestObject> objects{{11, 71, 91}, {12, 72, 92}};
    const std::vector<ManifestObject> imported{{101, 71, 91}, {102, 72, 92}};
    const auto bytes = encode_manifest(model, {}, objects);
    CHECK(inspect_manifest(bytes, imported).groups.size() == 2);
    CHECK(encode_manifest(model, {}, {{11, 71, 91}}).empty());
    CHECK(encode_manifest(model, {}, {{11, 71, 91}, {12, 72, 0}}).empty());
    CHECK(encode_manifest(model, {}, {{11, 71, 91}, {12, 71, 92}}).empty());
    CHECK(encode_manifest(model, {}, {{11, 71, 91}, {11, 72, 92}}).empty());

    check_invalid_manifest(inspect_manifest("", imported));
    check_invalid_manifest(inspect_manifest("BlendityVG 2\nEND\n", imported));
    check_invalid_manifest(inspect_manifest("BlendityVG 1\nO 11 71 91\nO 12 71 92\nEND\n", imported));
    const auto final_group = bytes.rfind("\n{");
    CHECK(final_group != bytes.npos && bytes.size() >= 4);
    if (final_group == bytes.npos || bytes.size() < 4) return;
    check_invalid_manifest(inspect_manifest(bytes.substr(0, bytes.size() - 4), imported));
    const auto corrupt = bytes.substr(0, final_group + 1) + "{broken\nEND\n";
    check_invalid_manifest(inspect_manifest(corrupt, imported));

    Model invalid_geometry = two_owner_group(11, 12);
    invalid_geometry.members.front().local.m[0] = 0;
    auto &convex = invalid_geometry.members.back();
    convex.shape = Shape::Convex;
    convex.vertices = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    const auto geometry_bytes = encode_manifest(invalid_geometry, {}, objects);
    const auto geometry = inspect_manifest(geometry_bytes, imported);
    const std::map<OwnerId, OwnerId> expected{{11, 101}, {12, 102}};
    CHECK(geometry.valid && geometry.owners == expected);
    CHECK(has_issue(geometry, "invalid analytic geometry for member 21"));
    CHECK(has_issue(geometry, "invalid analytic geometry for member 22"));

    const auto corrupt_path = fs::join(test_dir(), "1049-corrupt.vgmanifest");
    CHECK(fs::write_file(corrupt_path, corrupt));
    check_invalid_manifest(preview_manifest(corrupt_path, imported));
  });
}
