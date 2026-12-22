// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <climits>
#include "../../src/scene/ac123/api.h"
#include "../../src/scene/ac123/save.h"
#include "../../src/scene/colliders.h"

namespace {
namespace ac = bl::ac123;

ac::Compound edited_set(uint64_t owner) {
  ac::Compound s;
  s.owner = owner;
  s.source = UINT64_MAX - 3;
  s.high_water = UINT64_MAX - 1;
  s.limit = 11;
  s.padding = 0.012345678f;
  s.sampled = s.moving = true;
  s.options = "mode=1 \"fit\"\nnext";
  s.dependencies = "mesh\\source\tmodifier 2";
  s.parts.resize(4);
  auto &box = s.parts[0];
  box.id = UINT64_MAX - 7;
  box.center = {-1.2345678f, 2, 0};
  box.rotation = Quat::euler({12, 23, 34});
  box.size = {1, 2, 3};
  box.layer = 0;
  box.mask = 0;
  box.manual = box.trigger = true;
  box.material = "Folder/Steel \"A\".mat";
  auto &sphere = s.parts[1];
  sphere.id = 4;
  sphere.shape = ac::Shape::Sphere;
  sphere.radius = 0.75f;
  sphere.locked = true;
  sphere.layer = 31;
  sphere.mask = UINT32_MAX;
  auto &capsule = s.parts[2];
  capsule.id = 9;
  capsule.shape = ac::Shape::Capsule;
  capsule.radius = 0.125f;
  capsule.height = 1.25f;
  auto &hull = s.parts[3];
  hull.id = 11;
  hull.shape = ac::Shape::Hull;
  hull.hull.vertices = {{0,0,0}, {1,0,0}, {0,1,0}, {0,0,1}};
  hull.hull.triangles = {{0,2,1}, {0,1,3}, {0,3,2}, {1,2,3}};
  return s;
}

bool same_rotation(Quat a, Quat b) {
  return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
}

void check_set(const ac::Compound &a, const ac::Compound &b) {
  CHECK(a.owner == b.owner && a.source == b.source && a.high_water == b.high_water);
  CHECK(a.limit == b.limit && a.padding == b.padding && a.sampled == b.sampled && a.moving == b.moving);
  CHECK(a.version == b.version && a.algorithm == b.algorithm);
  CHECK(a.options == b.options && a.dependencies == b.dependencies);
  CHECK(a.parts.size() == b.parts.size());
  if (a.parts.size() != b.parts.size()) return;
  for (size_t i = 0; i < a.parts.size(); ++i) {
    const auto &p = a.parts[i], &q = b.parts[i];
    CHECK(p.id == q.id && p.shape == q.shape && p.center == q.center && p.size == q.size);
    CHECK(same_rotation(p.rotation, q.rotation) && p.radius == q.radius && p.height == q.height);
    CHECK(p.manual == q.manual && p.locked == q.locked && p.trigger == q.trigger);
    CHECK(p.material == q.material && p.layer == q.layer && p.mask == q.mask);
    CHECK(p.hull.vertices == q.hull.vertices && p.hull.triangles == q.hull.triangles);
  }
}
}  // namespace

void run_ac123_save_tests() {
  test("0952: fixed cc2 box record and invalid count with intact checksum", [] {
    // Independent little-endian fixture. One box with size (1,2,3), source 9, no overrides.
    const std::string data = "cc2 "
        "020000000100000009000000000000000100000000000000010000000000000000000000000000000000000000000000"
        "010000000100000000000000000000000000000000000000000000000000803f00000040000040400000000000000000"
        "000000000000803f00000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "0000000000000000000000007f3bbcc4";
    ac::Compound out;
    CHECK(ac::decode_compound(data, 7, out));
    CHECK(out.owner == 7 && out.source == 9 && out.parts.size() == 1);
    std::string saved;
    CHECK(ac::encode_compound(out, saved) && saved == data);
    // An oversized part count must fail even with a correctly recomputed checksum.
    CHECK(!ac::decode_compound("cc2 "
        "020000000100000009000000000000000100000000000000010000000000000000000000000000000000000000000000"
        "ffffffff6b09f87c", 8, out));
    // INT_MAX is a valid automatic budget, never an allocation size for this empty payload.
    CHECK(!ac::decode_compound("cc2 "
        "020000000100000009000000000000000100000000000000ffffff7f0000000000000000000000000000000000000000"
        "ffffff7f16ad10aa", 8, out));
    CHECK(out.owner == 7 && out.source == 9);
  });

  test("0998: automatic compound keeps 129 boxes and their source faces after reopen", [] {
    Scene scene, reopened;
    auto *g = scene.create("Arcade");
    ac::Compound set;
    set.owner = g->id;
    set.source = 9;
    set.limit = INT_MAX;
    ac::Exclusions x;
    for (uint64_t i = 1; i <= 129; ++i) {
      ac::Part box;
      box.id = set.high_water = i;
      box.center = {float(i * 2), 0, 0};
      box.size = {1, 2, 1};
      set.parts.push_back(box);
      x.provenance[i] = {i};
    }
    auto *component = g->add<CompoundColliderComponent>();
    CHECK(ac::encode_compound(set, component->data, x));
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), reopened, error));
    auto *obj = reopened.find(g->id);
    auto *group = obj ? obj->get<CompoundColliderComponent>() : nullptr;
    ac::Compound out;
    ac::Exclusions actual;
    CHECK(group && ac::decode_compound(group->data, g->id, out, &actual));
    check_set(out, set);
    CHECK(actual.provenance == x.provenance);
  });

  test("0952: duplicate and reopen keep local edits, hull topology, overrides and exclusions", [] {
    Scene scene, reopened;
    auto *g = scene.create("Edited");
    const auto s = edited_set(g->id);
    ac::Exclusions x;
    x.faces = {0, 17, UINT64_MAX};
    x.provenance = {{4, {17, 22}}, {s.parts[0].id, {UINT64_MAX}}};
    x.boxes.push_back({{1, -2, 3}, {4, 5, 6}, Quat::euler({0, 31, 0})});
    std::string data, error;
    CHECK(ac::encode_compound(s, data, x));
    CHECK(data.find("cc2 ") == 0);
    g->add<CompoundColliderComponent>()->data = data;
    auto *copy = scene.duplicate(g);
    CHECK(copy && copy->id != g->id);
    CHECK(load_scene_text(save_scene_text(scene), reopened, error));
    if (!copy) return;
    for (auto id : {g->id, copy->id}) {
      auto *obj = reopened.find(id);
      auto *group = obj ? obj->get<CompoundColliderComponent>() : nullptr;
      CHECK(group && group->data == data);
      if (!group) continue;
      ac::Compound out;
      ac::Exclusions actual;
      CHECK(ac::decode_compound(group->data, id, out, &actual));
      check_set(out, edited_set(id));
      CHECK(actual.provenance == x.provenance);
      CHECK(actual.faces == x.faces && actual.boxes.size() == 1);
      if (actual.boxes.empty()) continue;
      CHECK(actual.boxes[0].center == x.boxes[0].center && actual.boxes[0].size == x.boxes[0].size);
      CHECK(same_rotation(actual.boxes[0].rotation, x.boxes[0].rotation));
    }
  });

  test("0997: duplicated subtree colliders install under their own IDs through Undo, Redo and reopen", [] {
    Editor ed;
    ed.init_headless(900,600);
    auto *root = ed.scene().create("Building997");
    auto *folder = ed.scene().create("Wing997",root);
    auto *wall = ed.scene().create("Wall997",folder);
    const uint64_t original = wall->id;
    auto mesh = primitives::cube(1);
    wall->add<MeshFilter>()->mesh = mesh;
    ac::FitInput input;
    input.positions = mesh->positions;
    input.face_offsets = mesh->face_offsets;
    input.corner_verts = mesh->corner_verts;
    auto expected = edited_set(original);
    expected.source = ac::geometry_source(input);
    ac::Exclusions exclusions;
    exclusions.faces = {0,2};
    auto *group = wall->add<CompoundColliderComponent>();
    CHECK(ac::encode_compound(expected,group->data,exclusions));
    ed.commit_change("Grouped advanced collider");
    ed.step_frame_headless();  // Snapshot the original hierarchy before Duplicate.
    ed.select_for_test(root->id,false);
    ed.command("duplicate");
    ed.step_frame_headless();
    const auto selected = ed.selected_objects_for_test();
    CHECK(selected.size()==1 && selected[0]!=root);
    if (selected.size()!=1 || selected[0]==root) return;
    const auto *copy = selected[0];
    CHECK(copy->children.size()==1 && copy->children[0]->children.size()==1);
    if (copy->children.size()!=1 || copy->children[0]->children.size()!=1) return;
    const auto copied = copy->children[0]->children[0]->id;
    CHECK(copied!=original);
    auto verify = [&](Scene &scene, uint64_t id) {
      auto *owner = scene.find(id);
      ac::Compound set;
      CHECK(owner && ac::installed_compound(*owner,set));
      if (!owner || !owner->get<CompoundColliderComponent>()) return;
      auto local = expected;
      local.owner = id;
      check_set(set,local);
      ac::Exclusions actual;
      CHECK(ac::decode_compound(owner->get<CompoundColliderComponent>()->data,id,set,&actual));
      CHECK(actual.faces==exclusions.faces);
    };
    verify(ed.scene(),original);
    verify(ed.scene(),copied);
    ed.command("undo");
    CHECK(!ed.scene().find(copied));
    verify(ed.scene(),original);
    ed.command("redo");
    verify(ed.scene(),original);
    verify(ed.scene(),copied);
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(save_scene_text(ed.scene()),reopened,error));
    verify(reopened,original);
    verify(reopened,copied);
    auto *changed = reopened.find(copied);
    CHECK(changed && changed->get<MeshFilter>());
    if (!changed || !changed->get<MeshFilter>()) return;
    changed->get<MeshFilter>()->mesh = primitives::cube(2);
    ac::Compound set;
    CHECK(!ac::installed_compound(*changed,set));
    verify(reopened,original);
  });

  test("0952: installation requires current geometry, enabled compound and no single Collider", [] {
    Scene scene;
    auto *obj = scene.create("Current");
    auto *filter = obj->add<MeshFilter>();
    filter->mesh = primitives::cube(1);
    ac::FitInput input;
    input.positions = filter->mesh->positions;
    input.face_offsets = filter->mesh->face_offsets;
    input.corner_verts = filter->mesh->corner_verts;
    auto s = edited_set(obj->id);
    s.source = ac::geometry_source(input);
    CHECK(s.source != 0);
    auto *group = obj->add<CompoundColliderComponent>();
    CHECK(ac::encode_compound(s, group->data));
    ac::Compound out;
    CHECK(ac::installed_compound(*obj, out));
    check_set(out, s);
    group->enabled = false;
    CHECK(!ac::installed_compound(*obj, out));
    group->enabled = true;
    filter->mesh = primitives::cube(2);
    CHECK(!ac::installed_compound(*obj, out));
    CHECK(ac::decode_compound(group->data, obj->id, out));
    check_set(out, s);
    filter->mesh = primitives::cube(1);
    CHECK(ac::installed_compound(*obj, out));
    obj->add<ColliderComponent>();
    CHECK(!ac::installed_compound(*obj, out));
  });

  test("0952: reopen preserves single Collider, cc1 and unreadable Parts for recovery", [] {
    Scene scene, back;
    auto *one = scene.create("Single");
    auto *c = one->add<ColliderComponent>();
    c->fit = false;
    c->shape = 2;
    c->radius = 0.375f;
    c->height = 3;
    auto *old = scene.create("Legacy");
    old->add<MeshFilter>()->mesh = primitives::cube();
    ColliderFit fit;
    std::string fit_error;
    CHECK(preview_compound(*old, 32, 0, fit, fit_error));
    const std::string cc1 = "cc1 " + std::to_string(fit.source) + " 1 0 0 1 41 1 0 1 2 3 4 5 6 0 0 0 1 0 0";
    old->add<CompoundColliderComponent>()->data = cc1;
    auto *broken = scene.create("Recover");
    broken->add<CompoundColliderComponent>()->data = "cc2 bad!";
    std::string error;
    CHECK(load_scene_text(save_scene_text(scene), back, error));
    auto *a = back.find(one->id), *b = back.find(old->id), *d = back.find(broken->id);
    auto *single = a ? a->get<ColliderComponent>() : nullptr;
    CHECK(single && !single->fit && single->shape == 2 && single->radius == 0.375f && single->height == 3);
    CHECK(a && !a->get<CompoundColliderComponent>());
    CHECK(b && b->get<CompoundColliderComponent>() && b->get<CompoundColliderComponent>()->data == cc1);
    std::vector<ColliderPart> parts;
    CHECK(b && compound_parts(*b, parts) && parts.size() == 1 && parts[0].id == 41 && parts[0].manual);
    CHECK(d && d->get<CompoundColliderComponent>() && d->get<CompoundColliderComponent>()->data == "cc2 bad!");
  });

  test("0952: duplicate Parts or compound components cannot silently overwrite edits", [] {
    Scene scene;
    scene.create("Duplicate")->add<CompoundColliderComponent>()->data = "cc2 01";
    const auto text = save_scene_text(scene);
    const auto header = text.find("component CompoundCollider ");
    const auto field = text.find('\n', header);
    const auto end = text.find("\nend\n", field);
    CHECK(end != std::string::npos);
    if (end == std::string::npos) return;
    Scene back;
    std::string error;
    CHECK(!load_scene_text(text.substr(0, end) + text.substr(field), back, error));
    CHECK(!load_scene_text(text.substr(0, end + 5) + text.substr(header), back, error));
    auto *sentinel = back.create("Keep this object");
    const auto sentinel_id = sentinel->id;
    // Missing end before a single collider must not absorb the next component as unknown fields.
    CHECK(!load_scene_text(text.substr(0, end) + "\ncomponent Collider 1\n  Shape 0" + text.substr(end), back, error));
    CHECK(back.find(sentinel_id) == sentinel);
    auto oversized = text;
    const auto payload = oversized.find("cc2 01");
    CHECK(payload != std::string::npos);
    if (payload == std::string::npos) return;
    oversized.replace(payload, 6, "cc2 " + std::string(4 * 1024 * 1024 - 3, '0'));
    CHECK(!load_scene_text(oversized, back, error));
  });

  test("0952: invalid edits cannot replace saved Parts", [] {
    std::string data = "retain";
    auto reject = [&](const ac::Compound &s, const ac::Exclusions &x = {}) {
      CHECK(!ac::encode_compound(s, data, x));
      CHECK(data == "retain");
    };
    const auto good = edited_set(1);
    auto s = good;
    s.parts[0].id = s.parts[1].id;
    reject(s);
    s = good;
    s.parts[2].radius = std::numeric_limits<float>::quiet_NaN();
    reject(s);
    s = good;
    s.parts.back().hull.triangles[0][0] = 44;
    reject(s);
    s = good;
    s.version++;
    reject(s);
    s = good;
    s.parts[1].material.assign(4097, 'a');
    reject(s);
    ac::Exclusions x;
    x.faces = {0, 3, 0};
    reject(good, x);
    x.faces.clear();
    x.provenance = {{999, {17}}};
    reject(good, x);
    x.provenance = {{4, {0}}};
    reject(good, x);
    x.provenance.clear();
    x.boxes.push_back({{}, {1, 0, 1}, {}});
    reject(good, x);
  });

  test("0952: damaged, oversized or unknown Parts leave decode outputs intact", [] {
    std::string data;
    CHECK(ac::encode_compound(edited_set(4), data));
    if (data.size() < 8) return;
    const auto before = edited_set(8);
    auto reject = [&](const std::string &bad) {
      auto out = before;
      ac::Exclusions x;
      x.faces = {7};
      CHECK(!ac::decode_compound(bad, 4, out, &x));
      check_set(out, before);
      CHECK(x.faces == std::vector<uint64_t>{7} && x.boxes.empty());
    };
    reject("");
    reject("cc3 " + data.substr(4));
    reject(data.substr(0, data.size() - 2));
    reject(data.substr(0, data.size() - 1));
    reject(data + "00");
    reject(data + "!");
    reject("cc2 " + std::string(4 * 1024 * 1024, '0'));
    char &digit = data[data.size() / 2];
    digit = digit == '0' ? '1' : '0';
    reject(data);
  });
}
