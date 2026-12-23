// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/json.h"
#include "../../src/editor/ll125/ll125_emitters.h"
#include "../../src/render/probe_volume.h"
#include "../../src/render/reflection_probe.h"

namespace {
Json read_body(const std::string &body) {
  JsonParser parser{body.data(), body.data() + body.size()};
  auto value = parser.value();
  parser.ws();
  CHECK(parser.ok && parser.p == parser.e && value.type == Json::Obj);
  return value;
}

void check_vector(const Json &v, Vec3 expected) {
  CHECK(v.size() == 3);
  CHECK_NEAR(v[0].number(-999), expected.x, 1e-5);
  CHECK_NEAR(v[1].number(-999), expected.y, 1e-5);
  CHECK_NEAR(v[2].number(-999), expected.z, 1e-5);
}
}  // namespace

void run_ll125_1079_tests() {
  using namespace bl::ll125;
  test("Live Link follows a moving spot array and then its path in render order", [] {
    Scene scene;
    auto *rig = scene.create("Rig");
    auto *lamp = scene.create("Lamp", rig);
    auto *light = lamp->add<Light>();
    light->type = 2;
    light->intensity = 100;
    light->shadow_strength = 0.5f;
    light->shadow_radius = 0.25f;
    light->inner_spot_angle = 20;
    light->spot_angle = 40;
    auto *array = lamp->add<ArrayModifier>();
    array->count = 3;
    array->relative_offset = {0,0,0.25f};
    for (float x : {1.f, 8.f}) {
      rig->set_local_position({x,2,3});
      auto result = read_body(emitter_body(*lamp, false));
      CHECK(result["type"].str == "lights" && result["lights"].size() == 3);
      const auto &last = result["lights"][2];
      CHECK(last["ordinal"].integer() == 2 && last["kind"].integer() == 2);
      CHECK(last["unit"].integer() == 0 && last["assumed_unit"].integer() == int(LightUnit::Candela));
      CHECK(last["intensity"].number() == 100 && last["shadows"].integer() == 2);
      CHECK(last["shadow_strength"].number() == 0.5 && last["shadow_radius_m"].number() == 0.25);
      CHECK(last["inner_deg"].number() == 20 && last["outer_deg"].number() == 40);
      check_vector(last["position"], {x,2,3.5f});
    }
    rig->set_local_position({0,0,0});
    auto *path = scene.create("Diagonal");
    auto *curve = path->add<Curve>();
    curve->type = 2;
    curve->points = {{{0,0,0}},{{1,0,1}}};
    auto *bend = lamp->add<CurveModifier>();
    bend->object = path->name;
    bend->deform_axis = 2;
    auto result = read_body(emitter_body(*lamp, true));
    CHECK(result["lights"].size() == 3);
    const auto tangent = normalize(Vec3(1,0,1));
    for (int i = 0; i < 3; ++i) {
      const auto &copy = result["lights"][i];
      CHECK(copy["ordinal"].integer() == i);
      check_vector(copy["forward"], tangent);
      check_vector(copy["position"], tangent * (i * 0.25f));
    }
    light->inner_spot_angle = 41;
    CHECK(emitter_body(*lamp, true).empty());
    light->enabled = false;
    auto retired = read_body(emitter_body(*lamp, true));
    CHECK(retired["lights"].type == Json::Arr && !retired["lights"].size());
  });

  test("Live Link rotates an HDRI without leaking its path or rounding its asset ID", [] {
    EnvironmentSettings sky;
    sky.mode = 2;
    sky.hdri.path = "private/studio.hdr";
    sky.rotation = 90;
    sky.strength = 2.5f;
    const auto body = environment_body(sky, 9007199254740993ull);
    CHECK(body.find("private") == std::string::npos && body.find("studio") == std::string::npos);
    const auto env = read_body(body);
    CHECK(env["type"].str == "environment" && env["mode"].integer() == 2);
    CHECK(env["rotation_deg"].number() == 90 && env["strength"].number() == 2.5);
    CHECK(env["hdri_asset"].str == "9007199254740993");
    CHECK(read_body(environment_body(sky, 0))["hdri_asset"].str == "0");
    sky.rotation = std::numeric_limits<float>::infinity();
    CHECK(environment_body(sky, 42).empty());
  });

  test("Live Link retires an indoor reflection after movement and accepts a fresh bake", [] {
    Scene scene;
    auto *room = scene.create("Hall");
    room->set_local_position({1,2,3});
    auto *probe = room->add<ReflectionProbeComponent>();
    probe->box_offset = {2,0,0};
    probe->box_size = {6,4,8};
    probe->resolution = 16;
    probe->far_clip = 0.5f;  // The native bake clamps the far plane to at least one metre.
    auto place = probe_placement(*room, ProbeKind::Reflection, 7);
    CHECK(place.has_value());
    if (!place) return;
    const auto config = read_body(probe_body(*place));
    CHECK(config["far_m"].number() == 1.0 && probe->far_clip == 0.5f);
    check_vector(config["position"], {1,2,3});
    check_vector(config["center"], {3,2,3});
    check_vector(config["size_m"], {6,4,8});
    CHECK(probe_body(*place).find("\"capture\":null") != std::string::npos);
    ReflectionProbeBake cube;
    cube.size = 16;
    cube.capture_eye = {1,2,3};
    cube.capture_near = probe->near_clip;
    cube.capture_far = 1.0f;
    for (int f = 0; f < 6; ++f) cube.faces[f].assign(256, Vec3(float(f + 1)));
    CHECK(!ProbeCapture::reflection(*place, cube));
    cube.has_capture = true;
    cube.capture_far = probe->far_clip;
    CHECK(!ProbeCapture::reflection(*place, cube));
    cube.capture_far = 1.0f;
    auto frozen = ProbeCapture::reflection(*place, cube);
    CHECK(frozen.has_value());
    if (!frozen) return;
    cube.faces[0][0].x = 99;
    const auto sent = read_body(probe_body(*place, &*frozen));
    const auto &capture = sent["capture"];
    CHECK(capture["revision"].str == "7" && capture["source"].str == "blendity");
    CHECK(capture["format"].str == "cube_rgb" && capture["data"].size() == 6 * 256 * 3);
    for (int f = 0; f < 6; ++f) CHECK(capture["data"][f * 256 * 3].number() == f + 1);
    auto relit = *place;
    ++relit.spec.revision;
    CHECK(probe_body(relit, &*frozen) == probe_body(relit));
    room->set_local_position({2,2,3});
    auto moved = probe_placement(*room, ProbeKind::Reflection, 7);
    CHECK(moved.has_value());
    if (!moved) return;
    CHECK(probe_body(*moved, &*frozen) == probe_body(*moved));
    CHECK(!ProbeCapture::reflection(*moved, cube));
    cube.capture_eye = {2,2,3};
    auto fresh = ProbeCapture::reflection(*moved, cube);
    CHECK(fresh && read_body(probe_body(*moved, &*fresh))["capture"]["data"][0].number() == 99);
    cube.faces[5].pop_back();
    CHECK(!ProbeCapture::reflection(*moved, cube));
  });

  test("Live Link identifies sky already in irradiance and rejects partial or nonfinite SH", [] {
    Scene scene;
    auto *room = scene.create("Volume");
    auto *volume = room->add<ProbeVolume>();
    CHECK(!probe_placement(*room, ProbeKind::Irradiance, 1));
    volume->global = false;
    auto place = probe_placement(*room, ProbeKind::Irradiance, 1);
    CHECK(place.has_value());
    if (!place) return;
    ProbeVolumeData samples;
    samples.scene_key = 1;
    samples.position.push_back({1,2,3});
    CHECK(!ProbeCapture::irradiance(*place, samples));
    samples.sh.resize(1);
    samples.sh[0].c[8] = {1,0,-0.25f};
    samples.scene_key = 0;
    CHECK(!ProbeCapture::irradiance(*place, samples));
    samples.scene_key = 2;
    CHECK(!ProbeCapture::irradiance(*place, samples));
    samples.scene_key = 1;
    samples.unity_tetra_inside = 1;  // Native grouped bakes can also use tetrahedra.
    CHECK(ProbeCapture::irradiance(*place, samples).has_value());
    samples.unity_tetra_inside = 0;
    for (bool sky : {false, true}) {
      samples.sky_in_sh = sky;
      auto frozen = ProbeCapture::irradiance(*place, samples);
      CHECK(frozen.has_value());
      if (!frozen) continue;
      auto result = read_body(probe_body(*place, &*frozen));
      const auto &cap = result["capture"];
      CHECK(cap["includes_sky"].type == Json::Bool && cap["includes_sky"].b == sky);
      CHECK(cap["format"].str == "sh9_rgb" && cap["data"].size() == 30);
      CHECK(cap["data"][2].number() == 3 && cap["data"][29].number() == -0.25);
    }
    samples.sh[0].c[8].z = std::numeric_limits<float>::quiet_NaN();
    CHECK(!ProbeCapture::irradiance(*place, samples));
  });
}
