// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "model.h"
#include <map>
#include <string>
#include <string_view>

namespace bl {
class Scene;
namespace vg124 {

// Empty means no registry. "invalid" signals an unsavable registry and must abort the save.
std::string save_volumes(const Scene &scene);
bool load_volumes(std::string_view data, Scene &scene, std::string &error);
// Copies only mapped owners. Source and destination may be the same scene.
bool copy_volumes(const Scene &source, Scene &destination, const std::map<OwnerId, OwnerId> &owners,
                  std::string &error);

}  // namespace vg124
}  // namespace bl
