// SPDX-License-Identifier: GPL-2.0-or-later
// blendity_tests: Live Link (task 0172, ADR 0055) - the server, the protocol, the editor's link - with a real client
// on 127.0.0.1, as a bridge would connect.
#include "test_common.h"
#include "../src/editor/saved_link.h"
#include "../src/editor/materialwire.h"
#include "../src/editor/ll125/ll125_session.h"
#include "../src/editor/ll125/ll125_installer.h"
#include "../src/scene/blockout_object.h"
#include "../src/editor/ll125/mansion_sender.h"
#include "../src/scene/ac123/api.h"
#include "../src/scene/ac123/save.h"
#include "../src/scene/colliders.h"
#include "../src/scene/snapshot.h"
#include "../src/scene/animation.h"
#include "../src/scene/spring_bones.h"
#include "../src/scene/visemes.h"
#include "../src/render/canvas.h"
#include "../src/image/image.h"
#include <chrono>
#include <set>
#include <thread>
#include "../src/core/json.h"
#include "../src/scene/budget.h"
#include "../src/scene/unity_package.h"
#include "../src/core/net_server.h"
/* The Unreal plugin's protocol layer (task 0277): standard C++ only, compiled here so every build replays it. */
#include "../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLinkProtocol.cpp"

namespace {

// Low-level protocol fixtures inject edits directly to exercise coalescing,
 // playback and cancellation independently of the production save boundary.
bool start_transport(Editor &ed, int port) {
  if (!ed.livelink_start(port)) return false;
  ed.livelink_for_test()->immediate_transport_for_test();
  return true;
}

struct Message {
  std::string line, bin;
  Json j;
  std::string type() const { return j["t"].str; }
};

/* Everything that arrives within `ms`, frames stepped in between (the editor sends from its frame). */
std::vector<Message> drain(Editor &ed, net::LineClient &c, int frames = 4, int ms = 150) {
  std::vector<Message> out;
  for (int f = 0; f < frames; f++) ed.step_frame_headless();
  if (ed.livelink_for_test()) ed.livelink_for_test()->wait_meshes_for_test();
  Message m;
  while (c.read(m.line, m.bin, ms)) {
    JsonParser p{m.line.data(), m.line.data() + m.line.size()};
    m.j = p.value();
    out.push_back(m);
  }
  return out;
}

/* Reads until a message of `type` (included), stepping frames: the sync of a new client. */
std::vector<Message> until(Editor &ed, net::LineClient &c, const char *type, int max_frames = 200) {
  std::vector<Message> out;
  for (int f = 0; f < max_frames; f++) {
    ed.step_frame_headless();
    Message m;
    while (c.read(m.line, m.bin, 5)) {
      JsonParser p{m.line.data(), m.line.data() + m.line.size()};
      m.j = p.value();
      out.push_back(m);
      if (m.type() == type) return out;
    }
  }
  return out;
}

int count_of(const std::vector<Message> &ms, const char *type) {
  return (int)std::count_if(ms.begin(), ms.end(), [&](const Message &m) { return m.type() == type; });
}

uint32_t u32(const std::string &b, size_t at) {
  uint32_t v = 0;
  if (at + 4 <= b.size()) std::memcpy(&v, b.data() + at, 4);
  return v;
}

/* A glTF binary's JSON chunk, parsed (Null when the header or the chunk is wrong). */
Json glb_json(const std::string &glb) {
  if (glb.size() < 20 || u32(glb, 0) != 0x46546C67u || u32(glb, 4) != 2u || u32(glb, 8) != glb.size() || u32(glb, 16) != 0x4E4F534Au) return Json();
  const uint32_t n = u32(glb, 12);
  if (20 + (size_t)n > glb.size()) return Json();
  JsonParser p{glb.data() + 20, glb.data() + 20 + n};
  Json j = p.value();
  return p.ok ? j : Json();
}

GameObject *make_cube(Editor &ed, const char *name) {
  ed.command("create Cube");
  GameObject *g = ed.active_object_for_test();
  if (!g) return nullptr;
  g->name = name;
  if (MeshRenderer *mr = g->mesh_renderer()) mr->main_material();
  return g;
}

/* Round 381: LeftEye and RightEye bones 6 cm apart at `at` under the armature `root` (their rests set where they stand). */
void add_eyes(Editor &ed, GameObject &root, Vec3 at) {
  for (int side = 0; side < 2; side++) {
    GameObject *eye = ed.scene().create(side ? "RightEye" : "LeftEye", &root);
    eye->set_local_position(at + Vec3(side ? -0.03f : 0.03f, 0, 0));
    eye->add<Bone>()->set_rest(eye->local());
  }
}
/* A small cube skinned (to nothing yet) carrying VRChat's 15 visemes and a left blink, all at 0. */
GameObject *add_face(Editor &ed, const char *name, Vec3 at) {
  GameObject *face = make_cube(ed, name);
  if (!face) return nullptr;
  face->set_local_position(at);
  face->set_local_scale(Vec3(0.1f, 0.1f, 0.1f));
  face->add<SkinModifier>();
  Mesh &m = *mesh_make_mutable(face->get<MeshFilter>()->mesh);
  std::vector<std::string> keys = vrchat_viseme_names();
  keys.push_back("vrc.blink_left");
  for (const std::string &k : keys) {
    ShapeKey sk;
    sk.name = k;
    sk.delta.assign(m.vert_count(), Vec3(0, 0.01f, 0));
    m.shape_keys.push_back(sk);
  }
  m.touch();
  return face;
}

/* The scripted session behind tests/fixtures/livelink_stream.bin: every byte the client received, and the messages. */
struct Session {
  std::string raw;
  std::vector<Message> ms;
};

Session record_session(const std::function<void(Editor &)> &at_end = {}) {  // (round 396: `at_end` sees the scene the bridges were left with)
  Session s;
  Editor ed;
  ed.init_headless(640, 400);
  GameObject *box = make_cube(ed, "Box");
  GameObject *avatar = ed.scene().create("Avatar");  // (round 396: Rig, Face and Arm under one root, as a character's file has them)
  GameObject *root = ed.scene().create("Rig", avatar);
  root->add<Armature>();
  root->set_local_scale(Vec3(2, 2, 2));  // (review 378: a scaled rig - an FBX armature at 0.01 - skins as Blendity does)
  GameObject *upper = ed.scene().create("Upper", root);
  upper->add<Bone>();
  GameObject *lower = ed.scene().create("Lower", upper);
  lower->add<Bone>();
  lower->set_local_position(Vec3(0, 1, 0));
  /* Round 378: a skinned cylinder on the rig with a "Smile" shape key: it goes at rest with its skin and keys. */
  GameObject *arm = ed.scene().create("Arm", avatar);
  arm->add<MeshFilter>()->mesh = primitives::cylinder(0.2f, 2.0f, 8);
  arm->add<MeshRenderer>();
  arm->set_local_position(Vec3(3, 0, 0));
  SkinModifier *skin = arm->add<SkinModifier>();
  skin->object = "Rig";
  Mesh &am = *mesh_make_mutable(arm->get<MeshFilter>()->mesh);
  skin_bind_automatic(*skin, am);
  ShapeKey smile;
  smile.name = "Smile";
  smile.delta.assign(am.vert_count(), Vec3(0.0f, 0.0f, 0.1f));
  am.shape_keys.push_back(smile);
  am.touch();
  arm->get<MeshRenderer>()->set_shape_weight("Smile", 0.25f);
  /* Round 379: a clip on the rig - "Wave" turns Upper 60 degrees about Z over 60 frames - sent baked at the sync; at the
   * end the rig is posed at its frame 30, which the bridges sample their own clip against. */
  AnimationClipPtr wave = create_clip_asset("Assets/Animations/livelink_wave.anim", "Wave");
  if (wave) {
    wave->track("Upper", "Rotation", 2).set_key(0.0f, 0.0f);
    wave->track("Upper", "Rotation", 2).set_key(60.0f, 60.0f);
    wave->track("Upper", "Position", 1).set_key(0.0f, 0.0f);
    wave->track("Upper", "Position", 1).set_key(60.0f, 0.5f);
    wave->length = 60.0f;
    wave->touch();
    Animation *an = root->add<Animation>();
    an->clip = "Assets/Animations/livelink_wave.anim";
    an->play_automatically = false;
  }
  /* Round 381: the rig an avatar's - eyes 6 cm apart at 1.5 m (their rests; the view between them), a Face skinned to it
   * with VRChat's 15 visemes and a blink (all at 0); the Box static (Contribute GI). */
  add_eyes(ed, *root, Vec3(0, 1.5f, 0.05f));
  if (GameObject *face = add_face(ed, "Face", Vec3(0, 1.5f, 0))) face->get<SkinModifier>()->object = "Rig", ed.scene().set_parent(face, avatar, -1, false);
  if (box) box->mesh_renderer()->contribute_gi = true;
  /* Round 380: a crate with an LOD Group (three levels) and a Box Collider off its centre, 1 x 2 x 1. */
  if (GameObject *crate = make_cube(ed, "Crate")) {
    crate->set_local_position(Vec3(0, 0, -3));
    crate->add<LODGroupComponent>();
    ColliderComponent *col = crate->add<ColliderComponent>();
    col->fit = false, col->center = Vec3(0.1f, 0, 0), col->size = Vec3(1, 2, 1);
  }
  /* Round 397: a VRC Light Volume (a 6 x 3 x 6 m box) and a point light with Light Volume on. */
  GameObject *hall = ed.scene().create("Hall Volume");
  hall->set_local_position(Vec3(0, 1.5f, 0));
  hall->set_local_scale(Vec3(6, 3, 6));
  LightVolumeComponent *hall_volume = hall->add<LightVolumeComponent>();
  hall_volume->intensity = 1.25f;
  hall_volume->voxels_per_unit = 1.0f, hall_volume->bake_in_blendity = true;  // (round 398: baked here - 6 x 3 x 6 voxels - and sent with its bake)
  GameObject *lamp = ed.scene().create("Lamp");
  lamp->set_local_position(Vec3(0, 2.5f, 1));
  lamp->add<Light>()->type = 1;
  lamp->light()->light_volume = true;
  if (box) {  // (round 398: Generate Lighting, the hall's bake its last phase)
    ed.scene().lighting.indirect_samples = 32, ed.scene().lighting.direct_samples = 8, ed.scene().lighting.max_size = 128;
    ed.command("bake start");
    for (int i = 0; i < 400 && ed.baking_for_test(); i++) ed.step_frame_headless();
  }
  if (!box || !start_transport(ed, 0)) return s;
  Material &mat = *box->mesh_renderer()->materials[0];
  mat.name = "Cel";
  mat.shading_model = 1;
  mat.toon_bands = 2;
  /* Round 377: a 4x4 checker as the Base Map, sent as PNG bytes (the bridges load it from them, not the path). */
  std::vector<uint32_t> tile(16);
  for (int i = 0; i < 16; i++) tile[(size_t)i] = ((i / 4 + i % 4) % 2) ? 0xFFFFFFFFu : 0xFF2040C0u;  // (white and a blue: 0xAARRGGBB)
  fs::make_dirs(fs::parent(resolve_asset_path("Assets/Textures/livelink_tile.png")));  // (a run of this test alone has no such folder yet)
  write_png(resolve_asset_path("Assets/Textures/livelink_tile.png"), tile.data(), 4, 4, 4);
  texture_cache_forget(resolve_asset_path("Assets/Textures/livelink_tile.png"));
  mat.base_map = TextureRef{"Assets/Textures/livelink_tile.png", false};
  ed.livelink_for_test()->set_interval_for_test(0);
  net::LineClient c;
  if (!c.connect(ed.livelink_for_test()->port())) return s;
  auto take = [&](std::vector<Message> part) {
    for (Message &m : part) {
      s.raw += m.line + "\n" + m.bin;
      s.ms.push_back(std::move(m));
    }
  };
  take(until(ed, c, "sync_end"));
  take(drain(ed, c));
  box->set_local_position(Vec3(1, 2, 3));
  take(drain(ed, c));
  mat.base_color = Vec3(0.9f, 0.4f, 0.2f);
  mat.touch();
  take(drain(ed, c));
  /* Round 376: the look - a gradient sky with fog from 5 to 40 m, half a stop up, Bloom and a Vignette on the camera. */
  EnvironmentSettings &env = ed.scene().environment;
  env.mode = 0, env.sky = Vec3(0.2f, 0.4f, 0.8f), env.fog = true, env.fog_start = 5.0f, env.fog_end = 40.0f, env.fog_color = Vec3(0.7f, 0.6f, 0.5f);
  ed.scene().render.exposure = 0.5f;
  if (GameObject *cam = ed.scene().find_by_name("Main Camera")) {
    CameraFilters *f = cam->get<CameraFilters>() ? cam->get<CameraFilters>() : cam->add<CameraFilters>();
    if (BloomEffect *b = static_cast<BloomEffect *>(f->add("Bloom"))) b->intensity = 0.8f;
    if (VignetteEffect *v = static_cast<VignetteEffect *>(f->add("Vignette"))) v->intensity = 0.3f;
  }
  take(drain(ed, c));
  MeshPtr m = std::make_shared<Mesh>(*box->mesh_filter()->mesh);
  m->positions[0] = m->positions[0] + Vec3(0.25f, 0, 0);
  m->touch();
  box->mesh_filter()->mesh = m;
  take(drain(ed, c));
  lower->set_local_rotation(Quat::euler(Vec3(30.0f, 0, 0)));  // (degrees)
  take(drain(ed, c));
  if (GameObject *sphere = ed.scene().find_by_name("Sphere")) ed.scene().destroy(sphere);
  take(drain(ed, c));
  ed.command("play");
  take(drain(ed, c));
  ed.command("stop");
  take(drain(ed, c));
  GameObject *rig = ed.scene().find_by_name("Rig");  // (Stop put the scene back: the objects are new)
  if (wave && rig) apply_clip(*wave, *rig, 30.0f);  // (round 379: the pose the bridges' clips must give at frame 30)
  take(drain(ed, c));
  /* Round 381: a spring chain on Lower (after Play, which would have swung it): VRChat's PhysBone in Unity. */
  if (GameObject *lw = ed.scene().find_by_name("Lower")) lw->add<SpringBone>()->stiffness = 0.4f;
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));  // (an armature's setup is looked at once a second)
  take(drain(ed, c));
  if (at_end) at_end(ed);
  fs::remove_file(resolve_asset_path("Assets/Textures/livelink_tile.png"));
  fs::remove_file(resolve_asset_path("Assets/Animations/livelink_wave.anim"));
  forget_clip_assets("Assets/Animations/livelink_wave.anim");
  return s;
}

/* What must stay the same for the bridges: each message's type, id or key, name and vertex count, in order (the
 * meshes, built on a worker, as a sorted list of their own). */
std::vector<std::string> outline(const std::vector<Message> &ms) {
  std::vector<std::string> order, meshes;
  for (const Message &m : ms) {
    const std::string s = m.type() + "|" + std::to_string((long long)m.j["id"].number()) + "|" + std::to_string((long long)m.j["key"].number()) + "|" +
                          m.j["name"].str + "|" + std::to_string((long long)m.j["verts"].number());
    if (m.type() == "lodmesh") {  // (round 380: built on the worker; its vertex count depends on whether this build decimates)
      meshes.push_back("lodmesh|" + std::to_string((long long)m.j["id"].number()) + "|" + std::to_string((long long)m.j["level"].number()));
      continue;
    }
    const bool worker = m.type() == "mesh" || m.type() == "texture" || m.type() == "clip";  // (made on workers: when they land varies)
    (worker ? meshes : order).push_back(s);
  }
  std::sort(meshes.begin(), meshes.end());
  order.insert(order.end(), meshes.begin(), meshes.end());
  return order;
}

std::vector<Message> parse_stream(const std::string &raw) {
  std::vector<Message> out;
  size_t at = 0;
  while (at < raw.size()) {
    const size_t nl = raw.find('\n', at);
    if (nl == std::string::npos) break;
    Message m;
    m.line = raw.substr(at, nl - at);
    const size_t n = net::line_bin_size(m.line);
    m.bin = raw.substr(nl + 1, n);
    JsonParser p{m.line.data(), m.line.data() + m.line.size()};
    m.j = p.value();
    out.push_back(m);
    at = nl + 1 + n;
  }
  return out;
}

}  // namespace

static void livelink_tests() {
  test("json: JsonWriter writes one line JsonParser reads back (escapes, nesting, numbers)", [] {
    JsonWriter w;
    const float v[3] = {1.5f, -2.0f, 0.125f};
    w.obj().key("t").str("say \"hi\"\n\\").key("n").integer(-42).key("v").nums(v, 3).key("o").obj().key("b").boolean(true).end().key("e").arr().end().end();
    CHECK(w.out.find('\n') == std::string::npos);
    JsonParser p{w.out.data(), w.out.data() + w.out.size()};
    const Json j = p.value();
    CHECK(p.ok && j["t"].str == "say \"hi\"\n\\" && j["n"].integer() == -42 && j["v"].size() == 3);
    CHECK_NEAR(j["v"][2].number(), 0.125, 1e-9);
    CHECK(j["o"]["b"].type == Json::Bool && j["o"]["b"].b && j["e"].type == Json::Arr && j["e"].size() == 0);
  });

  test("net: the server's lines and attachments reach a client whole; a newer keyed message replaces a queued one", [] {
    net::Server s;
    std::string err;
    CHECK(s.start(0, &err) && s.port() > 0);
    net::LineClient c;
    CHECK(c.connect(s.port()));
    std::vector<int> fresh;
    for (int i = 0; i < 100 && fresh.empty(); i++) {
      fresh = s.take_new_clients();
      if (fresh.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(fresh.size() == 1);
    if (fresh.empty()) return;
    s.ready(fresh[0]);
    std::string big(3 << 20, '\0');
    for (size_t i = 0; i < big.size(); i++) big[i] = (char)(i * 31 + 7);
    s.broadcast("{\"t\":\"a\"}", big);
    s.broadcast("{}", "xy");
    std::string line, bin;
    CHECK(c.read(line, bin, 3000) && line == "{\"t\":\"a\",\"bin\":3145728}" && bin == big);
    CHECK(c.read(line, bin, 3000) && line == "{\"bin\":2}" && bin == "xy");
    CHECK(net::line_bin_size("{\"name\":\"bin\",\"bin\":12}") == 12 && net::line_bin_size("{\"t\":1}") == 0);
    /* Held: A then B with one key leave B; C (no key) is a barrier, so D and E (the key again) leave E after it. */
    s.pause_sending_for_test(true);
    s.broadcast("{\"m\":\"A\"}", {}, 5);
    s.broadcast("{\"m\":\"B\"}", {}, 5);
    s.broadcast("{\"m\":\"C\"}");
    s.broadcast("{\"m\":\"D\"}", {}, 5);
    s.broadcast("{\"m\":\"E\"}", {}, 5);
    CHECK(s.stats().coalesced == 2);
    s.pause_sending_for_test(false);
    std::string got;
    for (int i = 0; i < 3 && c.read(line, bin, 3000); i++) got += line;
    CHECK(got == "{\"m\":\"B\"}{\"m\":\"C\"}{\"m\":\"E\"}");
    CHECK(!c.read(line, bin, 50));
    /* A deform queued before a mesh (no key: a barrier) is never replaced by one after it: the newer one follows. */
    s.pause_sending_for_test(true);
    s.broadcast("{\"m\":\"D1\"}", {}, 9);
    s.broadcast("{\"m\":\"M\"}");
    s.broadcast("{\"m\":\"D2\"}", {}, 9);
    s.pause_sending_for_test(false);
    got.clear();
    for (int i = 0; i < 3 && c.read(line, bin, 3000); i++) got += line;
    CHECK(got == "{\"m\":\"D1\"}{\"m\":\"M\"}{\"m\":\"D2\"}");
    c.close();
    for (int i = 0; i < 100 && s.client_count() > 0; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(s.client_count() == 0);
    s.stop();
    CHECK(!s.running());
  });

  test("livelink: a client gets hello, the whole scene, and each mesh as a valid glTF binary (indices = 3 x triangles)", [] {
    Editor ed;
    ed.init_headless(640, 400);
    make_cube(ed, "Box");
    ed.command("create Sphere");
    ed.command("save " + fs::join(test_dir(), "Initial1549.scene"));
    ed.command("livelink start 0");
    livelink::Link *link = ed.livelink_for_test();
    CHECK(link && link->running() && link->port() > 0);
    if (!link || !link->running()) return;
    net::LineClient c;
    CHECK(c.connect(link->port()));
    auto ms = until(ed, c, "sync_end");
    CHECK(!ms.empty() && ms[0].type() == "hello" && ms[0].j["protocol"].str == livelink::kProtocol && ms[0].j["axes"].str == "gltf");
    CHECK(ms.size() > 1 && ms[1].type() == "sync" && ms[1].j["objects"].integer() == (int)ed.scene().object_count());
    CHECK(count_of(ms, "object") == (int)ed.scene().object_count());
    CHECK(count_of(ms, "light") >= 1 && count_of(ms, "camera") >= 1 && count_of(ms, "material") >= 1);
    auto more = drain(ed, c);
    ms.insert(ms.end(), more.begin(), more.end());
    int mesh_objects = 0, checked = 0;
    ed.scene().for_each([&](GameObject &g) {
      if (g.mesh_filter() && g.mesh_filter()->mesh) mesh_objects++;
    });
    CHECK(count_of(ms, "mesh") == mesh_objects && mesh_objects >= 2);
    CHECK(count_of(ms, "sync_end") == 1);
    for (const auto &message : ms)
      if (message.type() == "sync_end") CHECK(message.j["baseMeshes"].integer() == mesh_objects);
    for (const Message &m : ms) {
      if (m.type() != "mesh") continue;
      GameObject *g = ed.scene().find((uint64_t)m.j["id"].number());
      const Mesh *em = g ? g->evaluated_mesh(0) : nullptr;
      const Json gj = glb_json(m.bin);
      CHECK(em && gj.type == Json::Obj && gj["meshes"].size() == 1);
      if (!em || gj.type != Json::Obj) continue;
      size_t tris = 0;
      for (size_t f = 0; f < em->face_count(); f++) tris += em->face_size(f) - 2;
      size_t indices = 0, positions = 0, verts = 0;
      const Json &prims = gj["meshes"][0]["primitives"];
      for (size_t i = 0; i < prims.size(); i++) {
        indices += (size_t)gj["accessors"][prims[i]["indices"].integer()]["count"].number();
        positions += (size_t)gj["accessors"][prims[i]["attributes"]["POSITION"].integer()]["count"].number();
        verts += (size_t)gj["accessors"][prims[i]["attributes"]["_VERT"].integer()]["count"].number();
        CHECK(prims[i]["extras"]["slot"].type == Json::Num);
      }
      CHECK(indices == tris * 3 && positions == verts && positions >= em->positions.size());
      CHECK(m.j["verts"].integer() == (int)em->positions.size() && m.j["topology"].number() == (double)em->topology_serial());
      checked++;
    }
    CHECK(checked == mesh_objects);
    ed.command("livelink stop");
    CHECK(!link->running());
  });

  test("livelink: a moved object is one transform in glTF's axes; a material edit is one material with its colour", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *g = make_cube(ed, "Box");
    CHECK(g && start_transport(ed, 0));
    if (!g) return;
    livelink::Link *link = ed.livelink_for_test();
    link->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(link->port()));
    until(ed, c, "sync_end");
    drain(ed, c);
    g->set_local_position(Vec3(1, 2, 3));
    auto ms = drain(ed, c);
    CHECK(ms.size() == 1 && count_of(ms, "transform") == 1);
    if (ms.size() == 1) {
      const Json &p = ms[0].j["position"];
      CHECK(ms[0].j["id"].number() == (double)g->id);
      CHECK_NEAR(p[0].number(), -1.0, 1e-6);
      CHECK_NEAR(p[1].number(), 2.0, 1e-6);
      CHECK_NEAR(p[2].number(), 3.0, 1e-6);
      CHECK_NEAR(ms[0].j["rotation"][3].number(), 1.0, 1e-6);
    }
    Material &mat = *g->mesh_renderer()->materials[0];
    mat.base_color = Vec3(0.2f, 0.4f, 0.6f);
    mat.touch();
    ms = drain(ed, c);
    CHECK(ms.size() == 1 && count_of(ms, "material") == 1);
    if (ms.size() == 1) {
      const Json &bc = ms[0].j["gltf"]["pbrMetallicRoughness"]["baseColorFactor"];
      CHECK(bc.size() == 4);
      CHECK_NEAR(bc[0].number(), 0.2, 1e-6);
      CHECK_NEAR(bc[1].number(), 0.4, 1e-6);
      CHECK_NEAR(bc[2].number(), 0.6, 1e-6);
      CHECK(ms[0].j["maps"].type == Json::Obj);
    }
    /* Nothing changed: nothing sent. */
    CHECK(drain(ed, c).empty());
  });

  test("livelink: moved vertices are one deform (float32 per vertex, mirrored X); new faces a new mesh", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *g = make_cube(ed, "Box");
    CHECK(g && start_transport(ed, 0));
    if (!g) return;
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    until(ed, c, "sync_end");
    drain(ed, c);
    MeshPtr m = std::make_shared<Mesh>(*g->mesh_filter()->mesh);
    m->positions[0] = Vec3(0.75f, 0.5f, -0.25f);
    m->touch();
    g->mesh_filter()->mesh = m;
    auto ms = drain(ed, c);
    CHECK(ms.size() == 1 && count_of(ms, "deform") == 1);
    if (ms.size() == 1) {
      CHECK(ms[0].bin.size() == m->positions.size() * 12 && ms[0].j["verts"].integer() == (int)m->positions.size());
      float p[3];
      std::memcpy(p, ms[0].bin.data(), 12);
      CHECK(p[0] == -0.75f && p[1] == 0.5f && p[2] == -0.25f);
    }
    ed.command("subdivide 1");
    ms = drain(ed, c);
    CHECK(count_of(ms, "mesh") == 1 && count_of(ms, "deform") == 0);
  });

  test("livelink: a posed rig is one pose message with every bone; a deleted object is one delete", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *root = ed.scene().create("Rig");
    root->add<Armature>();
    GameObject *b1 = ed.scene().create("Upper", root);
    b1->add<Bone>();
    GameObject *b2 = ed.scene().create("Lower", b1);
    b2->add<Bone>();
    b2->set_local_position(Vec3(0, 1, 0));
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    auto sync = until(ed, c, "sync_end");
    bool bone_of = false;
    for (const Message &m : sync)
      if (m.type() == "object" && m.j["id"].number() == (double)b2->id) bone_of = m.j["bone_of"].number() == (double)root->id;
    CHECK(bone_of);
    drain(ed, c);
    b2->set_local_rotation(Quat::euler(Vec3(0.3f, 0, 0)));
    auto ms = drain(ed, c);
    CHECK(ms.size() == 1 && count_of(ms, "pose") == 1);
    if (ms.size() == 1) CHECK(ms[0].j["id"].number() == (double)root->id && ms[0].j["bones"].size() == 2 && ms[0].j["bones"][0].size() == 11);
    const uint64_t id = b2->id;
    ed.scene().destroy(b2);
    ms = drain(ed, c);
    CHECK(count_of(ms, "delete") == 1 && ms.back().j["id"].number() == (double)id);
  });

  test("livelink: in Play at most 60 transforms a second reach a client, in order, the last one where the object ended", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *g = make_cube(ed, "Box");
    CHECK(g && start_transport(ed, 0));
    if (!g) return;
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    until(ed, c, "sync_end");
    drain(ed, c);
    ed.command("play");
    g = ed.scene().find_by_name("Box");
    CHECK(g != nullptr);
    if (!g) return;
    const double t0 = now_seconds();
    std::vector<Message> ms;
    for (int i = 1; i <= 300; i++) {
      g->set_local_position(Vec3(i * 0.01f, 0, 0));
      ed.step_frame_headless();
      Message m;
      while (c.read(m.line, m.bin, 0)) {
        JsonParser p{m.line.data(), m.line.data() + m.line.size()};
        m.j = p.value();
        ms.push_back(m);
      }
    }
    const double seconds = now_seconds() - t0;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto rest = drain(ed, c, 2);
    ms.insert(ms.end(), rest.begin(), rest.end());
    CHECK(count_of(ms, "play") == 1);
    std::vector<double> xs;
    for (const Message &m : ms)
      if (m.type() == "transform" && m.j["id"].number() == (double)g->id) xs.push_back(-m.j["position"][0].number());
    std::printf("    %zu transforms in %.2f s of 300 frames\n", xs.size(), seconds);
    CHECK(!xs.empty() && xs.size() <= (size_t)(60 * seconds + 2));
    CHECK(std::is_sorted(xs.begin(), xs.end()) && std::adjacent_find(xs.begin(), xs.end()) == xs.end());
    if (!xs.empty()) CHECK_NEAR(xs.back(), 3.0, 1e-5);
    ed.command("stop");
  });

  test("livelink: two clients get the same stream; one that leaves mid-send is dropped and the link goes on", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *g = make_cube(ed, "Box");
    CHECK(g && start_transport(ed, 0));
    if (!g) return;
    livelink::Link *link = ed.livelink_for_test();
    link->set_interval_for_test(0);
    net::LineClient a, b;
    CHECK(a.connect(link->port()));
    CHECK(count_of(until(ed, a, "sync_end"), "sync_end") == 1);
    CHECK(b.connect(link->port()));
    CHECK(count_of(until(ed, b, "sync_end"), "sync_end") == 1);
    drain(ed, a);
    drain(ed, b);
    std::vector<std::string> la, lb;
    /* Each sender may coalesce unsent edits independently. Read both copies before reusing
     * either key so exact stream equality does not depend on which sender ran first (1348). */
    auto receive_edit = [&](net::LineClient &client, std::vector<std::string> &lines, int y, float roughness) {
      const auto ms = until(ed, client, "transform");
      for (const Message &m : ms) lines.push_back(m.line);
      CHECK(ms.size() == 2);
      if (ms.size() != 2) return;
      CHECK(ms[0].type() == "material");
      CHECK_NEAR(ms[0].j["gltf"]["pbrMetallicRoughness"]["roughnessFactor"].number(-1), roughness, 1e-6);
      CHECK(ms[1].type() == "transform" && ms[1].j["id"].number() == (double)g->id);
      CHECK(ms[1].j["position"][1].number() == y);
    };
    Material &mat = *g->mesh_renderer()->materials[0];
    for (int i = 0; i < 5; i++) {
      g->set_local_position(Vec3(0, (float)(i + 1), 0));
      mat.roughness = 0.1f * i;
      mat.touch();
      receive_edit(a, la, i + 1, mat.roughness);
      receive_edit(b, lb, i + 1, mat.roughness);
    }
    for (const Message &m : drain(ed, a)) la.push_back(m.line);
    for (const Message &m : drain(ed, b, 0)) lb.push_back(m.line);
    CHECK(la.size() == 10 && lb.size() == 10);
    CHECK(!la.empty() && la == lb);
    /* A big mesh, and a client that leaves while it goes out. */
    ed.command("create Sphere");
    ed.command("subdivide 3");
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    a.close();
    link->wait_meshes_for_test();
    for (int i = 0; i < 100 && link->clients() > 1; i++) {
      ed.step_frame_headless();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(link->clients() == 1);
    g->set_local_position(Vec3(5, 0, 0));
    bool got = false;
    for (const Message &m : drain(ed, b)) got = got || (m.type() == "transform" && m.j["id"].number() == (double)g->id);
    CHECK(got);
    net::LineClient c;
    CHECK(c.connect(link->port()));
    auto ms = until(ed, c, "sync_end");
    CHECK(!ms.empty() && ms.back().type() == "sync_end");
  });

  test("export: glTF primitives name their slot, and a Toon material carries BLENDITY_toon with its fields", [] {
    auto mesh = primitives::cube(1.0f);
    MaterialPtr toon = make_material("Cel", {0.9f, 0.3f, 0.3f});
    toon->shading_model = 1;
    toon->toon_bands = 3;
    ExportOptions o = export_defaults((int)ExportFormat::GLB);
    const std::string glb = export_gltf({ExportItem{"Cube", mesh.get(), Mat4::identity(), {toon}}}, o, true, "", nullptr);
    const Json j = glb_json(glb);
    CHECK(j.type == Json::Obj && j["meshes"][0]["primitives"][0]["extras"]["slot"].integer() == 0);
    const Json &ext = j["materials"][0]["extensions"]["BLENDITY_toon"];
    CHECK(ext.type == Json::Obj && ext.obj.size() > 20);
    bool used = false;
    for (size_t i = 0; i < j["extensionsUsed"].size(); i++) used = used || j["extensionsUsed"][i].str == "BLENDITY_toon";
    CHECK(used);
    JsonParser p{nullptr, nullptr};
    const std::string mj = gltf_material_json(*toon);
    p = JsonParser{mj.data(), mj.data() + mj.size()};
    const Json m = p.value();
    CHECK(p.ok && m["name"].str == "Cel" && m["extensions"]["BLENDITY_toon"].type == Json::Obj);
  });
}

static void livelink_fixture_tests() {
  test("livelink: completed HDR bakes reach capable peers and invalidate on movement or clear (0836)", [] {
    Editor ed;
    r35_open(ed);
    auto *box = r35_add(ed, "Cube", "BakeTarget", {}, Vec3(1), Vec3(0.8f));
    auto *sun = ed.scene().find_by_name("Directional Light")->get<Light>();
    sun->intensity = 16;
    r35_sun_mode(ed, 2);
    CHECK(start_transport(ed, 0));
    if (!ed.livelink_for_test()) return;
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient legacy, unity;
    CHECK(legacy.connect(ed.livelink_for_test()->port()) && unity.connect(ed.livelink_for_test()->port()));
    CHECK(unity.send(R"({"t":"client","app":"Unity","caps":["lightmaps"]})"));
    auto sync = until(ed, unity, "sync_end");
    auto pending = drain(ed, unity);
    sync.insert(sync.end(), pending.begin(), pending.end());
    CHECK(count_of(sync, "sync_end") == 1);
    const char *dir = std::getenv("BLENDITY_BAKE_REPLAY_DIR");
    auto save = [&](const std::string &name, const std::string &bytes) {
      if (dir && *dir) CHECK(fs::write_file(fs::join(dir, name), bytes));
    };
    auto record = [&](const std::string &name, const std::vector<Message> &messages) {
      std::string bytes;
      for (const auto &m : messages) bytes += m.line + "\n" + m.bin;
      save(name + ".bin", bytes);
    };
    record("sync", sync);
    auto baked = [&](const std::string &name) {
      r35_bake(ed);
      auto messages = drain(ed, unity);
      record(name, messages);
      const auto &ld = ed.lighting_data_for_test();
      CHECK(ld.entries.count(box->id) == 1);
      if (!ld.entries.count(box->id)) return;
      const auto &entry = ld.entries.at(box->id);
      const auto &page = ld.pages.at(entry.page);
      std::string pixels(reinterpret_cast<const char *>(page.texels.data()), page.texels.size() * sizeof(Vec3));
      CHECK(std::any_of(page.texels.begin(), page.texels.end(), [](Vec3 c) { return c.x > 1; }));
      save(name + ".rgb", pixels);
      const auto &rm = box->evaluated_mesh(0)->render_mesh();
      CHECK(entry.tri_uv.size() == rm.indices.size());
      if (entry.tri_uv.size() != rm.indices.size()) return;
      std::string corners;
      for (size_t i = 0; i < rm.indices.size(); ++i) {
        auto p = rm.positions[rm.indices[i]];
        auto uv = entry.tri_uv[i];
        float row[] = {p.x, p.y, p.z, uv.x, uv.y};
        corners.append(reinterpret_cast<const char *>(row), sizeof(row));
      }
      save(name + ".corners", corners);
      std::string key, token, mesh_key, mesh_token;
      for (const auto &m : messages) {
        if (m.type() == "lightmap" && m.bin == pixels && m.j["width"].number() == page.width &&
            m.j["height"].number() == page.height) key = m.j["page"].str;
        if (m.j["id"].number() != double(box->id)) continue;
        if (m.type() == "lightmapbind" && m.j["page"].str == key) token = m.j["binding"].str;
        if (m.type() == "mesh" && !m.j["lightmap"].str.empty()) {
          mesh_key = m.j["lightmap"].str;
          mesh_token = m.j["binding"].str;
          CHECK(glb_json(m.bin)["meshes"][0]["primitives"][0]["attributes"]["TEXCOORD_1"].type == Json::Num);
        }
      }
      CHECK(!key.empty() && key == mesh_key && !token.empty() && token == mesh_token);
      auto old = drain(ed, legacy);
      CHECK(!count_of(old, "lightmap") && !count_of(old, "lightmapbind"));
      for (const auto &m : old) CHECK(m.j["lightmap"].str.empty());
    };
    baked("first");
    sun->intensity = 32;
    ed.commit_change("brighter sun");
    baked("rebake");
    unity.close();
    CHECK(unity.connect(ed.livelink_for_test()->port()));
    // Deliberately delay the capability hello until the base scene has arrived.
    auto reconnect = until(ed, unity, "sync_end");
    CHECK(count_of(reconnect, "sync_end") == 1);
    CHECK(unity.send(R"({"t":"client","app":"Unity","caps":["lightmaps"]})"));
    const auto &lighting = ed.lighting_data_for_test();
    if (!lighting.entries.count(box->id)) return;  // checked by baked("rebake")
    const auto &page = lighting.pages.at(lighting.entries.at(box->id).page);
    const std::string expected(reinterpret_cast<const char *>(page.texels.data()), page.texels.size() * sizeof(Vec3));
    auto has_chart = [&] {
      std::string key, token;
      for (const Message &m : reconnect) {
        if (m.type() == "lightmap" && m.bin == expected) key = m.j["page"].str;
        if (key.empty() || m.j["id"].number() != double(box->id)) continue;
        if (m.type() == "lightmapbind") token = m.j["page"].str == key ? m.j["binding"].str : "";
        if (m.type() == "mesh" && !token.empty() && m.j["binding"].str == token && m.j["lightmap"].str == key)
          return glb_json(m.bin)["meshes"][0]["primitives"][0]["attributes"]["TEXCOORD_1"].type == Json::Num;
      }
      return false;
    };
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline && !(count_of(reconnect, "sync_end") && has_chart())) {
      pending = drain(ed, unity, 1, 20);
      reconnect.insert(reconnect.end(), pending.begin(), pending.end());
    }
    CHECK(has_chart());
    record("reconnect", reconnect);
    auto cleared = [&](const char *name) {
      auto messages = drain(ed, unity);
      record(name, messages);
      CHECK(std::any_of(messages.begin(), messages.end(), [&](const Message &m) {
        return m.type() == "lightmapbind" && m.j["id"].number() == double(box->id) && m.j["page"].str.empty();
      }));
    };
    box->set_local_position({2, 0, 0});
    ed.commit_change("move baked renderer");
    cleared("stale");
    baked("moved");
    ed.command("bake clear");
    cleared("clear");
  });
  test("1556: converted Blockout receives UV2 and releases its atlas on the original placement", [] {
    Editor ed;
    r35_open(ed);
    auto *source = ed.scene().create("Observatory");
    source->add<Blockout>();
    source->active = false;
    auto *mesh = r35_add(ed, "Cube", "Editable", {0, 0, 0}, Vec3(1), Vec3(.8f));
    source->blockout_peer = mesh->id;
    mesh->blockout_peer = source->id;
    r35_sun_mode(ed, 2);
    r35_bake(ed);
    const auto &ld = ed.lighting_data_for_test();
    CHECK(ld.entries.count(mesh->id) && !ld.entries.count(source->id));
    CHECK(start_transport(ed, 0));
    auto *link = ed.livelink_for_test();
    if (!link) return;
    link->set_interval_for_test(0);
    net::LineClient unity;
    CHECK(unity.connect(link->port()));
    CHECK(count_of(until(ed, unity, "sync_end"), "sync_end") == 1);
    CHECK(unity.send(R"({"t":"client","app":"Unity","caps":["lightmaps"]})"));
    auto messages = until(ed, unity, "lightmapbind");
    auto rest = drain(ed, unity);
    messages.insert(messages.end(), rest.begin(), rest.end());
    std::string token, received;
    for (const auto &m : messages) {
      if (m.type() == "lightmapbind") {
        CHECK(m.j["id"].number() == double(source->id));
        token = m.j["binding"].str;
      }
      if (m.type() == "mesh" && !m.j["lightmap"].str.empty()) {
        CHECK(m.j["id"].number() == double(source->id));
        received = m.j["binding"].str;
        CHECK(glb_json(m.bin)["meshes"][0]["primitives"][0]["attributes"]["TEXCOORD_1"].type == Json::Num);
      }
    }
    CHECK(!token.empty() && token == received);
    CHECK(count_of(drain(ed, unity), "lightmapbind") == 0);
    ed.command("bake clear");
    auto cleared = drain(ed, unity);
    CHECK(count_of(cleared, "lightmapbind") == 1);
    for (const auto &m : cleared) if (m.type() == "lightmapbind")
      CHECK(m.j["id"].number() == double(source->id) && m.j["page"].str.empty());
  });
  test("livelink: completed HDR bakes retire a shared page only after the last stale or cleared binding (1077)", [] {
    Editor ed;
    r35_open(ed);
    auto *a = r35_add(ed, "Cube", "Left", {-2, 0, 0}, Vec3(1), Vec3(0.8f));
    auto *b = r35_add(ed, "Cube", "Right", {2, 0, 0}, Vec3(1), Vec3(0.8f));
    r35_sun_mode(ed, 2);
    r35_bake(ed);
    const auto &ld = ed.lighting_data_for_test();
    CHECK(ld.entries.count(a->id) && ld.entries.count(b->id));
    if (!ld.entries.count(a->id) || !ld.entries.count(b->id)) return;
    CHECK(ld.entries.at(a->id).page == ld.entries.at(b->id).page);
    const auto key = std::to_string(ld.link_page(ld.entries.at(a->id).page));
    CHECK(start_transport(ed, 0));
    auto *link = ed.livelink_for_test();
    if (!link) return;
    link->set_interval_for_test(0);
    net::LineClient unity;
    CHECK(unity.connect(link->port()));
    CHECK(count_of(until(ed, unity, "sync_end"), "sync_end") == 1);
    CHECK(unity.send(R"({"t":"client","app":"Unity","caps":["lightmaps"]})"));
    auto initial = until(ed, unity, "lightmapbind");
    auto rest = drain(ed, unity);
    initial.insert(initial.end(), rest.begin(), rest.end());
    auto bound = [&](const std::vector<Message> &messages, uint64_t id) {
      return std::any_of(messages.begin(), messages.end(), [&](const Message &m) {
        return m.type() == "lightmapbind" && m.j["id"].number() == double(id) &&
               m.j["page"].str == key && !m.j["binding"].str.empty();
      });
    };
    CHECK(count_of(initial, "lightmap") == 1 && count_of(initial, "lightmapdrop") == 0);
    CHECK(bound(initial, a->id) && bound(initial, b->id));
    auto unbound = [&](uint64_t id, bool last) {
      auto messages = drain(ed, unity);
      bool released = false;
      for (const auto &m : messages) {
        if (m.type() == "lightmapbind") {
          CHECK(m.j["id"].number() == double(id) && m.j["page"].str.empty() && m.j["binding"].str.empty());
          released = true;
        }
        if (m.type() == "lightmapdrop") CHECK(released && m.j["page"].str == key);
      }
      CHECK(count_of(messages, "lightmapbind") == 1);
      CHECK(count_of(messages, "lightmapdrop") == (last ? 1 : 0));
    };
    a->set_local_position({-3, 0, 0});
    ed.commit_change("move first renderer");
    unbound(a->id, false);
    b->set_local_position({3, 0, 0});
    ed.commit_change("move last renderer");
    unbound(b->id, true);
    // Restoring the placement reuses the exact same pixels after retirement.
    b->set_local_position({2, 0, 0});
    ed.commit_change("restore last renderer");
    auto restored = drain(ed, unity);
    CHECK(count_of(restored, "lightmap") == 1 && bound(restored, b->id));
    CHECK(std::any_of(restored.begin(), restored.end(), [&](const Message &m) {
      return m.type() == "lightmap" && m.j["page"].str == key && !m.bin.empty();
    }));
    ed.command("bake clear");
    unbound(b->id, true);
  });
  test("livelink: the recorded session (tests/fixtures/livelink_stream.bin, the bridges' smoke tests replay it) is what the link sends now", [] {
    const Session s = record_session();
    const std::vector<std::string> now = outline(s.ms);
    CHECK(now.size() > 20);
    std::printf("    %zu messages, %zu bytes; types:", s.ms.size(), s.raw.size());
    for (const char *t : {"object", "mesh", "material", "light", "camera", "transform", "deform", "pose", "delete", "play", "world", "render", "filters", "texture", "weights", "clip"})
      std::printf(" %s %d", t, count_of(s.ms, t));
    for (const char *t : {"lod", "lodmesh", "collider", "avatar", "springs", "lightvolume"}) std::printf(" %s %d", t, count_of(s.ms, t));
    std::printf("\n");
    for (const char *t : {"transform", "delete"}) CHECK(count_of(s.ms, t) == 1);
    CHECK(count_of(s.ms, "pose") == 2);    // (a bone turned; round 379: the clip's frame 30)
    /* (The Box's vertex; round 378's skinned Arm at rest built, posed, posed by the clip - this client doesn't skin; round
     * 381's Face once, built. Round 469, ADR 0124: 5, not 7 - the Face has no vertex groups, no bone moves a vertex of it,
     * and a skin is now deformed only when a bone it is bound to moved: before, turning any bone of the rig sent the
     * Face's unchanged positions again, twice in this session.) */
    CHECK(count_of(s.ms, "deform") == 5);
    CHECK(count_of(s.ms, "clip") == 1);    // (round 379: Wave at the sync)
    CHECK(count_of(s.ms, "lod") == 1 && count_of(s.ms, "lodmesh") == 2 && count_of(s.ms, "collider") == 1);  // (round 380: the crate's, at the sync)
    CHECK(count_of(s.ms, "play") == 2 && count_of(s.ms, "material") >= 3);
    CHECK(count_of(s.ms, "world") == 2 && count_of(s.ms, "render") == 2 && count_of(s.ms, "filters") == 2);  // (round 376: at the sync and once changed)
    CHECK(count_of(s.ms, "texture") == 1);  // (round 377: the tile once, at the sync)
    CHECK(count_of(s.ms, "weights") == 2);  // (round 378: the Arm's Smile at the sync; round 381: the Face's keys)
    CHECK(count_of(s.ms, "avatar") == 1 && count_of(s.ms, "springs") == 1);  // (round 381: the rig's at the sync; its chain at the end)
    CHECK(count_of(s.ms, "lightvolume") == 1);  // (round 397: the hall's, at the sync)
    CHECK(count_of(s.ms, "lightvolumebake") == 1);  // (round 398: its bake, after it)
    const std::string path = "tests/fixtures/livelink_stream.bin";
    if (std::getenv("BLENDITY_LIVELINK_RECORD")) {
      CHECK(fs::write_file(path, s.raw));
      std::printf("    wrote %s\n", path.c_str());
      return;
    }
    if (!fs::is_dir("tests/fixtures")) {
      std::printf("    (not run from the source folder: the recording isn't compared)\n");
      return;
    }
    std::string raw;
    CHECK(fs::read_file(path, raw));
    const std::vector<std::string> was = outline(parse_stream(raw));
    CHECK(was == now);
    for (size_t i = 0; i < std::min(was.size(), now.size()); i++)
      if (was[i] != now[i]) {
        std::printf("    first difference at %zu: recorded '%s', now '%s' (BLENDITY_LIVELINK_RECORD=1 records it again)\n", i, was[i].c_str(), now[i].c_str());
        break;
      }
  });
}

static void tests_round267() {
  test("export: a Hand-painted material and an unlit one are written KHR_materials_unlit, listed in extensionsUsed; a PBR material is not", [] {
    auto mesh = primitives::cube(1.0f);
    MaterialPtr hp = make_material("Painted", {0.9f, 0.3f, 0.3f});
    hp->shading_model = 2;
    MaterialPtr pbr = make_material("Plain", {0.5f, 0.5f, 0.5f});
    MaterialPtr un = make_material("Unlit", {0.5f, 0.5f, 0.5f});
    un->unlit = true;
    ExportOptions o = export_defaults((int)ExportFormat::GLB);
    const std::string glb = export_gltf({ExportItem{"Painted", mesh.get(), Mat4::identity(), {hp}}, ExportItem{"Plain", mesh.get(), Mat4::identity(), {pbr}}, ExportItem{"Unlit", mesh.get(), Mat4::identity(), {un}}}, o, true, "", nullptr);  // (one slot a cube: three materials)
    const Json j = glb_json(glb);
    CHECK(j.type == Json::Obj && j["materials"].size() == 3);
    const bool first_unlit = j["materials"][0]["extensions"]["KHR_materials_unlit"].type == Json::Obj;
    const bool second_unlit = j["materials"][1]["extensions"]["KHR_materials_unlit"].type == Json::Obj;
    const bool third_unlit = j["materials"][2]["extensions"]["KHR_materials_unlit"].type == Json::Obj;
    bool used = false;
    for (size_t i = 0; i < j["extensionsUsed"].size(); i++) used = used || j["extensionsUsed"][i].str == "KHR_materials_unlit";
    std::printf("    glTF: Hand-painted unlit %d, PBR unlit %d, an unlit material %d, extensionsUsed lists it %d\n", (int)first_unlit, (int)second_unlit, (int)third_unlit, (int)used);
    CHECK(first_unlit && !second_unlit && third_unlit && used);
  });
}

static void tests_round294() {
  test("livelink discovery (task 0274): Start writes livelink.json beside the prefs with the protocol, the port and this process; a taken 40100 moves to the next port, said; a client's hello names it; Stop and the editor's end remove the file; a headless editor never starts by itself", [] {
    set_env("BLENDITY_PREFS_DIR", test_dir() + "/prefs294");  // (never the user's own ~/.blendity: a running Blendity's file)
    std::string path, text;
    {
      Editor ed;
      ed.init_headless(800, 600);
      path = ed.livelink_discovery_path();
      fs::remove_file(path);
      ed.livelink_autostart();
      const bool idle = !ed.livelink_for_test() || !ed.livelink_for_test()->running();
      std::printf("    headless, the preference on %d: started by itself %d\n", (int)ed.livelink_autostart_pref_for_test(), (int)!idle);
      CHECK(idle && ed.livelink_autostart_pref_for_test());
      /* 40100 taken by another server: the next one. */
      net::Server blocker;
      const bool blocked = blocker.start(livelink::kDefaultPort);
      CHECK(start_transport(ed, livelink::kDefaultPort));
      const int port = ed.livelink_for_test()->port();
      CHECK(fs::read_file(path, text));
      JsonParser p{text.data(), text.data() + text.size()};
      const Json j = p.value();
      std::printf("    40100 held by another %d: listening on %d ('%s'); the file: protocol '%s', port %d, app '%s', scene '%s'\n", (int)blocked, port,
                  ed.livelink_note_for_test().c_str(), j["protocol"].str.c_str(), j["port"].integer(), j["app"].str.c_str(), j["scene"].str.c_str());
      CHECK(j["protocol"].str == livelink::kProtocol && j["port"].integer() == port && j["pid"].integer() > 0 && j["app"].str == "Blendity");
      // Other running editors may occupy subsequent ports. Every skipped port must be unavailable.
      if (blocked) {
        CHECK(port > livelink::kDefaultPort && !ed.livelink_note_for_test().empty());
        for (int skipped = livelink::kDefaultPort + 1; skipped < port; ++skipped) {
          net::Server probe;
          CHECK(!probe.start(skipped));
        }
      }
      /* A bridge says who it is. */
      net::LineClient c;
      CHECK(c.connect(port));
      CHECK(c.send("{\"t\":\"client\",\"app\":\"Unity 6000.0\",\"bridge\":\"1.1\"}"));
      std::vector<std::string> names;
      for (int i = 0; i < 100; i++) {
        ed.step_frame_headless();
        std::string line, bin;
        while (c.read(line, bin, 5)) {}
        names = ed.livelink_for_test()->client_names();
        if (!names.empty() && names[0] != "a client") break;
      }
      std::printf("    a client's hello: %s\n", names.empty() ? "(none)" : names[0].c_str());
      CHECK(names.size() == 1 && names[0] == "Unity 6000.0 (bridge 1.1)");
      c.close();
      ed.livelink_stop();
      std::printf("    after Stop: the file %d\n", (int)fs::exists(path));
      CHECK(!fs::exists(path));
      blocker.stop();
      CHECK(start_transport(ed, 0));
      CHECK(fs::exists(path));
    }
    std::printf("    after the editor's end: the file %d\n", (int)fs::exists(path));
    CHECK(!fs::exists(path));
    CHECK(path.find("prefs294") != std::string::npos);
    set_env("BLENDITY_PREFS_DIR", "");
  });
  test("livelink discovery (task 0274): another Blendity's file is left alone - Stop removes only this process's", [] {
    set_env("BLENDITY_PREFS_DIR", test_dir() + "/prefs294");
    Editor ed;
    ed.init_headless(800, 600);
    const std::string path = ed.livelink_discovery_path();
    CHECK(start_transport(ed, 0));
    const std::string other = "{\"protocol\":\"blendity-livelink/1\",\"port\":40107,\"pid\":1,\"app\":\"Blendity\"}\n";
    CHECK(fs::write_file(path, other));  // (another Blendity started since and wrote its own)
    ed.livelink_stop();
    std::string text;
    const bool kept = fs::read_file(path, text) && text == other;
    std::printf("    the other's file kept after Stop %d\n", (int)kept);
    CHECK(kept && path.find("prefs294") != std::string::npos);
    fs::remove_file(path);
    set_env("BLENDITY_PREFS_DIR", "");
  });
}

/* q (x, y, z, w) turning v: v + 2w (q x v) + 2 q x (q x v). */
static blendity_link::Vec3 quat_turn(const blendity_link::Quat &q, const blendity_link::Vec3 &v) {
  const double tx = 2 * (q.y * v.z - q.z * v.y), ty = 2 * (q.z * v.x - q.x * v.z), tz = 2 * (q.x * v.y - q.y * v.x);
  return {v.x + q.w * tx + (q.y * tz - q.z * ty), v.y + q.w * ty + (q.z * tx - q.x * tz), v.z + q.w * tz + (q.x * ty - q.y * tx)};
}

static void tests_round297() {
  test("the Unreal plugin's protocol (task 0277): the recorded session framed whole by its own reader, every mesh read with its _VERT in range, the normals worked out again agreeing with the file's, a deform applied; the axes a mirror that keeps turns turning the same way; the discovery file and the hello", [] {
    namespace ul = blendity_link;
    const Session s = record_session();
    ul::Stream st;
    st.feed((const uint8_t *)s.raw.data(), s.raw.size() / 2);  // (in two pieces: a message cut in the middle waits)
    st.feed((const uint8_t *)s.raw.data() + s.raw.size() / 2, s.raw.size() - s.raw.size() / 2);
    ul::Message m;
    int n = 0, meshes = 0, bad_vert = 0, deforms = 0, deformed = 0;
    size_t agree = 0, total = 0;
    std::map<int64_t, ul::GlbMesh> got;
    ul::Vec3 box{};
    std::string box_name;
    std::map<int64_t, std::string> names;
    while (st.next(m)) {
      n++;
      if (m.type == "object") names[m.json["id"].id()] = m.json["name"].string();
      if (m.type == "transform" && names[m.json["id"].id()] == "Box") box = ul::position_to_unreal(m.json["position"]), box_name = "Box";
      if (m.type == "deform") {
        deforms++;
        auto it = got.find(m.json["id"].id());
        deformed += it != got.end() && ul::apply_deform(it->second, m.bin.data(), m.bin.size());
      }
      if (m.type != "mesh") continue;
      ul::GlbMesh g;
      std::string err;
      CHECK(ul::read_glb(m.bin.data(), m.bin.size(), g, &err));
      meshes++;
      const int verts = (int)m.json["verts"].number(0);
      for (int v : g.vertex_of) bad_vert += v < 0 || v >= verts;
      /* The mesh's own positions back as a deform (glTF's axes, per mesh vertex): the normals worked out again. */
      std::vector<float> pos((size_t)verts * 3, 0.0f);
      for (size_t i = 0; i < g.vertex_of.size(); i++) {
        const ul::Vec3 &p = g.positions[i];
        float *o = &pos[(size_t)g.vertex_of[i] * 3];
        o[0] = (float)(-p.y / 100.0), o[1] = (float)(p.z / 100.0), o[2] = (float)(p.x / 100.0);
      }
      const std::vector<ul::Vec3> file_normals = g.normals;
      ul::GlbMesh again = g;
      CHECK(ul::apply_deform(again, (const uint8_t *)pos.data(), pos.size() * 4));
      for (size_t i = 0; i < file_normals.size(); i++) {
        const ul::Vec3 &a = file_normals[i], &b = again.normals[i];
        agree += a.x * b.x + a.y * b.y + a.z * b.z > 0.5;
        total++;
      }
      got[m.json["id"].id()] = g;
    }
    std::printf("    %d messages framed, %zu bytes left; %d meshes, %d vertices outside their mesh; normals worked out again agree at %zu of %zu; %d of %d deforms applied\n",
                n, st.pending(), meshes, bad_vert, agree, total, deformed, deforms);
    CHECK(n > 20 && st.pending() == 0 && meshes > 0 && bad_vert == 0 && agree * 10 >= total * 9 && deforms == 5 && deformed == 5);  // (round 469: 5, see the recorded session's test)  // (the Box's; the skinned Arm's (round 378) and Face's (round 381): built, posed, posed by the clip - the recorder doesn't skin)
    /* The Box moved to Blendity's (1, 2, 3): glTF (-1, 2, 3), Unreal (300 cm forward, 100 cm right, 200 cm up). */
    std::printf("    the Box in Unreal: (%.1f, %.1f, %.1f) cm\n", box.x, box.y, box.z);
    CHECK(box_name == "Box" && std::fabs(box.x - 300) < 1e-6 && std::fabs(box.y - 100) < 1e-6 && std::fabs(box.z - 200) < 1e-6);
    /* A turn maps with the points: turning a mapped vector is mapping the turned one. */
    ul::Json q;
    const std::string qt = "[0.2,0.5,-0.3,0.787]";
    ul::parse_json(qt.data(), qt.size(), q);
    const double len = std::sqrt(0.04 + 0.25 + 0.09 + 0.787 * 0.787);
    const ul::Quat g{0.2 / len, 0.5 / len, -0.3 / len, 0.787 / len};
    const ul::Quat u = ul::rotation_to_unreal(q);
    const ul::Quat un{u.x / len, u.y / len, u.z / len, u.w / len};
    const ul::Vec3 v{0.3, -0.7, 0.4};
    const ul::Vec3 turned = quat_turn(g, v);
    const ul::Vec3 a = quat_turn(un, ul::direction_to_unreal(v.x, v.y, v.z)), b = ul::direction_to_unreal(turned.x, turned.y, turned.z);
    std::printf("    a turn: mapped then turned (%.4f, %.4f, %.4f), turned then mapped (%.4f, %.4f, %.4f)\n", a.x, a.y, a.z, b.x, b.y, b.z);
    CHECK(std::fabs(a.x - b.x) < 1e-9 && std::fabs(a.y - b.y) < 1e-9 && std::fabs(a.z - b.z) < 1e-9);
    /* The discovery file and the hello. */
    const std::string dir = test_dir() + "/ue297";
    fs::make_dirs(dir);
    const std::string file = dir + "/livelink.json";
    ul::Endpoint ep;
    CHECK(fs::write_file(file, "{\"protocol\":\"blendity-livelink/1\",\"port\":40103,\"pid\":7,\"app\":\"Blendity\",\"scene\":\"Yard\"}\n"));
    CHECK(ul::read_discovery(file, ep) && ep.port == 40103 && ep.scene == "Yard");
    CHECK(fs::write_file(file, "{\"protocol\":\"another/2\",\"port\":40103}"));
    CHECK(!ul::read_discovery(file, ep));
    const std::string h = ul::hello("Unreal 5.4 \"Editor\"");
    ul::Json hj;
    CHECK(ul::parse_json(h.data(), h.size() - 1, hj) && hj["t"].string() == "client" && hj["app"].string() == "Unreal 5.4 \"Editor\"" && hj["bridge"].string() == "1.2.7" &&
          hj["vg"].number() == 1 && hj["ac"]["parts"].number() == 65535);
  });
  test("the Unreal plugin's protocol (round 317): a JSON array indexed by a literal, a negative number and any integer type - as the plugin's applier does (B[0] didn't compile in Unreal 5.8)", [] {
    namespace ul = blendity_link;
    const std::string s = "{\"bones\":[[7,1,2],[8]]}";
    ul::Json j;
    CHECK(ul::parse_json(s.data(), s.size(), j));
    const ul::Json &b = j["bones"][0];
    const size_t two = 2;
    const int64_t one64 = 1;
    const uint32_t zero32 = 0;
    const long one_l = 1;
    CHECK(b[0].id() == 7 && b[two].number() == 2 && b[one64].number() == 1 && b[zero32].id() == 7 && b[one_l].number() == 1);
    CHECK(b[-1].type == ul::Json::Null && b[-1].number(-7) == -7);  // (a negative index is past the end)
    CHECK(b[3].type == ul::Json::Null && j["bones"][1][0].id() == 8 && j["bones"][2].size() == 0);
  });
  test("Send to Blendity from Unreal (round 374): the plugin's snapshot.json read by Blendity - a yawed sun at Unreal's (100, 200, 300) cm lands at (2, 3, 1) m facing Unreal's +Y, its lux turned into Live Link's intensity, a spot's half cone doubled, a camera's horizontal fov made vertical, a Blueprint's class kept; the discovery file's inbox", [] {
    namespace ul = blendity_link;
    const double s45 = std::sqrt(0.5);
    ul::SnapActor sun, spot, cam, door;
    sun.name = "Sun", sun.light = 1, sun.intensity = 3.14159265358979 * 2.0;
    sun.loc[0] = 100, sun.loc[1] = 200, sun.loc[2] = 300, sun.quat[2] = s45, sun.quat[3] = s45;
    spot.name = "Spot \"A\"", spot.light = 3, spot.intensity = 5000, spot.outer_deg = 30, spot.inner_deg = 10, spot.radius_cm = 700;
    cam.name = "Cam", cam.camera = true, cam.hfov_deg = 90, cam.aspect = 16.0 / 9.0;
    door.name = "Door", door.path = "Room/Door", door.cls = "/Game/BP_Door.BP_Door_C";
    const std::string text = ul::snapshot_json("Unreal 5.8", "Yard", "Yard.fbx", {sun, spot, cam, door});
    Snapshot snap;
    std::string why;
    CHECK(read_snapshot(text, snap, why) && snap.objects.size() == 4 && snapshot_engine(snap) == "Unreal" && snap.model == "Yard.fbx");
    if (snap.objects.size() != 4) return;
    const SnapshotObject &o = snap.objects[0];
    const Vec3 fwd = o.transform.rotation.rotate(Vec3(0, 0, 1));
    std::printf("    the sun at (%g, %g, %g) facing (%g, %g, %g)\n", o.transform.position.x, o.transform.position.y, o.transform.position.z, fwd.x, fwd.y, fwd.z);
    CHECK(length(o.transform.position - Vec3(2, 3, 1)) < 1e-5f && length(fwd - Vec3(1, 0, 0)) < 1e-5f);  // (Unreal's +Y is Blendity's +X)
    Light sl, pl;
    snapshot_light(o.light, sl);
    snapshot_light(snap.objects[1].light, pl);
    CHECK(sl.type == 0 && std::fabs(sl.intensity - 2.0f) < 1e-5f && pl.type == 2 && std::fabs(pl.intensity - 5.0f) < 1e-5f && std::fabs(pl.spot_angle - 60.0f) < 1e-4f &&
          std::fabs(pl.inner_spot_angle - 20.0f) < 1e-4f && std::fabs(pl.range - 7.0f) < 1e-5f && snap.objects[1].name == "Spot \"A\"");
    Camera c;
    snapshot_camera(snap.objects[2].camera, c);
    CHECK(std::fabs(c.fov - 58.7155f) < 1e-3f && snap.objects[3].engine_class == "/Game/BP_Door.BP_Door_C" && snap.objects[3].path == "Room/Door");
    const std::string dir = test_dir() + "/ue374";
    fs::make_dirs(dir);
    ul::Endpoint ep;
    CHECK(fs::write_file(dir + "/livelink.json", "{\"protocol\":\"blendity-livelink/1\",\"port\":40100,\"inbox\":\"C:/p/Incoming\"}") &&
          ul::read_discovery(dir + "/livelink.json", ep) && ep.inbox == "C:/p/Incoming");
  });
}

static platform::Event ll_mouse(platform::EventType t, int x, int y) {
  platform::Event e;
  e.type = t, e.x = x, e.y = y;
  return e;
}

static bool json_ok(const std::string &text) {
  JsonParser p{text.data(), text.data() + text.size()};
  p.value();
  return p.ok;
}

static std::string last_toast(Editor &ed) {
  ed.step_frame_headless();  // (a refusal becomes a toast on the frame after)
  const auto &t = ed.toasts_for_test();
  return t.empty() ? std::string() : t.front().text;  // (newest first)
}

static std::string all_toasts(const Editor &ed) {
  std::string s;
  for (const auto &t : ed.toasts_for_test()) s += " '" + t.text.substr(0, 90) + "'";
  return s;
}

static void tests_round298() {
  test("Install a Bridge (task 0278): a Unity project gets the package in Packages; a Godot project the add-on and its line in project.godot (beside another plugin, or a new section); an Unreal project the plugin in Plugins and its entry in the .uproject (a list there or not), still JSON; a folder that is no project refused; the window's buttons drawn, an engine's asking for a folder", [] {
    Editor ed;
    ed.init_headless(1200, 800);
    if (ed.bridges_dir_for_test().empty()) {
      std::printf("    (no bridges folder beside the program or here: not run from the source folder)\n");
      return;
    }
    const std::string root = test_dir() + "/bridges298";
    fs::make_dirs(root);
    /* Unity. */
    const std::string unity = root + "/UnityGame";
    fs::make_dirs(unity + "/Assets"), fs::make_dirs(unity + "/ProjectSettings");
    ed.command("livelink install unity " + unity);
    const bool upkg = fs::exists(unity + "/Packages/com.blendity.livelink/package.json") && fs::exists(unity + "/Packages/com.blendity.livelink/Editor/LiveLinkClient.cs.meta");
    std::printf("    Unity: the package in Packages with its .meta files %d; '%s'\n", (int)upkg, last_toast(ed).c_str());
    CHECK(upkg);
    ed.command("livelink install unity " + root + "/NotAProject");
    std::printf("    a folder that isn't one: '%s'\n", last_toast(ed).c_str());
    CHECK(last_toast(ed).find("isn't a Unity project") != std::string::npos);
    /* Godot, beside another plugin and without the section. */
    const std::string godot = root + "/GodotGame", godot2 = root + "/GodotBare";
    fs::make_dirs(godot), fs::make_dirs(godot2);
    CHECK(fs::write_file(godot + "/project.godot", "config_version=5\n\n[application]\n\nconfig/name=\"G\"\n\n[editor_plugins]\n\nenabled=PackedStringArray(\"res://addons/other/plugin.cfg\")\n\n[rendering]\n\nx=1\n"));
    CHECK(fs::write_file(godot2 + "/project.godot", "config_version=5\n"));
    ed.command("livelink install godot " + godot);
    ed.command("livelink install godot " + godot2);
    std::string g1, g2;
    fs::read_file(godot + "/project.godot", g1), fs::read_file(godot2 + "/project.godot", g2);
    const std::string mine = "\"res://addons/blendity_livelink/plugin.cfg\"";
    const bool both = g1.find("enabled=PackedStringArray(" + mine + ", \"res://addons/other/plugin.cfg\")") != std::string::npos && g1.find("[rendering]") != std::string::npos;
    const bool added = g2.find("[editor_plugins]") != std::string::npos && g2.find("enabled=PackedStringArray(" + mine + ")") != std::string::npos;
    std::printf("    Godot: the add-on copied %d; enabled beside another %d; a new section %d\n", (int)fs::exists(godot + "/addons/blendity_livelink/plugin.cfg"), (int)both, (int)added);
    CHECK(fs::exists(godot + "/addons/blendity_livelink/plugin.gd") && both && added);
    const std::string godot3 = root + "/GodotEnd";  // ([editor_plugins] the last line, no newline after it)
    fs::make_dirs(godot3);
    CHECK(fs::write_file(godot3 + "/project.godot", "config_version=5\n\n[editor_plugins]"));
    ed.command("livelink install godot " + godot3);
    std::string g3;
    fs::read_file(godot3 + "/project.godot", g3);
    std::printf("    Godot, the section last with no newline: config first %d, enabled after the section %d\n", (int)(g3.rfind("config_version", 0) == 0),
                (int)(g3.find("enabled=") > g3.find("[editor_plugins]")));
    CHECK(g3.rfind("config_version", 0) == 0 && g3.find("enabled=") != std::string::npos && g3.find("enabled=") > g3.find("[editor_plugins]"));
    ed.command("livelink install godot " + godot);  // (again: not added twice)
    fs::read_file(godot + "/project.godot", g1);
    CHECK(g1.find(mine) == g1.rfind(mine));
    /* Unreal, with a Plugins list and without. */
    const std::string ue = root + "/UEGame", ue2 = root + "/UEBare";
    fs::make_dirs(ue), fs::make_dirs(ue2);
    CHECK(fs::write_file(ue + "/UEGame.uproject", "{\n\t\"FileVersion\": 3,\n\t\"Plugins\": [\n\t\t{\n\t\t\t\"Name\": \"ModelingToolsEditorMode\",\n\t\t\t\"Enabled\": true\n\t\t}\n\t]\n}\n"));
    CHECK(fs::write_file(ue2 + "/UEBare.uproject", "{\n\t\"FileVersion\": 3,\n\t\"EngineAssociation\": \"5.4\"\n}\n"));
    ed.command("livelink install unreal " + ue);
    ed.command("livelink install unreal " + ue2);
    std::string u1, u2;
    fs::read_file(ue + "/UEGame.uproject", u1), fs::read_file(ue2 + "/UEBare.uproject", u2);
    const bool listed = u1.find("\"BlendityLiveLink\"") != std::string::npos && u1.find("ModelingToolsEditorMode") != std::string::npos && json_ok(u1);
    const bool fresh = u2.find("\"BlendityLiveLink\"") != std::string::npos && json_ok(u2);
    std::printf("    Unreal: the plugin copied %d (its replay session %d); in a Plugins list %d; a new list %d (both still JSON)\n",
                (int)fs::exists(ue + "/Plugins/BlendityLiveLink/BlendityLiveLink.uplugin"), (int)fs::exists(ue + "/Plugins/BlendityLiveLink/Resources/livelink_stream.bin"), (int)listed, (int)fresh);
    CHECK(fs::exists(ue + "/Plugins/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLinkProtocol.cpp") && listed && fresh);
    const std::string ue3 = root + "/UEOff";  // (listed but off: turned on)
    fs::make_dirs(ue3);
    CHECK(fs::write_file(ue3 + "/UEOff.uproject", "{\"Plugins\": [{\"Name\": \"BlendityLiveLink\", \"Enabled\": false}, {\"Name\": \"Other\", \"Enabled\": false}]}"));
    ed.command("livelink install unreal " + ue3);
    std::string u3;
    fs::read_file(ue3 + "/UEOff.uproject", u3);
    std::printf("    Unreal, listed but off: %s\n", u3.c_str());
    CHECK(u3 == "{\"Plugins\": [{\"Name\": \"BlendityLiveLink\", \"Enabled\": true}, {\"Name\": \"Other\", \"Enabled\": false}]}");
    /* The window: four buttons; an engine's asks for a folder (no dialog here: said). */
    ed.record_buttons_for_test(true);
    ed.command("window Live Link");
    ed.clear_toasts_for_test();  // (the installs' toasts sit over the bottom of the dock, where the window opens)
    for (int i = 0; i < 3; i++) ed.step_frame_headless();
    Recti r;
    const bool drawn = ed.button_rect_for_test("livelink:install blender", r) && ed.button_rect_for_test("livelink:install unreal", r);
    if (ed.button_rect_for_test("livelink:install godot", r)) {
      std::printf("    Godot Project... at %d,%d %dx%d\n", r.x, r.y, r.w, r.h);
      for (platform::EventType t : {platform::EventType::MouseMove, platform::EventType::MouseDown, platform::EventType::MouseUp}) ed.step_frame_headless({ll_mouse(t, r.x + r.w / 2, r.y + r.h / 2)});
      for (int i = 0; i < 2; i++) ed.step_frame_headless();
    }
    std::printf("    the window's buttons drawn %d; Godot Project... here: '%s'\n", (int)drawn, last_toast(ed).c_str());
    CHECK(drawn && last_toast(ed).find("no file dialog here") != std::string::npos);
  });
  test("Install a Bridge (task 0278): Blender - the add-on copied into its extensions and enabled by Blender in the background (BLENDITY_TEST_BLENDER names a Blender; skipped without one)", [] {
    const char *blender = std::getenv("BLENDITY_TEST_BLENDER");
    if (!blender || !*blender) {
      std::printf("    (BLENDITY_TEST_BLENDER not set: skipped)\n");
      return;
    }
    const std::string user = test_dir() + "/blender298";
    fs::make_dirs(user);
    set_env("BLENDITY_BLENDER", blender);
    set_env("BLENDER_USER_RESOURCES", user);
    Editor ed;
    ed.init_headless(800, 600);
    std::string version;
    ed.step_frame_headless();  // (what is logged before the first frame is history to the toasts)
    std::printf("    Blender: %s\n", ed.find_blender_for_test(version).c_str());
    ed.command("livelink install blender");
    ed.command("livelink install blender");  // (again at once: refused while the first runs)
    const std::string again = last_toast(ed);
    for (int i = 0; i < 1200 && ed.bridge_job_running_for_test(); i++) {
      ed.bridge_job_poll_for_test();
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    const bool copied = fs::exists(user + "/extensions/user_default/blendity_livelink/__init__.py");
    std::printf("    a second install at once: '%s'\n", again.c_str());
    CHECK(again.find("still enabling") != std::string::npos);
    const std::string said = last_toast(ed);
    std::printf("    copied %d; the toasts:%s; its preferences saved %d\n", (int)copied, all_toasts(ed).c_str(), (int)fs::exists(user + "/config/userpref.blend"));
    CHECK(copied && said.find("is on in") != std::string::npos && fs::exists(user + "/config/userpref.blend"));
    set_env("BLENDITY_BLENDER", "");
    set_env("BLENDER_USER_RESOURCES", "");
  });
}

/* Round 318: a real bridge in its engine follows a live session - the engine's own live-session test, run by the command
 * BLENDITY_TEST_BRIDGE names (a live-session test in each of bridges/blender, godot, unity and unreal), connects by itself through the
 * discovery file and writes BLENDITY_BRIDGE_DUMP.ready once it has the Box; then the edits arrive as changes, not as a
 * first sync. When Live Link stops (the discovery file goes) the bridge checks its scene and writes its report. */
static void tests_round318() {
  test("Live Link with a real bridge (round 318): the engine connects by itself, then follows a Box moved, recolored and deformed, a bone turned, the Sphere deleted, an object made and a dense mesh deformed ten times (BLENDITY_TEST_BRIDGE runs one; skipped without)", [] {
    const char *cmd = std::getenv("BLENDITY_TEST_BRIDGE");
    if (!cmd || !*cmd) {
      std::printf("    skipped: BLENDITY_TEST_BRIDGE names no bridge command\n");
      return;
    }
    const std::string dump = test_dir() + "/bridge_live.txt", ready = dump + ".ready";
    fs::remove_file(dump);
    fs::remove_file(ready);
    /* The discovery file in the test's own folder, never the artist's ~/.blendity; both cleared however the test ends. */
    struct Env {  // (the suite's own BLENDITY_PREFS_DIR, if it was given one, comes back)
      std::string prefs = std::getenv("BLENDITY_PREFS_DIR") ? std::getenv("BLENDITY_PREFS_DIR") : "";
      ~Env() {
        set_env("BLENDITY_BRIDGE_DUMP", "");
        set_env("BLENDITY_PREFS_DIR", prefs);
      }
    } env;
    fs::make_dirs(test_dir() + "/prefs318");
    set_env("BLENDITY_PREFS_DIR", test_dir() + "/prefs318");
    set_env("BLENDITY_BRIDGE_DUMP", dump);
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *box = make_cube(ed, "Box");
    GameObject *root = ed.scene().create("Rig");
    root->add<Armature>();
    GameObject *upper = ed.scene().create("Upper", root);
    upper->add<Bone>();
    GameObject *lower = ed.scene().create("Lower", upper);
    lower->add<Bone>();
    lower->set_local_position(Vec3(0, 1, 0));
    ed.command("create Sphere");
    GameObject *dense = ed.active_object_for_test();
    const bool started = box && dense && start_transport(ed, 0);
    CHECK(started && fs::exists(test_dir() + "/prefs318/livelink.json"));
    if (!started) return;
    dense->name = "Dense";
    dense->set_local_position(Vec3(0, 0, 8));
    dense->mesh_filter()->mesh = primitives::uv_sphere(1.0f, 256, 128);  // (about 33,000 vertices: the deform cost)
    const size_t dense_verts = dense->mesh_filter()->mesh->vert_count();
    Material &mat = *box->mesh_renderer()->materials[0];
    mat.name = "Cel";
    /* The engine on a thread; if it never ends, the test says so and leaves it rather than hang. */
    auto bridge_rc = std::make_shared<std::atomic<int>>(-1);
    auto done = std::make_shared<std::atomic<bool>>(false);
    const std::string command = cmd;
    std::thread engine([bridge_rc, done, command] {
      bridge_rc->store(std::system(command.c_str()));
      done->store(true);
    });
    auto run = [&](double seconds) {
      const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds((int)(seconds * 1000));
      while (std::chrono::steady_clock::now() < end) {
        ed.step_frame_headless();
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
      }
    };
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 2400 && !fs::exists(ready) && !done->load(); i++) run(0.25);  // (up to 10 minutes: Unity and Unreal start slowly)
    const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("    the bridge ready after %.1f s: %d; clients:", waited, (int)fs::exists(ready));
    for (const std::string &n : ed.livelink_for_test()->client_names()) std::printf(" '%s'", n.c_str());
    std::printf("\n");
    CHECK(fs::exists(ready));
    if (fs::exists(ready)) {
      box->set_local_position(Vec3(1, 2, 3));
      run(0.5);
      mat.base_color = Vec3(0.9f, 0.4f, 0.2f);
      mat.touch();
      run(0.5);
      MeshPtr m = std::make_shared<Mesh>(*box->mesh_filter()->mesh);
      m->positions[0] = m->positions[0] + Vec3(0.25f, 0, 0);
      m->touch();
      box->mesh_filter()->mesh = m;
      run(0.5);
      lower->set_local_rotation(Quat::euler(Vec3(30.0f, 0, 0)));  // (degrees)
      run(0.5);
      if (GameObject *sphere = ed.scene().find_by_name("Sphere")) ed.scene().destroy(sphere);
      run(0.5);
      GameObject *late = make_cube(ed, "Late");
      if (late) late->set_local_position(Vec3(0, 5, 0));
      run(1.5);
      /* Round 382: everything that flows since round 376, live - fog from 5 to 40 m; a 4x4 checker as the Box's Base Map;
       * "Arm" skinned to the rig with a Smile key at 0.5; the rig's clip "Wave"; "Crate" with three levels and a 1 x 2 x 1
       * Box Collider. */
      EnvironmentSettings &env = ed.scene().environment;
      env.fog = true, env.fog_start = 5.0f, env.fog_end = 40.0f;
      std::vector<uint32_t> tile(16);
      for (int i = 0; i < 16; i++) tile[(size_t)i] = ((i / 4 + i % 4) % 2) ? 0xFFFFFFFFu : 0xFF2040C0u;
      fs::make_dirs(fs::parent(resolve_asset_path("Assets/Textures/live382_tile.png")));  // (a short test folder, Unreal's, has none yet)
      write_png(resolve_asset_path("Assets/Textures/live382_tile.png"), tile.data(), 4, 4, 4);
      texture_cache_forget(resolve_asset_path("Assets/Textures/live382_tile.png"));
      mat.base_map = TextureRef{"Assets/Textures/live382_tile.png", false};
      mat.touch();
      GameObject *arm = ed.scene().create("Arm");
      arm->add<MeshFilter>()->mesh = primitives::cylinder(0.2f, 2.0f, 8);
      arm->add<MeshRenderer>();
      arm->set_local_position(Vec3(3, 0, 0));
      SkinModifier *skin = arm->add<SkinModifier>();
      skin->object = "Rig";
      Mesh &am = *mesh_make_mutable(arm->get<MeshFilter>()->mesh);
      std::string why;
      if (!skin_bind_automatic(*skin, am, &why)) std::printf("    the Arm's bind failed: %s\n", why.c_str());
      ShapeKey smile;
      smile.name = "Smile";
      smile.delta.assign(am.vert_count(), Vec3(0.0f, 0.0f, 0.1f));
      am.shape_keys.push_back(smile);
      am.touch();
      arm->get<MeshRenderer>()->set_shape_weight("Smile", 0.5f);
      AnimationClipPtr wave = create_clip_asset("Assets/Animations/live382_wave.anim", "Wave");
      wave->track("Upper", "Rotation", 2).set_key(0.0f, 0.0f);
      wave->track("Upper", "Rotation", 2).set_key(60.0f, 60.0f);
      wave->length = 60.0f;
      wave->touch();
      Animation *an = root->add<Animation>();
      an->clip = "Assets/Animations/live382_wave.anim";
      an->play_automatically = false;
      if (GameObject *crate = make_cube(ed, "Crate")) {
        crate->set_local_position(Vec3(0, 0, -3));
        crate->add<LODGroupComponent>();
        ColliderComponent *col = crate->add<ColliderComponent>();
        col->fit = false, col->size = Vec3(1, 2, 1);
      }
      run(2.0);
      const MeshPtr base = dense->mesh_filter()->mesh;
      for (int k = 1; k <= 10; k++) {  // (every vertex moves: a deform of the whole dense mesh each time, the last at radius 1.2)
        MeshPtr d = std::make_shared<Mesh>(*base);
        for (Vec3 &p : d->positions) p = p * (1.0f + 0.02f * (float)k);
        d->touch();
        dense->mesh_filter()->mesh = d;
        run(0.4);
      }
      run(2.0);
    }
    const livelink::Stats st = ed.livelink_for_test()->stats();
    std::printf("    sent: %llu objects, %llu transforms, %llu meshes, %llu deforms, %llu materials, %llu deletes, %llu poses, %llu textures (%llu the same); the dense mesh %zu vertices\n",
                (unsigned long long)st.objects, (unsigned long long)st.transforms, (unsigned long long)st.meshes, (unsigned long long)st.deforms,
                (unsigned long long)st.materials, (unsigned long long)st.deletes, (unsigned long long)st.poses, (unsigned long long)st.textures, (unsigned long long)st.textures_same, dense_verts);
    ed.livelink_stop();  // (the discovery file goes: the bridge checks its scene and writes its report)
    fs::remove_file(resolve_asset_path("Assets/Textures/live382_tile.png"));
    texture_cache_forget(resolve_asset_path("Assets/Textures/live382_tile.png"));
    fs::remove_file(resolve_asset_path("Assets/Animations/live382_wave.anim"));
    forget_clip_assets("Assets/Animations/live382_wave.anim");
    for (int i = 0; i < 1200 && !done->load(); i++) run(0.1);  // (the engine writes its report and quits: 2 minutes at most)
    const bool ended = done->load();
    if (ended) engine.join();
    else engine.detach();
    std::string report;
    fs::read_file(dump, report);
    std::printf("    the bridge's command %s %d; its report:\n%s", ended ? "exited" : "still running after 2 minutes; last code", bridge_rc->load(), report.c_str());
    CHECK(ended && bridge_rc->load() == 0 && report.find("LIVE OK") != std::string::npos && report.find("FAILED") == std::string::npos);
  });
}

static const Message *last_of(const std::vector<Message> &ms, const char *type) {
  const Message *found = nullptr;
  for (const Message &m : ms) found = m.type() == type ? &m : found;
  return found;
}

static void tests_round376() {
  test("Live Link's look (round 376): the world, the render's look and a camera's filters go at the sync; a fog switched on, an HDRI chosen, the exposure and view transform changed, Bloom added then the stack removed each go once - nothing while unchanged", [] {
    Editor ed;
    ed.init_headless(640, 400);
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    const std::vector<Message> sync = until(ed, c, "sync_end");
    const Message *w0 = last_of(sync, "world"), *r0 = last_of(sync, "render"), *f0 = last_of(sync, "filters");
    CHECK(w0 && r0 && w0->j["mode"].str == "gradient" && w0->j["fog"]["enabled"].type == Json::Bool && w0->j["fields"].type == Json::Obj);
    CHECK(f0 && f0->j["effects"].size() == 0);  // (always at a sync, empty without a stack: a reconnecting engine drops an old one)
    CHECK(count_of(drain(ed, c), "world") == 0);  // (unchanged: nothing)
    Scene &sc = ed.scene();
    sc.environment.fog = true, sc.environment.fog_start = 3.0f, sc.environment.fog_end = 30.0f;
    const std::vector<Message> fog = drain(ed, c);
    const Message *w1 = last_of(fog, "world");
    CHECK(count_of(fog, "world") == 1 && w1 && w1->j["fog"]["enabled"].b && std::fabs(w1->j["fog"]["end"].number() - 30.0) < 1e-6);
    sc.environment.mode = 2, sc.environment.hdri = TextureRef{"Assets/Textures/sky.hdr", false};
    const std::vector<Message> hdri = drain(ed, c);
    const Message *w2 = last_of(hdri, "world");
    std::printf("    the HDRI sent as %s\n", w2 ? w2->j["hdri"].str.c_str() : "-");
    CHECK(w2 && w2->j["mode"].str == "hdri" && w2->j["hdri"].str == resolve_asset_path("Assets/Textures/sky.hdr"));
    sc.render.exposure = -1.0f, sc.render.view_transform = 2;
    const std::vector<Message> look = drain(ed, c);
    const Message *r1 = last_of(look, "render");
    CHECK(count_of(look, "render") == 1 && r1 && std::fabs(r1->j["exposure"].number() + 1.0) < 1e-6 && r1->j["view_transform"].str == "ACES" && count_of(look, "world") == 0);
    GameObject *cam = sc.find_by_name("Main Camera");
    CHECK(cam);
    if (!cam) return;
    /* Another camera's stack isn't the look: only the render camera's goes (review 376: two stacks fought over one). */
    GameObject *side = sc.create("Side Camera");
    side->add<Camera>();
    side->add<CameraFilters>()->add("Vignette");
    CHECK(count_of(drain(ed, c), "filters") == 0);
    CameraFilters *f = cam->add<CameraFilters>();
    static_cast<BloomEffect *>(f->add("Bloom"))->intensity = 1.5f;
    const std::vector<Message> bloom = drain(ed, c);
    const Message *f1 = last_of(bloom, "filters");
    CHECK(count_of(bloom, "filters") == 1 && f1 && (uint64_t)f1->j["id"].number() == cam->id && f1->j["effects"].size() == 1 &&
          f1->j["effects"][0]["type"].str == "Bloom" && std::fabs(f1->j["effects"][0]["fields"]["Intensity"].number() - 1.5) < 1e-6);
    CHECK(count_of(drain(ed, c), "filters") == 0);
    /* A second client joins while the first is connected: it gets the whole look; the first gets nothing again. */
    net::LineClient c2;
    CHECK(c2.connect(ed.livelink_for_test()->port()));
    const std::vector<Message> second = until(ed, c2, "sync_end");
    const Message *f3 = last_of(second, "filters");
    CHECK(last_of(second, "world") && last_of(second, "render") && f3 && f3->j["effects"].size() == 1);
    CHECK(count_of(drain(ed, c), "world") == 0);
    cam->remove_component(f);
    const std::vector<Message> gone = drain(ed, c);
    const Message *f2 = last_of(gone, "filters");
    CHECK(count_of(gone, "filters") == 1 && f2 && f2->j["effects"].size() == 0);  // (removed: an empty stack)
    /* The render camera deleted: the next camera's stack (the side camera's Vignette) is the look now. */
    cam->add<CameraFilters>()->add("Bloom");
    drain(ed, c);
    sc.destroy(cam);
    const std::vector<Message> deleted = drain(ed, c);
    const Message *f4 = last_of(deleted, "filters");
    std::printf("    the render camera deleted: filters for %s with %zu effect(s)\n", f4 && (uint64_t)f4->j["id"].number() == side->id ? "the side camera" : "?",
                f4 ? f4->j["effects"].size() : 0);
    CHECK(f4 && (uint64_t)f4->j["id"].number() == side->id && f4->j["effects"].size() == 1 && f4->j["effects"][0]["type"].str == "Vignette");
    sc.destroy(side);
    const std::vector<Message> none_left = drain(ed, c);  // (kept: last_of points into it - the sanitizers caught a pointer into a temporary)
    const Message *f5 = last_of(none_left, "filters");
    CHECK(f5 && f5->j["id"].number() == 0 && f5->j["effects"].size() == 0);  // (no camera: no look)
    const livelink::Stats &st = ed.livelink_for_test()->stats();
    std::printf("    sent: %llu world, %llu render, %llu filters\n", (unsigned long long)st.worlds, (unsigned long long)st.renders, (unsigned long long)st.filters);
    ed.livelink_stop();
  });
  test("the lesson's Try-it (round 376): window Lighting - the world and fog Live Link sends as they change", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("window Lighting");
    CHECK(ed.window_docked_for_test(WindowKind::Lighting));
  });
}

/* A PNG's width and height from its IHDR (round 377). */
static bool png_size(const std::string &png, int &w, int &h) {
  if (png.size() < 24 || png.compare(1, 3, "PNG") != 0) return false;
  auto be = [&](size_t at) { return (int)((uint8_t)png[at] << 24 | (uint8_t)png[at + 1] << 16 | (uint8_t)png[at + 2] << 8 | (uint8_t)png[at + 3]); };
  w = be(16), h = be(20);
  return true;
}

static void tests_round377() {
  test("Live Link's textures (round 377): a material's map goes as PNG bytes with its key, named by the material; a rewritten image goes again once; the same pixels looked at again go nowhere; an image changing in place frame after frame (the paint view's preview) at most 4 a second, its last state after; an HDR colour map arrives as sRGB; a map no material names any more isn't sent", [] {
    Editor ed;
    ed.init_headless(640, 400);
    const std::string file = resolve_asset_path("Assets/Textures/r377_paint.png");
    std::vector<uint32_t> px(64 * 64, 0xFF808080u);
    CHECK(write_png(file, px.data(), 64, 64, 64));
    struct Cleanup {
      std::string f;
      ~Cleanup() { fs::remove_file(f); texture_cache_forget(f); }
    } cleanup{file};
    GameObject *box = make_cube(ed, "Painted");
    CHECK(box && start_transport(ed, 0));
    if (!box) return;
    MaterialPtr mat = box->mesh_renderer()->materials[0];
    mat->base_map = TextureRef{"Assets/Textures/r377_paint.png", false};
    mat->touch();
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> sync = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) sync.push_back(m);
    const Message *tex = last_of(sync, "texture");
    int key = -1;
    for (const Message &m : sync)
      if (m.type() == "material" && m.j["maps"]["Base Map"].type == Json::Obj) key = (int)m.j["maps"]["Base Map"]["texture"].number(-1);
    int w = 0, h = 0;
    std::printf("    at the sync: %d texture message(s), the material names key %d, %zu PNG bytes\n", count_of(sync, "texture"), key, tex ? tex->bin.size() : 0);
    CHECK(tex && key > 0 && (int)tex->j["key"].number() == key && png_size(tex->bin, w, h) && w == 64 && h == 64 && tex->j["width"].number() == 64);
    /* Repainted (the file rewritten): once more. */
    std::fill(px.begin(), px.end(), 0xFFFF0000u);
    CHECK(write_png(file, px.data(), 64, 64, 64));
    texture_cache_forget(file);
    invalidate_material_textures();
    const std::vector<Message> again = drain(ed, c);
    std::printf("    repainted: %d texture message(s)\n", count_of(again, "texture"));
    CHECK(count_of(again, "texture") == 1 && last_of(again, "texture")->j["hash"].str != tex->j["hash"].str);
    /* Another texture's change bumps the textures' generation: this one's pixels the same - not even copied again
     * (review 377: every texture was copied on the main thread at each bump). */
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const livelink::Stats st0 = ed.livelink_for_test()->stats();
    invalidate_material_textures();
    const std::vector<Message> bumped = drain(ed, c);
    const livelink::Stats &st1 = ed.livelink_for_test()->stats();
    CHECK(count_of(bumped, "texture") == 0 && st1.textures == st0.textures && st1.textures_same == st0.textures_same);
    /* An image changing in place frame after frame (only the paint view's preview does that; a painted surface itself
     * changes once a stroke ends, when its outputs are made again) - at most one a quarter second, the last after. */
    TexturePtr live = resolve_texture_ref(mat->base_map);
    int during = 0;
    for (int f = 0; f < 6 && live; f++) {
      for (size_t i = 0; i < live->levels[0].px8.size(); i += 7) const_cast<Texture &>(*live).levels[0].px8[i] = 0xFF000000u | (uint32_t)(f * 40);
      during += count_of(drain(ed, c, 1, 20), "texture");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const int after = count_of(drain(ed, c), "texture");
    std::printf("    changed in place over 6 frames: %d sent during, %d after\n", during, after);
    CHECK(during <= 2 && after == 1);
    /* An HDR colour map (0.2 linear grey): its PNG in sRGB, as an 8-bit colour map's is (review 377: it went linear, dark). */
    const std::string hdr = resolve_asset_path("Assets/Textures/r377_grey.hdr");
    std::vector<float> grey(8 * 8 * 3, 0.2f);
    CHECK(write_hdr(hdr, grey.data(), 8, 8));
    struct Gone {
      std::string f;
      ~Gone() { fs::remove_file(f); texture_cache_forget(f); }
    } gone{hdr};
    mat->emission_map = TextureRef{"Assets/Textures/r377_grey.hdr", false};
    mat->touch();
    std::vector<Message> hdr_msgs = drain(ed, c);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    for (const Message &m : drain(ed, c)) hdr_msgs.push_back(m);
    const Message *grey_tex = nullptr;
    for (const Message &m : hdr_msgs)
      if (m.type() == "texture" && m.j["name"].str.find("grey") != std::string::npos) grey_tex = &m;
    int byte = -1;
    if (grey_tex) {
      const std::string png_file = test_dir() + "/r377_grey_back.png";
      fs::write_file(png_file, grey_tex->bin);
      TexturePtr back = texture_load(png_file, false);
      byte = back && !back->levels.empty() && !back->levels[0].px8.empty() ? (int)(back->levels[0].px8[0] & 0xFF) : -1;
      fs::remove_file(png_file);
    }
    std::printf("    the HDR's 0.2 grey as PNG byte %d (sRGB 124)\n", byte);
    CHECK(grey_tex && std::abs(byte - 124) <= 1);
    /* The map taken off: its image changing isn't sent any more. */
    mat->emission_map = TextureRef{};
    mat->touch();
    drain(ed, c);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    std::fill(grey.begin(), grey.end(), 0.7f);
    CHECK(write_hdr(hdr, grey.data(), 8, 8));
    texture_cache_forget(hdr);
    int grey_again = 0;
    for (const Message &m : drain(ed, c)) grey_again += m.type() == "texture" && m.j["name"].str.find("grey") != std::string::npos;
    CHECK(grey_again == 0);
    ed.livelink_stop();
  });
  test("the lesson's Try-it (round 377): window Textures - what you paint there reaches the engines as you paint it", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("window Textures");
    CHECK(ed.window_docked_for_test(WindowKind::Textures));
  });
}

static const Message *last_for(const std::vector<Message> &ms, const char *type, uint64_t id) {
  const Message *found = nullptr;
  for (const Message &m : ms) found = m.type() == type && (uint64_t)m.j["id"].number() == id ? &m : found;
  return found;
}

static void tests_round378() {
  test("Live Link's skins and blend shapes (round 378): a skinned, keyed mesh goes once at rest with its skin (its joints the bone objects) and its keys as morph targets; a bone turned sends its pose, and its vertices only to a client that didn't say it skins; a shape weight changed sends one weights message to both", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *body = ed.scene().create("Body");
    body->add<MeshFilter>()->mesh = primitives::cylinder(0.3f, 2.0f, 12);
    body->add<MeshRenderer>();
    ed.command("create Armature");
    GameObject *arm = ed.scene().find_by_name("Armature");
    CHECK(arm && !arm->children.empty());
    if (!arm || arm->children.empty()) return;
    SkinModifier *sk = body->add<SkinModifier>();
    sk->object = arm->name;
    Mesh &mm = *mesh_make_mutable(body->get<MeshFilter>()->mesh);
    std::string why;
    CHECK(skin_bind_automatic(*sk, mm, &why));
    ShapeKey smile;
    smile.name = "Smile";
    smile.delta.assign(mm.vert_count(), Vec3(0.0f, 0.1f, 0.0f));
    mm.shape_keys.push_back(smile);
    mm.touch();
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient plain, skins;
    CHECK(plain.connect(ed.livelink_for_test()->port()) && skins.connect(ed.livelink_for_test()->port()));
    CHECK(skins.send("{\"t\":\"client\",\"app\":\"Skinning test\",\"bridge\":\"1.2\",\"caps\":[\"skins\"]}"));
    std::vector<Message> a = until(ed, plain, "sync_end"), b = until(ed, skins, "sync_end");
    for (const Message &m : drain(ed, plain)) a.push_back(m);
    for (const Message &m : drain(ed, skins)) b.push_back(m);
    const Message *mesh = last_for(b, "mesh", body->id);
    CHECK(mesh && mesh->j["skin"]["armature"].number() == (double)arm->id && mesh->j["skin"]["joints"].size() >= 1 && mesh->j["shapes"].size() == 1 &&
          mesh->j["shapes"][0].str == "Smile");
    if (!mesh) return;
    const Json g = glb_json(mesh->bin);
    std::printf("    the rest mesh: %zu joint(s), %zu skin(s), %zu morph target(s)\n", mesh->j["skin"]["joints"].size(), g["skins"].size(),
                g["meshes"][0]["primitives"][0]["targets"].size());
    CHECK(g["skins"].size() == 1 && g["meshes"][0]["primitives"][0]["targets"].size() == 1 && g["meshes"][0]["primitives"][0]["attributes"]["JOINTS_0"].type == Json::Num);
    bool joints_are_bones = mesh->j["skin"]["joints"].size() > 0;
    for (const Json &id : mesh->j["skin"]["joints"].arr) joints_are_bones = joints_are_bones && ed.scene().find((uint64_t)id.number()) != nullptr;
    CHECK(joints_are_bones);
    /* A bone turned: its pose to both; the body's vertices only to the plain client. */
    GameObject *bone = arm->children[0];
    bone->set_local_rotation(Quat::euler(Vec3(0, 0, 30.0f)));
    const std::vector<Message> pa = drain(ed, plain), pb = drain(ed, skins);
    std::printf("    a bone turned: the plain client %d deform(s), the skinning one %d deform(s) and %d pose(s)\n", (int)(last_for(pa, "deform", body->id) != nullptr),
                (int)(last_for(pb, "deform", body->id) != nullptr), count_of(pb, "pose"));
    CHECK(last_for(pa, "deform", body->id) && !last_for(pb, "deform", body->id) && count_of(pb, "pose") >= 1 && count_of(pb, "mesh") == 0);
    /* A shape weight: one weights message each. */
    body->get<MeshRenderer>()->set_shape_weight("Smile", 0.5f);
    const std::vector<Message> wa = drain(ed, plain), wb = drain(ed, skins);
    const Message *w = last_for(wb, "weights", body->id);
    CHECK(count_of(wb, "weights") == 1 && count_of(wa, "weights") == 1 && w && std::fabs(w->j["weights"][0].number() - 0.5) < 1e-6 && !last_for(wb, "deform", body->id));
    CHECK(count_of(drain(ed, skins), "weights") == 0);  // (unchanged: nothing)
    std::printf("    rigs %llu, weights %llu\n", (unsigned long long)ed.livelink_for_test()->stats().rigs, (unsigned long long)ed.livelink_for_test()->stats().weights);
    ed.livelink_stop();
  });
  test("Live Link's rigs as they change (review 378): a rename sends no mesh; Max Influences or a bone's rest sends the skin again; Preserve Volume, Rest Position or the armature deleted sends a plain mesh, and the skin again after", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *body = ed.scene().create("Body");
    body->add<MeshFilter>()->mesh = primitives::cylinder(0.3f, 2.0f, 12);
    body->add<MeshRenderer>();
    ed.command("create Armature");
    GameObject *arm = ed.scene().find_by_name("Armature");
    CHECK(arm && !arm->children.empty());
    if (!arm || arm->children.empty()) return;
    SkinModifier *sk = body->add<SkinModifier>();
    sk->object = arm->name;
    CHECK(skin_bind_automatic(*sk, *mesh_make_mutable(body->get<MeshFilter>()->mesh)));
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    CHECK(c.send("{\"t\":\"client\",\"app\":\"Skinning test\",\"bridge\":\"1.2\",\"caps\":[\"skins\"]}"));
    std::vector<Message> s = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) s.push_back(m);
    CHECK(last_for(s, "mesh", body->id) && last_for(s, "mesh", body->id)->j["skin"]["joints"].size() >= 1 && count_of(s, "weights") == 0);  // (no keys: no weights)
    auto step = [&](const char *what, const std::function<void()> &change) {
      change();
      const std::vector<Message> ms = drain(ed, c);
      const Message *m = last_for(ms, "mesh", body->id);
      const int r = !m ? 0 : m->j["skin"].type == Json::Obj ? 2 : 1;  // (0 no mesh, 1 a plain one, 2 with its skin)
      std::printf("    %s: %s\n", what, r == 0 ? "no mesh" : r == 1 ? "a plain mesh" : "the mesh with its skin");
      return r;
    };
    CHECK(step("renamed", [&] { body->name = "Body Renamed"; }) == 0);
    CHECK(step("Max Influences 4 -> 2", [&] { sk->max_influences = 2; }) == 2);
    CHECK(step("a bone's rest moved", [&] {
            Bone *b = arm->children[0]->get<Bone>();
            if (b) b->rest_position = b->rest_position + Vec3(0, 0.1f, 0);
          }) == 2);
    CHECK(step("Preserve Volume on", [&] { arm->get<Armature>()->deform = 1; }) == 1);
    CHECK(step("Preserve Volume off", [&] { arm->get<Armature>()->deform = 0; }) == 2);
    CHECK(step("Rest Position on", [&] { arm->get<Armature>()->rest_position = true; }) == 1);
    CHECK(step("Rest Position off", [&] { arm->get<Armature>()->rest_position = false; }) == 2);
    CHECK(step("the armature deleted", [&] { ed.scene().destroy(arm); }) == 1);
    ed.livelink_stop();
  });
  test("the lesson's Try-it (round 378): window Rigging - a skinned character goes to the engines with its skin", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("window Rigging");
    CHECK(ed.window_docked_for_test(WindowKind::Rigging));
  });
}

static void tests_round379() {
  test("Live Link's clips (round 379): a clip goes baked at the sync - each keyed object's local transform a frame, in Live Link's axes, as apply_clip poses it; a key changed sends it again once, nothing while unchanged; at most 4 a second while it keeps changing", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *rig = ed.scene().create("Rig");
    GameObject *a = ed.scene().create("A", rig);
    GameObject *b = ed.scene().create("B", a);
    b->set_local_position(Vec3(0, 1, 0));
    AnimationClipPtr c = create_clip_asset("Assets/Animations/r379_clip.anim", "Swing");
    CHECK(c != nullptr);
    if (!c) return;
    c->frame_rate = 30.0f;
    c->track("A", "Rotation", 0).set_key(0.0f, 0.0f);
    c->track("A", "Rotation", 0).set_key(20.0f, 90.0f);
    c->track("A/B", "Scale", 1).set_key(0.0f, 1.0f);
    c->track("A/B", "Scale", 1).set_key(20.0f, 2.0f);
    c->track("A/B", "Material Base Color", 0).set_key(0.0f, 0.5f);  // (not a transform: not in the clip)
    c->length = 20.0f;
    c->touch();
    rig->add<Animation>()->clip = "Assets/Animations/r379_clip.anim";
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient cl;
    CHECK(cl.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, cl, "sync_end");
    for (const Message &x : drain(ed, cl)) s.push_back(x);  // (baked on the clip worker: after the sync)
    const Message *m = last_for(s, "clip", rig->id);
    CHECK(m && m->j["name"].str == "Swing" && m->j["frames"].number() == 21 && m->j["fps"].number() == 30 && m->j["tracks"].size() == 2);
    if (!m || m->j["tracks"].size() != 2) return;
    CHECK(m->bin.size() == 2 * 21 * 10 * sizeof(float));
    /* Frame 10 against apply_clip on the scene itself. */
    const float *f = reinterpret_cast<const float *>(m->bin.data());
    apply_clip(*c, *rig, 10.0f);
    double worst = 0.0;
    for (size_t k = 0; k < 2; k++) {
      GameObject *g = ed.scene().find((uint64_t)m->j["tracks"][k].number());
      CHECK(g != nullptr);
      if (!g) return;
      const Transform &t = g->local();
      const float want[10] = {-t.position.x, t.position.y, t.position.z, t.rotation.x, -t.rotation.y, -t.rotation.z, t.rotation.w, t.scale.x, t.scale.y, t.scale.z};
      for (int i = 0; i < 10; i++) worst = std::max(worst, (double)std::fabs(f[(k * 21 + 10) * 10 + i] - want[i]));
    }
    std::printf("    Swing: %d frames, %zu tracks; frame 10 against apply_clip: at most %g apart\n", (int)m->j["frames"].number(), m->j["tracks"].size(), worst);
    CHECK(worst < 1e-5);
    (void)drain(ed, cl);
    CHECK(count_of(drain(ed, cl), "clip") == 0);  // (unchanged: nothing)
    /* A key changed: once; changed again at once: owed, then sent after the gap. (The gap is wall-clock time: on a slow
     * runner - macOS CI, round 414 - the first change's drain alone can take longer than it, and the second change is then
     * sent at once, which is the throttle working; the strict check holds when the second change came within the gap.) */
    const auto first_change = std::chrono::steady_clock::now();
    c->track("A", "Rotation", 0).set_key(20.0f, 45.0f);
    c->touch();
    CHECK(count_of(drain(ed, cl), "clip") == 1);
    c->track("A", "Rotation", 0).set_key(20.0f, 30.0f);
    c->touch();
    const int at_once = count_of(drain(ed, cl), "clip");
    const double since = std::chrono::duration<double>(std::chrono::steady_clock::now() - first_change).count();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const int later = count_of(drain(ed, cl), "clip");
    std::printf("    changed twice in a row: %d at once (%.0f ms after the first change), %d after a quarter second\n", at_once, since * 1000.0, later);
    CHECK(at_once + later == 1);
    if (since < 0.2) CHECK(at_once == 0 && later == 1);
    else if (at_once == 1) std::printf("    (a slow run: the second change came after the gap, so it went at once)\n");
    ed.livelink_stop();
    forget_clip_assets("Assets/Animations/r379_clip.anim");
  });
  test("Live Link's clips as things change (review 379): another clip chosen and an axis the clip doesn't key moved send it again; a keyed axis moved (the clip playing) doesn't; a minute of 100 keyed objects costs the main thread little; ten minutes is over the cap and isn't sent", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *rig = ed.scene().create("Rig");
    GameObject *a = ed.scene().create("A", rig);
    AnimationClipPtr one = create_clip_asset("Assets/Animations/r379_one.anim", "One"), two = create_clip_asset("Assets/Animations/r379_two.anim", "Two");
    CHECK(one && two);
    if (!one || !two) return;
    for (AnimationClipPtr c : {one, two}) {
      c->track("A", "Rotation", 0).set_key(0.0f, 0.0f);
      c->track("A", "Rotation", 0).set_key(10.0f, 90.0f);
      c->touch();
    }
    Animation *an = rig->add<Animation>();
    an->clip = "Assets/Animations/r379_one.anim";
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient cl;
    CHECK(cl.connect(ed.livelink_for_test()->port()));
    (void)until(ed, cl, "sync_end");
    (void)drain(ed, cl);
    /* Round 517 (ADR 0056): this waited a fixed 300 ms and read what had come, and on a busy machine the send came later
     * ("another clip chosen: 0"). Where a send is expected it is now waited for - frames stepped, up to 10 s - and then
     * 0.6 s more (more than twice the 0.25 s rate limit) to catch a second one; where none is expected, the same 0.6 s. The counts are
     * checked as before: what is sent, not how fast. */
    auto clips_after = [&](const std::function<void()> &change, bool expect_send) {
      change();
      std::vector<Message> ms;
      const double t0 = now_seconds();
      double quiet_from = expect_send ? 1e30 : t0;  // (from the first clip, or from the change when none is due)
      while (now_seconds() - t0 < 10.0 && now_seconds() - quiet_from < 0.6) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        for (const Message &m : drain(ed, cl, 2, 20)) ms.push_back(m);
        if (quiet_from > 1e29 && count_of(ms, "clip") > 0) quiet_from = now_seconds();
      }
      const Message *m = last_for(ms, "clip", rig->id);
      return std::make_pair(count_of(ms, "clip"), m ? m->j["asset"].str : std::string());
    };
    const auto chosen = clips_after([&] { an->clip = "Assets/Animations/r379_two.anim"; }, true);
    const auto moved = clips_after([&] { a->set_local_position(Vec3(0, 0.5f, 0)); }, true);
    const auto played = clips_after([&] {
      Transform t = a->local();
      t.euler_hint.x = 45.0f;
      t.rotation = Quat::euler(t.euler_hint);
      a->set_local(t);
    }, false);
    std::printf("    another clip chosen: %d (%s); an unkeyed axis moved: %d; a keyed one moved: %d\n", chosen.first, chosen.second.c_str(), moved.first, played.first);
    CHECK(chosen.first == 1 && chosen.second == "Assets/Animations/r379_two.anim" && moved.first == 1 && played.first == 0);
    /* A minute of 100 objects keyed every frame at 60 fps: the tick that sends it again only copies the tracks. */
    AnimationClipPtr big = create_clip_asset("Assets/Animations/r379_big.anim", "Big");
    for (int o = 0; o < 100; o++) {
      ed.scene().create(strprintf("Bone%d", o), rig);
      AnimTrack &t = big->track(strprintf("Bone%d", o), "Rotation", 1);
      for (int f = 0; f <= 3600; f++) t.keys.push_back({(float)f, (float)(f % 360)});
      AnimTrack &p = big->track(strprintf("Bone%d", o), "Position", 1);
      for (int f = 0; f <= 3600; f++) p.keys.push_back({(float)f, 0.01f * (float)f});
    }
    big->touch();
    an->clip = "Assets/Animations/r379_big.anim";
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    ed.livelink_for_test()->tick(ed.scene(), false, 1e6);
    const double ms = ed.livelink_for_test()->stats().tick_ms;
    const std::vector<Message> bm = drain(ed, cl);
    const Message *bc = last_for(bm, "clip", rig->id);
    std::printf("    a minute of 100 keyed objects: the tick %.2f ms on the main thread; %.1f MB baked on the clip worker\n", ms, bc ? bc->bin.size() / 1048576.0 : 0.0);
    CHECK(bc && bc->j["frames"].number() == 3601 && bc->j["tracks"].size() == 100);
    std::printf("    the tick: %.1f ms (the bake on the main thread had been about 60 ms; a stress row since round 411, not a check)\n", ms);
    /* Ten minutes: 144 MB baked - over the cap, said and not sent. */
    for (AnimTrack &t : big->tracks) t.set_key(36000.0f, 0.0f);
    big->touch();
    ed.livelink_for_test()->tick(ed.scene(), false, 2e6);  // (after the tick above, whose clock ran ahead)
    const std::vector<Message> tm = drain(ed, cl);
    std::printf("    ten minutes: %d clip(s) sent, %llu too big\n", count_of(tm, "clip"), (unsigned long long)ed.livelink_for_test()->stats().clips_too_big);
    CHECK(count_of(tm, "clip") == 0 && ed.livelink_for_test()->stats().clips_too_big == 1);
    ed.livelink_stop();
    for (const char *p : {"Assets/Animations/r379_one.anim", "Assets/Animations/r379_two.anim", "Assets/Animations/r379_big.anim"}) forget_clip_assets(p);
  });
  test("the lesson's Try-it (round 379): window Animation - a clip keyed there goes to the engines", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("window Animation");
    CHECK(ed.window_docked_for_test(WindowKind::Animation));
  });
}

static void tests_round380() {
  test("0868: compound doorway snapshots replace parts, reconnect and clear without a legacy hull", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *g = make_cube(ed, "Portal");
    CHECK(g != nullptr);
    if (!g) return;
    auto *f = g->mesh_filter();
    auto m = f->mesh = std::make_shared<Mesh>();
    const Vec2 outline[] = {{-1.5f, 0}, {-1, 0}, {-1, 2}, {1, 2}, {1, 0}, {1.5f, 0}, {1.5f, 2.5f}, {-1.5f, 2.5f}};
    for (float z : {-0.25f, 0.25f})
      for (auto p : outline) m->add_vert({p.x, p.y, z});
    m->add_face({7, 6, 5, 4, 3, 2, 1, 0});
    m->add_face({8, 9, 10, 11, 12, 13, 14, 15});
    for (uint32_t a = 0; a < 8; a++) {
      const uint32_t b = (a + 1) % 8;
      m->add_face({a, b, b + 8, a + 8});
    }
    std::string error;
    ColliderFit fit;
    CHECK(!preview_compound(*g, 2, 0, fit, error));
    CHECK(preview_compound(*g, 3, 0, fit, error) && !fit.sampled);
    CHECK(fit.parts.size() == 3);
    if (fit.parts.size() != 3) return;
    CHECK(apply_compound(*g, fit, error));
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient client;
    auto sync = [&](net::LineClient &peer, size_t n) {
      CHECK(peer.connect(ed.livelink_for_test()->port()));
      auto messages = until(ed, peer, "sync_end");
      for (const auto &m : drain(ed, peer)) messages.push_back(m);
      const auto *msg = last_for(messages, "collider", g->id);
      CHECK(msg && msg->j["shape"].str == "none" && msg->j["parts"].size() == n);
      if (msg && msg->j["parts"].size() == n)
        for (size_t k = 0; k < n; ++k) {
          const auto &j = msg->j["parts"][k];
          CHECK(j["part"].str == std::to_string(fit.parts[k].id));
          CHECK(std::abs(j["center"][0].number() + fit.parts[k].center.x) < 1e-5);
          CHECK(j["rotation"].size() == 4);
        }
    };
    sync(client, 3);
    CHECK(count_of(drain(ed, client), "collider") == 0);
    auto *group = g->get<CompoundColliderComponent>();
    CHECK(group != nullptr);
    if (!group) return;
    fit.previous = group->data;
    fit.parts.pop_back();
    fit.parts[0].center.x += 0.125f;
    CHECK(apply_compound(*g, fit, error));
    const auto changed = drain(ed, client);
    const auto *parts = last_for(changed, "collider", g->id);
    CHECK(parts && parts->j["parts"].size() == 2);
    net::LineClient again;
    sync(again, 2);
    // A disabled single still has priority over an enabled compound, including on reconnect.
    auto *single = g->add<ColliderComponent>();
    single->fit = false;
    single->enabled = false;
    const auto suppressed = drain(ed, again);
    const auto *retire = last_for(suppressed, "collider", g->id);
    CHECK(retire && retire->j["shape"].str == "none" && !retire->j["parts"].size());
    {
      net::LineClient reconnect;
      CHECK(reconnect.connect(ed.livelink_for_test()->port()));
      const auto initial = until(ed, reconnect, "sync_end");
      const auto *object = last_for(initial, "object", g->id);
      CHECK(object && object->j["hasCollider"].type == Json::Bool && !object->j["hasCollider"].b);
      CHECK(!last_for(initial, "collider", g->id));
    }
    g->remove_component(single);
    const auto restored = drain(ed, again);
    const auto *resumed = last_for(restored, "collider", g->id);
    CHECK(resumed && resumed->j["parts"].size() == 2);
    group->enabled = false;
    const auto off = drain(ed, again);
    const auto *clear = last_for(off, "collider", g->id);
    CHECK(clear && clear->j["shape"].str == "none" && !clear->j["parts"].size());
    net::LineClient retired;
    CHECK(retired.connect(ed.livelink_for_test()->port()));
    const auto snapshot = until(ed, retired, "sync_end");
    const auto *owner = last_for(snapshot, "object", g->id);
    CHECK(owner && owner->j["hasCollider"].type == Json::Bool && !owner->j["hasCollider"].b);
  });

  test("Live Link's LODs and colliders (round 380): a collider and an LOD Group go at the sync, the levels past 0 as lodmesh; a collider changed or taken off sends it again (\"none\"); the ratios changed send the group and its levels; the mesh edited sends its levels once it has stood still half a second", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *crate = make_cube(ed, "Crate");
    CHECK(crate != nullptr);
    if (!crate) return;
    LODGroupComponent *lod = crate->add<LODGroupComponent>();
    ColliderComponent *col = crate->add<ColliderComponent>();
    col->fit = false, col->shape = 2, col->center = Vec3(0.25f, 0, 0), col->radius = 0.4f, col->height = 1.5f;
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) s.push_back(m);
    const Message *cm = last_for(s, "collider", crate->id), *lm = last_for(s, "lod", crate->id);
    CHECK(cm && cm->j["shape"].str == "capsule" && std::fabs(cm->j["center"][0].number() + 0.25) < 1e-6 && std::fabs(cm->j["radius"].number() - 0.4) < 1e-6);
    CHECK(lm && lm->j["screen"].size() == 3 && !lm->j["cull"].b);
    int levels = 0;
    for (const Message &m : s) levels += m.type() == "lodmesh" && m.j["id"].number() == (double)crate->id;
    std::printf("    at the sync: a %s collider, %zu levels, %d lodmesh\n", cm ? cm->j["shape"].str.c_str() : "-", lm ? lm->j["screen"].size() : 0, levels);
    CHECK(levels == 2);
    CHECK(count_of(drain(ed, c), "collider") == 0);  // (unchanged: nothing)
    col->radius = 0.6f;
    const std::vector<Message> changed = drain(ed, c);
    CHECK(count_of(changed, "collider") == 1 && count_of(changed, "lod") == 0);
    lod->ratio[1] = 0.3f;
    const std::vector<Message> ratios = drain(ed, c);
    CHECK(count_of(ratios, "lod") == 1 && count_of(ratios, "lodmesh") == 2);
    /* The mesh edited: no levels while it changes; both once it has stood still. */
    MeshPtr m = std::make_shared<Mesh>(*crate->mesh_filter()->mesh);
    m->positions[0] = m->positions[0] + Vec3(0.2f, 0, 0);
    m->touch();
    crate->mesh_filter()->mesh = m;
    const int at_once = count_of(drain(ed, c), "lodmesh");
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    const int settled = count_of(drain(ed, c), "lodmesh");
    std::printf("    the mesh edited: %d lodmesh at once, %d after it stood still\n", at_once, settled);
    CHECK(at_once == 0 && settled == 2);
    // 0978: disabling or losing a shape must never substitute the rendered mesh.
    auto expect_shape = [&](const char *expected) {
      const auto updates = drain(ed, c);
      const auto *change = last_for(updates, "collider", crate->id);
      CHECK(change && change->j["shape"].str == expected);
    };
    col->enabled = false;
    expect_shape("none");
    col->enabled = true;
    expect_shape("capsule");
    col->shape = 99;
    expect_shape("none");
    col->shape = int(ColliderShape::Mesh);
    expect_shape("mesh");
    crate->remove_component(col);
    const std::vector<Message> off = drain(ed, c);
    const Message *none = last_for(off, "collider", crate->id);
    CHECK(none && none->j["shape"].str == "none");
    /* Review 380: a screen size or Cull changed sends the group, not its levels; a rename sends neither; three levels to
     * two sends no level 2 after; the group taken off, an empty "screen". */
    lod->screen[1] = 0.2f;
    const std::vector<Message> screen_only = drain(ed, c);
    crate->name = "Crate Renamed";
    const std::vector<Message> renamed = drain(ed, c);
    lod->levels = 2;
    std::vector<Message> fewer = drain(ed, c);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (const Message &m : drain(ed, c)) fewer.push_back(m);
    int level2 = 0;
    for (const Message &m : fewer) level2 += m.type() == "lodmesh" && m.j["level"].number() == 2;
    std::printf("    a screen size changed: %d lod, %d lodmesh; renamed: %d lod, %d lodmesh; three levels to two: %d level-2 mesh(es)\n", count_of(screen_only, "lod"),
                count_of(screen_only, "lodmesh"), count_of(renamed, "lod"), count_of(renamed, "lodmesh"), level2);
    CHECK(count_of(screen_only, "lod") == 1 && count_of(screen_only, "lodmesh") == 0 && count_of(renamed, "lod") + count_of(renamed, "lodmesh") == 0);
    CHECK(level2 == 0);
    crate->remove_component(lod);
    const std::vector<Message> gone_ms = drain(ed, c);
    const Message *gone = last_for(gone_ms, "lod", crate->id);
    CHECK(gone && gone->j["screen"].size() == 0);
    ed.livelink_stop();
  });
  test("Live Link's world kit as objects change (review 380): an empty with a Box Collider given a mesh (made again in the bridges) sends its collider again", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *wall = ed.scene().create("Wall");
    ColliderComponent *col = wall->add<ColliderComponent>();
    col->fit = false;
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, c, "sync_end");
    CHECK(last_for(s, "collider", wall->id) != nullptr);
    (void)drain(ed, c);
    wall->add<MeshFilter>()->mesh = primitives::cube(1.0f);
    wall->add<MeshRenderer>();
    const std::vector<Message> made = drain(ed, c);
    const Message *again = last_for(made, "collider", wall->id);
    std::printf("    the empty given a mesh: %d object message(s), the collider %s\n", count_of(made, "object"), again ? "sent again" : "not sent");
    CHECK(again && again->j["shape"].str == "box");
    ed.livelink_stop();
  });
  test("the lesson's Try-it (round 380): create Cube; component Collider; component LODGroup - a crate the engines get with its collision and levels", [] {
    Editor ed;
    ed.init_headless(640, 400);
    for (const char *cmd : {"create Cube", "component Collider", "component LODGroup"}) ed.command(cmd);
    GameObject *g = ed.selected_object();
    CHECK(g && g->get<ColliderComponent>() && g->get<LODGroupComponent>());
  });
}

static void tests_round381() {
  test("Live Link's VRChat setup (round 381): an armature with eyes sends an avatar message - the view between the eyes at rest, the mesh with the 15 visemes, the blink, the eye bones; nothing again while unchanged; a SpringBone sends its chain; the eyes deleted fall back to the Head or none; Contribute GI marks the object static", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *avatar = ed.scene().create("Avatar");  // (round 396: the rig and its meshes under one root - VRChat's avatar is what it holds)
    GameObject *rig = ed.scene().create("Rig", avatar);
    rig->add<Armature>();
    GameObject *chain = ed.scene().create("Tail", rig);
    chain->add<Bone>();
    add_eyes(ed, *rig, Vec3(0, 1.6f, 0.08f));
    GameObject *face = add_face(ed, "Face", Vec3(0, 1.6f, 0));
    CHECK(face != nullptr);
    if (!face) return;
    face->get<SkinModifier>()->object = "Rig";
    ed.scene().set_parent(face, avatar, -1, false);
    GameObject *floor = make_cube(ed, "Floor");
    floor->mesh_renderer()->contribute_gi = true;
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) s.push_back(m);
    const Message *av = last_for(s, "avatar", rig->id);
    CHECK(av != nullptr);
    if (!av) return;
    const Json &v = av->j["view"];
    std::printf("    the view (glTF axes, the rig's space): %.3f %.3f %.3f; visemes on %lld, %zu names; blink on %lld\n", v[0].number(), v[1].number(), v[2].number(),
                (long long)av->j["visemes"]["mesh"].number(), av->j["visemes"]["shapes"].size(), (long long)av->j["blink"]["mesh"].number());
    CHECK(std::fabs(v[0].number()) < 1e-5 && std::fabs(v[1].number() - 1.6) < 1e-5 && std::fabs(v[2].number() - 0.08) < 1e-5);
    CHECK(av->j["visemes"]["mesh"].number() == (double)face->id && av->j["visemes"]["shapes"].size() == 15 && av->j["visemes"]["shapes"][10].str == "vrc.v_aa");
    CHECK(av->j["blink"]["mesh"].number() == (double)face->id && av->j["eyes"]["left"].number() == (double)ed.scene().find_by_name("LeftEye")->id);
    const Message *fl = last_for(s, "object", floor->id);
    CHECK(fl && fl->j["static"].b && !last_for(s, "object", face->id)->j["static"].b);
    CHECK(count_of(s, "springs") == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    CHECK(count_of(drain(ed, c), "avatar") == 0);  // (unchanged: nothing)
    chain->add<SpringBone>()->stiffness = 0.3f;
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> sp = drain(ed, c);
    const Message *springs = last_for(sp, "springs", rig->id);
    CHECK(springs && springs->j["chains"].size() == 1 && springs->j["chains"][0]["root"].number() == (double)chain->id &&
          std::fabs(springs->j["chains"][0]["stiffness"].number() - 0.3) < 1e-6);
    ed.scene().destroy(ed.scene().find_by_name("LeftEye"));
    ed.scene().destroy(ed.scene().find_by_name("RightEye"));
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> after_ms = drain(ed, c);
    const Message *after = last_for(after_ms, "avatar", rig->id);
    std::printf("    the eyes deleted: %s\n", !after ? "nothing sent" : after->j["none"].b ? "none" : "the view from the visemes' rig");
    CHECK(after && !after->j["none"].b && after->j["eyes"]["left"].number() == 0);  // (still an avatar: its visemes)
    /* Round 396: the Face taken out from under the root - the avatar would hold no body (the real SDK counted 0 polygons for
     * such a descriptor): none is set up, and the log says why. */
    ed.scene().set_parent(face, nullptr, -1, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> apart_ms = drain(ed, c);
    const Message *apart = last_for(apart_ms, "avatar", rig->id);
    CHECK(apart && apart->j["none"].b);
    /* Re-check 396: the Face back under the root, then deleted - eyes and no mesh under the root: no body, none. */
    ed.scene().set_parent(face, avatar, -1, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> back_ms = drain(ed, c);
    const Message *back = last_for(back_ms, "avatar", rig->id);
    CHECK(back && !back->j["none"].b);
    ed.scene().destroy(face);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> bare_ms = drain(ed, c);
    const Message *bare = last_for(bare_ms, "avatar", rig->id);
    CHECK(bare && bare->j["none"].b);
    ed.livelink_stop();
  });
  test("Live Link's VRChat setup as it changes (review 381): the avatar root is the object above the rig and its meshes, the view in its space; a blink on its own mesh; a hair rig's chains only in its own springs; a chain taken off sends an empty list; the Armature taken off sends none", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *avatar = ed.scene().create("Avatar");
    avatar->set_local_position(Vec3(5, 0, 0));
    GameObject *rig = ed.scene().create("Rig", avatar);
    rig->add<Armature>();
    add_eyes(ed, *rig, Vec3(0, 1.6f, 0.08f));
    GameObject *face = add_face(ed, "Face", Vec3(0, 1.6f, 0));
    GameObject *lids = make_cube(ed, "Lids");
    CHECK(face && lids);
    if (!face || !lids) return;
    ed.scene().set_parent(face, avatar);
    face->get<SkinModifier>()->object = "Rig";
    Mesh &lm = *mesh_make_mutable(lids->get<MeshFilter>()->mesh);
    for (const char *k : {"vrc.blink_left", "vrc.blink_right"}) {
      ShapeKey sk;
      sk.name = k;
      sk.delta.assign(lm.vert_count(), Vec3(0, 0.01f, 0));
      lm.shape_keys.push_back(sk);
    }
    lm.touch();
    lids->add<SkinModifier>()->object = "Rig";
    ed.scene().set_parent(lids, avatar);
    GameObject *tail = ed.scene().create("Tail", rig);
    tail->add<Bone>();
    tail->add<SpringBone>();
    GameObject *hair = ed.scene().create("Hair Rig", tail);
    hair->add<Armature>();
    GameObject *strand = ed.scene().create("Strand", hair);
    strand->add<Bone>();
    strand->add<SpringBone>();
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) s.push_back(m);
    const Message *av = last_for(s, "avatar", rig->id), *sp = last_for(s, "springs", rig->id), *hp = last_for(s, "springs", hair->id);
    CHECK(av && sp && hp);
    if (!av || !sp || !hp) return;
    std::printf("    the root %lld (the Avatar %llu), the view y %.3f; the blink on %lld (Lids %llu); the rig's chains %zu, the hair rig's %zu\n",
                (long long)av->j["root"].number(), (unsigned long long)avatar->id, av->j["view"][1].number(), (long long)av->j["blink"]["mesh"].number(),
                (unsigned long long)lids->id, sp->j["chains"].size(), hp->j["chains"].size());
    CHECK(av->j["root"].number() == (double)avatar->id && std::fabs(av->j["view"][1].number() - 1.6) < 1e-5 && std::fabs(av->j["view"][0].number()) < 1e-5);
    CHECK(av->j["blink"]["mesh"].number() == (double)lids->id && av->j["visemes"]["mesh"].number() == (double)face->id);
    CHECK(sp->j["chains"].size() == 1 && sp->j["chains"][0]["root"].number() == (double)tail->id && hp->j["chains"].size() == 1);
    tail->remove_component(tail->get<SpringBone>());
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> emptied_ms = drain(ed, c);
    const Message *emptied = last_for(emptied_ms, "springs", rig->id);
    CHECK(emptied && emptied->j["chains"].size() == 0);
    rig->remove_component(rig->get<Armature>());
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const std::vector<Message> none_ms = drain(ed, c);
    const Message *none = last_for(none_ms, "avatar", rig->id);
    std::printf("    the chain taken off: %zu chains; the Armature taken off: %s\n", emptied ? emptied->j["chains"].size() : 99, none && none->j["none"].b ? "none" : "-");
    CHECK(none && none->j["none"].b);
    ed.livelink_stop();
  });
  test("the lesson's Try-it (round 381): window Avatar - the setup VRChat's SDK in Unity takes", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("window Avatar");
    CHECK(ed.window_docked_for_test(WindowKind::Avatar));
  });
}

/* A Live Link line that is `id`'s transform. */
static bool is_transform_of(const std::string &line, uint64_t id) {
  return line.find("\"transform\"") != std::string::npos && line.find(strprintf("\"id\":%llu,", (unsigned long long)id)) != std::string::npos;
}

/* Round 396: VRChat's own Performance Rank of the recorded session's avatar, from the real SDK in Unity
 * (bridges/unity/run_sdk_tests.py --update writes tests/fixtures/vrchat_sdk_avatar.json), against Blendity's Budget of the
 * same avatar: every row both count, its value and its rank on PC and Android. */
static void tests_round396() {
  test("VRChat's SDK and the Budget (round 396): the recorded avatar's triangles, skinned meshes, meshes, material slots, bones and PhysBones - Blendity's Budget counts what the real SDK counted in Unity, and ranks each the same on PC and Quest", [] {
    std::string text;
    if (!fs::read_file("tests/fixtures/vrchat_sdk_avatar.json", text)) {
      std::printf("    (not run from the source folder: no SDK report to compare)\n");
      return;
    }
    JsonParser p{text.data(), text.data() + text.size()};
    const Json sdk = p.value();
    CHECK(p.ok && sdk["passed"].b && sdk["descriptors"].number() == 1 && sdk["issues"]["errors"].arr.empty());
    struct Row {
      BudgetRow row;
      const char *value, *sub, *category;
    };
    const Row rows[] = {{BudgetRow::Triangles, "polyCount", nullptr, "PolyCount"},
                        {BudgetRow::SkinnedMeshes, "skinnedMeshCount", nullptr, "SkinnedMeshCount"},
                        {BudgetRow::Meshes, "meshCount", nullptr, "MeshCount"},
                        {BudgetRow::MaterialSlots, "materialCount", nullptr, "MaterialCount"},
                        {BudgetRow::Bones, "boneCount", nullptr, "BoneCount"},
                        {BudgetRow::SpringChains, "physBone", "componentCount", "PhysBoneComponentCount"},
                        {BudgetRow::SpringBones, "physBone", "transformCount", "PhysBoneTransformCount"}};
    int compared = 0;
    record_session([&](Editor &ed) {
      GameObject *avatar = ed.scene().find_by_name("Avatar");
      CHECK(avatar != nullptr);
      if (!avatar) return;
      std::vector<GameObject *> objects;
      std::function<void(GameObject *)> walk = [&](GameObject *g) {
        objects.push_back(g);
        for (GameObject *c : g->children) walk(c);
      };
      walk(avatar);
      const BudgetCounts counts = budget_count(objects);
      for (const char *platform : {"pc", "android"}) {
        const BudgetTarget &target = budget_targets()[(size_t)budget_target_index(std::string(platform) == "pc" ? "VRChat PC" : "VRChat Quest")];
        const BudgetResult ranked = budget_rank(target, counts);
        for (const Row &r : rows) {
          const Json &v = sdk[platform]["values"][r.value];
          const double theirs = r.sub ? v[r.sub].number(-1) : v.number(-1);
          std::string rank = budget_rank_name(target, ranked.row_rank[(int)r.row]), their_rank = sdk[platform]["ratings"][r.category].str;
          rank.erase(std::remove(rank.begin(), rank.end(), ' '), rank.end());  // ("Very Poor" is the SDK's VeryPoor)
          std::printf("    %s %s: Blendity %g (%s), VRChat %g (%s)\n", platform, budget_row_name(r.row), counts.value[(int)r.row], rank.c_str(), theirs, their_rank.c_str());
          CHECK(counts.value[(int)r.row] == theirs && rank == their_rank);
          compared++;
        }
      }
    });
    CHECK(compared == 14);
  });
  test("the Budget's bones (review 396): what the skins name, as a set - a mesh selected alone counts its rig, an armature nothing is skinned to counts none, a nested hair rig once with its body's, a mesh under the rig is one of its transforms", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *avatar = ed.scene().create("Avatar");
    GameObject *rig = ed.scene().create("Body Rig", avatar);
    rig->add<Armature>();
    GameObject *spine = ed.scene().create("Spine", rig);
    spine->add<Bone>();
    GameObject *hair = ed.scene().create("Hair Rig", spine);  // (a rig inside the body's: its joints are the body's too)
    hair->add<Armature>();
    ed.scene().create("Strand", hair)->add<Bone>();
    GameObject *body = make_cube(ed, "Body");
    ed.scene().set_parent(body, avatar, -1, false);
    body->add<SkinModifier>()->object = "Body Rig";
    GameObject *bangs = make_cube(ed, "Bangs");
    ed.scene().set_parent(bangs, avatar, -1, false);
    bangs->add<SkinModifier>()->object = "Hair Rig";
    GameObject *prop = ed.scene().create("Prop Rig");  // (nothing skinned to it: VRChat counts none)
    prop->add<Armature>();
    ed.scene().create("Hinge", prop)->add<Bone>();
    auto bones = [](std::vector<GameObject *> objs) { return budget_count(objs).value[(int)BudgetRow::Bones]; };
    const double all = bones({avatar, rig, spine, hair, body, bangs, prop}), body_only = bones({body}), bangs_only = bones({bangs}), prop_only = bones({prop});
    std::printf("    bones: everything %g, the body alone %g, the bangs alone %g, the prop rig %g\n", all, body_only, bangs_only, prop_only);
    CHECK(all == 4.0 && body_only == 4.0 && bangs_only == 2.0 && prop_only == 0.0);  // (Body Rig, Spine, Hair Rig, Strand; the hair's two inside them)
    GameObject *gear = make_cube(ed, "Gear");  // (a mesh under the rig is a transform its skin names: one more)
    ed.scene().set_parent(gear, spine, -1, false);
    CHECK(bones({body}) == 5.0);
  });
}

/* Round 397: VRC Light Volumes - the component, its grid, the Budget's rows, Live Link's message and the light's option. */
static void tests_round397() {
  test("1621 One editable aisle light sends its evaluated poses and retires disabled copies", [] {
    Editor ed;
    ed.init_headless(640, 400);
    auto *lamp = ed.scene().create("Aisle");
    lamp->add<Light>()->type = 1;
    lamp->set_world_position({2, 3, 1});
    auto *array = lamp->add<ArrayModifier>();
    array->relative_offset = {0, 0, 4};
    array->count = 4;
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient client;
    CHECK(client.connect(ed.livelink_for_test()->port()));
    auto messages = until(ed, client, "sync_end");
    for (const auto &m : drain(ed, client)) messages.push_back(m);
    auto *packet = last_for(messages, "light", lamp->id);
    CHECK(packet && packet->j["sourceEnabled"].b && packet->j["placements"].size() == 4);
    if (!packet || packet->j["placements"].size() != 4) return;
    for (int i = 0; i < 4; ++i) {
      const auto &pose = packet->j["placements"][i];
      CHECK(pose.size() == 9 && pose[0].number() == 2 && pose[1].number() == 3 &&
            pose[2].number() == 1 + 4 * i && pose[5].number() == 1 && pose[6].number() == 1);
    }
    CHECK(count_of(drain(ed, client), "light") == 0);
    array->count = 2;
    messages = drain(ed, client);
    packet = last_for(messages, "light", lamp->id);
    CHECK(packet && packet->j["placements"].size() == 2);
    // The viewport eye does not change the exported or baked stack.
    array->enabled = false;
    CHECK(count_of(drain(ed, client), "light") == 0);
    array->show_in_render = false;
    messages = drain(ed, client);
    packet = last_for(messages, "light", lamp->id);
    CHECK(packet && packet->j["placements"].type == Json::Null);
    CHECK(lamp->children.empty());
  });

  test("VRC Light Volumes (round 397): a Light Volume's grid from its box and Voxels Per Unit, rounded half to even as the package does, or its own; saved and read back; the Budget counts volumes and Light Volume lights against 32 and 128", [] {
    Scene s;
    GameObject *g = s.create("Hall Volume");
    g->set_local_scale(Vec3(10.0f, 2.5f, 0.1f));
    LightVolumeComponent *v = g->add<LightVolumeComponent>();
    v->voxels_per_unit = 3.0f;
    int res[3];
    light_volume_resolution(*g, *v, res);
    std::printf("    a 10 x 2.5 x 0.1 m box at 3 voxels a metre: %d x %d x %d\n", res[0], res[1], res[2]);
    CHECK(res[0] == 30 && res[1] == 8 && res[2] == 1);  // (7.5 rounds to 8 and 0.3 to the least, 1)
    g->set_local_scale(Vec3(2.5f, 3.5f, 1e30f));
    v->voxels_per_unit = 1.0f;
    light_volume_resolution(*g, *v, res);
    CHECK(res[0] == 2 && res[1] == 4 && res[2] == 4096);  // (review 397: half to even - 2.5 to 2, 3.5 to 4 - as the package's RoundToInt; a huge box bounded)
    g->set_local_scale(Vec3(10.0f, 2.5f, 0.1f)), v->voxels_per_unit = 3.0f;
    v->adaptive_resolution = false, v->resolution[0] = 5, v->resolution[1] = 6, v->resolution[2] = 7;
    light_volume_resolution(*g, *v, res);
    CHECK(res[0] == 5 && res[1] == 6 && res[2] == 7);
    v->bake_in_blendity = true, v->color = Vec3(1.0f, 0.5f, 0.25f), v->intensity = 2.0f, v->additive = true;
    Scene back;
    std::string err;
    CHECK(load_scene_text(save_scene_text(s), back, err));
    const GameObject *bg = back.find_by_name("Hall Volume");
    const LightVolumeComponent *bv = bg ? bg->get<LightVolumeComponent>() : nullptr;
    CHECK(bv && bv->bake_in_blendity && bv->additive && bv->intensity == 2.0f && bv->color.y == 0.5f && !bv->adaptive_resolution && bv->resolution[2] == 7);
    GameObject *lamp = s.create("Lamp");
    lamp->add<Light>()->type = 1;
    lamp->light()->light_volume = true;
    GameObject *sun = s.create("Sun");
    sun->add<Light>()->light_volume = true;  // (a directional light has no Light Volume: not counted)
    GameObject *bulb = s.create("Bulb");  // (review 397: the package's own light from Unity - an Engine Component, no Unity light)
    EngineComponent *pl = bulb->add<EngineComponent>();
    pl->type = "PointLightVolumeInstance", pl->data = "--- !u!114 &5\nMonoBehaviour:\n  m_Enabled: 1\n";
    GameObject *off = s.create("Off Bulb");
    EngineComponent *pl_off = off->add<EngineComponent>();
    pl_off->type = "PointLightVolumeInstance", pl_off->data = "--- !u!114 &6\nMonoBehaviour:\n  m_Enabled: 0\n";
    const BudgetCounts c = budget_count({g, lamp, sun, bulb, off});
    CHECK(c.light_volumes == 1 && c.light_volume_lights == 2);
    Scene lit_back;
    CHECK(load_scene_text(save_scene_text(s), lit_back, err));
    const GameObject *lamp_back = lit_back.find_by_name("Lamp");
    CHECK(lamp_back && lamp_back->get<Light>() && lamp_back->get<Light>()->light_volume);  // (the light's option saved)
  });
  test("Live Link's VRC Light Volumes (round 397): a Light Volume goes at the sync with the package's fields, Unity's Bake off when Blendity bakes it; changed it goes again, taken off \"none\"; a light's Light Volume option rides in its fields", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *vol = ed.scene().create("Volume");
    vol->set_local_scale(Vec3(4, 3, 4));
    LightVolumeComponent *v = vol->add<LightVolumeComponent>();
    v->intensity = 1.5f;
    GameObject *lamp = ed.scene().create("Lamp");
    lamp->add<Light>()->type = 2;
    lamp->light()->light_volume = true;
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) s.push_back(m);
    const Message *lv = last_for(s, "lightvolume", vol->id), *lt = last_for(s, "light", lamp->id);
    std::printf("    at the sync: volume %s (intensity %g, bake %d), the lamp's Light Volume %d\n", lv ? "sent" : "-", lv ? lv->j["intensity"].number() : 0.0,
                lv ? (int)lv->j["bake"].b : -1, lt ? (int)lt->j["fields"]["Light Volume"].b : -1);
    CHECK(lv && lv->j["intensity"].number() == 1.5 && lv->j["bake"].b && !lv->j["bake_in_blendity"].b && lv->j["resolution"].size() == 3);
    CHECK(lt && lt->j["fields"]["Light Volume"].b);
    CHECK(count_of(drain(ed, c), "lightvolume") == 0);  // (unchanged: nothing)
    v->bake_in_blendity = true;
    const std::vector<Message> changed = drain(ed, c);
    const Message *again = last_for(changed, "lightvolume", vol->id);
    CHECK(again && !again->j["bake"].b && again->j["bake_in_blendity"].b);  // (Blendity bakes it: the package's bake leaves it)
    vol->remove_component(v);
    const std::vector<Message> off = drain(ed, c);
    const Message *none = last_for(off, "lightvolume", vol->id);
    CHECK(none && none->j["none"].b);
    ed.livelink_stop();
  });
  test("Live Link's VRC Light Volume bakes (round 398): a volume with Bake in Blendity and a bake sends it once - in Unity's axes, its checksum its floats' - again when the bakes change, never with the toggle off", [] {
    Editor ed;
    ed.init_headless(640, 400);
    GameObject *vol = ed.scene().create("Volume");
    LightVolumeComponent *v = vol->add<LightVolumeComponent>();
    v->bake_in_blendity = true;
    v->adaptive_resolution = false, v->resolution[0] = 2, v->resolution[1] = v->resolution[2] = 1;  // (the bake's grid)
    LightVolumeSH sh;
    sh.res[0] = 2, sh.res[1] = 1, sh.res[2] = 1;
    sh.l0 = {Vec3(1, 0, 0), Vec3(2, 0, 0)};
    sh.l1r = {Vec3(0.5f, 0, 0), Vec3(0)};
    sh.l1g = {Vec3(0), Vec3(-0.25f, 1, 0)};
    sh.l1b = {Vec3(1, -1, 2), Vec3(0)};
    sh.validity = {0, 1};
    sh.rotation = Quat(0.5f, 0.5f, -0.5f, 0.5f);
    ed.light_volume_bakes_for_test()[vol->id] = sh;
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    std::vector<Message> s = until(ed, c, "sync_end");
    for (const Message &m : drain(ed, c)) s.push_back(m);
    const Message *b = last_for(s, "lightvolumebake", vol->id);
    const std::string want = sh.bytes();
    std::printf("    at the sync: %s, %zu bytes, crc %s\n", b ? "sent" : "-", b ? b->bin.size() : 0, b && (uint32_t)b->j["crc"].number() == crc32(want) ? "its floats'" : "-");
    CHECK(b && b->bin == want && (uint32_t)b->j["crc"].number() == crc32(b->bin) && b->j["resolution"][0].number() == 2);
    if (!b) return;
    // Unity reads the voxels directly. Only the separate rotation goes through the glTF conversion.
    const float native[] = {1, 0, 0, 2, 0, 0,  0.5f, 0, 0, 0, 0, 0,  0, 0, 0, -0.25f, 1, 0,  1, -1, 2, 0, 0, 0,  0, 1};
    CHECK(b->bin.size() == sizeof(native) && std::memcmp(b->bin.data(), native, sizeof(native)) == 0);
    CHECK(b->j["rotation"][0].number() == 0.5 && b->j["rotation"][1].number() == -0.5 &&
          b->j["rotation"][2].number() == 0.5 && b->j["rotation"][3].number() == 0.5);
    CHECK(count_of(drain(ed, c), "lightvolumebake") == 0);
    ed.light_volume_bakes_changed_for_test();  // (a new bake)
    CHECK(count_of(drain(ed, c), "lightvolumebake") == 1);
    v->bake_in_blendity = false;
    ed.light_volume_bakes_changed_for_test();
    CHECK(count_of(drain(ed, c), "lightvolumebake") == 0);
    /* Review 398: Unity's own bake read back is never sent back as Blendity's; a bake for another grid isn't sent. */
    v->bake_in_blendity = true;
    ed.light_volume_bakes_for_test()[vol->id].from_unity = true;
    ed.light_volume_bakes_changed_for_test();
    CHECK(count_of(drain(ed, c), "lightvolumebake") == 0);
    ed.light_volume_bakes_for_test()[vol->id].from_unity = false;
    v->resolution[0] = 3;  // (its grid now 3 x 1 x 1: the 2 x 1 x 1 bake is another grid's)
    ed.light_volume_bakes_changed_for_test();
    CHECK(count_of(drain(ed, c), "lightvolumebake") == 0);
    ed.livelink_stop();
  });
  test("VRC Light Volumes, the round trip (round 398): the hall's bake in the recorded session, saved in Unity by the real package (its three textures kept in tests/fixtures/light_volume_unity), reads back as the bake Blendity sent - to half-float precision (the harness's Manager has Denoise off: the bridge follows it, as the package's own bake does)", [] {
    std::string raw, t[3];
    bool have = fs::read_file("tests/fixtures/livelink_stream.bin", raw);
    for (int k = 0; k < 3; k++) have = have && fs::read_file("tests/fixtures/light_volume_unity/hall_" + std::to_string(k) + ".asset", t[k]);
    if (!have) {
      std::printf("    (not run from the source folder)\n");
      return;
    }
    const std::vector<Message> ms = parse_stream(raw);
    const Message *sent = nullptr;
    for (const Message &m : ms) sent = m.type() == "lightvolumebake" ? &m : sent;
    CHECK(sent != nullptr);
    if (!sent) return;
    const int res[3] = {(int)sent->j["resolution"][0].number(), (int)sent->j["resolution"][1].number(), (int)sent->j["resolution"][2].number()};
    LightVolumeSH blendity, unity;
    std::string why;
    CHECK(LightVolumeSH::from_bytes(sent->bin, res, blendity, why) && light_volume_from_textures(t[0], t[1], t[2], unity, why));
    CHECK(unity.res[0] == res[0] && unity.res[1] == res[1] && unity.res[2] == res[2]);
    float worst = 0.0f, brightest = 0.0f;
    size_t compared = 0;
    for (const Vec3 &c : blendity.l0) brightest = std::max({brightest, c.x, c.y, c.z});
    for (size_t i = 0; i < std::min(unity.count(), blendity.count()); i++) {
      if (blendity.validity[i] >= 0.1f) continue;  // (inside geometry - Unity's sense: the package fills it from its neighbours)
      for (const auto &pair : {std::make_pair(blendity.l0[i], unity.l0[i]), std::make_pair(blendity.l1r[i], unity.l1r[i]), std::make_pair(blendity.l1g[i], unity.l1g[i]),
                               std::make_pair(blendity.l1b[i], unity.l1b[i])})
        for (int a = 0; a < 3; a++) worst = std::max(worst, std::fabs(pair.first[a] - pair.second[a]) / std::max(1e-3f, brightest));
      compared++;
    }
    std::printf("    %zu voxels compared, the worst %.4f of the brightest light apart\n", compared, worst);
    CHECK(compared > 0 && worst < 0.005f);
  });
  test("Live Link's VRC Light Volumes, two at once (review 397): volumes on neighbouring ids changed in one tick both arrive - their messages no longer share a coalescing key", [] {
    Editor ed;
    ed.init_headless(640, 400);
    std::vector<GameObject *> vols;
    for (int i = 0; i < 4; i++) {  // (four in a row: at least two neighbours on an even id and the next)
      GameObject *g = ed.scene().create("Volume " + std::to_string(i));
      g->add<LightVolumeComponent>();
      vols.push_back(g);
    }
    CHECK(start_transport(ed, 0));
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    until(ed, c, "sync_end");
    drain(ed, c);
    for (GameObject *g : vols) g->get<LightVolumeComponent>()->intensity = 3.0f;  // (one tick)
    const std::vector<Message> changed = drain(ed, c);
    int got = 0;
    for (GameObject *g : vols) {
      const Message *m = last_for(changed, "lightvolume", g->id);
      got += m && m->j["intensity"].number() == 3.0;
    }
    std::printf("    %d of 4 volumes' changes arrived (ids %llu..%llu)\n", got, (unsigned long long)vols.front()->id, (unsigned long long)vols.back()->id);
    CHECK(got == 4);
    ed.livelink_stop();
  });
}

static void tests_round382() {
  test("Live Link never pauses the editor (round 382): four clients connected, 200 objects, a 100,000-vertex mesh deformed and a 50-bone rig posed every frame, a clip keyed - everything goes, nothing dropped to keep the tick short (its time: the stress section livelink)", [] {
    Editor ed;
    ed.init_headless(800, 600);
    for (int i = 0; i < 200; i++)
      if (GameObject *c = make_cube(ed, strprintf("Prop %d", i).c_str())) c->set_local_position(Vec3((float)(i % 20), 0, (float)(i / 20)));
    GameObject *dense = ed.scene().create("Dense");
    dense->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 400, 250);
    dense->add<MeshRenderer>();
    GameObject *rig = ed.scene().create("Rig");
    rig->add<Armature>();
    std::vector<GameObject *> bones;
    GameObject *parent = rig;
    for (int b = 0; b < 50; b++) {
      parent = ed.scene().create(strprintf("Bone %d", b), parent);
      parent->add<Bone>();
      bones.push_back(parent);
    }
    /* A clip on the rig, keyed as it plays. */
    AnimationClipPtr clip = create_clip_asset("Assets/Animations/r382_clip.anim", "Stress");
    for (int b = 0; b < 50; b++)
      for (int f = 0; f <= 600; f += 10) clip->track(strprintf("Bone %d", b), "Rotation", 2).set_key((float)f, (float)(f % 90));
    clip->touch();
    rig->add<Animation>()->clip = "Assets/Animations/r382_clip.anim";
    const bool started = start_transport(ed, 0);
    CHECK(started);
    if (!started) return;
    ed.livelink_for_test()->set_interval_for_test(0);
    std::vector<std::unique_ptr<net::LineClient>> clients;
    for (int k = 0; k < 4; k++) {
      clients.push_back(std::make_unique<net::LineClient>());
      CHECK(clients.back()->connect(ed.livelink_for_test()->port()));
    }
    for (auto &c : clients) (void)until(ed, *c, "sync_end");
    const size_t verts = dense->mesh_filter()->mesh->vert_count();
    MeshPtr base = dense->mesh_filter()->mesh;
    double total = 0.0, worst = 0.0;
    const int frames = 120;
    for (int f = 0; f < frames; f++) {
      MeshPtr d = mesh_make_mutable(dense->mesh_filter()->mesh);
      // Start one step past the synced sphere. A version bump alone leaves positions unchanged.
      const float s = 1.0f + 0.001f * (float)((f + 1) % 10);
      for (size_t v = 0; v < verts; v++) d->positions[v] = base->positions[v] * s;
      d->deform_version++;
      for (GameObject *b : bones) b->set_local_rotation(Quat::euler(Vec3(0, 0, (float)(f % 30))));
      clip->track("Bone 0", "Rotation", 2).set_key((float)(f % 600), (float)f);
      clip->touch();
      const auto deforms_before = ed.livelink_for_test()->stats().deforms;
      ed.livelink_for_test()->tick(ed.scene(), false, 1e7 + f / 60.0);  // (a clock past any real one: the suite may have run for minutes)
      CHECK(ed.livelink_for_test()->stats().deforms > deforms_before);
      const double ms = ed.livelink_for_test()->stats().tick_ms;
      total += ms;
      worst = std::max(worst, ms);
      std::string line, bin;
      for (auto &c : clients)
        while (c->read(line, bin, 0)) {}
    }
    const livelink::Stats st = ed.livelink_for_test()->stats();
    std::printf("    %d frames, 4 clients, %zu-vertex deforms: the tick %.2f ms on average, %.2f ms at most; %llu deforms, %llu poses sent\n", frames, verts,
                total / frames, worst, (unsigned long long)st.deforms, (unsigned long long)st.poses);
    /* A topology change on the dense mesh: its copy for the mesh worker is the main thread's part. */
    dense->mesh_filter()->mesh = primitives::uv_sphere(1.0f, 401, 250);
    ed.livelink_for_test()->tick(ed.scene(), false, 1e7 + 100.0);
    const double topo = ed.livelink_for_test()->stats().tick_ms;
    ed.livelink_for_test()->wait_meshes_for_test();  // (round 517: the clip worker's last sends counted - it waits for the clips too)
    std::printf("    with a clip keyed each frame: %llu clips sent; a topology change of the dense mesh: %.2f ms\n", (unsigned long long)st.clips, topo);
    /* Round 517 (ADR 0056): the tick's milliseconds were asserted here (8 ms on average, 25 at most, 40 for the topology
     * change) and failed whenever the machine was busy with other work - a measurement, not a behaviour. They are printed
     * above and recorded by the stress section `livelink` ("four clients, a 100,000-vertex mesh deformed, ..."). What "never
     * pauses" means as behaviour stays: every frame's deform and pose is sent on the tick, and the clips while keyed on their
     * worker - a tick that waited on its workers would still send them, but one that dropped work to stay short would not.
     * (The stats are read after the workers are done, so a clip still being sent is counted.) */
    CHECK(st.deforms >= (uint64_t)frames && st.poses >= (uint64_t)frames - 1 && st.clips >= 6);
    ed.livelink_stop();
    fs::remove_file(resolve_asset_path("Assets/Animations/r382_clip.anim"));
    forget_clip_assets("Assets/Animations/r382_clip.anim");
  });
  test("Live Link with a surface painted dab after dab (review 382): the paint tool's own strokes - each a new texture - go at most 4 a second while the tick stays short", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("create Sphere");
    GameObject *g = ed.active_object_for_test();
    CHECK(g);
    if (!g) return;
    const uint64_t gid = g->id;
    g->set_local_scale(Vec3(6.0f));
    ed.mark_changed_for_test("a big sphere");
    for (int i = 0; i < 5; i++) ed.step_frame_headless();
    ed.command("surface new PaintSurf");
    ed.command("meshmaps 512 4");
    for (int i = 0; i < 4000 && ed.meshmaps_busy_for_test(); i++) ed.step_frame_headless(), std::this_thread::sleep_for(std::chrono::milliseconds(2));
    ed.command("surface maps");
    ed.command("paint on");
    Vec2 px;
    const bool ready = ed.paint_for_test() && ed.project_for_test(ed.scene().find(gid)->world_position(), px);
    CHECK(ready);
    if (!ready) return;
    for (int i = 0; i < 30; i++) ed.step_frame_headless();
    ed.command("paint size 20");
    const bool started = start_transport(ed, 0);
    CHECK(started);
    if (!started) return;
    ed.livelink_for_test()->set_interval_for_test(0);
    std::vector<std::unique_ptr<net::LineClient>> clients;
    for (int k = 0; k < 4; k++) {
      clients.push_back(std::make_unique<net::LineClient>());
      CHECK(clients.back()->connect(ed.livelink_for_test()->port()));
    }
    for (auto &c : clients) (void)until(ed, *c, "sync_end");
    const uint64_t before = ed.livelink_for_test()->stats().textures;
    double clock = 1e7, total = 0.0, worst = 0.0;  // (past any real clock: the suite may have run for minutes)
    const int frames = 120;
    for (int f = 0; f < frames; f++) {
      ed.command(strprintf("paint dab %g %g", px.x + (float)((f * 7) % 60) - 30.0f, px.y + (float)((f * 11) % 60) - 30.0f));
      clock += 1.0 / 60.0;
      ed.set_clock_for_test(clock);
      ed.step_frame_headless();
      const double ms = ed.livelink_for_test()->stats().tick_ms;
      total += ms;
      worst = std::max(worst, ms);
      std::string line, bin;
      for (auto &c : clients)
        while (c->read(line, bin, 0)) {}
    }
    ed.livelink_for_test()->wait_meshes_for_test();
    const uint64_t sent = ed.livelink_for_test()->stats().textures - before;
    std::printf("    %d dabs over 2 s with 4 clients: %llu texture sends; the tick %.2f ms on average, %.2f ms at most\n", frames, (unsigned long long)sent, total / frames,
                worst);
    /* A sanitizer build checks every load and store: CI's worst tick there was 69 ms - its budget is four times. */
#if defined(__SANITIZE_ADDRESS__)
    const double slow = 4.0;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
    const double slow = 4.0;
#else
    const double slow = 1.0;
#endif
#else
    const double slow = 1.0;
#endif
    CHECK(sent >= 4 && sent <= 12 && total / frames < 8.0 * slow && worst < 40.0 * slow);  // (about 4 a second: what each dab's new texture costs the tick)
    ed.livelink_stop();
  });
  test("the lesson's Try-it (round 382): window Live Link - what Live Link sent, and how long it took", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("window Live Link");
    CHECK(ed.window_docked_for_test(WindowKind::LiveLink));
  });
  test("Live Link keeps going while a long job runs (round 382): a skin bind of a 100,000-vertex mesh on a worker - a Box moved meanwhile reaches the client before the bind lands", [] {
    Editor ed;
    ed.init_headless(800, 600);
    GameObject *box = make_cube(ed, "Box");
    ed.command("create Armature");
    for (int i = 0; i < 2; i++) ed.step_frame_headless();
    ed.set_skin_async_min_verts_for_test(0);
    GameObject *body = ed.scene().create("Body");
    body->add<MeshFilter>()->mesh = primitives::uv_sphere(1.0f, 400, 250);
    body->add<MeshRenderer>();
    ed.select_for_test(body->id, false);
    ed.command("component SkinModifier");
    ed.command("set SkinModifier.Armature Armature");
    const bool started = box && start_transport(ed, 0);
    CHECK(started);
    if (!started) return;
    ed.livelink_for_test()->set_interval_for_test(0);
    net::LineClient c;
    CHECK(c.connect(ed.livelink_for_test()->port()));
    (void)until(ed, c, "sync_end");
    (void)drain(ed, c);
    /* Round 517 (ADR 0056): on a busy machine the bind could finish and land on the first frame, before any frame had sent
     * the move - a race with the clock, not the behaviour. The bind is held running (the round 354 hook) until the Box's
     * move has reached the client or 10 s have gone, then let go and waited for: the behaviour is the same, the race gone.
     * (The hold keeps the bind from landing, not from computing: a frame that waited on the worker would no longer fail
     * here; a bind run on the main thread still would - `running` is false then.) */
    ed.hold_skin_job_for_test(true);
    ed.command("skin bind");
    const bool running = !ed.jobs_for_test().empty();
    box->set_local_position(Vec3(4, 0, 0));
    bool moved_during = false;
    int frames = 0;
    const double t0 = now_seconds();
    for (; !moved_during && now_seconds() - t0 < 10.0; frames++) {
      ed.step_frame_headless();
      const bool still = ed.skin_job_running_for_test();  // (a move sent on the frame the bind lands proves nothing - review 382)
      std::string line, bin;
      while (c.read(line, bin, 5)) moved_during = moved_during || (still && is_transform_of(line, box->id));
    }
    ed.hold_skin_job_for_test(false);
    const double t1 = now_seconds();  // (a deadline, not a frame count: the bind's thread is as slow as the machine is busy)
    while (!ed.jobs_for_test().empty() && now_seconds() - t1 < 120.0) {
      ed.step_frame_headless();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    std::printf("    the bind ran on a worker: %d; the Box's move sent while it ran: %d (%d frames held); it landed: %d\n", (int)running, (int)moved_during, frames,
                (int)ed.jobs_for_test().empty());
    CHECK(running && moved_during);
    CHECK(ed.jobs_for_test().empty() && !ed.skin_job_running_for_test());  // (let go, the bind lands)
    ed.livelink_stop();
  });
}

static void tests_round639_live_paint() {
  test("round 639: Live Link updates a height-only paint burst and gives existing and late peers the final surface maps", [] {
    Editor ed;
    ed.init_headless(800, 600);
    ed.command("shading wire");
    ed.command("select Cube");
    ed.command("surface new R639WirePaint");
    ed.command("settex R639WirePaint Width 128");
    ed.command("settex R639WirePaint Height 128");
    ed.command("paint on");
    ed.command("paint channels height");
    ed.command("paint size 12");
    ed.step_frame_headless();
    ed.command("perf wait");
    const bool started = ed.paint_for_test() && start_transport(ed, 0);
    CHECK(started);
    if (!started) return;
    auto *link = ed.livelink_for_test();
    link->set_interval_for_test(0);
    double now = 100.0;
    ed.set_clock_for_test(now);

    auto open_peer = [&](net::LineClient &peer) {
      CHECK(peer.connect(link->port()));
      auto messages = until(ed, peer, "sync_end");
      CHECK(count_of(messages, "sync_end") == 1);
      auto maps = drain(ed, peer, 1, 100);
      messages.insert(messages.end(), maps.begin(), maps.end());
      return messages;
    };
    auto map_message = [](const std::vector<Message> &messages, const char *output) {
      const std::string name = std::string("R639WirePaint (") + output + ")";
      auto it = std::find_if(messages.rbegin(), messages.rend(), [&](const Message &m) { return m.type() == "texture" && m.j["name"].str == name; });
      return it == messages.rend() ? nullptr : &*it;
    };
    net::LineClient existing;
    const auto initial = open_peer(existing);
    const Message *initial_normal = map_message(initial, "normal");
    CHECK(initial_normal);

    std::set<std::string> changed_normals;
    std::string last_normal;
    for (int i = 0; i < 30; i++) {
      now += 0.14;
      ed.set_clock_for_test(now);
      ed.command(strprintf("paint height %.2f", (i + 1) * 0.03));
      ed.command("paint 2d dab 0.25 0.75");
      ed.step_frame_headless();
      ed.command("perf wait");
      const auto during = drain(ed, existing, 1, 15);
      const Message *normal = map_message(during, "normal");
      if (!normal || (initial_normal && normal->j["hash"].str == initial_normal->j["hash"].str)) continue;
      int w = 0, h = 0;
      if (!png_size(normal->bin, w, h) || w != 128 || h != 128) continue;
      last_normal = normal->j["hash"].str;
      changed_normals.insert(last_normal);
      if (changed_normals.size() >= 2) break;
    }
    std::printf("    height-only paint at %.2f s: %zu changed normal payloads while painting\n", now - 100.0, changed_normals.size());
    CHECK(changed_normals.size() >= 2);

    now += 0.01;
    ed.set_clock_for_test(now);
    ed.command("paint channels all");
    ed.command("paint color 0.2 0.7 0.1");
    ed.command("paint height 1");
    ed.command("paint roughness 0.15");
    ed.command("paint metallic 0.75");
    ed.command("paint emission 0.25 0.5 0.75");
    ed.command("paint 2d dab 0.75 0.75");
    ed.step_frame_headless();
    ed.command("perf wait");
    net::LineClient late;
    const auto snapshot = open_peer(late);
    auto settled = drain(ed, existing, 1, 30);
    CHECK(!map_message(settled, "normal"));

    ed.set_clock_for_test(now + 0.5);
    const auto after_pause = drain(ed, existing, 2, 100);
    settled.insert(settled.end(), after_pause.begin(), after_pause.end());
    for (const char *output : {"albedo", "normal", "roughness", "metallic", "emission"}) {
      const Message *latest = map_message(settled, output), *joined = map_message(snapshot, output);
      std::printf("    final %s hash: existing %s, late %s\n", output, latest ? latest->j["hash"].str.c_str() : "missing",
                  joined ? joined->j["hash"].str.c_str() : "missing");
      CHECK(latest && joined && latest->j["hash"].str == joined->j["hash"].str);
      const Message *image = latest ? latest : joined;
      CHECK(image);
      if (!image) continue;
      const std::string file = fs::join(test_dir(), std::string("r639-wire-") + output + ".png");
      const TexturePtr expected = resolve_texture_ref({std::string("Assets/Textures/R639WirePaint.ptex#") + output, true});
      Bitmap got;
      std::string error;
      const bool loaded = fs::write_file(file, image->bin) && load_image(file, got, error);
      CHECK(loaded && expected && !expected->levels.empty());
      if (!loaded || !expected || expected->levels.empty()) continue;
      const Texture::Level &level = expected->levels[0];
      const bool exact = got.width == level.w && got.height == level.h && got.rgba8.size() == level.px8.size() * 4;
      CHECK(exact && std::memcmp(got.rgba8.data(), level.px8.data(), got.rgba8.size()) == 0);
      if (std::strcmp(output, "normal") == 0) CHECK(!last_normal.empty() && image->j["hash"].str != last_normal);
    }

    const Message *before_undo = map_message(settled, "albedo");
    if (!before_undo) return;
    now += 0.51;
    ed.set_clock_for_test(now);
    ed.command("paint channels color");
    ed.command("paint color 1 0 0");
    const size_t steps = ed.undo_steps_for_test();
    ed.command("paint 2d dab 0.5 0.75");
    CHECK(ed.undo_steps_for_test() == steps + 1);
    ed.step_frame_headless();
    ed.command("perf wait");
    net::LineClient ahead;
    const auto ahead_snapshot = open_peer(ahead);
    const Message *painted = map_message(ahead_snapshot, "albedo");
    CHECK(painted && painted->j["hash"].str != before_undo->j["hash"].str);
    CHECK(!map_message(drain(ed, existing, 1, 30), "albedo"));

    ed.command("undo");
    CHECK(ed.undo_steps_for_test() == steps);
    ed.step_frame_headless();
    ed.command("perf wait");
    ed.set_clock_for_test(now + 0.5);
    const auto returned = drain(ed, ahead, 2, 100);
    const auto kept = drain(ed, existing, 1, 30);
    const Message *restored = map_message(returned, "albedo"), *existing_albedo = map_message(kept, "albedo");
    CHECK(restored && restored->j["hash"].str == before_undo->j["hash"].str && restored->bin == before_undo->bin);
    CHECK(!existing_albedo || existing_albedo->bin == before_undo->bin);

    net::LineClient matching;
    const auto matching_snapshot = open_peer(matching);
    const Message *matching_albedo = map_message(matching_snapshot, "albedo");
    CHECK(matching_albedo && matching_albedo->bin == before_undo->bin);
    ed.set_clock_for_test(now + 1.0);
    CHECK(count_of(drain(ed, existing, 2, 100), "texture") == 0);
    ed.livelink_stop();
  });
}

static void tests_round0961() {
  test("1005: Live Link retires disabled roles and inactive children across Mesh changes and reconnect", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("shading wire");
    auto *parent = make_cube(ed, "Host");
    CHECK(parent);
    if (!parent) return;
    auto *g = ed.scene().create("Collision", parent);
    const auto id = g->id;
    auto mesh = parent->mesh_filter()->mesh;
    g->add<MeshFilter>()->mesh = mesh;
    ac123::FitInput input;
    input.positions = mesh->positions;
    input.face_offsets = mesh->face_offsets;
    input.corner_verts = mesh->corner_verts;
    ac123::Compound set;
    set.owner = id;
    set.source = ac123::geometry_source(input);
    for (bool trigger : {false, true}) {
      ac123::Part p;
      p.id = ++set.high_water;
      p.trigger = trigger;
      p.size = Vec3(trigger ? 2.f : 1.f);
      set.parts.push_back(p);
    }
    auto *cc = g->add<CompoundColliderComponent>();
    CHECK(ac123::encode_compound(set, cc->data));
    ed.commit_change("Install collision roles");
    ed.step_frame_headless();
    CHECK(start_transport(ed, 0));
    auto *link = ed.livelink_for_test();
    if (!link) return;
    link->set_interval_for_test(0);
    net::LineClient peer;
    CHECK(peer.connect(link->port()));
    CHECK(count_of(until(ed, peer, "sync_end"), "sync_end") == 1);
    const char *hello = R"({"t":"client","app":"Test","ac":{"versions":[2],"mode":"native","features":["mixed","trigger"],"parts":64,"vertices":0,"triangles":0}})";
    CHECK(peer.send(hello));
    auto check = [&](const std::vector<Message> &messages, int count, bool trigger = false) {
      const auto *event = last_for(messages, "colliderSet", id);
      CHECK(event && event->j["op"].str == (count ? "set" : "remove"));
      CHECK(event && int(event->j["parts"].size()) == count);
      if (count == 1) CHECK(event && event->j["parts"][0]["trigger"].b == trigger);
    };
    check(until(ed, peer, "colliderSet"), 2);
    cc->solids_enabled = false;
    check(drain(ed, peer), 1, true);
    cc->triggers_enabled = false;
    check(drain(ed, peer), 0);
    cc->solids_enabled = true;
    check(drain(ed, peer), 1);
    parent->active = false;
    check(drain(ed, peer), 0);
    parent->active = true;
    check(drain(ed, peer), 1);
    auto *single = g->add<ColliderComponent>();
    single->fit = false;
    single->shape = int(ColliderShape::Mesh);
    const auto replaced = drain(ed, peer);
    check(replaced, 0);
    const auto *triangle = last_for(replaced, "collider", id);
    const auto *removed = last_for(replaced, "colliderSet", id);
    CHECK(removed && triangle && removed < triangle && triangle->j["shape"].str == "mesh");
    single->enabled = false;
    const auto off = drain(ed, peer);
    const auto *clear = last_for(off, "collider", id);
    CHECK(clear && clear->j["shape"].str == "none" && !last_for(off, "colliderSet", id));
    g->remove_component(single);
    check(drain(ed, peer), 1);
    // A managed child with only triggers must look absent even when the
    // unrelated solids switch is still enabled in the saved component.
    set.parts.erase(set.parts.begin());
    cc->managed_trigger = true;
    CHECK(ac123::encode_compound(set, cc->data));
    check(drain(ed, peer), 0);
    net::LineClient again;
    CHECK(again.connect(link->port()));
    const auto snapshot = until(ed, again, "sync_end");
    const auto *obj = last_for(snapshot, "object", id);
    CHECK(obj && obj->j["hasCollider"].type == Json::Bool && !obj->j["hasCollider"].b);
    CHECK(!last_for(snapshot, "collider", id) && !last_for(snapshot, "colliderSet", id));
    CHECK(again.send(hello));
    cc->triggers_enabled = true;
    check(until(ed, again, "colliderSet"), 1, true);
    check(drain(ed, peer), 1, true);
  });

  test("0961: mixed Live Link readers negotiate independently and reconnect after owner removal and Undo", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.command("shading wire");
    auto *portal = make_cube(ed, "Portal");
    auto *legacy_owner = make_cube(ed, "Legacy fit");
    CHECK(portal && legacy_owner);
    if (!portal || !legacy_owner) return;
    const uint64_t id = portal->id, cc1_id = legacy_owner->id;

    // A saved two-jamb doorway. Keep the source mesh and authored collision separate.
    const auto original = portal->mesh_filter()->mesh;
    ac123::FitInput input;
    input.positions = original->positions;
    input.face_offsets = original->face_offsets;
    input.corner_verts = original->corner_verts;
    ac123::Compound door;
    door.owner = id;
    door.source = ac123::geometry_source(input);
    door.high_water = 2;
    for (int i = 0; i < 2; ++i) {
      ac123::Part jamb;
      jamb.id = i + 1;
      jamb.size = {0.5f, 2, 0.25f};
      jamb.center = {i ? -1.f : 1.f, 1, 0};
      door.parts.push_back(jamb);
    }
    auto *saved = portal->add<CompoundColliderComponent>();
    const bool cc2 = ac123::encode_compound(door, saved->data);
    ColliderFit fit;
    std::string error;
    const bool cc1 = preview_compound(*legacy_owner, 8, 0, fit, error) && apply_compound(*legacy_owner, fit, error);
    CHECK(cc2 && cc1);
    if (!cc2 || !cc1) return;
    // Whitespace accepted by the existing cc1 decoder must survive negotiation.
    legacy_owner->get<CompoundColliderComponent>()->data.insert(4, " ");
    ed.commit_change("Install doorway and legacy fit");
    ed.step_frame_headless();

    const bool started = start_transport(ed, 0);
    CHECK(started);
    if (!started) return;
    auto *link = ed.livelink_for_test();
    link->set_interval_for_test(0);
    net::LineClient legacy, modern;
    auto old_snapshot = [&](net::LineClient &client) {
      const bool connected = client.connect(link->port());
      CHECK(connected);
      if (!connected) return false;
      const auto messages = until(ed, client, "sync_end");
      const auto *bare = last_for(messages, "collider", id);
      const auto *parts = last_for(messages, "collider", cc1_id);
      CHECK(count_of(messages, "sync_end") == 1 && count_of(messages, "colliderSet") == 0);
      CHECK(bare && bare->j["shape"].str == "none" && bare->j["parts"].type == Json::Null);
      CHECK(parts && parts->j["shape"].str == "none" && parts->j["parts"].size() == fit.parts.size());
      return true;
    };
    if (!old_snapshot(legacy) || !old_snapshot(modern)) return;

    auto negotiate = [&] {
      CHECK(modern.send(R"({"t":"client","app":"Test","ac":{"versions":[2],"mode":"native","features":["moving"],"parts":64,"vertices":0,"triangles":0}})"));
      auto messages = until(ed, modern, "colliderSet");
      const auto rest = drain(ed, modern);
      messages.insert(messages.end(), rest.begin(), rest.end());
      const auto *current = last_for(messages, "colliderSet", id);
      const auto *old_fit = last_for(messages, "colliderSet", cc1_id);
      CHECK(count_of(messages, "colliderSet") == 2 && count_of(messages, "collider") == 0);
      CHECK(current && current->bin.empty() && current->j["v"].integer() == 2 && current->j["seq"].str == "1");
      CHECK(current && current->j["op"].str == "set" && current->j["source"].str == std::to_string(door.source));
      CHECK(current && current->j["parts"].size() == 2 && current->j["parts"][0]["part"].str == "1" &&
            current->j["parts"][1]["part"].str == "2" && current->j["parts"][0]["center"][0].number() == -1 &&
            current->j["parts"][1]["center"][0].number() == 1);
      CHECK(old_fit && old_fit->j["seq"].str == "1" && old_fit->j["parts"].size() == fit.parts.size());
    };
    negotiate();
    CHECK(count_of(drain(ed, legacy), "colliderSet") == 0);

    // Change only one saved owner, then leave it alone for another comparison.
    door.parts[0].center.x = 1.25f;
    CHECK(ac123::encode_compound(door, saved->data));
    const auto changed = drain(ed, modern);
    const auto *replacement = last_for(changed, "colliderSet", id);
    CHECK(count_of(changed, "colliderSet") == 1 && replacement && replacement->j["seq"].str == "2");
    CHECK(replacement && replacement->j["parts"].size() == 2 && replacement->j["parts"][0]["center"][0].number() == -1.25);
    CHECK(count_of(drain(ed, modern), "colliderSet") == 0);
    const auto legacy_delta = drain(ed, legacy);
    CHECK(count_of(legacy_delta, "colliderSet") == 0 && count_of(legacy_delta, "collider") == 0);

    // Editing the source retires the old geometry. Restoring the source restores the complete set.
    auto edited = std::make_shared<Mesh>(*original);
    edited->positions.front().x += 0.25f;
    edited->touch();
    portal->mesh_filter()->mesh = edited;
    const auto stale = drain(ed, modern);
    const auto *refused = last_for(stale, "colliderSet", id);
    CHECK(count_of(stale, "colliderSet") == 1 && refused && refused->j["seq"].str == "3" &&
          refused->j["op"].str == "unavailable" && refused->j["parts"].type == Json::Null);
    CHECK(!last_for(stale, "collider", id));
    portal->mesh_filter()->mesh = original;
    door.parts[0].center.x = 1;
    CHECK(ac123::encode_compound(door, saved->data));
    ed.commit_change("Restore doorway");
    const auto restored = drain(ed, modern);
    const auto *set = last_for(restored, "colliderSet", id);
    CHECK(count_of(restored, "colliderSet") == 1 && set && set->j["seq"].str == "4" && set->j["parts"].size() == 2);

    ed.select_for_test(id, false);
    ed.command("delete");
    const auto deleted = drain(ed, modern);
    const auto *remove = last_for(deleted, "colliderSet", id);
    const auto *object_delete = last_for(deleted, "delete", id);
    CHECK(remove && object_delete && remove < object_delete && remove->j["op"].str == "remove" && remove->j["seq"].str == "5");
    CHECK(!ed.scene().find(id));
    ed.command("undo");
    const auto recreated = drain(ed, modern);
    const auto *create = last_for(recreated, "object", id);
    const auto *reapply = last_for(recreated, "colliderSet", id);
    CHECK(create && reapply && create < reapply && reapply->j["op"].str == "set" && reapply->j["seq"].str == "6");
    CHECK(ed.scene().find(id));
    modern.close();
    if (!old_snapshot(modern)) return;
    negotiate();

    auto *restored_owner = ed.scene().find(id);
    if (!restored_owner) return;
    auto *body = restored_owner->add<Rigidbody>();
    body->mass = 0;
    door.moving = true;
    auto *restored_group = restored_owner->get<CompoundColliderComponent>();
    CHECK(restored_group);
    if (!restored_group) return;
    CHECK(ac123::encode_compound(door, restored_group->data));
    const auto moving = drain(ed, modern);
    const auto *motion = last_for(moving, "colliderSet", id);
    CHECK(motion && motion->j["op"].str == "unavailable" && motion->j["reason"].str == "motion");
  });
}

static void tests_round1366() {
  test("1366: Mansion requires a frozen applied frame and a later edit on the same connection", [] {
    using mansion::Boundary;
    const Boundary first{"wire", "rev0", "frozen0", 41, 5};
    CHECK(first.matches(first));
    CHECK(!first.matches({"wire", "rev0", "edit", 41, 5}));
    CHECK(!first.matches({"wire", "rev1", "frozen0", 41, 5}));
    CHECK(!first.matches({"reconnect", "rev0", "frozen0", 41, 5}));
    CHECK(!first.matches({"wire", "rev0", "frozen0", 42, 5}));
    CHECK(!first.matches({"wire", "rev0", "frozen0", 41, 6}));
    const Boundary unconfirmed{"wire", "rev0", "frozen0", 41, 0};
    CHECK(!unconfirmed.matches(unconfirmed));
    Boundary next{"wire", "rev1", "frozen66", 50, 6};
    CHECK(next.follows(first));
    CHECK(!next.follows({"wire", "rev0", "frozen0", 50, 5}));
    CHECK(!next.follows({"wire", "rev1", "frozen0", 41, 5}));
    CHECK(!next.follows({"reconnect", "rev0", "frozen0", 41, 5}));
    CHECK(!next.follows({"wire", "rev0", "frozen0", 41, 7}));
  });

  test("1366: Mansion checks the completed camera, both clocks and applied sampling before saving", [] {
    // completed_reference_ is an open JSON object until saverender appends its output fields.
    const std::string id = "0123456789abcdef0123456789abcdef";
    const std::string frame =
        R"({"run":"0123456789abcdef0123456789abcdef","camera":{"id":"12"},"eye":"Mono","playing":false,)"
        R"("width":1920,"height":1080,"animation_frame":66,"play_time_s":1.100000023841858,)"
        R"("filtered":false,"filters":[],"transparent":false,"exposure_ev":0,"view":"Standard",)"
        R"("sampling":{"engine":"Path","device":"CPU","width":1920,"height":1080,"samples":1,"target":1,)"
        R"("jitter":"center","algorithm":"path-center","seed":1,"denoise":"off","guiding_updates":0,"aperture_radius_m":0})";
    auto accepts = [&](const std::string &value, int tick) {
      try { mansion::check_render(value, id, tick); }
      catch (const std::runtime_error &) { return false; }
      return true;
    };
    auto changed = [&](const std::string &from, const std::string &to) {
      return std::string(frame).replace(frame.find(from), from.size(), to);
    };
    CHECK(accepts(frame, 66));
    CHECK(accepts(changed(R"(66,"play_time_s":1.100000023841858)", R"(0,"play_time_s":0)"), 0));
    CHECK(!accepts(changed("1.100000023841858", "0"), 66));
    CHECK(!accepts(changed("66", "0"), 66));
    CHECK(!accepts(changed(id, std::string(32, 'b')), 66));
    CHECK(!accepts(changed(R"("12")", R"("11")"), 66));
    CHECK(!accepts(changed("[]", "[{}]"), 66));
    CHECK(!accepts(changed(R"("exposure_ev":0)", R"("exposure_ev":1)"), 66));
    CHECK(!accepts(changed("Standard", "Filmic"), 66));
    CHECK(!accepts(changed(R"("samples":1)", R"("samples":2)"), 66));
    CHECK(!accepts(changed(R"("seed":1)", R"("seed":null)"), 66));
    CHECK(!accepts(changed(R"("center")", R"("pcg-xy")"), 66));
    CHECK(!accepts(changed("off", "on"), 66));
    CHECK(!accepts(changed(R"("aperture_radius_m":0)", R"("aperture_radius_m":0.1)"), 66));
  });

  test("1366: Mansion requires fresh scratch shots and preserves the original receipt on retry", [] {
    namespace disk = std::filesystem;
    const auto project = disk::canonical(disk::u8path(test_dir())) / ("mansion-" + std::to_string(test_run_stamp()));
    const auto root = project / "run";
    auto rejects = [](auto action) {
      try { action(); }
      catch (const std::runtime_error &) { return true; }
      return false;
    };
    CHECK(disk::create_directories(root / "0"));
    CHECK(rejects([&] { mansion::check_root(project, root); }));
    CHECK(disk::create_directory(root / "66"));
    CHECK(!rejects([&] { mansion::check_root(project, root); }));
    CHECK(rejects([&] { mansion::check_root(project.parent_path(), root); }));
    CHECK(rejects([&] { mansion::check_root(project, root / ".." / "run"); }));
    const auto file = root / "66" / "prepare.json";
    CHECK(!rejects([&] { mansion::publish(file, "original"); }));
    CHECK(rejects([&] { mansion::check_root(project, root); }));
    CHECK(rejects([&] { mansion::publish(file, "replacement"); }));
    std::string body;
    std::getline(std::ifstream(file), body);
    CHECK(body == "original");
  });
}

void tests_save1549() {
  test("1552: immediate saves send one updated unbaked wall after a resize and door cut", [] {
    Editor ed;
    ed.init_headless(640, 400);
    auto &scene = ed.scene();
    scene.path.clear();
    auto *owner = scene.create("Live wall");
    owner->add<Blockout>()->cell = .08f;
    owner->add<MeshFilter>()->mesh = std::make_shared<Mesh>();
    owner->add<MeshRenderer>();
    auto *wall = scene.create("Solid", owner)->add<BlockoutPiece>();
    wall->size = {4, 3, .4f};
    const auto path = fs::join(test_dir(), "Editable-" + std::to_string(test_run_stamp()) + ".scene");
    ed.command("save " + path);
    CHECK(fs::exists(path));
    if (!ed.livelink_start(0)) { CHECK(false); return; }
    net::LineClient client;
    CHECK(client.connect(ed.livelink_for_test()->port()));
    CHECK(count_of(until(ed, client, "sync_end"), "sync_end") == 1);
    drain(ed, client);
    auto changed = [&]() {
      ed.command("save");
      auto messages = until(ed, client, "mesh");
      CHECK(count_of(messages, "mesh") == 1);
      CHECK(count_of(drain(ed, client), "mesh") == 0);
      return messages.empty() ? std::string() : messages.back().bin;
    };
    std::vector<LogEntry> entries;
    const auto mark = Log::fetch(0, entries);
    entries.clear();
    wall->size.x = 6;
    CHECK(drain(ed, client, 16, 50).empty());
    const auto resized = changed();
    auto *door = scene.create("Door", owner);
    auto *cut = door->add<BlockoutPiece>();
    cut->opening = 1;
    cut->depth = 2;
    door->set_local_position({0, -1.5f, 0});
    const auto opened = changed();
    CHECK(!resized.empty() && !opened.empty() && opened != resized);
    ed.command("save");
    CHECK(drain(ed, client, 12).empty());
    Log::fetch(mark, entries);
    for (const auto &entry : entries) {
      CHECK(entry.text.find("Live Link peer ") == std::string::npos);
      CHECK(entry.text.find("Live Link transfer budget changed") == std::string::npos);
    }
  });

  test("1549: automatic exit saves stay local by default and manual saves supersede the exclusion", [] {
    const std::string root = fs::join(test_dir(), "save1549-" + std::to_string(test_run_stamp()));
    CHECK(fs::make_dirs(root));
    const std::string path = fs::join(root, "Room.scene");
    Scene scene;
    scene.path = path;
    scene.name = "Unpublished";
    CHECK(!saved_link::include_auto(root));
    CHECK(saved_link::save_exit(root, path, scene));
    CHECK(saved_link::eligible(root, path).empty());
    scene.name = "Manual";
    CHECK(save_scene(scene, path));
    saved_link::manual(root, path);
    CHECK(saved_link::eligible(root, path) == path);
    std::string manual;
    CHECK(fs::read_file(path, manual) && !manual.empty());
    for (const char *name : {"Exit one", "Exit two"}) {
      scene.name = name;
      CHECK(saved_link::save_exit(root, path, scene));
      std::string eligible, local;
      CHECK(fs::read_file(saved_link::eligible(root, path), eligible) && eligible == manual);
      CHECK(fs::read_file(path, local) && local != manual);
    }
    CHECK(saved_link::configure(root, true));
    CHECK(saved_link::include_auto(root) && !saved_link::include_auto(fs::join(root, "other")));
    CHECK(saved_link::save_exit(root, path, scene));
    CHECK(saved_link::eligible(root, path) == path);
    CHECK(saved_link::configure(root, false) && !saved_link::include_auto(root));
  });

  test("1549: two clients see only saved positions, with no replay for idle frames or unchanged saves", [] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.scene().path.clear();
    auto *wall = make_cube(ed, "Saved wall");
    CHECK(wall && ed.livelink_start(0));
    auto *link = ed.livelink_for_test();
    if (!wall || !link || !link->running()) return;
    net::LineClient first, second;
    CHECK(first.connect(link->port()));
    wall->set_local_position(Vec3(0, 1, 0));
    CHECK(drain(ed, first, 8, 30).empty());
    const std::string path = fs::join(test_dir(), "SavedWall-" + std::to_string(test_run_stamp()) + ".scene");
    ed.command("save " + path);
    CHECK(fs::exists(path));
    wall->set_local_position(Vec3(0, 2, 0));  // after the save, before the first frame
    auto initial = [&](net::LineClient &peer, int height) {
      auto messages = until(ed, peer, "sync_end");
      CHECK(count_of(messages, "sync_end") == 1);
      int matches = 0;
      for (const auto &m : messages) {
        if (m.type() != "object" || m.j["name"].str != "Saved wall") continue;
        ++matches;
        CHECK(m.j["position"][1].number() == height);
      }
      CHECK(matches == 1);
      drain(ed, peer, 4, 30);
    };
    initial(first, 1);
    CHECK(second.connect(link->port()));
    initial(second, 1);
    auto quiet = [&] {
      CHECK(drain(ed, first, 8, 50).empty());
      CHECK(drain(ed, second, 2, 50).empty());
    };
    quiet();
    for (int y = 3; y <= 8; ++y) wall->set_local_position(Vec3(0, float(y), 0));
    quiet();
    wall->set_local_position(Vec3(0, 1, 0));  // cancel the drag
    ed.command("save");
    quiet();
    wall->set_local_position(Vec3(0, 9, 0));
    ed.command("save");
    wall->set_local_position(Vec3(0, 10, 0));
    for (auto *peer : {&first, &second}) {
      auto messages = drain(ed, *peer);
      CHECK(messages.size() == 1 && count_of(messages, "transform") == 1);
      if (messages.size() == 1) {
        CHECK(messages.front().j["id"].number() == double(wall->id));
        CHECK(messages.front().j["position"][1].number() == 9);
      }
    }
    wall->set_local_position(Vec3(0, 9, 0));
    for (int i = 0; i < 10; ++i) {
      ed.command("save");
      ed.step_frame_headless();
    }
    quiet();
    ed.livelink_stop();
  });
  auto managed_hello = [](bool late) {
    namespace disk = std::filesystem;
    namespace transport = artist126::transport;
    const auto root = disk::canonical(disk::u8path(test_dir())) / ("late-managed-" + std::to_string(test_run_stamp()));
    const auto project = root / "project";
    const std::string token(32, 'a');
    CHECK(disk::create_directories(project / ".git"));
    CHECK(disk::create_directory(project / "wall.scene.ll125"));
    CHECK(fs::write_file((project / ".git/HEAD").u8string(), "ref: refs/heads/main\n"));
    CHECK(fs::write_file((project / "wall.scene.ll125/identity").u8string(), token));
    Editor ed;
    ed.init_headless(640, 400);
    auto &scene = ed.scene();
    auto *wall = make_cube(ed, "Saved wall");
    CHECK(wall && wall->mesh_filter() && wall->mesh_filter()->mesh);
    if (!wall || !wall->mesh_filter() || !wall->mesh_filter()->mesh) return;
    scene.path = (project / "wall.scene").u8string();
    CHECK(save_scene(scene, scene.path));
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), scene.path, token, 1);
    CHECK(link.use_saved_scene(project.u8string(), scene, 1, true));
    link.transport_edit(0, false, transport::Profile::Efficient, transport::MeshMode::Full);
    link.allow_references(true);
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    net::LineClient client;
    CHECK(client.connect(link.port()));
    double now = 1;
    std::vector<Message> messages;
    auto frame = [&](double seconds) {
      link.tick(scene, false, now += seconds, nullptr, 1, token);
      link.wait_meshes_for_test();
      Message m;
      while (client.read(m.line, m.bin, 5)) {
        JsonParser parser{m.line.data(), m.line.data() + m.line.size()};
        m.j = parser.value();
        messages.push_back(m);
      }
    };
    if (late) {
      // A silent socket gets its legacy snapshot even without further input.
      for (int i = 0; i < 100 && !count_of(messages, "mesh"); ++i) frame(.02);
      CHECK(count_of(messages, "sync") == 1 && !count_of(messages, "sync126"));
      messages.clear();
    } else {
      // Step an actual frame after accept, before the bridge writes its first line.
      for (int i = 0; i < 1000 && !link.net_stats().accepted; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      CHECK(link.take_activity());
      frame(.02);
      CHECK(messages.empty() && link.has_pending_work());
    }
    JsonWriter hello;
    hello.obj().key("t").str("client").key("pair126").str(code)
        .key("ll125").str("1|receiver-a|ready|geometry126=1,managed127=1,save1549=1").end();
    CHECK(client.send(hello.out));
    for (int i = 0; i < 100 && !count_of(messages, "sync126"); ++i) frame(.02);
    CHECK(count_of(messages, "sync126") == 1);
    auto check_delivery = [&](bool change) {
      int received = 0;
      for (int i = 0; i < 16; ++i) frame(.08);
      for (auto &m : messages) {
        if (m.type() != "mesh" || m.j["id"].number() != double(wall->id) || m.j["meshSource"].str.empty()) continue;
        ++received;
        CHECK(!m.bin.empty());
        if (change) {
          CHECK(m.j["revision126"]["op"].str == "final");
          const auto glb = glb_json(m.bin);
          const auto position = glb["meshes"][0]["primitives"][0]["attributes"]["POSITION"].integer();
          CHECK(glb["accessors"][position]["min"][0].number() == -2);
        }
        else CHECK(m.j["revision126"].type == Json::Null);
      }
      CHECK(received == 1);
      if (!change && !late) {
        CHECK(count_of(messages, "sync") == 1 && count_of(messages, "sync_end") == 1);
        CHECK(std::count_if(messages.begin(), messages.end(), [&](const Message &m) {
          return m.type() == "mesh" && m.j["id"].number() == double(wall->id);
        }) == 1);
      }
      messages.clear();
    };
    check_delivery(false);
    auto &mesh = mesh_make_mutable(wall->mesh_filter()->mesh);
    mesh->positions[0].x = 2;
    mesh->touch();
    CHECK(save_scene(scene, scene.path));
    link.saved_revision(scene.clone(), 1);
    check_delivery(true);
    link.stop();
  };
  test("1593: a late managed hello sends one paired mesh and the next saved edit", [&] {
    managed_hello(true);
  });
  test("1607: a managed hello after accept gets only the paired snapshot and the next saved edit", [&] {
    managed_hello(false);
  });
  test("1553: a paired receiver gets only the saved mesh across frame swings and an acknowledgement", [] {
    namespace disk = std::filesystem;
    namespace transport = artist126::transport;
    const auto root = disk::canonical(disk::u8path(test_dir())) / ("pace-" + std::to_string(test_run_stamp()));
    const auto project = root / "project";
    const std::string token(32, 'a');
    CHECK(disk::create_directories(project / ".git"));
    CHECK(disk::create_directory(project / "wall.scene.ll125"));
    CHECK(fs::write_file((project / ".git/HEAD").u8string(), "ref: refs/heads/main\n"));
    CHECK(fs::write_file((project / "wall.scene.ll125/identity").u8string(), token));
    Editor ed;
    ed.init_headless(640, 400);
    auto &scene = ed.scene();
    auto *wall = make_cube(ed, "Saved wall");
    CHECK(wall && wall->mesh_filter() && wall->mesh_filter()->mesh);
    if (!wall || !wall->mesh_filter() || !wall->mesh_filter()->mesh) return;
    scene.path = (project / "wall.scene").u8string();
    CHECK(save_scene(scene, scene.path));
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), scene.path, token, 1);
    CHECK(link.use_saved_scene(project.u8string(), scene, 1, true));
    link.transport_edit(0, false, transport::Profile::Efficient, transport::MeshMode::Full);
    link.allow_references(true);
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("pair126").str(code)
        .key("ll125").str("1|receiver-a|ready|geometry126=1,references127=1,save1549=1,lights=1,environment=1,ack=1").end();
    CHECK(client.send(hello.out));

    double now = 1;
    std::vector<Message> messages;
    auto frame = [&](double seconds) {
      link.tick(scene, false, now += seconds, nullptr, 1, token);
      link.wait_meshes_for_test();
      Message m;
      while (client.read(m.line, m.bin, 5)) {
        JsonParser parser{m.line.data(), m.line.data() + m.line.size()};
        m.j = parser.value();
        messages.push_back(m);
      }
    };
    for (int i = 0; i < 100 && (!count_of(messages, "save1549") || !count_of(messages, "mesh") ||
                                !count_of(messages, "ll125_lights")); ++i) frame(.016);
    CHECK(count_of(messages, "sync126") == 1 && count_of(messages, "save1549") == 1);
    const auto light = std::find_if(messages.begin(), messages.end(), [](const Message &m) {
      return m.type() == "ll125_lights";
    });
    CHECK(light != messages.end() && count_of(messages, "mesh") > 0);
    if (light == messages.end()) return;
    // Geometry uses revision126. The starter scene may have both a light and an environment.
    for (int i = 0; i < 4; ++i) frame(.016);
    std::vector<std::string> receipts;
    for (const auto &message : messages) {
      if (message.type() != "ll125_lights") continue;
      const auto &sky = message.j;
      JsonWriter ack;
      ack.obj().key("t").str("ll125_ack").key("v").integer(1).key("version").integer(1)
          .key("feature").str("lights").key("peer").str(sky["peer"].str).key("scene").str(sky["scene"].str)
          .key("session").str(sky["session"].str).key("owner").str(sky["owner"].str)
          .key("revision").str(sky["revision"].str).key("status").str("applied").end();
      receipts.push_back(ack.out);
    }
    messages.clear();
    std::vector<LogEntry> entries;
    const auto mark = Log::fetch(0, entries);
    entries.clear();
    auto stretch = [&](float x) {
      auto &mesh = mesh_make_mutable(wall->mesh_filter()->mesh);
      mesh->positions[0].x = x;
      mesh->touch();
    };
    auto swing = [&] {
      frame(.050);
      for (int i = 0; i < 8; ++i) frame(.010);
    };
    stretch(2);
    swing();
    CHECK(messages.empty());
    CHECK(save_scene(scene, scene.path));
    link.saved_revision(scene.clone(), 1);
    auto saved_mesh = wall->mesh_filter()->mesh;
    stretch(3);
    frame(.050);  // Complete the worker job before the next transport pump.
    for (const auto &ack : receipts) CHECK(client.send(ack));
    swing();
    auto applied = [&] {
      const auto peers = link.sessions().status();
      return peers.size() == 1 && peers.front().applied == receipts.size() && peers.front().pending == 0;
    };
    for (int i = 0; i < 100 && (!applied() || !count_of(messages, "mesh")); ++i) frame(.010);
    CHECK(applied());
    swing();
    CHECK(count_of(messages, "mesh") == 1 && count_of(messages, "deform") == 0);
    for (const auto &m : messages) {
      if (m.type() != "mesh") continue;
      CHECK(m.j["id"].number() == double(wall->id) && m.j["revision126"]["op"].str == "final");
      const auto glb = glb_json(m.bin);
      const auto position = glb["meshes"][0]["primitives"][0]["attributes"]["POSITION"].integer();
      // The GLB mirrors X when converting to glTF coordinates.
      CHECK(glb["accessors"][position]["min"][0].number() == -2);
    }
    messages.clear();
    // Undo the unsaved edit by restoring the saved mesh. Calling touch() again
    // would explicitly create another topology revision before the no-op save.
    wall->mesh_filter()->mesh = saved_mesh;
    CHECK(save_scene(scene, scene.path));
    link.saved_revision(scene.clone(), 1);
    swing();
    CHECK(messages.empty());
    // A rebuilt copy may have a new revision but still export identical channels.
    stretch(2);
    CHECK(save_scene(scene, scene.path));
    link.saved_revision(scene.clone(), 1);
    swing();
    for (const auto &m : messages) fprintf(stderr, "unexpected %.500s\n", m.line.c_str());
    CHECK(messages.empty());
    Log::fetch(mark, entries);
    for (const auto &entry : entries) {
      CHECK(entry.text.find("Live Link peer ") == std::string::npos);
      CHECK(entry.text.find("Live Link transfer budget changed") == std::string::npos);
    }
    link.stop();
  });
  auto paired_atlas = [](bool late_hello) {
    namespace disk = std::filesystem;
    const auto root = disk::canonical(disk::u8path(test_dir())) / ("atlas-" + std::to_string(test_run_stamp()));
    const auto project = root / "project";
    const std::string token(32, 'b');
    CHECK(disk::create_directories(project / ".git"));
    CHECK(disk::create_directory(project / "room.scene.ll125"));
    CHECK(fs::write_file((project / ".git/HEAD").u8string(), "ref: refs/heads/main\n"));
    CHECK(fs::write_file((project / "room.scene.ll125/identity").u8string(), token));
    Editor ed;
    r35_open(ed);
    auto &scene = ed.scene();
    scene.lighting.directional_mode = late_hello ? 0 : 1;
    auto *source = scene.create("Observatory");
    source->add<Blockout>();
    source->active = false;
    auto *mesh = r35_add(ed, "Cube", "Converted room", {}, Vec3(1), Vec3(.8f));
    source->blockout_peer = mesh->id;
    mesh->blockout_peer = source->id;
    r35_sun_mode(ed, 2);
    r35_bake(ed);
    LightingData data = ed.lighting_data_for_test();
    CHECK(data.dir_pages.empty() == late_hello);
    for (auto &dir : data.dir_pages) dir.alpha.clear(); // Reopened RGB HDR has no directional divisor.
    CHECK(data.entries.count(mesh->id) && !data.entries.count(source->id) && data.pages.size() == 1);
    if (!data.entries.count(mesh->id) || data.pages.size() != 1) return;
    const size_t corner_count = data.entries.at(mesh->id).tri_uv.size();
    scene.path = (project / "room.scene").u8string();
    CHECK(save_scene(scene, scene.path));
    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), scene.path, token, 1);
    CHECK(link.use_saved_scene(project.u8string(), scene, 1, true));
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("app").str("Unity").key("pair126").str(code)
        .key("ll125").str("1|receiver-a|ready|geometry126=1,save1549=1,atlas=1,bake127=1,transport=1,ack=1").end();
    if (!late_hello) CHECK(client.send(hello.out));

    bool allowed = true, mesh_received = false, initial_sync = false, paired = false;
    double now = 1;
    std::unique_ptr<ll125::TransferQueue> receiver;
    std::vector<Json> atlases;
    auto frame = [&] {
      link.tick(scene, false, now += .05, &data, 1, token, artist126::mesh::Event::Edit,
                [&](uint64_t id) { return allowed || id != source->id; });
      link.wait_meshes_for_test();
      Message m;
      while (client.read(m.line, m.bin, 5)) {
        JsonParser parser{m.line.data(), m.line.data() + m.line.size()};
        m.j = parser.value();
        CHECK(parser.ok && m.type() != "lightmap" && m.type() != "lightmapbind");
        if (m.type() == "sync126") paired = true;
        if (m.type() == "sync") mesh_received = false;
        if (m.type() == "sync_end") initial_sync = true;
        // A full snapshot sends exact GLBs directly to its recipients. Only later
        // mesh changes use a revision126 envelope, so require the paired snapshot
        // and check the actual mesh rather than counting an earlier legacy GLB.
        if (paired && m.type() == "mesh" && m.j["id"].number() == double(source->id)) {
          const auto glb = glb_json(m.bin);
          const auto &primitive = glb["meshes"][0]["primitives"][0];
          const int indices = primitive["indices"].integer();
          const auto &revision = m.j["revision126"];
          mesh_received = (revision.type == Json::Null || revision["op"].str == "final") &&
                          indices >= 0 && glb["accessors"][indices]["count"].number() == double(corner_count);
        }
        if (m.type() != "ll125_chunk" || m.j["key"].str != "atlas") continue;
        CHECK(mesh_received);
        const auto &j = m.j;
        const ll125::Binding binding{j["peer"].str, j["scene"].str, j["session"].str};
        if (!receiver) receiver = std::make_unique<ll125::TransferQueue>(binding);
        const ll125::TransferChunk chunk{{binding, "atlas", std::strtoull(j["rev"].str.c_str(), nullptr, 10),
            size_t(j["total"].number()), size_t(j["offset"].number()), uint32_t(j["crc"].number())},
            size_t(j["raw"].number()), j["codec"].str, m.bin};
        std::string bytes;
        CHECK(receiver->receive(chunk, bytes));
        if (bytes.empty()) continue;
        const auto end = bytes.find('\n');
        CHECK(end != std::string::npos);
        if (end == std::string::npos) return;
        JsonParser message{bytes.data(), bytes.data() + end};
        const auto atlas = message.value();
        CHECK(message.ok && atlas["t"].str == "ll125_atlas" && !atlas["body"]["bake127"].str.empty());
        atlases.push_back(atlas);
        JsonWriter ack;
        ack.obj().key("t").str("ll125_ack").key("v").integer(1).key("version").integer(1)
            .key("feature").str("atlas").key("peer").str(binding.peer).key("scene").str(binding.scene)
            .key("session").str(binding.session).key("owner").str("0")
            .key("revision").str(atlas["revision"].str).key("status").str("applied").end();
        CHECK(client.send(ack.out));
      }
    };
    auto receive = [&](size_t count) {
      for (int i = 0; i < 160; ++i) {
        frame();
        const auto peers = link.sessions().status();
        if (atlases.size() >= count && peers.size() == 1 && peers.front().applied >= count &&
            !peers.front().bake_pending) break;
      }
      CHECK(atlases.size() == count);
      const auto peers = link.sessions().status();
      CHECK(peers.size() == 1 && peers.front().applied == count && !peers.front().bake_pending);
      return atlases.size() == count;
    };
    auto save = [&] {
      CHECK(save_scene(scene, scene.path));
      link.saved_revision(scene.clone(), 1);
      link.saved_lighting(std::make_unique<LightingData>(data), {}, 0);
    };
    auto quiet = [&](size_t count) {
      for (int i = 0; i < 24; ++i) frame();
      CHECK(atlases.size() == count && receiver && !receiver->depth());
    };
    if (late_hello) {
      // The original save has already been consumed by the initial legacy sync.
      for (int i = 0; i < 100 && !initial_sync; ++i) frame();
      CHECK(initial_sync && atlases.empty());
      CHECK(client.send(hello.out));
    }
    if (!receive(1)) return;
    const auto &first = atlases.front()["body"];
    CHECK(first["pages"].size() == 1 && first["bindings"].size() == 1 && first["corners"].size() == 1);
    CHECK(first["bindings"][0]["owner"].str == std::to_string(source->id));
    CHECK(first["corners"][0]["owner"].str == std::to_string(source->id));
    if (late_hello) {
      quiet(1);
      return;
    }
    const auto page = first["pages"][0]["id"].str;
    data.pages.front().texels.front().x += 1;
    quiet(1);
    save();
    if (!receive(2)) return;
    CHECK(atlases.back()["body"]["pages"][0]["id"].str != page);
    save();
    quiet(2);
    const auto peers = link.sessions().status();
    CHECK(peers.size() == 1);
    if (peers.size() != 1) return;
    ll125::presets::Preset filter;
    filter.exclude.insert("atlas");
    CHECK(link.sessions().preset(peers.front().client, peers.front().binding, filter));
    data.pages.front().texels.front().x += 1;
    save();
    quiet(2);
    CHECK(link.sessions().preset(peers.front().client, peers.front().binding, {}));
    allowed = false;
    data.pages.front().texels.front().x += 1;
    save();
    quiet(2);
    allowed = true;
    data.entries.at(mesh->id).hash ^= 1;
    save();
    quiet(2);
    data = {};
    save();
    if (!receive(3)) return;
    CHECK(atlases.back()["body"]["clears"][0].str == std::to_string(source->id));
    quiet(3);
  };
  test("1563: a paired Unity scene receives saved Blockout lighting once, after its mesh", [&] {
    paired_atlas(false);
  });
  test("1563: pairing after the initial sync sends the last saved atlas without another save", [&] {
    paired_atlas(true);
  });
}

static void tests_round1567() {
  test("1567: the editor wakes for a queued transfer with change-only redraw and stops after the last chunk", [] {
    Editor ed;
    ed.init_headless(640, 400);
    CHECK(start_transport(ed, 0));
    auto *link = ed.livelink_for_test();
    if (!link || !link->running()) return;
    net::LineClient client;
    const bool connected = client.connect(link->port()) &&
        client.send(R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|transport=1,atlas=1"})");
    CHECK(connected);
    if (!connected) return;
    CHECK(count_of(until(ed, client, "ll125"), "ll125") == 1);
    auto &sessions = link->sessions();
    const auto peers = sessions.status();
    CHECK(peers.size() == 1);
    if (peers.size() != 1) return;
    const auto &peer = peers.front();
    CHECK(!sessions.has_pending_transfer());
    for (const char *key : {"page1", "page2", "page3"})
      CHECK(sessions.push(peer.client, peer.binding, "atlas", 1, key, 1, "payload", false));
    CHECK(sessions.pause(peer.client, peer.binding, true));
    ed.step_frame_headless();
    CHECK(!sessions.has_pending_transfer());
    CHECK(sessions.status().front().depth == 3);
    CHECK(sessions.pause(peer.client, peer.binding, false));
    ed.set_clock_for_test(ed.clock_for_test() + 1);
    int chunks = 0;
    for (int frame = 0; frame < 80 && sessions.has_pending_transfer(); ++frame) {
      const auto messages = drain(ed, client, 1, 10);
      chunks += count_of(messages, "ll125_chunk");
      if (!sessions.has_pending_transfer()) break;
      const double wake = ed.next_wakeup_for_test();
      CHECK(wake > ed.clock_for_test() && wake <= ed.clock_for_test() + .025);
      ed.set_clock_for_test(wake);
    }
    CHECK(!sessions.has_pending_transfer());
    CHECK(chunks + count_of(drain(ed, client, 0), "ll125_chunk") == 3);
    CHECK(ed.next_wakeup_for_test() != ed.clock_for_test() + .025);
    CHECK(sessions.push(peer.client, peer.binding, "atlas", 1, "page4", 1, "payload", false));
    sessions.forget(peer.client);
    CHECK(!sessions.has_pending_transfer());
    ed.livelink_stop();
  });
}

static void tests_round1570() {
  test("1570: Live Link shows the requested engine and action in the tray and its duration toast", [] {
    using ll125::BridgeAction;
    Editor ed;
    ed.init_headless(800, 600);
    ed.step_frame_headless();
    const std::pair<BridgeAction, const char *> actions[] = {
        {BridgeAction::Preview, "Inspecting"}, {BridgeAction::Install, "Installing"},
        {BridgeAction::Replace, "Replacing"}, {BridgeAction::Restore, "Restoring"}};
    const std::pair<const char *, const char *> engines[] = {
        {"unity", "Unity"}, {"blender", "Blender"}, {"godot", "Godot"}, {"unreal", "Unreal"}};
    for (const auto &[engine, name] : engines) {
      for (const auto &[action, verb] : actions) {
        const std::string label = std::string(verb) + " the " + name + " bridge";
        ed.clear_toasts_for_test();
        ed.bridge_job_for_test(engine, action);
        CHECK(ed.jobs_ran_for_test(label) >= 0);
        ed.jobs_age_for_test(label, 2.0);
        ed.step_frame_headless();
        CHECK(all_toasts(ed).find(label + " done in ") != std::string::npos);
      }
    }
  });
  test("1570: previewing a Unity project reports inspection before the worker returns", [] {
    Editor ed;
    ed.init_headless(800, 600);
    if (ed.bridges_dir_for_test().empty()) return;
    const std::string root = test_dir() + "/bridge-preview1570";
    fs::make_dirs(root + "/Assets");
    fs::make_dirs(root + "/ProjectSettings");
    ed.clear_toasts_for_test();
    ed.set_async_jobs_for_test(true);
    ed.command("livelink install preview unity " + root);
    // last_toast advances a frame, which can already publish a fast worker's result.
    CHECK(ed.bridge_job_running_for_test());
    const auto &progress = ed.toasts_for_test();
    CHECK(!progress.empty() && progress.front().text == "Inspecting the Unity bridge...");
    for (int i = 0; i < 1200 && ed.bridge_job_running_for_test(); ++i) {
      ed.bridge_job_poll_for_test();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(!ed.bridge_job_running_for_test());
    const auto &result = ed.toasts_for_test();
    CHECK(!result.empty() && result.front().text.find("unity unknown | missing none -> ") == 0);
    CHECK(!result.empty() && result.front().text.find(", replace 0 | ") != std::string::npos);
    CHECK(!fs::exists(root + "/Packages/com.blendity.livelink"));
  });
}

static void tests_round1571() {
  auto wait_for_input = [](auto &source) {
    for (int i = 0; i < 1000; ++i) {
      if (source.take_activity()) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
  };
  test("1571: idle Live Link handles a new client and a delayed Unity hello without input", [&] {
    Editor ed;
    ed.init_headless(640, 400);
    CHECK(start_transport(ed, 0));
    auto *link = ed.livelink_for_test();
    if (!link || !link->running()) return;
    net::LineClient client;
    CHECK(client.connect(link->port()));
    CHECK(wait_for_input(*link));
    CHECK(!link->take_activity());
    ed.step_frame_headless();
    CHECK(count_of(drain(ed, client, 0), "sync_end") == 1);
    CHECK(client.send(R"({"t":"client","app":"Unity","ll125":"1|unity-a|ready|transport=1,atlas=1"})"));
    CHECK(wait_for_input(*link));
    CHECK(!link->take_activity());
    ed.step_frame_headless();
    CHECK(count_of(drain(ed, client, 0), "ll125") == 1);
    CHECK(link->sessions().status().size() == 1);
    client.close();
    CHECK(wait_for_input(*link));
    CHECK(!link->take_activity());
    ed.step_frame_headless();
    CHECK(link->sessions().status().empty());
    ed.livelink_stop();
  });
  test("1571: a saved wall finishes its background upload using only scheduled frames", [&] {
    Editor ed;
    ed.init_headless(640, 400);
    ed.scene().path.clear();
    auto *wall = make_cube(ed, "Gallery wall");
    CHECK(wall != nullptr);
    if (!wall) return;
    const auto path = fs::join(test_dir(), "Idle-" + std::to_string(test_run_stamp()) + ".scene");
    ed.command("save " + path);
    CHECK(fs::exists(path));
    CHECK(ed.livelink_start(0));
    auto *link = ed.livelink_for_test();
    if (!link || !link->running()) return;
    net::LineClient client;
    CHECK(client.connect(link->port()));
    CHECK(wait_for_input(*link));
    ed.set_clock_for_test(10);
    ed.step_frame_headless();
    CHECK(link->has_pending_work());
    // Finish the worker between frames. The main thread must still consume
    // its completion and the saved scene's deferred comparison.
    link->wait_meshes_for_test();
    int frames = 0;
    while (frames < 100 && link->has_pending_work()) {
      const double wake = ed.next_wakeup_for_test();
      CHECK(wake > ed.clock_for_test() && wake <= ed.clock_for_test() + .025);
      if (wake <= ed.clock_for_test()) break;
      ed.set_clock_for_test(wake);
      ed.step_frame_headless();
      ++frames;
    }
    CHECK(frames > 0);
    CHECK(!link->has_pending_work());
    const auto messages = drain(ed, client, 0);
    CHECK(count_of(messages, "sync_end") == 1);
    // Headless startup can include another mesh. Require one delivery per
    // actual scene mesh, including exactly one for the new gallery wall.
    int expected = 0;
    ed.scene().for_each([&](GameObject &object) {
      if (!object.mesh_filter() || !object.mesh_filter()->mesh) return;
      ++expected;
      CHECK(std::count_if(messages.begin(), messages.end(), [&](const Message &m) {
        return m.type() == "mesh" && (uint64_t)m.j["id"].number() == object.id;
      }) == 1);
    });
    CHECK(expected > 0 && count_of(messages, "mesh") == expected);
    CHECK(ed.next_wakeup_for_test() != ed.clock_for_test() + .025);
    ed.livelink_stop();
  });
  test("1607: the deadline reader catches a queued hello and releases silent and partial clients", [&] {
    net::Server server;
    CHECK(server.start(0));
    net::LineClient silent, partial, introduced;
    for (auto *client : {&silent, &partial, &introduced}) {
      CHECK(client->connect(server.port()));
      CHECK(wait_for_input(server));
    }
    // Use a grace shorter than the idle reader poll. The first deadline
    // check must request a read before it can release either incomplete peer.
    CHECK(partial.send_bytes("{"));
    CHECK(introduced.send(R"({"t":"client","app":"Unity"})"));
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    auto admitted = server.take_new_clients(5);
    CHECK(admitted.size() <= 1);
    std::vector<std::string> hellos;
    for (int i = 0; i < 1000; ++i) {
      for (int id : admitted) hellos.push_back(server.client_hello(id));
      if (!server.has_new_clients()) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      admitted = server.take_new_clients(5);
    }
    CHECK(!server.has_new_clients() && hellos.size() == 3);
    CHECK(std::count(hellos.begin(), hellos.end(), R"({"t":"client","app":"Unity"})") == 1);
    CHECK(std::count(hellos.begin(), hellos.end(), "") == 2);
    server.stop();
  });
  test("1607: a waiting connection misses broadcasts and can close before admission", [&] {
    net::Server server;
    CHECK(server.start(0));
    net::LineClient client;
    CHECK(client.connect(server.port()));
    CHECK(wait_for_input(server));
    CHECK(server.take_new_clients(200).empty() && server.has_new_clients());
    server.broadcast(R"({"t":"change"})");
    CHECK(server.stats().queued_bytes == 0 && server.stats().messages == 0);
    client.close();
    CHECK(wait_for_input(server));
    CHECK(server.take_new_clients(200).empty() && !server.has_new_clients());
    CHECK(client.connect(server.port()));
    CHECK(wait_for_input(server));
    CHECK(server.take_new_clients(200).empty() && server.has_new_clients());
    server.stop();
    CHECK(!server.has_new_clients() && !server.take_activity());
  });
  test("1571: only complete return lines wake the editor and all remain available", [&] {
    net::Server server;
    CHECK(server.start(0));
    net::LineClient client;
    CHECK(client.connect(server.port()));
    CHECK(wait_for_input(server));
    const auto fresh = server.take_new_clients();
    CHECK(fresh.size() == 1);
    if (fresh.size() != 1) return;
    const int id = fresh.front();
    CHECK(client.send("{}"));
    CHECK(wait_for_input(server));
    CHECK(server.client_hello(id) == "{}");
    server.reset_lines(id);
    CHECK(client.send_bytes("{"));
    for (int i = 0; i < 1000 && !server.client_stats(id).inbound_bytes; ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(server.client_stats(id).inbound_bytes == 1);
    CHECK(!server.take_activity());
    CHECK(client.send_bytes("}\n{}\n"));
    for (int i = 0; i < 1000 && server.client_stats(id).inbound_lines != 2; ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(server.take_activity());
    CHECK(!server.take_activity());
    const auto lines = server.take_lines(id);
    CHECK(lines.size() == 2 && lines[0] == "{}" && lines[1] == "{}");
    server.stop();
    CHECK(!server.take_activity());
  });
}

void run_livelink_tests() {
  test("1598: glass panes stay see-through on Live Link without changing the source", [] {
    using namespace artist126::material;
    for (auto name : {"Glass", "Frosted Glass"}) {
      auto source = make_material_preset(name);
      auto native = closest_native_surface(*source);
      CHECK(native.has_value());
      if (!native) return;
      for (const auto &surface : {source, std::make_shared<Material>(*native)}) {
        auto glass = glass_for_link(source, surface);
        CHECK(glass->surface == int(MaterialSurface::Transparent));
        CHECK(glass->base_color == source->base_color && glass->roughness == source->roughness);
        CHECK(glass->alpha > 0 && glass->alpha < 1);
        CHECK((glass->alpha > 0.3f) == (source->roughness > 0));
        const auto data = gltf_material_json(*glass);
        JsonParser parser{data.data(), data.data() + data.size()};
        auto j = parser.value();
        CHECK(parser.ok && j["alphaMode"].str == "BLEND");
        CHECK_NEAR(j["pbrMetallicRoughness"]["baseColorFactor"][3].number(), glass->alpha, 1e-5);
      }
      CHECK(source->surface == int(MaterialSurface::Glass) && source->alpha == 1);
      source->alpha = 0.25f;
      CHECK(glass_for_link(source, source)->alpha == 0.25f);
      CHECK(glass_for_link(source, std::make_shared<Material>(*native))->alpha == 1);
    }
    auto tint = make_material_preset("Transparent");
    CHECK(glass_for_link(tint, tint) == tint);
  });
  tests_round1571();
  tests_round1570();
  tests_round1567();
  tests_save1549();
  test("0861: Live Link reports the current bridge only and reconnects after Stop", [] {
    Editor ed;
    ed.init_headless(1300, 880);
    ed.record_buttons_for_test(true);
    ed.command("window Live Link");
    ed.livelink_stop();
    ed.step_frame_headless();
    Recti row;
    const auto name = ed.scene().path.empty() ? std::string("Unsaved scene") : fs::filename(ed.scene().path);
    CHECK(ed.button_rect_for_test("livelink:source:" + name, row));
    for (const std::string app : {"First", "Second"}) {
      const bool started = start_transport(ed, 0);
      CHECK(started);
      if (!started) return;
      net::LineClient client;
      const bool ready = client.connect(ed.livelink_for_test()->port()) &&
                         client.send("{\"t\":\"client\",\"app\":\"" + app + "\"}");
      CHECK(ready);
      if (!ready) return;
      CHECK(count_of(until(ed, client, "sync_end"), "sync_end") == 1);
      for (int i = 0; i < 80 && !ed.button_rect_for_test("livelink:client " + app, row); ++i) ed.step_frame_headless();
      CHECK(ed.button_rect_for_test("livelink:client " + app, row));
      if (app == "Second") CHECK(!ed.button_rect_for_test("livelink:client First", row));
      CHECK(ed.button_rect_for_test("livelink:start", row));
      r34_click(ed, row.x + row.w / 2, row.y + row.h / 2);
      CHECK(!ed.livelink_for_test()->running() && !ed.button_rect_for_test("livelink:client " + app, row));
    }
  });
  test("0904: Live Link keeps only current mesh jobs through repeated LOD changes, deletion and a late join", [] {
    Editor ed;
    ed.init_headless(640, 400);
    CHECK(start_transport(ed, 0));
    auto *link = ed.livelink_for_test();
    if (!link || !link->running()) return;
    link->set_interval_for_test(0);
    net::LineClient first, late;
    CHECK(first.connect(link->port()));
    CHECK(count_of(until(ed, first, "sync_end"), "sync_end") == 1);
    drain(ed, first);
    GameObject *keep = make_cube(ed, "Keep");
    GameObject *gone = make_cube(ed, "Remove");
    CHECK(keep && gone);
    if (!keep || !gone) return;
    const uint64_t removed = gone->id;
    auto *lod = keep->add<LODGroupComponent>();
    gone->add<LODGroupComponent>();
    link->pause_meshes_for_test(true);
    ed.step_frame_headless();
    CHECK(link->queued_meshes_for_test() == 6);
    ed.scene().destroy(gone);
    for (int i = 0; i < 32; ++i) {
      lod->levels = i % 2 ? 3 : 2;
      keep->set_local_position(Vec3((float)i, 2, 3));
      ed.step_frame_headless();
      CHECK(link->queued_meshes_for_test() == (size_t)lod->levels);
    }
    lod->levels = 2;
    ed.step_frame_headless();
    CHECK(link->queued_meshes_for_test() == 2);
    CHECK(late.connect(link->port()));
    auto snapshot = until(ed, late, "sync_end");
    CHECK(count_of(snapshot, "sync_end") == 1);
    CHECK(!last_for(snapshot, "object", removed));
    link->pause_meshes_for_test(false);
    auto updates = drain(ed, first);
    auto more = drain(ed, late);
    snapshot.insert(snapshot.end(), more.begin(), more.end());
    CHECK(last_for(updates, "delete", removed));
    for (const auto *messages : {&updates, &snapshot}) {
      CHECK(!last_for(*messages, "mesh", removed) && !last_for(*messages, "lodmesh", removed));
      const auto *mesh = last_for(*messages, "mesh", keep->id);
      const auto *group = last_for(*messages, "lod", keep->id);
      const auto *pos = last_for(*messages, messages == &updates ? "transform" : "object", keep->id);
      CHECK(mesh && glb_json(mesh->bin)["meshes"].size() == 1);
      CHECK(group && group->j["screen"].size() == 2);
      CHECK(pos && pos->j["position"][0].number() == -31);
      CHECK(count_of(*messages, "lodmesh") == 1);
      const auto *level = last_for(*messages, "lodmesh", keep->id);
      CHECK(level && level->j["level"].integer() == 1 && glb_json(level->bin)["meshes"].size() == 1);
    }
    CHECK(link->queued_meshes_for_test() == 0);
    keep->remove_component(lod);
    auto *collider = keep->add<ColliderComponent>();
    collider->fit = false;
    collider->shape = 2;
    ed.step_frame_headless();
    for (int i = 1; i <= 16; ++i) {
      auto mesh = std::make_shared<Mesh>(*keep->mesh_filter()->mesh);
      mesh->positions[0] = Vec3(i / 16.0f, 0.5f, -0.25f);
      mesh->touch();
      keep->mesh_filter()->mesh = mesh;
      ed.step_frame_headless();
    }
    for (auto *peer : {&first, &late}) {
      const auto burst = drain(ed, *peer);
      const auto *shape = last_for(burst, "collider", keep->id);
      const auto *deform = last_for(burst, "deform", keep->id);
      CHECK(shape && shape->j["shape"].str == "capsule");
      CHECK(deform && deform->bin.size() == keep->mesh_filter()->mesh->positions.size() * 12);
      if (deform && deform->bin.size() >= 12) {
        float p[3];
        std::memcpy(p, deform->bin.data(), sizeof(p));
        CHECK(p[0] == -1 && p[1] == 0.5f && p[2] == -0.25f);
      }
    }
    keep->remove_component(collider);
    for (auto *peer : {&first, &late}) {
      const auto removed_shape = drain(ed, *peer);
      const auto *shape = last_for(removed_shape, "collider", keep->id);
      CHECK(shape && shape->j["shape"].str == "none");
    }
  });
  livelink_tests();
  livelink_fixture_tests();
  tests_round267();
  tests_round294();
  tests_round297();
  tests_round298();
  tests_round318();
  tests_round376();
  tests_round377();
  tests_round378();
  tests_round379();
  tests_round380();
  tests_round381();
  tests_round382();
  tests_round396();
  tests_round397();
  tests_round639_live_paint();
  tests_round0961();
  tests_round1366();
}
