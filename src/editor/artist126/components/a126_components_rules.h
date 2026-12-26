// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace bl {
struct Component;
class GameObject;
}

namespace bl::artist126::components {

enum class RuleStatus { Allowed, TargetLocked, UnknownComponent, Duplicate, MissingDependency, Incompatible };

struct RuleResult {
  RuleStatus status = RuleStatus::Allowed;
  std::string reason;
  bool allowed() const { return status == RuleStatus::Allowed; }
};

RuleResult check_add(const GameObject &target, const std::string &type, bool locked);
RuleResult check_paste(const GameObject &target, const Component &source, bool locked);
// The name-based check uses factory defaults. Apply validates the actual preset payload.
RuleResult check_preset(const GameObject &target, const std::vector<std::string> &types, bool locked);

// The caller resolves current edit permissions and owns the Undo boundary.
Component *add_component(GameObject &target, const std::string &type, bool locked);
Component *paste_component(GameObject &target, const Component &source, bool locked);
bool apply_preset(GameObject &target, std::vector<std::unique_ptr<Component>> candidates, bool locked);

}  // namespace bl::artist126::components
