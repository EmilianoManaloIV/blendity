// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_components_picker.h"

#include "../../../scene/blockout_object.h"
#include "../../../scene/colliders.h"
#include "../../../scene/scene.h"

#include <cmath>
#include <string_view>

namespace bl::artist126::components {
namespace {

constexpr char kPhysicsDoor[] = "Physics Door";
constexpr char kAutoColliders[] = "Auto Colliders";
constexpr char kRetroFilterAlias[] = "Retro Console Filter";

const Mesh *source_mesh(const GameObject &target) {
  const auto *filter = target.mesh_filter();
  return filter ? filter->mesh.get() : nullptr;
}

bool finite(Vec3 value) {
  return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

RuleResult check_physics_door(const GameObject &target) {
  const auto *leaf = target.get<BlockoutLeaf>();
  if (!leaf || leaf->kind != kPartKindLeaf)
    return {RuleStatus::Incompatible, "Physics Door requires a door leaf."};
  const Mesh *mesh = source_mesh(target);
  if (!mesh || mesh->positions.empty())
    return {RuleStatus::MissingDependency, "Physics Door requires a mesh."};
  return check_preset(target, {ColliderComponent::kName, Rigidbody::kName}, false);
}

bool fit_physics_door(ColliderComponent &collider, const Mesh &mesh) {
  for (Vec3 position : mesh.positions)
    if (!finite(position)) return false;
  fit_collider(collider, mesh);
  const Vec3 size = collider.size;
  return finite(collider.center) && finite(size) && size.x > 0 && size.y > 0 && size.z > 0;
}

bool apply_physics_door(GameObject &target) {
  if (!check_physics_door(target).allowed()) return false;
  auto collider = std::make_unique<ColliderComponent>();
  // Fit before inserting either component so invalid or stale geometry cannot leave a partial preset.
  if (!fit_physics_door(*collider, *source_mesh(target))) return false;
  collider->fit = false;  // Keep the fitted source mesh dimensions when the Inspector opens.
  auto body = std::make_unique<Rigidbody>();
  body->is_kinematic = true;
  body->use_gravity = false;
  std::vector<std::unique_ptr<Component>> preset;
  preset.push_back(std::move(collider));
  preset.push_back(std::move(body));
  return apply_preset(target, std::move(preset), false);
}

}  // namespace

RuleResult check_choice(const GameObject &target, const std::string &name, bool locked) {
  if (name != kPhysicsDoor && name != kAutoColliders && name != kRetroFilterAlias)
    return check_add(target, name, locked);
  if (locked) return {RuleStatus::TargetLocked, "Object is locked."};
  if (name == kRetroFilterAlias) {
    if (!target.camera()) return {RuleStatus::MissingDependency, "Camera Filters requires a Camera."};
    return target.get<CameraFilters>() ? RuleResult{} : check_add(target, CameraFilters::kName, false);
  }
  if (name == kPhysicsDoor) {
    RuleResult result = check_physics_door(target);
    if (!result.allowed()) return result;
    ColliderComponent collider;
    if (!fit_physics_door(collider, *source_mesh(target)))
      return {RuleStatus::Incompatible, "Physics Door needs a mesh with finite, nonzero dimensions."};
    return {};
  }
  const Mesh *mesh = source_mesh(target);
  if (!mesh || mesh->positions.empty())
    return {RuleStatus::MissingDependency, "Auto Colliders requires a mesh."};
  return {};
}

bool apply_choice(GameObject &target, const std::string &name, bool locked) {
  if (name != kPhysicsDoor && name != kAutoColliders && name != kRetroFilterAlias)
    return add_component(target, name, locked) != nullptr;
  if (locked || name == kAutoColliders) return false;
  if (name == kPhysicsDoor) return apply_physics_door(target);
  if (!check_choice(target, name, false).allowed()) return false;
  auto *stack = target.get<CameraFilters>();
  if (!stack) stack = static_cast<CameraFilters *>(add_component(target, CameraFilters::kName, false));
  return stack && stack->add(RetroConsoleFilter::kName);
}

std::vector<std::string> picker_extras(const GameObject &target, const std::string &lowercase_search) {
  const bool physics_door = std::string_view("physics door").find(lowercase_search) != std::string_view::npos;
  const bool auto_colliders = std::string_view("auto colliders").find(lowercase_search) != std::string_view::npos;
  const bool suggest_auto = physics_door && auto_colliders &&
                            check_choice(target, kAutoColliders, false).allowed() &&
                            !target.get<ColliderComponent>() && !target.get<CompoundColliderComponent>() &&
                            !check_physics_door(target).allowed();
  std::vector<std::string> choices;
  if (auto_colliders && suggest_auto) choices.emplace_back(kAutoColliders);
  if (physics_door) choices.emplace_back(kPhysicsDoor);
  if (auto_colliders && !suggest_auto) choices.emplace_back(kAutoColliders);
  return choices;
}

}  // namespace bl::artist126::components
