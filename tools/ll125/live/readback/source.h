// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "tests/test_common.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>

namespace source1124 {

// Analytic membership needs no baked trigger part or local effect binding.
inline bool ensure_group(bl::Scene &scene, uint64_t owner) {
  auto &model = scene.volume_groups;
  if (model.groups.empty()) {
    bl::vg124::Member member;
    member.id = 1;
    while (bl::vg124::find_member(model, member.id)) ++member.id;
    member.owner = owner;
    member.label = "LL1130Volume";
    model.members.push_back(member);
    bl::vg124::Group group;
    group.id = 1;
    group.label = "LL1130Group";
    group.members.push_back(member.id);
    model.groups.push_back(group);
    ++model.revision;
  }
  return bl::vg124::valid_model(model);
}

inline bool capture(const std::string &dir, int index, bl::Editor &editor, bl::GameObject &box,
                    uint64_t victim, const bl::Light &light, const bl::Camera &camera) {
  constexpr const char *stages[] = {"initial", "changed", "isolated", "rejoined", "deleted"};
  auto &scene = editor.scene();
  const auto &groups = scene.volume_groups.groups;
  const auto *mesh = box.evaluated_mesh(0);
  auto *renderer = box.mesh_renderer();
  if (index < 1 || index > 5 || !renderer || !mesh || mesh->positions.empty() || groups.empty())
    return false;
  if (!light.owner || !camera.owner || renderer->materials.empty() || !renderer->materials.front())
    return false;
  const auto color = renderer->materials.front()->base_color;
  const auto &group = groups.front();
  const auto &entries = editor.lighting_data_for_test().entries;
  const auto baked = entries.find(box.id);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
  const auto path = dir + "source" + std::to_string(index) + ".json";
  if (std::ifstream(path)) return false;
  std::ofstream out(path + ".tmp", std::ios::binary);
  out.imbue(std::locale::classic());
  out << std::boolalpha << std::setprecision(9)
      << "{\"stage\":\"" << stages[index - 1] << "\",\"ms\":" << ms
      << ",\"light_id\":\"" << light.owner->id << "\",\"camera_id\":\"" << camera.owner->id
      << "\",\"delete_target\":\"" << victim << "\",\"group_revision\":\"" << scene.volume_groups.revision
      << "\",\"measurements\":{\"box_id\":\"" << box.id << "\",\"victim_id\":";
  if (const auto *target = scene.find(victim)) out << '"' << target->id << '"';
  else out << "null";
  out << ",\"x\":" << std::abs(box.world_position().x)
      << ",\"rgb\":[" << color.x << ',' << color.y << ',' << color.z << ']'
      << ",\"intensity\":" << light.intensity << ",\"fov\":" << camera.fov
      << ",\"group_id\":\"" << group.id << "\",\"enabled\":" << group.enabled
      << ",\"positions\":[";
  const char *sep = "";
  for (const auto &p : mesh->positions) {
    out << sep << '[' << p.x << ',' << p.y << ',' << p.z << ']';
    sep = ",";
  }
  out << "],\"uv2\":[";
  sep = "";
  if (baked != entries.end()) {
    for (const auto &uv : baked->second.tri_uv) {
      out << sep << '[' << uv.x << ',' << uv.y << ']';
      sep = ",";
    }
  }
  out << "]}}\n";
  out.close();
  return out.good() && std::rename((path + ".tmp").c_str(), path.c_str()) == 0;
}

} // namespace source1124
