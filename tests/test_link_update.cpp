// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/json.h"
#include "../src/core/net_server.h"
#include "../src/scene/link_update.h"
#include "../src/scene/blockout_pair.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <thread>
#include <fstream>
#include <limits>
#include <random>
#include <set>

namespace {

// The base packet omits level. Only the explicit second level of this
// two-level fixture may count as lodmesh. Reject malformed or duplicate fields.
int wall_level(const Json &msg) {
  const bool base = msg["t"].str == "mesh";
  if (!base && msg["t"].str != "lodmesh") return -1;
  bool present = false;
  for (const auto &field : msg.obj) {
    if (field.first != "level") continue;
    if (present || field.second.number(-1) != (base ? 0 : 1)) return -1;
    present = true;
  }
  return base ? msg["level"].integer(0) : msg["level"].integer();
}

struct LinkedTriangle {
  link_identity::Scope scope{"project", "branch", "scene"};
  link_identity::Target target{scope, "41", "mesh", "mesh_41"};
  std::string stream = link_identity::keys(scope, target)->level_mesh;
  RevisionJournal journal{stream};
  MeshPtr live = std::make_shared<Mesh>();
  std::vector<Vec2> lightmap{{0, 0}, {1, 0}, {0, 1}};
  MeshRenderer renderer;
  Mesh incoming;

  LinkedTriangle() {
    renderer.materials = {default_material(), std::make_shared<Material>()};
    live->positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    live->corner_verts = {0, 1, 2};
    live->face_offsets = {0, 3};
    live->uvs = lightmap;
    live->face_material = {1};
    incoming = *live;
    incoming.positions[1].x = 2;
  }

  RevisionResult send(uint64_t revision, const std::vector<Vec2> *uv1 = nullptr) {
    return link_update::upsert({*live, lightmap, renderer.materials.size(), journal}, scope, target, 0,
                               {stream, revision, "content"}, incoming, uv1);
  }
};

}  // namespace

void tests_link_update() {
  test("1475: linked placements retain mesh identity, renderer slots and both UV channels", [] {
    LinkedTriangle f;
    MeshFilter first, second;
    first.mesh = second.mesh = f.live;
    const auto slots = f.renderer.materials;
    const auto uid = f.live->uid.v;
    const auto version = f.live->version;
    f.incoming.uvs[0].x = 0.25f;
    auto uv1 = f.lightmap;
    uv1[0].x = 0.5f;
    CHECK(f.send(2, &uv1) == RevisionResult::Applied);
    CHECK(first.mesh == f.live && second.mesh == f.live && first.mesh->uid.v == uid);
    CHECK(second.mesh->positions[1].x == 2 && first.mesh->version == version + 1);
    CHECK(f.renderer.materials == slots && first.mesh->material_of(0) == 1);
    CHECK(f.send(2, &uv1) == RevisionResult::Replay);
    CHECK(f.send(1) == RevisionResult::Stale);
    CHECK(f.live->version == version + 1);
    f.incoming.uvs.clear();
    f.incoming.positions[1].x = 3;
    CHECK(f.send(3) == RevisionResult::Applied);
    CHECK(first.mesh->positions[1].x == 3 && first.mesh->uvs.at(0).x == 0.25f);
    CHECK(f.lightmap.at(0).x == 0.5f);
    f.incoming.positions.push_back({1, 1, 0});
    f.incoming.face_offsets = {0, 4};
    f.incoming.corner_verts = {0, 1, 3, 2};
    f.incoming.uvs = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    uv1 = f.incoming.uvs;
    CHECK(f.send(4, &uv1) == RevisionResult::Applied);
    CHECK(first.mesh->uid.v == uid && second.mesh->corner_count() == 4);
    CHECK(first.mesh->uvs.size() == 4 && f.lightmap.size() == 4);
  });

  test("1475: malformed or misrouted replacements leave the active mesh and revision intact", [] {
    LinkedTriangle f;
    auto version = f.live->version;
    f.incoming.face_material[0] = 2;
    CHECK(f.send(1) == RevisionResult::Failed);
    f.incoming.face_material[0] = 1;
    f.incoming.corner_verts[0] = 3;
    CHECK(f.send(1) == RevisionResult::Failed);
    f.incoming.corner_verts = {2, 1, 0};
    CHECK(f.send(1) == RevisionResult::Failed);
    f.incoming.corner_verts = {0, 1, 2};
    auto bad = f.lightmap;
    bad[0].x = std::numeric_limits<float>::quiet_NaN();
    CHECK(f.send(1, &bad) == RevisionResult::Failed);
    f.target.scope.branch = "elsewhere";
    CHECK(f.send(1) == RevisionResult::Invalid);
    CHECK(!f.journal.record() && f.live->version == version);
    CHECK(f.live->positions[1].x == 1 && f.lightmap.at(0).x == 0);
    f.target.scope = f.scope;
    CHECK(f.send(1) == RevisionResult::Applied);
  });

  test("1475: legacy full, LOD and deform frames remain unchanged through rename and copy", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    CHECK(g && g->mesh_filter());
    if (!g || !g->mesh_filter()) return;
    g->add<LODGroupComponent>()->levels = 2;
    CHECK(ed.livelink_start(0));
    auto *link = ed.livelink_for_test();
    if (!link || !link->running()) return;
    link->immediate_transport_for_test();  // Inject synthetic transport changes independently of saving.
    link->set_interval_for_test(0);
    net::LineClient client;
    CHECK(client.connect(link->port()));
    bool full = false, lod = false, deform = false;
    auto receive = [&] {
      ed.step_frame_headless();
      link->wait_meshes_for_test();
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const Json msg = parser.value();
        if (msg["id"].number() != double(g->id)) continue;
        const auto &kind = msg["t"].str;
        if (kind == "mesh") full = true;
        else if (kind == "lodmesh") lod = true;
        else if (kind == "deform") deform = true;
        else continue;
        CHECK(msg["meshSource"].str.empty() && !bytes.empty());
      }
    };
    for (int i = 0; i < 100 && !(full && lod); ++i) receive();
    CHECK(full && lod);
    g->name = "Renamed";
    auto &mesh = g->mesh_filter()->mesh;
    mesh = std::make_shared<Mesh>(*mesh);
    mesh->positions[0].x += 0.125f;
    mesh->touch();
    for (int i = 0; i < 100 && !deform; ++i) receive();
    CHECK(deform);
  });

  test("1475: shared sources follow actual references per level, rebind, deletion and reconnect", [] {
    Scene scene;
    auto *a = scene.create("Wall");
    auto *b = scene.create("Wall");
    auto *c = scene.create("Wall");
    const auto common = std::make_shared<Mesh>(LinkedTriangle{}.incoming);
    for (auto *g : {a, b, c}) {
      g->add<MeshFilter>()->mesh = common;
      g->add<MeshRenderer>();
      g->add<LODGroupComponent>()->levels = 3;
    }
    c->mesh_filter()->mesh = std::make_shared<Mesh>(*common);
    b->get<LODGroupComponent>()->ratio[2] = 0.15f;
    const link_identity::Scope scope{"project", "branch", "scene"};
    artist126::settings::Store store;
    auto routes = link_update::routes(scene, store, scope, {});
    CHECK(routes.at(b->id).owners[0] == a->id && routes.at(b->id).owners[1] == a->id);
    CHECK(routes.at(b->id).owners[2] == b->id && routes.at(c->id).owners[0] == c->id);
    CHECK(link_update::routes(scene, store, scope, {}) == routes);
    const auto key = link_identity::keys(scope, {scope, std::to_string(b->id), "mesh", link_update::source(b->id)});
    CHECK(key && store.set(artist126::settings::Scope::Object, key->placement, "instance_mode", "frozen"));
    routes = link_update::routes(scene, store, scope, routes);
    CHECK(routes.at(b->id).mode == link_instances::Mode::Frozen);
    CHECK(routes.at(b->id).owners[0] == a->id && routes.at(a->id).mode == link_instances::Mode::Follow);
    CHECK(key && store.reset(artist126::settings::Scope::Object, key->placement, "instance_mode"));
    b->mesh_filter()->mesh = c->mesh_filter()->mesh;
    routes = link_update::routes(scene, store, scope, routes);
    CHECK(routes.at(b->id).owners[0] == b->id && routes.at(c->id).owners[0] == b->id);
    scene.destroy(b);
    routes = link_update::routes(scene, store, scope, routes);
    CHECK(routes.size() == 2 && routes.at(c->id).owners[0] == c->id);
  });

  test("1475: switching Blockout representations keeps one placement and the visible geometry", [] {
    Editor ed;
    ed.init_headless(900, 600);
    ed.command("blockout new");
    ed.command("blockout wait");
    ed.step_frame_headless();
    ed.step_frame_headless();
    auto *piece = ed.selected_object();
    auto *source = piece ? blockout_of_piece(*piece) : nullptr;
    CHECK(source);
    if (!source) return;
    auto *mesh = blockout_pair::convert(ed.scene(), *source);
    CHECK(mesh);
    if (!mesh) return;
    CHECK(!link_update::placement(*source) && link_update::placement(*mesh) == source->id);
    CHECK(link_update::visible(ed.scene(), source->id) == mesh);
    CHECK(!link_update::visible(ed.scene(), mesh->id));
    CHECK(blockout_pair::show(ed.scene(), *mesh, true));
    CHECK(link_update::placement(*source) == source->id && !link_update::placement(*mesh));
    CHECK(link_update::visible(ed.scene(), source->id) == source);
  });

  test("1475: only the paired managed receiver gets source identity on a shared broadcast", [] {
    namespace disk = std::filesystem;
    const auto root = disk::temp_directory_path() / ("blendity-linked-" + std::to_string(std::random_device{}()));
    const bool created = disk::create_directory(root);
    CHECK(created);
    if (!created) return;
    const auto project = root / "project";
    const std::string scene(32, 'a');
    disk::create_directories(project / ".git");
    disk::create_directory(project / "room.ll125");
    std::ofstream(project / "room") << "scene";
    std::ofstream(project / ".git/HEAD") << "ref: refs/heads/main\n";
    std::ofstream(project / "room.ll125/identity") << scene;
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("create Cube");
    auto *g = ed.active_object_for_test();
    CHECK(g && g->mesh_filter());
    if (!g || !g->mesh_filter()) { disk::remove_all(root); return; }
    auto *copy = ed.scene().create("Placed wall");
    copy->add<MeshFilter>()->mesh = g->mesh_filter()->mesh;
    copy->add<MeshRenderer>()->main_material();
    g->add<LODGroupComponent>()->levels = 2;
    copy->add<LODGroupComponent>()->levels = 2;
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), (project / "room").u8string(), scene, 1);
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    net::LineClient managed, legacy;
    CHECK(managed.connect(link.port()) && legacy.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("ll125").str("1|receiver-a|ready|geometry126=1,managed127=1")
        .key("pair126").str(code).end();
    CHECK(managed.send(hello.out));
    bool plain = false;
    const uint64_t original = g->id;
    uint64_t watched = copy->id;
    uint64_t owner = original;
    std::set<int> sources, copies;
    std::string expected = "follow";
    auto read = [&](net::LineClient &client, bool opted_in) {
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const Json msg = parser.value();
        if (msg["t"].str != "mesh" && msg["t"].str != "lodmesh") continue;
        const auto id = uint64_t(msg["id"].number());
        if (id != original && id != watched) continue;
        if (!opted_in) {
          CHECK(msg["meshSource"].str.empty() && msg["instanceMode"].str.empty());
          plain = true;
          continue;
        }
        if (msg["meshSource"].str.empty()) continue;  // A late hello receives a fresh paired snapshot.
        const int level = wall_level(msg);
        CHECK(level >= 0 && !bytes.empty());
        if (level < 0) continue;
        CHECK(msg["meshSource"].str == link_update::source(owner));
        if (id == original) sources.insert(level);
        else {
          CHECK((owner == watched || sources.count(level) == 1) && msg["instanceMode"].str == expected);
          copies.insert(level);
        }
      }
    };
    double now = 0;
    auto receive = [&] {
      for (int i = 0; i < 100 && (copies.size() != 2 || !plain); ++i) {
        link.tick(ed.scene(), false, now += 0.05, nullptr, 1, scene);
        link.wait_meshes_for_test();
        read(managed, true);
        read(legacy, false);
      }
      CHECK(copies.count(0) && copies.count(1) && plain);
    };
    receive();
    const auto scope = link.instance_scope();
    const auto key = link_identity::keys(scope, {scope, std::to_string(copy->id), "mesh", link_update::source(g->id)});
    CHECK(key);
    artist126::settings::Store settings;
    uint64_t revision = 20;
    for (const char *mode : {"frozen", "follow", "unlinked"}) {
      if (!key) break;
      expected = mode;
      copies.clear();
      CHECK(settings.set(artist126::settings::Scope::Object, key->placement, "instance_mode", mode));
      link.texture_settings(settings, ++revision, true);
      receive();
    }
    // Use a separate follower. The previous placement is terminally unlinked.
    auto *survivor = ed.scene().create("Surviving wall");
    survivor->add<MeshFilter>()->mesh = g->mesh_filter()->mesh;
    survivor->add<MeshRenderer>()->main_material();
    survivor->add<LODGroupComponent>()->levels = 2;
    watched = survivor->id;
    expected = "follow";
    copies.clear();
    receive();  // First prove that both levels borrowed the original resource.

    // A separate copy of identical geometry is no longer a shared resource.
    survivor->mesh_filter()->mesh = mesh_copy(*g->mesh_filter()->mesh);
    owner = watched;
    copies.clear();
    receive();
    survivor->mesh_filter()->mesh = g->mesh_filter()->mesh;
    owner = original;
    copies.clear();
    receive();

    ed.scene().destroy(g);
    owner = watched;
    sources.clear();
    copies.clear();
    receive();  // No geometry edit. Both levels must be reissued under the surviving ID.
    CHECK(sources.empty());
    auto &edited = *mesh_make_mutable(survivor->mesh_filter()->mesh);
    edited.positions[0].x += 0.25f;
    edited.touch();
    copies.clear();
    receive();  // The next edit and its settled LOD must still use the new owner.
    CHECK(sources.empty());
    link.stop();
    disk::remove_all(root);
  });

  test("1475: only base geometry may omit the level in a two-level wall", [] {
    auto level = [](const std::string &line) {
      JsonParser parser{line.data(), line.data() + line.size()};
      const auto msg = parser.value();
      CHECK(parser.ok && parser.p == parser.e);
      return wall_level(msg);
    };
    CHECK(level(R"({"t":"mesh"})") == 0);
    CHECK(level(R"({"t":"mesh","level":0})") == 0);
    CHECK(level(R"({"t":"lodmesh","level":1})") == 1);
    CHECK(level(R"({"t":"mesh","level":1})") == -1);
    CHECK(level(R"({"t":"mesh","level":null})") == -1);
    CHECK(level(R"({"t":"lodmesh"})") == -1);
    CHECK(level(R"({"t":"lodmesh","level":0})") == -1);
    CHECK(level(R"({"t":"lodmesh","level":1.5})") == -1);
    CHECK(level(R"({"t":"lodmesh","level":"1"})") == -1);
    CHECK(level(R"({"t":"lodmesh","level":2})") == -1);
  });

  test("1475: a late paired snapshot repeats box groups and baked pages only for that socket", [] {
    namespace disk = std::filesystem;
    const auto root = disk::temp_directory_path() / ("blendity-replay-" + std::to_string(std::random_device{}()));
    const bool created = disk::create_directory(root);
    CHECK(created);
    if (!created) return;
    const auto project = root / "project";
    const std::string token(32, 'b');
    disk::create_directories(project / ".git");
    disk::create_directory(project / "room.ll125");
    std::ofstream(project / "room") << "scene";
    std::ofstream(project / ".git/HEAD") << "ref: refs/heads/main\n";
    std::ofstream(project / "room.ll125/identity") << token;

    Scene scene;
    auto *wall = scene.create("Wall");
    LinkedTriangle triangle;
    wall->add<MeshFilter>()->mesh = triangle.live;
    auto *renderer = wall->add<MeshRenderer>();
    renderer->materials = triangle.renderer.materials;
    renderer->contribute_gi = true;
    wall->add<ColliderComponent>()->fit = false;
    vg124::Member box;
    box.id = 11;
    box.owner = wall->id;
    vg124::Group group;
    group.id = 44;
    group.label = "Hall";
    group.members = {box.id};
    vg124::Group empty;
    empty.id = 45;
    empty.label = "Future room";
    scene.volume_groups = {{box}, {group, empty}, 1};
    LightingData bake;
    auto &page = bake.pages.emplace_back();
    page.width = page.height = 2;
    page.texels.assign(4, Vec3(0.5f));
    auto &entry = bake.entries[wall->id];
    entry.hash = lightmap_content_hash(*triangle.live, wall->world_matrix());
    entry.tri_uv = triangle.lightmap;
    bake.prepare_link_keys();
    const std::string key = std::to_string(bake.link_page(0));

    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), (project / "room").u8string(), token, 1);
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    auto connect = [&](net::LineClient &client, const std::string &app, bool pair) {
      CHECK(client.connect(link.port()));
      JsonWriter hello;
      hello.obj().key("t").str("client").key("app").str(app).key("vg").integer(1)
          .key("caps").arr().str("lightmaps").end();
      if (pair) hello.key("ll125").str("1|receiver-b|ready|geometry126=1").key("pair126").str(code);
      CHECK(client.send(hello.end().out));
      // Ensure both capability readers can see the same hello without racing the TCP reader.
      for (int i = 0; i < 500; ++i) {
        const auto names = link.client_names();
        if (std::find(names.begin(), names.end(), app) != names.end()) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      CHECK(false);
    };
    double now = 0;
    auto tick = [&] {
      now += 0.1;
      link.tick(scene, false, now, &bake, 1, token);
      link.wait_meshes_for_test();
    };
    auto verify = [&](net::LineClient &client, int expected, const std::string &seq, bool pairing) {
      int announcements = 0, groups = 0, labels = 0, pages = 0, binds = 0, meshes = 0, colliders = 0;
      std::string line, bytes, binding;
      while (client.read(line, bytes, 100)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const Json msg = parser.value();
        CHECK(parser.ok);
        const auto &type = msg["t"].str;
        if (type == "sync126") ++announcements;
        if (type == "collider") {
          CHECK(!pairing || announcements == 1);
          CHECK(msg["id"].number() == double(wall->id) && msg["shape"].str == "box");
          ++colliders;
        }
        if (type == "vg1") {
          CHECK(colliders == 1 && msg["op"].str == "set");
          CHECK(msg["seq"].str == seq);
          if (msg["group"].str == "45") ++labels;
          else {
            CHECK(msg["group"].str == "44");
            ++groups;
          }
        }
        if (type == "lightmap") {
          CHECK(!pairing || announcements == 1);
          CHECK(msg["page"].str == key && bytes.size() == 4 * sizeof(Vec3));
          ++pages;
        }
        if (type == "lightmapbind") {
          CHECK(pages == 1 && msg["page"].str == key && msg["id"].number() == double(wall->id));
          binding = msg["binding"].str;
          CHECK(!binding.empty());
          ++binds;
        }
        if (type == "mesh" && !msg["lightmap"].str.empty()) {
          CHECK(binds == 1 && msg["lightmap"].str == key && msg["binding"].str == binding && !bytes.empty());
          ++meshes;
        }
      }
      CHECK(announcements == int(pairing) && groups == expected && labels == expected && colliders == expected);
      CHECK(pages == expected && binds == expected && meshes == expected);
    };

    net::LineClient steady, late;
    connect(steady, "steady", false);
    tick();
    verify(steady, 1, "1", false);
    connect(late, "late", true);
    link.delay_next_hello_for_test();
    tick();
    verify(late, 1, "1", false);
    tick();
    verify(late, 1, "2", true);
    verify(steady, 0, "", false);
    tick();
    verify(late, 0, "", false);
    verify(steady, 0, "", false);
    link.stop();
    disk::remove_all(root);
  });
}
