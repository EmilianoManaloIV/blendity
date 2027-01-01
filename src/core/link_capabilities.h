// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <initializer_list>
#include <string>
#include <string_view>

namespace bl::link127 {

enum class Group { Geometry, Image, Lighting, Import };

struct Capability {
  Group group;
  std::string_view key;
  bool supported;
};

using Report = std::array<Capability, 18>;

// Supply Sessions::allows bound to one client and the requested binding. Rebuild
// at async completion so an earlier connection cannot authorize a replacement.
template<class Allows>
Report report(Allows allows, bool png_only) {
  const bool texture = allows("texture126", 1);
  const bool exr = texture && !png_only && allows("hdr126", 1);
  const bool lighting = allows("lighting126", 1);
  return {{
      {Group::Geometry, "geometry126", allows("geometry126", 1)},
      {Group::Geometry, "collision126", allows("collision126", 1)},
      {Group::Geometry, "recovery126", allows("recovery126", 1)},
      {Group::Geometry, "managed127", allows("managed127", 1)},
      {Group::Image, "texture126", texture},
      {Group::Image, "jpeg", texture && !png_only && allows("jpeg", 1)},
      {Group::Image, "hdr126", exr},
      {Group::Image, "exrzip", exr && allows("exrzip", 1)},
      {Group::Image, "alpha126", texture && allows("alpha126", 1)},
      {Group::Image, "edge4096", texture && allows("edge4096", 1)},
      {Group::Image, "edge8192", texture && allows("edge8192", 1)},
      {Group::Lighting, "lights", allows("lights", 1)},
      {Group::Lighting, "lighting126", lighting},
      {Group::Lighting, "volumes126", lighting && allows("volumes126", 1)},
      {Group::Lighting, "atlas", allows("atlas", 1)},
      {Group::Lighting, "bake127", allows("bake127", 1)},
      {Group::Import, "auto127", allows("auto127", 1)},
      {Group::Import, "enforce127", allows("enforce127", 1)},
  }};
}

inline bool supports(const Report &rows, std::string_view key) {
  for (const auto &row : rows)
    if (row.key == key) return row.supported;
  return false;
}

struct Decision {
  bool supported;
  std::string reason;
};

// Validate the entire operation before touching the last complete result.
// The caller owns payload checks, permissions and native commit success.
template<class Commit>
Decision apply_if_supported(const Report &rows, std::initializer_list<std::string_view> required, Commit commit) {
  if (!required.size()) return {false, "Choose at least one receiver feature."};
  for (auto key : required) {
    if (!supports(rows, key))
      return {false, "Receiver unavailable or missing feature " + std::string(key) + ". Kept the previous result."};
  }
  commit();
  return {true, {}};
}

}  // namespace bl::link127
