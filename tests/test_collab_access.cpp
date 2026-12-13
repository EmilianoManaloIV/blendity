// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_project.h"
#include "../src/core/collab_projection.h"
#include "../src/core/collab_wire.h"
#include "../src/scene/collab_scene.h"

namespace {
using namespace bl::collab;

const std::string project_id = "b87357fcf8e41c6f08f5965248a48830";
const std::string scene_id = "a2647fc665d4bdd46c40852eedb18344";
const std::string prefix = "scenes/" + scene_id + "/";
const std::string hidden_name = "Hidden roof mechanism";
const std::string hidden_child = "Hidden roof fastener";
const std::string public_name = "Visible triangle";
const std::string shared_name = "Shared frame";
const std::string group_name = "Private authoring weights";

void attach_mesh(GameObject &object, const MeshPtr &mesh) {
  object.add<MeshFilter>()->mesh = mesh;
  object.add<MeshRenderer>();
}

struct SceneFixture {
  Scene source;
  GameObject *hidden = source.create(hidden_name);
  GameObject *child = source.create(hidden_child, hidden);
  GameObject *shared = source.create(shared_name);
  GameObject *visible = source.create(public_name);
  collab_scene::Ids ids;
  RecordMap canonical = {{"project/id", project_id}, {"project/name", "Engineering"},
                         {"assets/files/Secret/roof.png", "Private roof image bytes"},
                         {"internal/roster", "Private membership metadata"}};
  std::string error;

  SceneFixture() {
    auto frame = primitives::cube(1.0f);
    frame->name = "Private shared frame source";
    attach_mesh(*hidden, frame);
    attach_mesh(*shared, frame);
    attach_mesh(*child, primitives::cube(2.0f));

    auto triangle = std::make_shared<Mesh>();
    triangle->add_vert({0, 0, 0});
    triangle->add_vert({1, 0, 0});
    triangle->add_vert({0, 1, 0});
    triangle->add_vert({100, 100, 100});
    triangle->add_vert({200, 200, 200});
    triangle->add_face({0, 1, 2});
    triangle->add_face({0, 2, 3});
    triangle->face_group = {0, -1};
    triangle->vertex_groups = {{group_name, std::vector<float>(5, 0.5f)}};
    attach_mesh(*visible, triangle);
  }

  bool capture() {
    RecordMap records;
    const bool encoded = collab_scene::encode(source.clone(), {}, ids, records, error);
    CHECK(encoded && !records.count("scene/opaque"));
    if (!encoded || records.count("scene/opaque")) return false;
    auto it = canonical.lower_bound(prefix);
    while (it != canonical.end() && it->first.compare(0, prefix.size(), prefix) == 0)
      it = canonical.erase(it);
    canonical[prefix + "name"] = "Assembly";
    for (const auto &[key, bytes] : records) canonical[prefix + key] = bytes;
    return true;
  }

  std::string uuid(const GameObject &object) const {
    for (const auto &[key, id] : ids)
      if (id == object.id) return key;
    return {};
  }
};

const Revision *publish_view(ReplicaProjection &projection, const AccessPolicy &policy,
                             const AccessSession &session, const RecordMap &canonical,
                             const ProjectionCodecs &codecs = {}) {
  std::string error;
  const bool ok = projection.update(policy, session, canonical, codecs, error);
  if (!ok) std::printf("    projection error: %s\n", error.c_str());
  CHECK(ok);
  const auto *revision = projection.find(policy, session, projection.head(policy, session));
  CHECK(revision && !revision->id.empty());
  return revision;
}

bool reopen_scene(const Revision &revision, Scene &guest) {
  RecordMap records;
  for (const auto &[key, bytes] : revision.records) {
    if (key.compare(0, prefix.size(), prefix) == 0 && key != prefix + "name")
      records.emplace(key.substr(prefix.size()), bytes);
  }
  collab_scene::Ids ids;
  std::string error;
  const bool ok = collab_scene::apply_remote(records, ids, guest, error);
  if (!ok) std::printf("    projected scene error: %s\n", error.c_str());
  CHECK(ok);
  return ok;
}

void check_private_bytes(const Revision &revision, const SceneFixture &fixture,
                         const std::string &canonical_tip) {
  std::string wire;
  CHECK(encode_revision(revision, wire));
  for (const auto &secret : {project_id, canonical_tip, fixture.uuid(*fixture.hidden), fixture.uuid(*fixture.child),
                            fixture.hidden->name, hidden_child, group_name, std::string("Private shared frame source"),
                            std::string("assets/files/Secret/roof.png"), std::string("Private roof image bytes"),
                            std::string("internal/roster"), std::string("Private membership metadata")}) {
    CHECK(!secret.empty());
    CHECK(wire.find(secret) == wire.npos);
  }
}

std::string transform_key(const SceneFixture &fixture, const GameObject &object) {
  return prefix + "scene/transform/" + fixture.uuid(object);
}

std::string transform_marker(const SceneFixture &fixture, const GameObject &object) {
  return "access/transform/" + scene_id + "/" + fixture.uuid(object);
}

std::string replace_transform_token(std::string line, size_t index, const std::string &replacement) {
  auto first = line.find(' ') + 1;
  while (index-- > 0) first = line.find(' ', first) + 1;
  const auto end = line.find_first_of(" \n", first);
  line.replace(first, end - first, replacement);
  return line;
}

Change translate_x(const SceneFixture &fixture, const GameObject &object, const std::string &x) {
  const auto key = transform_key(fixture, object);
  const auto &before = fixture.canonical.at(key);
  return {key, before, replace_transform_token(before, 0, x)};
}

void check_transform_refused(const ReplicaProjection &projection, const AccessPolicy &policy,
                             const AccessSession &session, const RecordMap &canonical,
                             const std::string &displayed_head, const Edit &draft) {
  std::string error;
  const RecordMap before = canonical;
  Edit output{{{"sentinel/state", "original", "keep"}}};
  CHECK(!projection.authorize_transforms(policy, session, canonical, displayed_head, draft, output, error));
  CHECK(output.changes.size() == 1 && output.changes.front().key == "sentinel/state" &&
        output.changes.front().after == Value{"keep"});
  CHECK(canonical == before);
}

}  // namespace

void run_collab_access_tests() {
  test("Collaboration permissions: closest scene or folder rule wins, with named rules first at that scope", [] {
    AccessPolicy policy;
    const std::string parent_id = "aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa";
    const std::string child_id = "bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb";
    const auto parent = scene_access_path(scene_id, {parent_id});
    const auto child = scene_access_path(scene_id, {parent_id, child_id});
    const auto folder = folder_access_path("Models/Approved");
    CHECK(!parent.empty() && !child.empty() && !folder.empty());
    if (parent.empty() || child.empty() || folder.empty()) return;
    const auto unconfigured = policy.bind("guest-1", "artist");
    CHECK(policy.effective(unconfigured, child) == AccessLevel::Hidden);

    CHECK(policy.set_named_rule("project", "guest-1", AccessLevel::Read));
    CHECK(policy.set_role_rule("project", "artist", AccessLevel::View));
    CHECK(policy.set_role_rule(parent.back(), "artist", AccessLevel::Write));
    CHECK(policy.set_named_rule(parent.back(), "guest-2", AccessLevel::Hidden));
    CHECK(policy.set_role_rule(folder.back(), "artist", AccessLevel::Read));
    CHECK(policy.set_named_rule(folder.back(), "guest-1", AccessLevel::View));

    const auto guest = policy.bind("guest-1", "artist");
    const auto other = policy.bind("guest-2", "artist");
    CHECK(policy.current(guest) && policy.current(other) && !policy.current(unconfigured));
    CHECK(policy.effective(guest, {"project"}) == AccessLevel::Read);
    CHECK(policy.effective(guest, child) == AccessLevel::Write);
    CHECK(policy.effective(other, child) == AccessLevel::Hidden);
    CHECK(policy.effective(guest, folder_access_path("Models/Approved/Props/cube.glb")) == AccessLevel::View);
    CHECK(policy.effective(other, folder_access_path("Models/Approved/Props/cube.glb")) == AccessLevel::Read);
    CHECK(policy.effective(other, folder_access_path("Models/ApprovedArchive/Props/cube.glb")) == AccessLevel::View);
    auto wrong_role = guest;
    wrong_role.role = "owner";
    CHECK(!policy.current(wrong_role));
    CHECK(policy.effective(wrong_role, child) == AccessLevel::Hidden);
    CHECK(policy.effective(guest, folder_access_path("Models/../Private")) == AccessLevel::Hidden);
    CHECK(policy.effective(guest, scene_access_path(scene_id, {parent_id, parent_id})) == AccessLevel::Hidden);
  });

  test("Collaboration permissions: write checks both move endpoints, all affected consumers, and the current epoch", [] {
    AccessPolicy policy;
    const auto source = folder_access_path("Shared/gear.obj");
    const auto destination = folder_access_path("Protected/gear.obj");
    const auto other = folder_access_path("Shared/gears_backup.obj");
    CHECK(!source.empty() && !destination.empty() && !other.empty());
    if (source.empty() || destination.empty() || other.empty()) return;
    CHECK(policy.set_role_rule("assets", "artist", AccessLevel::Write));
    CHECK(policy.set_role_rule("assets/Protected", "artist", AccessLevel::Read));
    auto artist = policy.bind("artist-one", "artist");
    CHECK(policy.can_move(artist, source, other));
    CHECK(!policy.can_move(artist, source, destination));
    CHECK(!policy.can_move(artist, destination, source));
    CHECK(policy.shared_level(artist, {source, destination}) == AccessLevel::Read);
    CHECK(policy.shared_level(artist, {}) == AccessLevel::Hidden);

    const Edit draft{{{"assets/files/Shared/gear.obj", "old geometry", "offline work"}}};
    const WriteScopes one_file = [&](const Change &change, std::vector<AccessPath> &scopes) {
      if (change.key != draft.changes.front().key) return false;
      scopes = {source};
      return true;
    };
    const WriteScopes move_or_alias = [&](const Change &, std::vector<AccessPath> &scopes) {
      scopes = {source, destination};
      return true;
    };
    CHECK(authorize_edit(policy, artist, draft, one_file));
    CHECK(!authorize_edit(policy, artist, draft, move_or_alias));
    CHECK(!authorize_edit(policy, artist, Edit{{{"assets/files/unknown.obj", {}, "unknown"}}}, one_file));
    CHECK(policy.set_named_rule("assets/Shared", artist.principal, AccessLevel::View));
    CHECK(!authorize_edit(policy, artist, draft, one_file));
    artist = policy.bind("artist-one", "artist");
    CHECK(!authorize_edit(policy, artist, draft, one_file));
    CHECK(draft.changes.front().after == Value{"offline work"});

    const auto scene_source = scene_access_path(scene_id, {"632ee86c-ae9a-445d-8d2e-6e61efe75652"});
    const auto scene_destination = scene_access_path(scene_id, {"d4bdeb2a-2885-4976-acef-19a303a4fcc4"});
    CHECK(!scene_source.empty() && !scene_destination.empty());
    if (scene_source.empty() || scene_destination.empty()) return;
    CHECK(policy.set_role_rule("scenes", "artist", AccessLevel::Write));
    CHECK(policy.set_role_rule(scene_destination.back(), "artist", AccessLevel::View));
    artist = policy.bind("artist-one", "artist");
    CHECK(!policy.can_move(artist, scene_source, scene_destination));
    CHECK(!policy.can_move(artist, scene_destination, scene_source));
    CHECK(policy.effective(artist, scene_source) == AccessLevel::Write);
  });

  test("Collaboration permissions: guests can render filtered geometry and can only fetch their own ancestry", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "viewer", AccessLevel::View));
    const auto hidden = scene_access_path(scene_id, {fixture.uuid(*fixture.hidden)});
    CHECK(!hidden.empty());
    if (hidden.empty()) return;
    CHECK(policy.set_role_rule(hidden.back(), "viewer", AccessLevel::Hidden));
    const auto guest = policy.bind("viewer-one", "viewer");
    ReplicaProjection live;
    const auto canonical_initial = revision_id({}, fixture.canonical);
    const Revision *first = publish_view(live, policy, guest, fixture.canonical);
    if (!first) return;
    const auto live_initial = first->id;
    CHECK(first->parents.empty() && live_initial != canonical_initial);
    check_private_bytes(*first, fixture, canonical_initial);

    Scene displayed;
    if (!reopen_scene(*first, displayed)) return;
    CHECK(!displayed.find_by_name(hidden_name) && !displayed.find_by_name(hidden_child));
    const auto *shared = displayed.find_by_name(shared_name);
    CHECK(shared && !shared->get<MeshFilter>());
    const auto *object = displayed.find_by_name(public_name);
    const auto *filter = object ? object->get<MeshFilter>() : nullptr;
    CHECK(filter && filter->mesh && object->get<MeshRenderer>());
    if (!filter || !filter->mesh) return;
    CHECK(filter->mesh->render_mesh().indices.size() == 3);
    CHECK(filter->mesh->vert_count() == 3 && filter->mesh->vertex_groups.empty());

    fixture.hidden->name = "Hidden rebuilt roof mechanism";
    if (!fixture.capture()) return;
    const auto hidden_tip = revision_id({canonical_initial}, fixture.canonical);
    const Revision *after_hidden_edit = publish_view(live, policy, guest, fixture.canonical);
    CHECK(after_hidden_edit && after_hidden_edit->id == live_initial);
    CHECK(!live.find(policy, guest, hidden_tip));

    fixture.visible->set_local_position({3, 0, 0});
    if (!fixture.capture()) return;
    const auto canonical_tip = revision_id({hidden_tip}, fixture.canonical);
    const Revision *after_visible_edit = publish_view(live, policy, guest, fixture.canonical);
    if (!after_visible_edit) return;
    CHECK(after_visible_edit->id != live_initial);
    CHECK(after_visible_edit->parents == std::vector<std::string>{live_initial});
    check_private_bytes(*after_visible_edit, fixture, canonical_tip);
    CHECK(live.find(policy, guest, live_initial) && !live.find(policy, guest, canonical_tip));

    const auto late_guest = policy.bind("viewer-two", "viewer");
    ReplicaProjection late_join;
    const Revision *fresh = publish_view(late_join, policy, late_guest, fixture.canonical);
    if (!fresh) return;
    CHECK(fresh->parents.empty());
    CHECK(fresh->id != after_visible_edit->id);
    CHECK(record_value(fresh->records, "project/id") != record_value(after_visible_edit->records, "project/id"));
    check_private_bytes(*fresh, fixture, canonical_tip);
    CHECK(!late_join.find(policy, late_guest, live_initial));
    CHECK(!live.find(policy, late_guest, live_initial));
    CHECK(!late_join.find(policy, guest, fresh->id));
  });

  test("Collaboration permissions: narrowed access closes the old stream and previously delivered data stays local", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "viewer", AccessLevel::View));
    const auto guest = policy.bind("viewer-one", "viewer");
    ReplicaProjection before;
    const Revision *initial = publish_view(before, policy, guest, fixture.canonical);
    if (!initial) return;
    const Revision saved = *initial;

    const auto scene = scene_access_path(scene_id);
    CHECK(!scene.empty());
    if (scene.empty()) return;
    CHECK(policy.set_named_rule(scene.back(), guest.principal, AccessLevel::Hidden));
    CHECK(!policy.current(guest));
    CHECK(before.head(policy, guest).empty() && !before.find(policy, guest, saved.id));
    std::string error;
    CHECK(!before.update(policy, guest, fixture.canonical, {}, error));
    const auto after = policy.bind("viewer-one", "viewer");
    CHECK(before.head(policy, after).empty() && !before.update(policy, after, fixture.canonical, {}, error));

    ReplicaProjection fresh;
    const Revision *restricted = publish_view(fresh, policy, after, fixture.canonical);
    if (!restricted) return;
    CHECK(restricted->parents.empty() && restricted->records.lower_bound("scenes/") == restricted->records.end());
    CHECK(!fresh.find(policy, after, saved.id));
    Scene retained;
    if (reopen_scene(saved, retained)) CHECK(retained.find_by_name(public_name));
  });

  test("Collaboration permissions: opaque scenes and unclassified assets fail closed", [] {
    Scene source;
    source.create("Private opaque scene")->add<Rigidbody>();
    collab_scene::Ids ids;
    RecordMap native;
    std::string error;
    CHECK(collab_scene::encode(source.clone(), {}, ids, native, error));
    CHECK(native.count("scene/opaque") == 1);
    RecordMap canonical{{"project/id", project_id},
                        {prefix + "name", "Private opaque scene label"},
                        {"extensions/unclassified", "Private opaque extension bytes"},
                        {"assets/files/Public/plain.txt", "Raw public authoring file bytes"},
                        {"assets/files/Public/embedded.blend", "Unclassified container source bytes"},
                        {"assets/files/Hidden/forced.txt", "Private containing folder"},
                        {"assets/files/Public/../escape.txt", "Invalid path bytes"}};
    for (const auto &[key, value] : native) canonical[prefix + key] = value;

    const std::string external_scene = "c15d53e5fb43b6a2378c30652f81f2b2";
    const auto external_prefix = "scenes/" + external_scene + "/";
    Scene unclassified;
    auto *item = unclassified.create("Private external material object");
    attach_mesh(*item, primitives::cube(1.0f));
    auto material = std::make_shared<Material>();
    material->asset_path = "Materials/unclassified.mat";
    material->base_map.path = "Private/unclassified.png";
    item->get<MeshRenderer>()->materials = {material};
    collab_scene::Ids external_ids;
    RecordMap external;
    CHECK(collab_scene::encode(unclassified.clone(), {}, external_ids, external, error));
    CHECK(!external.count("scene/opaque"));
    canonical[external_prefix + "name"] = "Private external scene label";
    for (const auto &[key, value] : external) canonical[external_prefix + key] = value;

    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "reader", AccessLevel::Read));
    CHECK(policy.set_role_rule("assets/Hidden", "reader", AccessLevel::Hidden));
    CHECK(policy.set_named_rule("assets/Hidden/forced.txt", "guest-one", AccessLevel::Read));
    const auto guest = policy.bind("guest-one", "reader");
    ReplicaProjection projection;
    const auto *first = publish_view(projection, policy, guest, canonical);
    if (!first) return;
    CHECK(first->records.size() == 2 && first->records.count("project/id") &&
          record_value(first->records, "project/view-only") == std::string("1"));

    ProjectionCodecs codecs;
    std::vector<std::string> considered;
    codecs.asset = [&](const std::string &path, const RecordMap &, const AccessPolicy &, const AccessSession &,
                       std::string &replacement) {
      considered.push_back(path);
      if (path != "Public/plain.txt") return false;
      replacement = "Regenerated display bytes";
      return true;
    };
    const auto *next = publish_view(projection, policy, guest, canonical, codecs);
    if (!next) return;
    CHECK(next->records.size() == 3 && record_value(next->records, "project/view-only") == std::string("1"));
    CHECK(record_value(next->records, "assets/files/Public/plain.txt") == Value{"Regenerated display bytes"});
    const std::vector<std::string> expected{"Public/embedded.blend", "Public/plain.txt"};
    CHECK(considered == expected);
    std::string wire;
    CHECK(encode_revision(*next, wire));
    for (const auto &[key, value] : canonical) {
      if (key != "assets/files/Public/plain.txt") CHECK(wire.find(key) == wire.npos || key == "project/id");
      CHECK(wire.find(value) == wire.npos);
    }
  });

  test("Collaboration permissions: a visible child does not disclose its hidden scene identity", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    AccessPolicy policy;
    const auto path = scene_access_path(scene_id, {fixture.uuid(*fixture.visible)});
    CHECK(!path.empty());
    if (path.empty()) return;
    CHECK(policy.set_named_rule(path.back(), "guest-one", AccessLevel::View));
    const auto guest = policy.bind("guest-one", "viewer");
    ReplicaProjection projection;
    const auto *head = publish_view(projection, policy, guest, fixture.canonical);
    if (!head) return;
    std::string wire;
    CHECK(encode_revision(*head, wire));
    CHECK(wire.find(public_name) != wire.npos);
    CHECK(wire.find(scene_id) == wire.npos);
    CHECK(wire.find(fixture.canonical.at(prefix + "name")) == wire.npos);
    CHECK(wire.find(hidden_name) == wire.npos && wire.find(shared_name) == wire.npos);
  });

  test("Collaboration permissions: ancestry cannot restore a mesh that has moved into hidden ownership", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "viewer", AccessLevel::View));
    const auto hidden = scene_access_path(scene_id, {fixture.uuid(*fixture.hidden)});
    CHECK(!hidden.empty());
    if (hidden.empty()) return;
    CHECK(policy.set_role_rule(hidden.back(), "viewer", AccessLevel::Hidden));
    const auto guest = policy.bind("guest-one", "viewer");
    ReplicaProjection projection;
    const auto *first = publish_view(projection, policy, guest, fixture.canonical);
    if (!first) return;
    const Revision retained = *first;
    // Keep the canonical visible slot key stable throughout the ownership change.
    const auto mesh_key = prefix + "scene/mesh/" + fixture.uuid(*fixture.visible) + "-0";
    CHECK(fixture.canonical.count(mesh_key) == 1);
    const auto public_geometry = record_value(fixture.canonical, mesh_key);

    // The old mesh now belongs only to a hidden object.
    auto *visible_filter = fixture.visible->get<MeshFilter>();
    fixture.child->get<MeshFilter>()->mesh = visible_filter->mesh;
    visible_filter->mesh = primitives::cube(1.0f);
    if (!fixture.capture()) return;
    CHECK(fixture.canonical.count(mesh_key) == 1);
    CHECK(record_value(fixture.canonical, mesh_key) != public_geometry);
    const auto *current = publish_view(projection, policy, guest, fixture.canonical);
    if (!current) return;
    CHECK(current->id != retained.id);
    Scene displayed;
    if (!reopen_scene(*current, displayed)) return;
    const auto *cube = displayed.find_by_name(public_name);
    const auto *mesh = cube ? cube->get<MeshFilter>() : nullptr;
    CHECK(mesh && mesh->mesh && mesh->mesh->render_mesh().indices.size() == 36);
    CHECK(current->parents.empty());
    CHECK(!projection.find(policy, guest, retained.id));
  });


  test("Collaboration permissions: View omits non-solid and unevaluated mesh geometry", [] {
    Scene source;
    const auto cube_for = [&](const char *name, GameObject *parent = nullptr) {
      auto *object = source.create(name, parent);
      attach_mesh(*object, primitives::cube(1.0f));
      return object;
    };
    auto *control = cube_for("Visible solid");
    auto *without_renderer = source.create("Mesh without renderer");
    without_renderer->add<MeshFilter>()->mesh = primitives::cube(2.0f);
    cube_for("Renderer disabled")->get<MeshRenderer>()->enabled = false;
    cube_for("Filter disabled")->get<MeshFilter>()->enabled = false;
    auto *inactive_parent = source.create("Inactive group");
    inactive_parent->active = false;
    cube_for("Inactive group child", inactive_parent);
    cube_for("Bounds display")->get<MeshRenderer>()->display_as = 2;
    cube_for("Wire display")->get<MeshRenderer>()->display_as = 1;
    cube_for("Wire overlay")->get<MeshRenderer>()->show_wireframe = true;
    cube_for("Excluded from render")->get<MeshRenderer>()->show_in_renders = false;
    cube_for("Custom material")->get<MeshRenderer>()->materials = {std::make_shared<Material>()};
    auto *shaped = cube_for("Evaluated shape");
    auto &basis = *shaped->get<MeshFilter>()->mesh;
    const std::string shape_name = "Private basis offset";
    basis.shape_keys = {{shape_name, std::vector<Vec3>(basis.vert_count(), Vec3{4, 0, 0})}};
    shaped->get<MeshRenderer>()->set_shape_weight(shape_name, 0.75f);

    auto *shared_solid = cube_for("Shared solid");
    auto *shared_bounds = source.create("Shared bounds");
    attach_mesh(*shared_bounds, shared_solid->get<MeshFilter>()->mesh);
    shared_bounds->get<MeshRenderer>()->display_as = 2;
    CHECK(control->get<MeshFilter>()->mesh != shared_solid->get<MeshFilter>()->mesh);

    collab_scene::Ids ids;
    RecordMap native;
    std::string error;
    const bool encoded = collab_scene::encode(source.clone(), {}, ids, native, error);
    CHECK(encoded && !native.count("scene/opaque"));
    if (!encoded || native.count("scene/opaque")) return;
    RecordMap canonical{{"project/id", project_id}, {prefix + "name", "Display Test"}};
    for (const auto &[key, value] : native) canonical.emplace(prefix + key, value);

    Scene complete;
    if (!reopen_scene({revision_id({}, canonical), {}, canonical}, complete)) return;
    const auto *decoded_shape = complete.find_by_name("Evaluated shape");
    CHECK(decoded_shape && decoded_shape->get<MeshFilter>() && decoded_shape->get<MeshRenderer>());
    if (!decoded_shape || !decoded_shape->get<MeshFilter>() || !decoded_shape->get<MeshRenderer>()) return;
    const auto *evaluated = decoded_shape->evaluated_mesh();
    const auto &decoded_basis = decoded_shape->get<MeshFilter>()->mesh;
    CHECK(decoded_basis && evaluated && !evaluated->positions.empty());
    if (!decoded_basis || !evaluated || evaluated->positions.empty()) return;
    CHECK_NEAR(evaluated->positions.front().x - decoded_basis->positions.front().x, 3.0f, 1e-5f);

    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "viewer", AccessLevel::View));
    const auto guest = policy.bind("guest-one", "viewer");
    ReplicaProjection projection;
    const auto *head = publish_view(projection, policy, guest, canonical);
    if (!head) return;
    std::string wire;
    CHECK(encode_revision(*head, wire));
    Revision received;
    const bool decoded = decode_revision(wire, received);
    CHECK(decoded);
    if (!decoded) return;
    CHECK(wire.find(shape_name) == wire.npos);
    const auto mesh_prefix = prefix + "scene/mesh/";
    const auto mesh_records = [&](const RecordMap &records) {
      return std::count_if(records.begin(), records.end(), [&](const auto &item) {
        return item.first.compare(0, mesh_prefix.size(), mesh_prefix) == 0;
      });
    };
    CHECK(mesh_records(canonical) == 12);
    CHECK(mesh_records(received.records) == 1);

    Scene visible;
    if (!reopen_scene(received, visible)) return;
    const auto *solid = visible.find_by_name("Visible solid");
    const auto *filter = solid ? solid->get<MeshFilter>() : nullptr;
    CHECK(filter && filter->mesh && solid->get<MeshRenderer>());
    if (filter && filter->mesh) CHECK(filter->mesh->render_mesh().indices.size() == 36);
    for (const char *name : {"Mesh without renderer", "Renderer disabled", "Filter disabled", "Inactive group child",
                             "Bounds display", "Wire display", "Wire overlay", "Excluded from render", "Evaluated shape",
                             "Shared solid", "Shared bounds", "Custom material"}) {
      const auto *object = visible.find_by_name(name);
      CHECK(object && (!object->get<MeshFilter>() || !object->get<MeshFilter>()->mesh));
    }
  });


  test("Collaboration permissions: a guest with Write publishes in-place transforms against the displayed revision", [] {
    SceneFixture fixture;
    fixture.child->set_local_position({1, 0, 0});
    if (!fixture.capture()) return;
    std::string error;
    Project host(std::filesystem::u8path(test_dir()) / ("0737-transforms-" + new_collaboration_id()));
    const bool seeded = host.open(error) && host.create(project_id, "Engineering", error) &&
                        host.apply(record_difference(host.records(), fixture.canonical), error);
    CHECK(seeded && host.records() == fixture.canonical);
    if (!seeded) return;
    const auto canonical_head = host.head();

    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "artist", AccessLevel::View));
    const auto parent_scope = scene_access_path(scene_id, {fixture.uuid(*fixture.hidden)});
    const auto object_scope = scene_access_path(scene_id, {fixture.uuid(*fixture.visible)});
    CHECK(!parent_scope.empty() && !object_scope.empty());
    if (parent_scope.empty() || object_scope.empty()) return;
    CHECK(policy.set_named_rule(parent_scope.back(), "guest-one", AccessLevel::Write));
    CHECK(policy.set_named_rule(object_scope.back(), "guest-one", AccessLevel::Write));
    const auto guest = policy.bind("guest-one", "artist");
    ReplicaProjection projection;
    const auto *displayed = publish_view(projection, policy, guest, host.records());
    if (!displayed) return;
    CHECK(record_value(displayed->records, transform_marker(fixture, *fixture.hidden)) == Value{"1"});
    CHECK(record_value(displayed->records, transform_marker(fixture, *fixture.child)) == Value{"1"});
    CHECK(record_value(displayed->records, transform_marker(fixture, *fixture.visible)) == Value{"1"});
    const auto displayed_head = displayed->id;
    const Edit draft{{translate_x(fixture, *fixture.hidden, "3"), translate_x(fixture, *fixture.visible, "5")}};
    Edit authorized;
    const bool accepted = projection.authorize_transforms(
        policy, guest, host.records(), displayed_head, draft, authorized, error);
    CHECK(accepted && authorized.changes.size() == 2 && host.head() == canonical_head);
    if (!accepted) return;
    RecordMap expected = host.records();
    for (const auto &change : draft.changes) expected[change.key] = *change.after;
    const auto committed_id = revision_id({canonical_head}, expected);
    const bool committed = host.apply(authorized, error, committed_id);
    CHECK(committed && host.head() == committed_id && host.records() == expected);
    if (!committed) return;

    Revision persisted;
    const bool read = host.store().read_revision(committed_id, persisted, error);
    CHECK(read && persisted.parents == std::vector<std::string>{canonical_head});
    if (!read) return;
    Scene applied;
    if (!reopen_scene(persisted, applied)) return;
    const auto *parent = applied.find_by_name(hidden_name);
    const auto *child = applied.find_by_name(hidden_child);
    const auto *object = applied.find_by_name(public_name);
    CHECK(parent && child && object && child->parent == parent);
    if (parent && child && object) {
      CHECK_NEAR(parent->world_position().x, 3, 1e-6f);
      CHECK_NEAR(child->world_position().x, 4, 1e-6f);
      CHECK_NEAR(object->world_position().x, 5, 1e-6f);
    }
    check_transform_refused(projection, policy, guest, host.records(), displayed_head, draft);
    const auto *current = publish_view(projection, policy, guest, host.records());
    if (!current) return;
    CHECK(current->id != displayed_head && current->parents == std::vector<std::string>{displayed_head});
    check_transform_refused(projection, policy, guest, host.records(), displayed_head, draft);
    check_transform_refused(projection, policy, guest, host.records(), current->id, draft);
    CHECK(!host.apply(authorized, error, committed_id) && host.head() == committed_id);
  });

  test("Collaboration permissions: a transform requires Write on the object and each affected descendant", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    const auto child_scope = scene_access_path(scene_id, {fixture.uuid(*fixture.hidden), fixture.uuid(*fixture.child)});
    CHECK(!child_scope.empty());
    if (child_scope.empty()) return;
    for (const auto level : {AccessLevel::Hidden, AccessLevel::View, AccessLevel::Read}) {
      AccessPolicy policy;
      CHECK(policy.set_role_rule("project", "artist", AccessLevel::Write));
      CHECK(policy.set_role_rule(child_scope.back(), "artist", level));
      const auto guest = policy.bind("guest-one", "artist");
      ReplicaProjection projection;
      const auto *displayed = publish_view(projection, policy, guest, fixture.canonical);
      if (!displayed) return;
      CHECK(!displayed->records.count(transform_marker(fixture, *fixture.hidden)));
      CHECK(!displayed->records.count(transform_marker(fixture, *fixture.child)));
      CHECK(displayed->records.count(transform_marker(fixture, *fixture.visible)) == 1);
      CHECK(displayed->records.count(transform_key(fixture, *fixture.child)) ==
            (level == AccessLevel::Hidden ? 0u : 1u));
      const auto parent_edit = translate_x(fixture, *fixture.hidden, "3");
      const auto child_edit = translate_x(fixture, *fixture.child, "3");
      const auto allowed_edit = translate_x(fixture, *fixture.visible, "3");
      check_transform_refused(projection, policy, guest, fixture.canonical, displayed->id, Edit{{parent_edit}});
      check_transform_refused(projection, policy, guest, fixture.canonical, displayed->id, Edit{{child_edit}});
      check_transform_refused(projection, policy, guest, fixture.canonical, displayed->id,
                              Edit{{allowed_edit, child_edit}});
    }
  });

  test("Collaboration permissions: detached and aliased transforms are visible without an edit marker", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    const auto root = scene_access_path(scene_id);
    const auto parent = scene_access_path(scene_id, {fixture.uuid(*fixture.hidden)});
    const auto child = scene_access_path(scene_id, {fixture.uuid(*fixture.hidden), fixture.uuid(*fixture.child)});
    const auto visible = scene_access_path(scene_id, {fixture.uuid(*fixture.visible)});
    CHECK(!root.empty() && !parent.empty() && !child.empty() && !visible.empty());
    if (root.empty() || parent.empty() || child.empty() || visible.empty()) return;
    AccessPolicy policy;
    CHECK(policy.set_role_rule(parent.back(), "artist", AccessLevel::Hidden));
    CHECK(policy.set_role_rule(child.back(), "artist", AccessLevel::Write));
    CHECK(policy.set_role_rule(visible.back(), "artist", AccessLevel::Write));
    for (const auto scene_level : {AccessLevel::View, AccessLevel::Hidden}) {
      CHECK(policy.set_role_rule(root.back(), "artist", scene_level));
      const auto guest = policy.bind("guest-one", "artist");
      ReplicaProjection projection;
      const auto *displayed = publish_view(projection, policy, guest, fixture.canonical);
      if (!displayed) return;
      const auto edit = translate_x(fixture, *fixture.child, "2");
      const auto visible_edit = translate_x(fixture, *fixture.visible, "2");
      if (scene_level == AccessLevel::View) {
        CHECK(!displayed->records.count(transform_marker(fixture, *fixture.child)));
        CHECK(displayed->records.count(transform_marker(fixture, *fixture.visible)) == 1);
        Scene detached;
        if (!reopen_scene(*displayed, detached)) return;
        const auto *shown_child = detached.find_by_name(hidden_child);
        CHECK(shown_child && !shown_child->parent);
        check_transform_refused(projection, policy, guest, fixture.canonical, displayed->id, Edit{{edit}});
        continue;
      }

      CHECK(!displayed->records.count(transform_marker(fixture, *fixture.visible)));
      const auto identity = "/scene/transform/" + fixture.uuid(*fixture.visible);
      const auto alias = std::find_if(displayed->records.begin(), displayed->records.end(), [&](const auto &entry) {
        return entry.first.find(identity) != entry.first.npos;
      });
      CHECK(alias != displayed->records.end() && alias->first != visible_edit.key);
      if (alias != displayed->records.end()) {
        check_transform_refused(projection, policy, guest, fixture.canonical, displayed->id,
                                Edit{{{alias->first, alias->second, visible_edit.after}}});
      }
      CHECK(std::none_of(displayed->records.begin(), displayed->records.end(), [](const auto &entry) {
        return entry.first.find("access/transform/") == 0;
      }));
      check_transform_refused(projection, policy, guest, fixture.canonical, displayed->id, Edit{{visible_edit}});
    }
  });

  test("Collaboration permissions: malformed, forged, stale and mixed transform proposals cannot publish", [] {
    SceneFixture fixture;
    if (!fixture.capture()) return;
    AccessPolicy policy;
    CHECK(policy.set_role_rule("project", "artist", AccessLevel::Write));
    const auto guest = policy.bind("guest-one", "artist");
    ReplicaProjection projection;
    const auto *displayed = publish_view(projection, policy, guest, fixture.canonical);
    if (!displayed) return;
    const auto head = displayed->id;
    const auto legal = translate_x(fixture, *fixture.visible, "3");
    const Edit draft{{legal}};
    std::string draft_bytes, error;
    CHECK(encode_edit(draft, draft_bytes));
    Edit validated;
    CHECK(projection.authorize_transforms(policy, guest, fixture.canonical, head, draft, validated, error));
    for (const auto &invalid : {std::string{"invalid\n"}, *legal.after + "object 25 0\n", std::string(513, '1'),
                                replace_transform_token(*legal.after, 0, "nan"),
                                replace_transform_token(*legal.after, 0, "inf"),
                                replace_transform_token(*legal.after, 0, "1e39"),
                                replace_transform_token(*legal.after, 6, "0")}) {
      check_transform_refused(projection, policy, guest, fixture.canonical, head,
                              Edit{{{legal.key, legal.before, invalid}}});
    }
    check_transform_refused(projection, policy, guest, fixture.canonical, head,
                            Edit{{{legal.key, legal.before, {}}}});
    check_transform_refused(projection, policy, guest, fixture.canonical, head,
                            Edit{{{legal.key, {}, legal.after}}});
    check_transform_refused(projection, policy, guest, fixture.canonical, head,
                            Edit{{legal, {prefix + "name", "Assembly", "Replacement"}}});
    check_transform_refused(projection, policy, guest, fixture.canonical, head, Edit{{legal, legal}});
    check_transform_refused(projection, policy, guest, fixture.canonical, head,
                            Edit{{{prefix + "scene/transform/00000000-0000-0000-0000-000000000000",
                                   legal.before, legal.after}}});
    check_transform_refused(projection, policy, guest, fixture.canonical, head,
                            Edit{{{"scenes/00000000000000000000000000000000/" + legal.key.substr(prefix.size()),
                                   legal.before, legal.after}}});
    check_transform_refused(projection, policy, guest, fixture.canonical,
                            revision_id({}, fixture.canonical), draft);

    auto drifted = fixture.canonical;
    drifted["internal/roster"] = "Changed opaque data";
    CHECK(record_value(drifted, legal.key) == legal.before);
    check_transform_refused(projection, policy, guest, drifted, head, draft);

    fixture.source.set_parent(fixture.visible, fixture.hidden, -1, false);
    if (!fixture.capture()) return;
    CHECK(record_value(fixture.canonical, legal.key) == legal.before);
    check_transform_refused(projection, policy, guest, fixture.canonical, head, draft);
    const auto *reparented = publish_view(projection, policy, guest, fixture.canonical);
    if (!reparented) return;
    const auto current_head = reparented->id;
    CHECK(current_head != head);
    check_transform_refused(projection, policy, guest, fixture.canonical, head, draft);
    CHECK(policy.set_role_rule("project", "artist", AccessLevel::Read));
    check_transform_refused(projection, policy, guest, fixture.canonical, current_head, draft);
    std::string recovered;
    CHECK(encode_edit(draft, recovered) && recovered == draft_bytes);
  });

}
