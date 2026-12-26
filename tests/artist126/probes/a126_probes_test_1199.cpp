// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/core/json.h"
#include "../../../src/editor/artist126/probes/a126_probes_1199.h"

using namespace bl::artist126::probes;

namespace {

Json parse_group(const std::string &wire) {
  JsonParser parser{wire.data(), wire.data() + wire.size()};
  Json body = parser.value();
  parser.ws();
  CHECK(parser.ok && parser.p == parser.e);
  CHECK(body["type"].str == "probe_group");
  return body;
}

}  // namespace

void test_a126_probes_1199() {
  test("Light Probe Group replaces moved and deleted probes in authored order", [] {
    LightProbeGroupComponent group;
    group.positions = {Vec3(0, 1, 0), Vec3(2, 1, 0)};
    LightingSettings settings;
    settings.probe_dering = 2;
    settings.probe_dering_width = 6.5f;
    const Mat4 world = Mat4::translate(Vec3(5, 0, 0)) * Mat4::scale(Vec3(-2, 3, 1));
    Json body = parse_group(light_probe_group_body(group, world, settings));
    CHECK(body["positions"].size() == 2 && body["positions"][0].size() == 3);
    CHECK(body["positions"][0][0].number() == 5 && body["positions"][1][0].number() == 1);
    CHECK(body["positions"][0][1].number() == 3);
    CHECK(body["dering"]["mode"].number() == 2 && body["dering"]["width"].number() == 6.5);
    CHECK(body["enabled"].type == Json::Bool && body["enabled"].b);
    group.set_control_point(0, Vec3(1, 1, 0));
    body = parse_group(light_probe_group_body(group, world, settings));
    CHECK(body["positions"].size() == 2 && body["positions"][0][0].number() == 3);
    group.positions.erase(group.positions.begin() + 1);
    group.enabled = false;
    body = parse_group(light_probe_group_body(group, world, settings));
    CHECK(body["positions"].size() == 1 && body["positions"][0][0].number() == 3);
    CHECK(body["enabled"].type == Json::Bool && !body["enabled"].b);
    group.positions.clear();
    body = parse_group(light_probe_group_body(group, world, settings));
    CHECK(body["positions"].type == Json::Arr && body["positions"].size() == 0);
    CHECK(body["retire"].type == Json::Null);
    CHECK(parse_group(light_probe_group_retire_body())["retire"].b);
  });

  test("Light Probe Group shares only finite samples from its current placement and bake", [] {
    LightProbeGroupComponent group;
    LightingSettings settings;
    group.positions = {Vec3(0, 1, 0), Vec3(2, 1, 0)};
    LightProbeGroupBake bake{7, group.positions, std::vector<ProbeSH>(2)};
    bake.sh[1].c[8] = Vec3(-0.125f, 0.25f, 1.5f);

    auto encode = [&](uint64_t key, const LightProbeGroupBake *source) {
      return parse_group(light_probe_group_body(group, Mat4::identity(), settings, key, source));
    };
    const Json body = encode(7, &bake);
    CHECK(body["sh"].size() == 2 && body["sh"][0].size() == 27);
    CHECK(body["sh"][1][24].number() == -0.125 && body["sh"][1][25].number() == 0.25 &&
          body["sh"][1][26].number() == 1.5);
    CHECK(encode(8, &bake)["sh"].size() == 0);
    CHECK(encode(7, nullptr)["sh"].size() == 0);

    group.set_control_point(0, Vec3(1, 1, 0));
    CHECK(encode(7, &bake)["sh"].size() == 0);
    group.positions = bake.positions;
    group.enabled = false;
    CHECK(encode(7, &bake)["sh"].size() == 0);
    group.enabled = true;
    bake.sh[0].c[1].z = std::numeric_limits<float>::infinity();
    CHECK(encode(7, &bake)["sh"].size() == 0);
    bake.sh[0].c[1].z = 0;
    bake.sh.pop_back();
    CHECK(encode(7, &bake)["sh"].size() == 0);
    CHECK(group.positions == bake.positions && bake.scene_key == 7);
  });

  test("Light Probe Groups keep their own world-space samples through placement edits", [] {
    LightProbeGroupComponent first;
    const std::string saved_positions = "1 2 3; 4 5 6";
    probe_positions_from_text(saved_positions, first.positions);
    LightProbeGroupComponent second;
    second.positions = first.positions;
    const Mat4 first_world = Mat4::translate(Vec3(8, 0, -2));
    const Mat4 second_world = Mat4::translate(Vec3(-8, 0, -2));
    constexpr uint64_t bake_key = 23;
    const LightProbeGroupBake first_bake{
        bake_key, {Vec3(9, 2, 1), Vec3(12, 5, 4)}, std::vector<ProbeSH>(2)};
    LightProbeGroupBake second_bake{
        bake_key, {Vec3(-7, 2, 1), Vec3(-4, 5, 4)}, std::vector<ProbeSH>(2)};
    second_bake.sh[0].c[0].x = 0.125f;
    second_bake.sh[1].c[0].x = 0.25f;
    const LightingSettings settings;

    auto encode_first = [&](const LightProbeGroupBake &bake) {
      return parse_group(light_probe_group_body(first, first_world, settings, bake_key, &bake));
    };
    auto encode_second = [&](const Mat4 &world) {
      return parse_group(light_probe_group_body(second, world, settings, bake_key, &second_bake));
    };

    const Json first_with_own_samples = encode_first(first_bake);
    CHECK(first_with_own_samples["positions"][0][0].number() == 9);
    CHECK(first_with_own_samples["sh"].size() == 2);
    const Json first_with_other_samples = encode_first(second_bake);
    CHECK(first_with_other_samples["positions"][0][0].number() == 9);
    CHECK(first_with_other_samples["sh"].type == Json::Arr && first_with_other_samples["sh"].size() == 0);

    const Json second_with_own_samples = encode_second(second_world);
    CHECK(second_with_own_samples["positions"][0][0].number() == -7);
    CHECK(second_with_own_samples["positions"][0][2].number() == 1);
    CHECK(second_with_own_samples["sh"][0][0].number() == 0.125);
    CHECK(second_with_own_samples["sh"][1][0].number() == 0.25);
    CHECK(encode_second(first_world)["sh"].size() == 0);

    std::swap(second.positions[0], second.positions[1]);
    const Json reordered = encode_second(second_world);
    CHECK(reordered["positions"][0][0].number() == -4);
    CHECK(reordered["sh"].size() == 0);
    second.positions.erase(second.positions.begin());
    const Json removed = encode_second(second_world);
    CHECK(removed["positions"].size() == 1 && removed["positions"][0][0].number() == -7);
    CHECK(removed["sh"].size() == 0);

    second.positions = first.positions;
    CHECK(encode_second(second_world)["sh"][1][0].number() == 0.25);
    std::vector<Vec3> reread_positions;
    probe_positions_from_text(probe_positions_to_text(first.positions), reread_positions);
    CHECK(reread_positions.size() == 2 && reread_positions[0] == Vec3(1, 2, 3) &&
          reread_positions[1] == Vec3(4, 5, 6));
  });

  test("Light Probe Group transfers default and supported dering settings", [] {
    const LightProbeGroupComponent group;
    LightingSettings settings;
    auto encode = [&]() { return light_probe_group_body(group, Mat4::identity(), settings); };
    const Json defaults = parse_group(encode());
    CHECK(defaults["positions"].size() == 8);
    CHECK(defaults["dering"]["mode"].type == Json::Num && defaults["dering"]["mode"].number() == 0);
    CHECK(defaults["dering"]["width"].number() == 4);
    CHECK(defaults["sh"].type == Json::Arr && defaults["sh"].size() == 0);

    for (int mode = 0; mode <= 2; ++mode) {
      settings.probe_dering = mode;
      for (float width : {3.0f, 16.0f}) {
        settings.probe_dering_width = width;
        const Json body = parse_group(encode());
        CHECK(body["dering"]["mode"].number() == mode && body["dering"]["width"].number() == width);
      }
    }
    settings.probe_dering = 3;
    CHECK(encode().empty());
    settings.probe_dering = 1;
    settings.probe_dering_width = 2.5f;
    CHECK(encode().empty());
    settings.probe_dering_width = 16.5f;
    CHECK(encode().empty());
  });

  test("Light Probe Group rejects invalid placement before replacing the remote copy", [] {
    LightProbeGroupComponent group;
    LightingSettings settings;
    group.positions = {Vec3(0, 1, 0)};
    const std::string known_good = light_probe_group_body(group, Mat4::identity(), settings);
    group.positions.push_back(Vec3(std::numeric_limits<float>::quiet_NaN(), 0, 0));
    CHECK(light_probe_group_body(group, Mat4::identity(), settings).empty());
    CHECK(parse_group(known_good)["positions"].size() == 1);
    group.positions.pop_back();
    settings.probe_dering_width = std::numeric_limits<float>::infinity();
    CHECK(light_probe_group_body(group, Mat4::identity(), settings).empty());
  });
}
