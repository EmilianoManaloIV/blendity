// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_components_review.h"

#include "a126_components_picker.h"
#include "../../../scene/scene.h"

#include <algorithm>
#include <unordered_set>
#include <utility>

namespace bl::artist126::components {
namespace {

const Component *copy_source(const Review &plan, const std::vector<GameObject *> &targets) {
  for (const auto *target : targets) {
    if (!target || target->id != plan.source) continue;
    if (plan.index >= target->components.size()) return nullptr;
    const auto *component = target->components[plan.index].get();
    return component && component->is_modifier() && component->type_name() == plan.name ? component : nullptr;
  }
  return nullptr;
}

bool same_row(const ReviewRow &left, const ReviewRow &right) {
  return left.id == right.id && left.name == right.name && left.reason == right.reason;
}

}  // namespace

Review review(const std::vector<GameObject *> &targets, const std::string &name,
              uint64_t scene, uint64_t revision, bool locked, uint64_t source,
              std::size_t index, const std::vector<uint64_t> &locked_ids) {
  Review plan;
  plan.name = name;
  plan.source = source;
  plan.scene = scene;
  plan.revision = revision;
  plan.index = index;
  const Component *component = source ? copy_source(plan, targets) : nullptr;
  if (source && !component) return {};

  const std::unordered_set<uint64_t> per_object_locks(locked_ids.begin(), locked_ids.end());
  std::unordered_set<uint64_t> seen;
  seen.reserve(targets.size());
  plan.rows.reserve(targets.size());
  for (const auto *target : targets) {
    if (!target || !target->id || !seen.insert(target->id).second) return {};
    if (target->id == source) {
      plan.source_position = plan.rows.size();
      continue;
    }
    const bool target_locked = locked || per_object_locks.count(target->id) != 0;
    RuleResult result = component ? check_paste(*target, *component, target_locked) :
                                    check_choice(*target, name, target_locked);
    if (result.allowed()) ++plan.compatible;
    plan.rows.push_back({target->id, target->name, std::move(result.reason)});
  }
  return plan;
}

bool apply_review(const Review &plan, const std::vector<GameObject *> &targets,
                  uint64_t scene, uint64_t revision, bool locked, bool confirmed,
                  const std::vector<uint64_t> &locked_ids) {
  if (!confirmed || !plan.compatible || plan.scene != scene || plan.revision != revision) return false;

  // The confirmation covers the same targets and eligibility the user just saw.
  const Review current = review(targets, plan.name, scene, revision, locked, plan.source, plan.index, locked_ids);
  if (current.source_position != plan.source_position || current.compatible != plan.compatible ||
      !std::equal(current.rows.begin(), current.rows.end(), plan.rows.begin(), plan.rows.end(), same_row))
    return false;

  const Component *component = plan.source ? copy_source(plan, targets) : nullptr;
  bool changed = false;
  auto row = current.rows.begin();
  for (auto *target : targets) {
    if (target->id == plan.source) continue;
    const bool compatible = row++->reason.empty();
    if (!compatible) continue;
    if (component ? paste_component(*target, *component, false) != nullptr : apply_choice(*target, plan.name, false))
      changed = true;
  }
  return changed;
}

}  // namespace bl::artist126::components
