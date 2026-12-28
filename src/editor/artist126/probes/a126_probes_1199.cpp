// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_probes_1199.h"

#include "../../../core/json.h"
#include "../../../scene/scene.h"

namespace bl::artist126::probes {
namespace {

bool finite_vec(Vec3 v) {
  return finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z);
}

bool current_samples(const LightProbeGroupBake &bake, uint64_t scene_key,
                     const std::vector<Vec3> &positions) {
  if (scene_key == 0 || bake.scene_key != scene_key ||
      bake.sh.size() != positions.size() || bake.positions != positions) return false;
  for (const ProbeSH &sample : bake.sh)
    for (Vec3 coefficient : sample.c)
      if (!finite_vec(coefficient)) return false;
  return true;
}

}  // namespace

std::string light_probe_group_body(const LightProbeGroupComponent &group, const Mat4 &local_to_world,
                                   const LightingSettings &settings, uint64_t scene_key,
                                   const LightProbeGroupBake *bake) {
  const int mode = settings.probe_dering;
  const float width = settings.probe_dering_width;
  if (mode < 0 || mode > 2 || !finite_bits(width) || width < 3.0f || width > 16.0f) return {};

  std::vector<Vec3> positions;
  positions.reserve(group.positions.size());
  for (Vec3 local : group.positions) {
    const Vec3 world = local_to_world.point(local);
    if (!finite_vec(world)) return {};
    positions.push_back(world);
  }

  JsonWriter out;
  out.obj().key("type").str("probe_group").key("enabled").boolean(group.enabled)
      .key("dering").obj().key("mode").integer(mode).key("width").num(width).end()
      .key("positions").arr();
  for (Vec3 p : positions) out.arr().num(p.x).num(p.y).num(p.z).end();
  out.end().key("sh").arr();
  if (group.enabled && bake && current_samples(*bake, scene_key, positions)) {
    for (const ProbeSH &sample : bake->sh) {
      out.arr();
      for (Vec3 coefficient : sample.c) out.num(coefficient.x).num(coefficient.y).num(coefficient.z);
      out.end();
    }
  }
  out.end().end();
  return std::move(out.out);
}

std::string light_probe_group_retire_body() {
  return R"({"type":"probe_group","retire":true})";
}

}  // namespace bl::artist126::probes
