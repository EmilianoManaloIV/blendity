// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_components_rules.h"

#include "../../../scene/ac123/save.h"
#include "../../../scene/blockout_object.h"
#include "../../../scene/blockout_piece_stack.h"
#include "../../../scene/colliders.h"
#include "../../../scene/scene.h"
#include "../../../scene/spring_bones.h"
#include "../../../scene/stroke_object.h"

#include <algorithm>
#include <string_view>

namespace bl::artist126::components {
namespace {

using Candidates = std::vector<std::unique_ptr<Component>>;

RuleResult locked_target() { return {RuleStatus::TargetLocked, "Object is locked."}; }
RuleResult unknown_type() { return {RuleStatus::UnknownComponent, "Component type is unavailable."}; }

const Component *find_type(const Candidates &components, std::string_view type) {
  for (const auto &component : components)
    if (component && type == component->type_name()) return component.get();
  return nullptr;
}

std::unique_ptr<Component> make_candidate(const std::string &type) {
  const auto *info = find_component_info(type);
  return info && info->create ? info->create() : nullptr;
}

RuleResult check_candidate(const GameObject &target, const Component &candidate, const Candidates &batch) {
  const std::string_view type = candidate.type_name();
  const auto *info = find_component_info(candidate.type_name());
  if (!info || !info->create) return unknown_type();

  if (candidate.unique()) {
    const auto matches = [type](const auto &component) {
      return component && type == component->type_name();
    };
    if (find_type(target.components, type) || std::count_if(batch.begin(), batch.end(), matches) > 1)
      return {RuleStatus::Duplicate, "Object already has " + std::string(type) + "."};
  }

  const auto find = [&](std::string_view name) {
    const Component *existing = find_type(target.components, name);
    return existing ? existing : find_type(batch, name);
  };
  const auto *filter = dynamic_cast<const MeshFilter *>(find(MeshFilter::kName));
  if (candidate.is_modifier()) {
    if (const auto *leaf = target.get<BlockoutLeaf>(); leaf && leaf->copy > 0 && !leaf->made_by.empty() &&
        target.parent && leaf->made_by == std::to_string(target.parent->id))
      return {RuleStatus::Incompatible, "Edit the modifier stack on the original opening part."};
    if (const auto *piece = target.get<BlockoutPiece>()) {
      std::string reason = blockout_piece_modifier_refusal(candidate.type_name());
      if (reason.empty()) reason = blockout_piece_stack_refusal(*piece);
      if (reason.empty()) return {};
      return {RuleStatus::Incompatible, std::move(reason)};
    }
    if (!filter && find(Light::kName)) {
      if (type == ArrayModifier::kName || type == CurveModifier::kName || type == MirrorModifier::kName) return {};
      return {RuleStatus::Incompatible, "Lights support Array, Curve and Mirror."};
    }
  }

  if (type == CompoundColliderComponent::kName) {
    if (!filter || !filter->mesh) return {RuleStatus::MissingDependency, "Auto Colliders requires a mesh."};
    return {RuleStatus::Incompatible, "Use Auto Colliders to fit and apply shapes to this object."};
  }
  if (type == BlockoutLeaf::kName || type == BlockoutBaked::kName)
    return {RuleStatus::Incompatible, "This component is managed by Blockout."};
  if (type == BlockoutPiece::kName && !blockout_of_piece(target))
    return {RuleStatus::MissingDependency, "A Blockout piece needs a parent Blockout."};
  if (type == CameraFilters::kName && !find(Camera::kName))
    return {RuleStatus::MissingDependency, "Camera Filters requires a Camera."};
  if ((type == IKConstraint::kName || type == SpringBone::kName) && !find(Bone::kName))
    return {RuleStatus::MissingDependency, "This component requires a Bone."};

  const auto *compound = dynamic_cast<const CompoundColliderComponent *>(find(CompoundColliderComponent::kName));
  const auto *body = dynamic_cast<const Rigidbody *>(&candidate);
  if (body && body->enabled && compound && compound->enabled && !find(ColliderComponent::kName)) {
    ac123::Compound decoded;
    if (!ac123::decode_compound(compound->data, target.id, decoded) || !decoded.moving)
      return {RuleStatus::Incompatible, "Refit or remove the static Auto Collider before adding a Rigidbody."};
  }
  const auto *collider = dynamic_cast<const ColliderComponent *>(&candidate);
  if (collider && compound)
    return {RuleStatus::Incompatible, "Remove the Auto Collider before adding a single Collider."};
  if (collider && (collider->shape < int(ColliderShape::Box) || collider->shape > int(ColliderShape::Mesh)))
    return {RuleStatus::Incompatible, "Collider shape is unavailable."};
  const bool mesh_shape = collider &&
                          (collider->shape == int(ColliderShape::Convex) || collider->shape == int(ColliderShape::Mesh));
  if ((candidate.is_modifier() || mesh_shape || type == Outline::kName || type == CameraFlatten::kName ||
       type == ViewAngleShapes::kName || type == PlanarReflection::kName || type == LODGroupComponent::kName) &&
      (!filter || !filter->mesh))
    return {RuleStatus::MissingDependency, "This component requires a mesh."};
  if (type == Strokes::kName && !filter && !find_type(batch, MeshRenderer::kName))
    return {RuleStatus::MissingDependency, "This component requires a Mesh Filter to hold its generated geometry."};
  return {};
}

RuleResult check_batch(const GameObject &target, const Candidates &batch, bool locked) {
  if (locked) return locked_target();
  if (batch.empty()) return unknown_type();
  for (const auto &candidate : batch) {
    if (!candidate || candidate->owner) return unknown_type();
    RuleResult result = check_candidate(target, *candidate, batch);
    if (!result.allowed()) return result;
  }
  return {};
}

Component *insert_candidate(GameObject &target, std::unique_ptr<Component> candidate) {
  if (std::string_view(candidate->type_name()) == MeshRenderer::kName && !target.mesh_filter()) target.add<MeshFilter>();
  return target.add_component(std::move(candidate));
}

}  // namespace

RuleResult check_add(const GameObject &target, const std::string &type, bool locked) {
  if (locked) return locked_target();
  auto candidate = make_candidate(type);
  return candidate ? check_candidate(target, *candidate, {}) : unknown_type();
}

RuleResult check_paste(const GameObject &target, const Component &source, bool locked) {
  return locked ? locked_target() : check_candidate(target, source, {});
}

RuleResult check_preset(const GameObject &target, const std::vector<std::string> &types, bool locked) {
  if (locked) return locked_target();
  Candidates batch;
  batch.reserve(types.size());
  for (const auto &type : types) batch.push_back(make_candidate(type));
  return check_batch(target, batch, false);
}

Component *add_component(GameObject &target, const std::string &type, bool locked) {
  if (locked) return nullptr;
  auto candidate = make_candidate(type);
  if (!candidate || !check_candidate(target, *candidate, {}).allowed()) return nullptr;
  return insert_candidate(target, std::move(candidate));
}

Component *paste_component(GameObject &target, const Component &source, bool locked) {
  if (!check_paste(target, source, locked).allowed()) return nullptr;
  return insert_candidate(target, source.clone());
}

bool apply_preset(GameObject &target, Candidates candidates, bool locked) {
  if (!check_batch(target, candidates, locked).allowed()) return false;
  // An explicitly supplied filter can carry mesh data. Add it before a renderer can supply the default.
  for (auto &candidate : candidates)
    if (std::string_view(candidate->type_name()) == MeshFilter::kName) target.add_component(std::move(candidate));
  for (auto &candidate : candidates)
    if (candidate) insert_candidate(target, std::move(candidate));
  return true;
}

}  // namespace bl::artist126::components
