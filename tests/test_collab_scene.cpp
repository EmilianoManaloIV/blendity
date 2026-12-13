// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/collab_scene.h"

namespace {
using namespace bl::collab_scene;

struct Fixture {
  Scene scene;
  GameObject *body = scene.create("Body \"A\"");
  GameObject *camera = scene.create("Camera\nobject 99 0", body);
  Ids ids;
  Records base;
  std::string error;

  Fixture() {
    auto geometry = primitives::plane(2.0f, 40);
    geometry->name = "binary\nend";
    body->add<MeshFilter>()->mesh = geometry;
    camera->add<MeshFilter>()->mesh = geometry;
    auto paint = std::make_shared<Material>();
    paint->asset_path = "Materials/car paint.mat";
    paint->base_map.path = "components/car paint.png";
    paint->roughness = 0.375f;
    body->add<MeshRenderer>()->materials = {paint, nullptr, paint};
    camera->add<MeshRenderer>()->materials = {paint};
    camera->add<Camera>();
    scene.active_camera = camera->id;
    scene.render.percent = 63;
    scene.guides.push_back({{1,2,3}, {0,1,0}});
  }

  bool capture() {
    const bool ok = encode(scene.clone(), {}, ids, base, error);
    CHECK(ok);
    return ok;
  }
};

std::vector<std::string> changed(const Records &base, const Records &after) {
  std::set<std::string> keys;
  for (const auto &kv : base) keys.insert(kv.first);
  for (const auto &kv : after) keys.insert(kv.first);
  std::vector<std::string> edits;
  for (const std::string &key : keys) {
    auto before = base.find(key), now = after.find(key);
    if (before == base.end() || now == after.end() || before->second != now->second)
      edits.push_back(key);
  }
  return edits;
}
}  // namespace

void test_collab_scene() {
  using namespace bl::collab_scene;

  test("Shared scene keeps detached native bytes, binary mesh, and material aliases", [] {
    Fixture f;
    auto original = save_scene_text(f.scene);
    CHECK(!scene_binary_spans(original).empty());
    auto snapshot = f.scene.clone();
    bool encoded = false;
    std::thread worker([&, owned = std::move(snapshot)]() mutable {
      encoded = encode(std::move(owned), {}, f.ids, f.base, f.error);
    });
    f.body->name = "changed after capture";
    f.body->get<MeshRenderer>()->materials[0]->roughness = 0.9f;
    mesh_make_mutable(f.body->get<MeshFilter>()->mesh)->positions[0].x += 12;
    worker.join();
    CHECK(encoded);
    if (!encoded) return;
    CHECK(f.ids.size() == 2);
    bool binary_key = false;
    for (auto &[key,value] : f.base)
      if (key.find("scene/mesh/") == 0 && value.find('\0') != value.npos) binary_key = true;
    CHECK(binary_key);
    Scene reopened;
    Ids peer;
    const bool applied = apply(f.base, peer, reopened, f.error);
    CHECK(applied);
    if (!applied) return;
    CHECK(save_scene_text(reopened) == original);
    CHECK(peer == f.ids);
    auto *a = reopened.find(f.body->id), *b = reopened.find(f.camera->id);
    CHECK(a && b && b->parent == a);
    if (!a || !b) return;
    auto *am = a->get<MeshFilter>(), *bm = b->get<MeshFilter>();
    CHECK(am && bm && am->mesh && am->mesh == bm->mesh);
    auto *ar = a->get<MeshRenderer>(), *br = b->get<MeshRenderer>();
    CHECK(ar && br && ar->materials.size() == 3 && br->materials.size() == 1);
    if (!ar || !br || ar->materials.size() != 3 || br->materials.size() != 1) return;
    CHECK(ar->materials[0] && !ar->materials[1] && ar->materials[0] == ar->materials[2]);
    CHECK(ar->materials[0] == br->materials[0]);
  });

  test("Shared scene keeps UUIDs and parent and camera references on a renumbered peer", [] {
    Fixture f;
    if (!f.capture()) return;
    Ids peer = f.ids;
    // Deliberately exchange the IDs: remapping one object at a time would lose a reference.
    for (auto &[uuid,id] : peer) id = id == f.body->id ? f.camera->id : f.body->id;
    auto expected = peer;
    Scene target;
    const bool applied = apply(f.base, peer, target, f.error);
    CHECK(applied);
    if (!applied) return;
    CHECK(peer == expected);
    auto *camera = target.find(f.body->id);
    CHECK(camera && camera->parent == target.find(f.camera->id) && camera->get<Camera>());
    CHECK(target.active_camera == f.body->id);
    Records again;
    CHECK(encode(target.clone(), f.base, peer, again, f.error));
    CHECK(again == f.base);
    CHECK(peer == expected);
  });

  test("Shared scene merges rename, transform and shared material edits on independent keys", [] {
    Fixture f;
    if (!f.capture()) return;
    auto local = f.scene.clone(), remote = f.scene.clone();
    local->find(f.body->id)->name = "Renamed";
    local->find(f.camera->id)->get<MeshRenderer>()->materials[0]->metallic = 0.75f;
    remote->find(f.body->id)->set_local_position({4,5,6});
    Records left, right;
    CHECK(encode(std::move(local), f.base, f.ids, left, f.error));
    CHECK(encode(std::move(remote), f.base, f.ids, right, f.error));
    auto a = changed(f.base,left), b = changed(f.base,right);
    CHECK(a.size() == 2 && b.size() == 1);
    if (a.size() != 2 || b.size() != 1) return;
    CHECK(a[0].find("scene/material/") == 0 && a[1].find("scene/object/") == 0);
    CHECK(b[0].find("scene/transform/") == 0);
    if (!right.count(b[0])) return;
    Records merged = left;
    merged[b[0]] = right.at(b[0]);
    Scene result;
    const bool ok = apply(merged, f.ids, result, f.error);
    CHECK(ok);
    if (!ok) return;
    auto *body = result.find(f.body->id);
    CHECK(body && body->name == "Renamed" && body->local().position.x == 4);
    if (!body) return;
    auto *renderer = body->get<MeshRenderer>();
    CHECK(renderer && !renderer->materials.empty() && renderer->materials[0] &&
          renderer->materials[0]->metallic == 0.75f);
  });

  test("Shared mesh edits through either alias conflict on one opaque resource", [] {
    Fixture f;
    if (!f.capture()) return;
    auto change = [&](uint64_t id, float displacement) {
      auto branch = f.scene.clone();
      auto edited = mesh_copy(*branch->find(id)->get<MeshFilter>()->mesh);
      edited->positions[0].y += displacement;
      for (auto *g : {branch->find(f.body->id),branch->find(f.camera->id)})
        g->get<MeshFilter>()->mesh = edited;
      Records out;
      CHECK(encode(std::move(branch), f.base, f.ids, out, f.error));
      return out;
    };
    auto left = change(f.body->id,1), right = change(f.camera->id,2);
    auto a = changed(f.base,left), b = changed(f.base,right);
    CHECK(a == b && a.size() == 1);
    if (a.size() != 1) return;
    CHECK(a[0].find("scene/mesh/") == 0);
    CHECK(left.count(a[0]) && right.count(a[0]) && left.at(a[0]) != right.at(a[0]));
  });

  test("Shared scene keeps unsupported graphs whole and refuses partial application", [] {
    Fixture f;
    if (!f.capture()) return;
    const Records semantic = f.base;
    f.camera->add<Rotator>()->enabled = false;
    Records opaque;
    CHECK(encode(f.scene.clone(), semantic, f.ids, opaque, f.error));
    CHECK(opaque.size() == 1 && opaque.count("scene/opaque"));
    if (!opaque.count("scene/opaque")) return;
    Scene target;
    Ids peer;
    CHECK(apply(opaque, peer, target, f.error));
    const std::string expected_text = save_scene_text(f.scene);
    CHECK(save_scene_text(target) == expected_text);
    CHECK(peer == f.ids);
    Records partial = semantic;
    partial.erase("scene/settings");
    Records mixed = semantic;
    mixed.insert(*opaque.begin());
    const Ids expected_ids = peer;
    for (const Records *bad : {&partial,&mixed}) {
      CHECK(!apply(*bad, peer, target, f.error));
      CHECK(!f.error.empty());
      CHECK(peer == expected_ids && save_scene_text(target) == expected_text);
    }
  });

  test("Peer landing admits bounded geometry and approved local image references", [] {
    Fixture f;
    if (!f.capture()) return;
    const AssetAdmission local_files = [](const std::string &p) {
      return p == "Materials/car paint.mat" || p == "components/car paint.png";
    };
    Ids peer;
    Scene scene;
    CHECK(!apply_remote(f.base,peer,scene,f.error));
    CHECK(peer.empty());
    bool ok = apply_remote(f.base,peer,scene,f.error,local_files);
    if (!ok) std::printf("Peer admission: %s\n", f.error.c_str());
    CHECK(ok);
    if (!ok) return;
    CHECK(save_scene_text(scene) == save_scene_text(f.scene));
    const auto before = save_scene_text(scene);
    for (auto path : {"../outside.png", "C:/images/external.png", "//server/share/remote.png",
                      "textures/tool.cmd", "textures/aux.png", "https://example.test/sample.png"}) {
      auto branch = f.scene.clone();
      branch->find(f.body->id)->get<MeshRenderer>()->materials[0]->base_map.path = path;
      Records candidate;
      CHECK(encode(std::move(branch), f.base, f.ids, candidate, f.error));
      CHECK(!apply_remote(candidate,peer,scene,f.error,[](const std::string &){ return true; }));
      CHECK(peer == f.ids && save_scene_text(scene) == before);
    }
    f.scene.render.engine = 2;
    Records external;
    CHECK(encode(f.scene.clone(), f.base, f.ids, external, f.error));
    CHECK(!apply_remote(external,peer,scene,f.error,local_files));
  });

  test("Peer landing rejects oversized native declarations and unsupported graphs before apply", [] {
    Fixture f;
    if (!f.capture()) return;
    Records bounded = f.base;
    for (auto &[key,value] : bounded)
      if (key.find("scene/mesh/") == 0) value = "mesh 0 \"large\" 0 1000001 0\nend\n";
    Scene scene;
    Ids peer;
    CHECK(!apply_remote(bounded,peer,scene,f.error));
    f.camera->add<Rotator>();
    Records whole;
    CHECK(encode(f.scene.clone(),f.base,f.ids,whole,f.error));
    CHECK(!apply_remote(whole,peer,scene,f.error));
    CHECK(peer.empty());
    CHECK(apply(whole,peer,scene,f.error));
  });

  test("Shared scene regains independent edits after adding objects to an empty project", [] {
    Scene s;
    Records empty, whole, semantic, changed_scene;
    Ids ids;
    std::string error;
    CHECK(encode(s.clone(),{},ids,empty,error));
    auto *g = s.create("First");
    CHECK(encode(s.clone(),empty,ids,whole,error));
    CHECK(whole.count("scene/opaque") == 1);
    CHECK(encode(s.clone(),whole,ids,semantic,error));
    CHECK(semantic.count("scene/layout") == 1);
    g->set_local_position({3,0,0});
    CHECK(encode(s.clone(),semantic,ids,changed_scene,error));
    auto keys = changed(semantic,changed_scene);
    CHECK(keys.size() == 1 && keys[0].find("scene/transform/") == 0);
  });

  test("Peer landing bounds scene layout and identity tables before native decoding", [] {
    Scene s;
    std::string error;
    Ids ids;
    Records too_many{{"scene/layout","1\nscene/mesh/a 0 -\nscene/mesh/b 1 -\nscene/mesh/c 2 -\n"},
                     {"scene/settings","blendity_scene 1\n"}};
    CHECK(!apply_remote(too_many,ids,s,error));
    std::string rows = "1\n";
    for (unsigned i = 1; i <= 8193; ++i) {
      char line[80];
      std::snprintf(line,sizeof(line),"00000000-0000-4000-8000-%012x %u\n",i,i);
      rows += line;
    }
    CHECK(!apply_remote({{"scene/opaque",rows + "\nblendity_scene 1\n"}},ids,s,error));
    CHECK(ids.empty());
  });
}
