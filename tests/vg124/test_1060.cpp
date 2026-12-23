// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/scene/snapshot.h"
#include "../../src/scene/vg124/save.h"

#include <filesystem>

void run_vg124_1060_tests() {
  test("1060: volume owners require a unique explicit path or an unambiguous omitted-path name", [] {
    Scene scene;
    auto *root = scene.create("Building");
    auto *top = scene.create("Room", root);
    auto *wing = scene.create("Wing", root);
    auto *nested = scene.create("Room", wing);
    Snapshot snap;
    std::string why;
    CHECK(read_snapshot(R"({"snapshot":1,"model":"floor.obj","objects":[
      {"name":"Room","volume_owner":"1"},
      {"name":"Room","volume_owner":"2","path":"Room"},
      {"name":"Room","volume_owner":"3","path":"Wing/Room"},
      {"name":"Wing","volume_owner":"4","path":"Missing/Wing"},
      {"name":"Room"},{"name":"Wing","path":"Missing/Wing"}]})", snap, why));
    CHECK(snap.objects.size() == 6);
    if (snap.objects.size() != 6) return;
    bool blocked = false;
    auto resolve = [&](size_t i) { return resolve_snapshot_object(root, "Building", snap.objects[i], blocked); };
    CHECK(resolve(0) == nullptr && blocked);
    CHECK(resolve(1) == top && !blocked);
    CHECK(resolve(2) == nested && !blocked);
    CHECK(resolve(3) == nullptr && blocked);
    CHECK(resolve(4) == top && !blocked);
    CHECK(resolve(5) == wing && !blocked);
    scene.create("Room", wing);
    CHECK(resolve(2) == nullptr && blocked);
  });
  test("1060: snapshot maps imported volume owners in one Undo and rejects aliases", [] {
    Editor ed;
    ed.init_headless(900, 600);
    Scene source;
    for (int i = 1; i <= 2; ++i) {
      vg124::Member member;
      member.id = i;
      member.owner = 8000 + i;
      member.local = Mat4::identity();
      source.volume_groups.members.push_back(member);
    }
    vg124::Group group;
    group.id = 55;
    group.label = "Interior";
    group.members = {1, 2};
    source.volume_groups.groups.push_back(group);
    const auto payload = vg124::save_volumes(source);
    CHECK(!payload.empty() && payload != "invalid");
    const auto dir = fs::join(test_dir(), "vg1060.blendity-snapshot");
    const auto model = fs::join(dir, "vg1060.obj");
    const auto file = fs::join(dir, "snapshot.json");
    const auto asset = resolve_asset_path("Assets/Meshes/vg1060.obj");
    const bool existing = fs::exists(asset);
    fs::make_dirs(dir);
    CHECK(fs::write_file(model, "o Room1060\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"
                                "o Hall1060\nv 0 0 1\nv 1 0 1\nv 0 1 1\nf 4 5 6\n"));
    auto load = [&](const char *second, const char *path = nullptr) {
      JsonWriter json;
      json.obj().key("snapshot").integer(1).key("model").str("vg1060.obj").key("name").str("Floor1060")
          .key("volume_groups").str(payload).key("objects").arr()
          .obj().key("name").str("Room1060").key("volume_owner").str("8001").end()
          .obj().key("name").str(second).key("volume_owner").str("8002");
      if (path) json.key("path").str(path);
      json.key("transform").obj().key("position").arr().integer(1).integer(2).integer(3).end().end()
          .end().end().end();
      CHECK(fs::write_file(file, json.out));
      ed.command("import " + dir);
    };
    auto verify = [&] {
      const auto &v = ed.scene().volume_groups;
      auto *room = ed.scene().find_by_name("Room1060");
      auto *zone = ed.scene().find_by_name("Zone1060");
      CHECK(room && zone && v.groups.size() == 1 && v.members.size() == 2);
      if (!room || !zone || v.groups.size() != 1 || v.members.size() != 2) return;
      CHECK(v.groups.front().label == "Interior" && v.groups.front().members.size() == 2);
      CHECK(v.members[0].owner == room->id && v.members[1].owner == zone->id);
    };
    load("Zone1060");
    verify();
    ed.command("undo");
    CHECK(!ed.scene().find_by_name("Floor1060") && ed.scene().volume_groups.members.empty());
    ed.command("redo");
    verify();
    ed.command("undo");
    load("Hall1060", "Missing/Hall1060");
    CHECK(ed.scene().find_by_name("Floor1060") && ed.scene().volume_groups.groups.empty());
    CHECK(ed.scene().volume_groups.members.empty());
    ed.command("undo");
    load("Room1060");
    CHECK(ed.scene().find_by_name("Floor1060") && ed.scene().volume_groups.groups.empty());
    CHECK(ed.scene().volume_groups.members.empty());
    std::error_code ec;
    if (!existing) std::filesystem::remove(asset, ec);
    std::filesystem::remove(file, ec);
    std::filesystem::remove(model, ec);
    std::filesystem::remove(dir, ec);
  });
}
