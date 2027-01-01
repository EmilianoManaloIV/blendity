// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/probes/a126_probes_1201.h"

using namespace bl::artist126::probes;

namespace {

LightVolumeSH completed_bake(const LightVolumeBakeStart &start) {
  LightVolumeSH bake;
  std::copy(start.resolution.begin(), start.resolution.end(), bake.res);
  const size_t count = bake.count();
  bake.l0.assign(count, {1, 2, 3});
  bake.l1r.assign(count, {0.25f, 0.5f, 0.75f});
  bake.l1g.assign(count, {0, 0, 0.5f});
  bake.l1b.assign(count, {0, 0.125f, 0});
  bake.validity.assign(count, 0);
  bake.l0[1] = {4, 5, 6};
  bake.validity[1] = 1.0f;
  bake.rotation = start.rotation;
  return bake;
}

}  // namespace

void test_a126_probes_1201() {
  test("A late Unity hello requires verified replay and a missing Hybrid bake allows Unity baking", [] {
    CHECK(volume_route("") == VolumeRoute::PendingHello);
    CHECK(volume_route(R"({"t":"client","app":"Unity"})") == VolumeRoute::Legacy);
    CHECK(volume_route(R"({"t":"client","ll125":"1|unity|ready|lights=1,probes=1"})") == VolumeRoute::Legacy);
    CHECK(volume_route(R"({"t":"client","ll125":"1|unity|ready|lighting126=1"})") == VolumeRoute::Refused);
    CHECK(volume_route(R"({"t":"client","ll125":"1|unity|busy|lighting126=1,volumes126=1"})") == VolumeRoute::Refused);
    CHECK(volume_route(R"({"t":"client","ll125":"1|unity|ready|lighting126=1,volumes126=1"})") == VolumeRoute::Verified);
    CHECK(prefer_local_volume(true, false, false));
    CHECK(prefer_local_volume(false, true, true));
    CHECK(!prefer_local_volume(false, false, true));
    CHECK(!prefer_local_volume(false, true, false));
  });
  test("VRChat Light Volume uses the native payload only with a compatible destination", [] {
    Scene scene;
    auto *parent = scene.create("Workshop");
    parent->set_local_position({10, 2, 3});
    parent->set_local_rotation(Quat::euler({0, 90, 0}));
    auto *owner = scene.create("Workshop volume", parent);
    owner->set_local_scale({2, 1, 1});
    auto *volume = owner->add<LightVolumeComponent>();
    volume->bake_in_blendity = true;
    volume->voxels_per_unit = 1.0f;

    const auto start = begin_light_volume_bake(*owner, 43);
    CHECK(start.has_value());
    if (!start) return;
    CHECK(start->owner == owner->id && start->scene_key == 43);
    CHECK(start->resolution[0] == 2 && start->resolution[1] == 1 && start->resolution[2] == 1);
    CHECK(start->world.translation() == Vec3(10, 2, 3));

    const auto bake = completed_bake(*start);
    const auto proof = finish_light_volume_bake(*start, bake);
    CHECK(proof.has_value());
    if (!proof) return;

    for (bool lighting : {false, true}) {
      for (bool volumes : {false, true}) {
        const auto result = validate_light_volume_transfer(lighting, volumes, *owner, 43, &bake, &*proof);
        CHECK((result.bake == &bake) == (lighting && volumes));
        CHECK(result.reason.empty() == (lighting && volumes));
        CHECK(!result.local_bake);
      }
    }
    const auto no_volume_support = validate_light_volume_transfer(true, false, *owner, 43, nullptr, nullptr);
    CHECK(!no_volume_support.bake && !no_volume_support.local_bake);
    const auto missing_package = validate_light_volume_transfer(
        true, false, *owner, 43, &bake, &*proof, LightVolumePackage::Missing);
    const auto bad_package = validate_light_volume_transfer(
        true, false, *owner, 43, &bake, &*proof, LightVolumePackage::Incompatible);
    CHECK(!missing_package.bake && !missing_package.local_bake);
    CHECK(missing_package.reason.find("Install red.sim.lightvolumes 3.0.1") != std::string::npos);
    CHECK(!bad_package.bake && !bad_package.local_bake);
    CHECK(bad_package.reason.find("SaveCustomProbesBaked") != std::string::npos);

    const auto unity = light_volume_to_unity(bake);
    const std::string raw = unity.bytes();
    LightVolumeSH decoded;
    std::string why;
    CHECK(LightVolumeSH::from_bytes(raw, unity.res, decoded, why));
    CHECK(raw.size() == 2 * 13 * sizeof(float));
    if (decoded.count() != 2 || decoded.l0.size() != 2) return;
    // The package consumes these arrays directly, without the glTF transform's X reflection.
    CHECK(decoded.l0[0] == Vec3(1, 2, 3) && decoded.l0[1] == Vec3(4, 5, 6));
    CHECK(decoded.l1r[0] == Vec3(0.25f, 0.5f, 0.75f));
    CHECK(decoded.validity[0] == 0 && decoded.validity[1] == 1);
    CHECK(decoded.checksum() == crc32(raw));
  });

  test("VRChat Light Volume keeps the previous bake after placement, source identity, or payload changes", [] {
    Scene scene;
    auto *parent = scene.create("Hall");
    auto *owner = scene.create("Hall volume", parent);
    owner->set_local_scale({2, 1, 1});
    auto *volume = owner->add<LightVolumeComponent>();
    volume->bake_in_blendity = true;
    volume->voxels_per_unit = 1.0f;
    const auto start = begin_light_volume_bake(*owner, 43);
    CHECK(start.has_value());
    if (!start) return;

    const auto bake = completed_bake(*start);
    const auto proof = finish_light_volume_bake(*start, bake);
    CHECK(proof.has_value());
    if (!proof) return;
    const auto refuse = [&](const GameObject &g, uint64_t key, const LightVolumeSH &payload, const char *reason) {
      const auto result = validate_light_volume_transfer(true, true, g, key, &payload, &*proof);
      CHECK(!result.bake && !result.local_bake && result.reason.find(reason) != std::string::npos);
    };

    refuse(*owner, 44, bake, "scene lighting state");
    auto *other = scene.create("Another volume", parent);
    other->set_local_scale(owner->local().scale);
    auto *other_volume = other->add<LightVolumeComponent>();
    other_volume->bake_in_blendity = true;
    other_volume->voxels_per_unit = 1.0f;
    refuse(*other, 43, bake, "different owner");

    parent->set_local_position({1, 0, 0});
    refuse(*owner, 43, bake, "world transform");
    parent->set_local_position({std::nextafter(1.0f, 2.0f) - 1.0f, 0, 0});
    refuse(*owner, 43, bake, "world transform");
    parent->set_local_position({});
    parent->set_local_rotation(Quat::euler({0, 0, 90}));
    refuse(*owner, 43, bake, "world transform");
    parent->set_local_rotation({});
    owner->set_local_scale({2.2f, 1, 1});
    refuse(*owner, 43, bake, "world transform");
    owner->set_local_scale({2, 1, 1});
    volume->voxels_per_unit = 2;
    refuse(*owner, 43, bake, "voxel grid");
    volume->voxels_per_unit = 1;

    auto changed = bake;
    std::swap(changed.res[0], changed.res[1]);
    CHECK(changed.count() == bake.count() && changed.bytes() == bake.bytes());
    refuse(*owner, 43, changed, "voxel grid");
    CHECK(!finish_light_volume_bake(*start, changed));
    changed = bake;
    changed.l0[1].x += 1;
    refuse(*owner, 43, changed, "payload differs");
    changed = bake;
    changed.validity[1] = 0.5f;
    refuse(*owner, 43, changed, "payload differs");
    changed = bake;
    changed.from_unity = true;
    refuse(*owner, 43, changed, "native Blendity bake");
    CHECK(!finish_light_volume_bake(*start, changed));
    changed = bake;
    changed.rotation = Quat::euler({0, 0, 90});
    CHECK(!finish_light_volume_bake(*start, changed));
    refuse(*owner, 43, changed, "world transform");
    auto invalid_start = *start;
    invalid_start.rotation.x = std::numeric_limits<float>::quiet_NaN();
    changed.rotation = invalid_start.rotation;
    CHECK(!finish_light_volume_bake(invalid_start, changed));
    changed = bake;
    changed.l0[1].x = std::numeric_limits<float>::infinity();
    CHECK(!finish_light_volume_bake(*start, changed));
    changed = bake;
    changed.validity[1] = 2;
    CHECK(!finish_light_volume_bake(*start, changed));

    owner->set_local_scale({2, 0, 1});
    CHECK(!begin_light_volume_bake(*owner, 43));
    refuse(*owner, 43, bake, "invalid world transform");
    owner->set_local_scale({2, 1, 1});
    owner->set_local_position({0, std::numeric_limits<float>::quiet_NaN(), 0});
    CHECK(!begin_light_volume_bake(*owner, 43));
    owner->set_local_position({});
    CHECK(!begin_light_volume_bake(*owner, 0));
    volume->adaptive_resolution = false;
    volume->resolution[0] = std::numeric_limits<int>::max();
    CHECK(!begin_light_volume_bake(*owner, 43));
    volume->resolution[0] = 256;
    volume->resolution[1] = 256;
    volume->resolution[2] = 32;
    CHECK(!begin_light_volume_bake(*owner, 43));
    refuse(*owner, 43, bake, "voxel grid exceeds");
    volume->resolution[0] = 2;
    volume->resolution[1] = 1;
    volume->resolution[2] = 1;
    parent->active = false;
    CHECK(!begin_light_volume_bake(*owner, 43));
    refuse(*owner, 43, bake, "inactive");
    parent->active = true;
    volume->bake_in_blendity = false;
    CHECK(!begin_light_volume_bake(*owner, 43));
    const auto local = validate_light_volume_transfer(true, true, *owner, 43, &bake, &*proof);
    CHECK(!local.bake && local.local_bake && local.reason.find("configured to bake in the destination") != std::string::npos);
  });

  test("VRChat Light Volume still loads existing bakes when an interrupted or unverifiable bake cannot transfer", [] {
    Scene scene;
    auto *owner = scene.create("Room volume");
    owner->set_local_scale({2, 1, 1});
    auto *volume = owner->add<LightVolumeComponent>();
    volume->bake_in_blendity = true;
    volume->voxels_per_unit = 1.0f;
    const auto start = begin_light_volume_bake(*owner, 43);
    CHECK(start.has_value());
    if (!start) return;

    const auto previous = completed_bake(*start);
    const auto proof = finish_light_volume_bake(*start, previous);
    CHECK(proof.has_value());
    if (!proof) return;

    auto cancelled = previous;
    cancelled.validity.pop_back();
    CHECK(!finish_light_volume_bake(*start, cancelled));
    const auto interrupted = validate_light_volume_transfer(true, true, *owner, 43, &cancelled, &*proof);
    CHECK(!interrupted.bake && !interrupted.local_bake && interrupted.reason.find("Invalid Light Volume bake") != std::string::npos);
    CHECK(validate_light_volume_transfer(true, true, *owner, 43, &previous, &*proof).bake == &previous);

    const auto absent = validate_light_volume_transfer(true, true, *owner, 43, nullptr, nullptr);
    CHECK(!absent.bake && absent.local_bake && !absent.reason.empty());

    const auto path = fs::join(test_dir(), "1201-LightVolumes.bin");
    std::string why;
    CHECK(save_light_volume_bakes(path, {{owner->id, previous}}, why));
    std::map<uint64_t, LightVolumeSH> loaded;
    CHECK(load_light_volume_bakes(path, loaded, why));
    auto found = loaded.find(owner->id);
    CHECK(found != loaded.end());
    if (found == loaded.end()) return;
    CHECK(found->second.valid(why) && found->second.bytes() == previous.bytes());

    const auto legacy = validate_light_volume_transfer(true, true, *owner, 43, &found->second, nullptr);
    CHECK(!legacy.bake && !legacy.local_bake && legacy.reason.find("original placement") != std::string::npos);
    CHECK(found->second.valid(why) && found->second.bytes() == previous.bytes());
  });

  test("VRChat Light Volume accepts equivalent rotations and rejects nonfinite rotations", [] {
    Scene scene;
    auto *owner = scene.create("Rotated volume");
    owner->set_local_scale({2, 1, 1});
    owner->set_local_rotation(Quat::euler({20, 35, 50}));
    auto *volume = owner->add<LightVolumeComponent>();
    volume->bake_in_blendity = true;
    volume->voxels_per_unit = 1.0f;
    const auto start = begin_light_volume_bake(*owner, 43);
    CHECK(start.has_value());
    if (!start) return;

    const auto bake = completed_bake(*start);
    const auto proof = finish_light_volume_bake(*start, bake);
    CHECK(proof.has_value());
    if (!proof) return;

    const auto scaled_rotation = [rotation = start->rotation](float scale) {
      return Quat{rotation.x * scale, rotation.y * scale, rotation.z * scale, rotation.w * scale};
    };
    auto changed = bake;
    changed.rotation = scaled_rotation(-1.0f);
    CHECK(finish_light_volume_bake(*start, changed).has_value());
    CHECK(validate_light_volume_transfer(true, true, *owner, 43, &changed, &*proof).bake == &changed);

    auto rounded = *start;
    rounded.rotation = scaled_rotation(1.000025f);
    changed.rotation = rounded.rotation;
    CHECK(finish_light_volume_bake(rounded, changed).has_value());
    rounded.rotation = scaled_rotation(1.000075f);
    changed.rotation = rounded.rotation;
    CHECK(!finish_light_volume_bake(rounded, changed));

    for (auto component : {&Quat::x, &Quat::y, &Quat::z, &Quat::w}) {
      for (float invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                            -std::numeric_limits<float>::infinity()}) {
        auto invalid_start = *start;
        invalid_start.rotation.*component = invalid;
        changed.rotation = invalid_start.rotation;
        CHECK(!finish_light_volume_bake(invalid_start, changed));
        CHECK(!finish_light_volume_bake(invalid_start, bake));
        CHECK(!finish_light_volume_bake(*start, changed));
        const auto refused = validate_light_volume_transfer(true, true, *owner, 43, &changed, &*proof);
        CHECK(!refused.bake && !refused.local_bake && refused.reason.find("world transform") != std::string::npos);
      }
    }
  });
}
