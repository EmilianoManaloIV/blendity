// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/core/json.h"
#include "../../../src/editor/artist126/probes/a126_probes_1200.h"
#include "../../../src/render/reflection_probe.h"

using namespace bl::artist126::probes;

namespace {

Json parse_reflection(const ReflectionProbeTransfer &transfer) {
  const auto &wire = transfer.body;
  JsonParser parser{wire.data(), wire.data() + wire.size()};
  Json body = parser.value();
  parser.ws();
  CHECK(parser.ok && parser.p == parser.e);
  CHECK(body["type"].str == "probe" && body["kind"].integer() == 1);
  return body;
}

ReflectionProbeBake native_cube(const ReflectionCaptureStart &start) {
  ReflectionProbeBake bake;
  bake.has_capture = true;
  bake.size = start.placement.resolution;
  bake.capture_eye = start.placement.spec.frame.position;
  bake.capture_near = start.placement.near_clip;
  bake.capture_far = start.placement.far_clip;
  for (int face = 0; face < 6; ++face)
    bake.faces[face].assign(bake.size * bake.size, Vec3(float(face + 1), 0.25f, 0.5f));
  return bake;
}

}  // namespace

void test_a126_probes_1200() {
  test("Reflection Probe transfers its scaled offset box and settings independently of the capture eye", [] {
    Scene scene;
    GameObject *owner = scene.create("Workshop reflection");
    owner->set_local_position({1, 2, 3});
    owner->set_local_scale({-2, 3, 4});
    auto *settings = owner->add<ReflectionProbeComponent>();
    settings->box_size = {6, 4, 2};
    settings->box_offset = {2, -1, 0.5f};
    settings->box_projection = true;
    settings->blend_distance = 0.5f;
    settings->intensity = 2;
    settings->mode = 1;
    settings->importance = 3;
    settings->resolution = 16;
    settings->near_clip = 0.125f;
    settings->far_clip = 80;
    settings->hdr = false;
    settings->culling_mask = 5;
    const auto start = begin_reflection_capture(*owner, 7);
    CHECK(start.has_value());
    if (!start) return;

    const auto transfer = reflection_probe_transfer(start->placement, 7, 9);
    const Json body = parse_reflection(transfer);
    CHECK(body["revision"].str == "9" && body["owner"].str == std::to_string(owner->id));
    CHECK(body["position"][0].number() == 1 && body["position"][1].number() == 2 &&
          body["position"][2].number() == 3);
    CHECK(body["center"][0].number() == 5 && body["center"][1].number() == -1 &&
          body["center"][2].number() == 5);
    CHECK(body["size_m"][0].number() == 12 && body["size_m"][1].number() == 12 &&
          body["size_m"][2].number() == 8);
    CHECK(body["projection"].b && body["blend_m"].number() == 0.5 && body["intensity"].number() == 2);
    CHECK(body["mode"].integer() == 1 && body["importance"].integer() == 3 && body["resolution"].integer() == 16);
    CHECK(body["near_m"].number() == 0.125 && body["far_m"].number() == 80);
    CHECK(body["hdr"].type == Json::Bool && !body["hdr"].b && body["mask"].integer() == 5);
    CHECK(transfer.local_recapture && body["capture"].type == Json::Null);
  });

  test("Reflection Probe transfers six completed faces only while placement and scene inputs match", [] {
    Scene scene;
    auto *owner = scene.create("Hall reflection");
    auto *settings = owner->add<ReflectionProbeComponent>();
    settings->resolution = 16;
    const auto start = begin_reflection_capture(*owner, 7);
    CHECK(start.has_value());
    if (!start) return;
    auto bake = native_cube(*start);
    const auto capture = finish_reflection_capture(*start, bake);
    CHECK(capture.has_value());
    if (!capture) return;
    bake.faces[0][0].x = 100;

    const auto transfer = reflection_probe_transfer(start->placement, 7, 9007199254740993ull, &*capture);
    const Json body = parse_reflection(transfer);
    const auto &cube = body["capture"];
    CHECK(!transfer.local_recapture && cube.type == Json::Obj);
    CHECK(body["revision"].str == "9007199254740993" && cube["revision"].str == body["revision"].str);
    CHECK(cube["format"].str == "cube_rgb" && cube["source"].str == "blendity");
    CHECK(cube["size"].integer() == 16 && cube["count"].integer() == 6 * 16 * 16);
    CHECK(cube["data"].size() == 6 * 16 * 16 * 3);
    for (int face = 0; face < 6; ++face)
      CHECK(cube["data"][face * 16 * 16 * 3].number() == face + 1);
    CHECK(cube["data"][1].number() == 0.25 && cube["data"][2].number() == 0.5);

    auto missing = [&](const ll125::ProbePlacement &placement, uint64_t scene_key) {
      const auto transfer = reflection_probe_transfer(placement, scene_key, 10, &*capture);
      const auto body = parse_reflection(transfer);
      CHECK(transfer.local_recapture && body["capture"].type == Json::Null);
      CHECK(body["revision"].str == "10");
    };
    missing(start->placement, 8);
    missing(start->placement, 0);
    settings->box_offset = {0, 2, 0};  // Same eye, changed influence box.
    auto edited = ll125::probe_placement(*owner, ll125::ProbeKind::Reflection, 42);
    CHECK(edited.has_value());
    if (edited) missing(*edited, 7);
    auto other = start->placement;
    ++other.owner;
    missing(other, 7);
    CHECK(reflection_probe_transfer(start->placement, 7, 0, &*capture).body.empty());
  });

  test("Reflection Probe keeps configuration available after an incomplete or unsupported capture", [] {
    Scene scene;
    auto *owner = scene.create("Room reflection");
    auto *settings = owner->add<ReflectionProbeComponent>();
    settings->resolution = 16;
    const auto start = begin_reflection_capture(*owner, 7);
    CHECK(start.has_value());
    if (!start) return;
    auto bake = native_cube(*start);
    auto clipped = *start;
    clipped.placement.far_clip = 2;
    clipped.geometry.add(Vec3(1, 1, 1));
    CHECK(finish_reflection_capture(clipped, native_cube(clipped)).has_value());
    clipped.geometry.add(Vec3(0, 0, -20));
    CHECK(!finish_reflection_capture(clipped, native_cube(clipped)));
    auto masked = *start;
    masked.placement.mask = 0;
    CHECK(!finish_reflection_capture(masked, bake));
    const auto masked_config = reflection_probe_transfer(masked.placement, 7, 1);
    CHECK(masked_config.local_recapture && parse_reflection(masked_config)["mask"].integer() == 0);
    bake.from_unity = true;
    CHECK(!finish_reflection_capture(*start, bake));
    bake.from_unity = false;
    bake.has_capture = false;
    CHECK(!finish_reflection_capture(*start, bake));
    bake.has_capture = true;
    bake.faces[5].pop_back();
    CHECK(!finish_reflection_capture(*start, bake));
    bake = native_cube(*start);
    bake.faces[5].back().z = kNaN;
    CHECK(!finish_reflection_capture(*start, bake));
    bake = native_cube(*start);
    bake.capture_near *= 2;
    CHECK(!finish_reflection_capture(*start, bake));

    const auto transfer = reflection_probe_transfer(start->placement, 7, 1);
    CHECK(transfer.local_recapture && parse_reflection(transfer)["capture"].type == Json::Null);

    settings->resolution = 256;
    const auto large = begin_reflection_capture(*owner, 7);
    CHECK(large.has_value());
    if (large) {
      CHECK(!finish_reflection_capture(*large, native_cube(*large)));
      const auto config = reflection_probe_transfer(large->placement, 7, 1);
      CHECK(config.local_recapture && parse_reflection(config)["resolution"].integer() == 256);
    }

    settings->resolution = 128;
    const auto inline_limit = begin_reflection_capture(*owner, 7);
    CHECK(inline_limit.has_value());
    if (inline_limit) {
      auto cube = native_cube(*inline_limit);
      CHECK(finish_reflection_capture(*inline_limit, cube).has_value());
      for (auto &face : cube.faces)
        face.assign(cube.size * cube.size, Vec3(1.00405256e+20f));
      CHECK(!finish_reflection_capture(*inline_limit, cube));
    }

    settings->mode = 2;
    CHECK(!begin_reflection_capture(*owner, 7));
    CHECK(!begin_reflection_capture(*owner, 0));
    settings->enabled = false;
    CHECK(!ll125::probe_placement(*owner, ll125::ProbeKind::Reflection, 1));
    CHECK(!begin_reflection_capture(*owner, 7));
  });

  test("Reflection Probe keeps a saved legacy cube usable while requesting a fresh transfer capture", [] {
    Scene scene;
    auto *owner = scene.create("Saved reflection");
    owner->add<ReflectionProbeComponent>()->resolution = 16;
    const auto start = begin_reflection_capture(*owner, 7);
    CHECK(start.has_value());
    if (!start) return;

    auto legacy = native_cube(*start);
    legacy.has_capture = false;
    const auto path = fs::join(test_dir(), "Probes1200Legacy.bin");
    std::string error;
    std::map<uint64_t, ReflectionProbeBake> loaded;
    CHECK(save_reflection_probe_bakes(path, {{owner->id, legacy}}, error));
    CHECK(load_reflection_probe_bakes(path, loaded, error));
    const auto saved = loaded.find(owner->id);
    CHECK(saved != loaded.end());
    if (saved == loaded.end()) return;
    CHECK(!saved->second.has_capture && !finish_reflection_capture(*start, saved->second));

    const auto transfer = reflection_probe_transfer(start->placement, 7, 2);
    const auto body = parse_reflection(transfer);
    CHECK(transfer.local_recapture && body["capture"].type == Json::Null &&
          body["resolution"].integer() == saved->second.size);
    const Vec3 colour = saved->second.sample({0, 0, -1});
    CHECK(colour.x == 6 && colour.y == 0.25f && colour.z == 0.5f);
  });
}
