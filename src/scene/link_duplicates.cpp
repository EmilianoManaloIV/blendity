// SPDX-License-Identifier: GPL-2.0-or-later
#include "link_duplicates.h"

namespace bl::link_duplicates {
namespace {

bool verified(const Resource &resource)
{
  using artist126::identity::valid_token;
  return resource.origin == Origin::Generated && resource.unchanged &&
         valid_token(resource.native_id) && resource.created_id == resource.native_id &&
         valid_token(resource.delivery) && resource.revision != 0;
}

}  // namespace

Decision reconcile(const link_identity::Scope &trusted, const Resource &active,
                   const Resource &candidate)
{
  if (candidate.quarantined || candidate.origin == Origin::Manual ||
      candidate.origin == Origin::IntentionalCopy) return Decision::Keep;
  if (active.quarantined || !verified(active) || !verified(candidate)) return Decision::Review;

  const auto current = link_identity::keys(trusted, active.target, active.lod);
  const auto observed = link_identity::keys(trusted, candidate.target, candidate.lod);
  if (!current || !observed) return Decision::Review;

  // Instances can share a mesh, even when their placements have different components.
  if (current->binding != observed->binding) return Decision::Keep;
  if (current->level_mesh != observed->level_mesh || active.revision != candidate.revision ||
      active.delivery != candidate.delivery) return Decision::Review;
  if (active.native_id == candidate.native_id) return Decision::Replay;

  // Another renderer, collider or frozen instance may still need this resource.
  return candidate.usage == Usage::Unused ? Decision::Quarantine : Decision::Review;
}

}  // namespace bl::link_duplicates
