// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_deletion_policy.h"

namespace bl::artist126::deletion {

Policy deletion_policy(std::string_view project_setting)
{
  if (project_setting == "two_way") return Policy::two_way;
  if (project_setting == "restore") return Policy::automatic_restore;
  return Policy::protected_sync;
}

std::optional<PolicyPrompt> policy_prompt(Policy policy)
{
  switch (policy) {
    case Policy::protected_sync:
      return PolicyPrompt{"A linked object was removed from this destination.",
                          {Choice::restore, Choice::unlink}, {"Restore", "Unlink"}};
    case Policy::two_way:
      return PolicyPrompt{"Delete the source object in Blendity?",
                          {Choice::keep_source, Choice::delete_source}, {"Keep Source", "Delete Source"}};
    case Policy::automatic_restore:
      return std::nullopt;
  }
  return std::nullopt;
}

bool accepts_reverse_removal(const DestinationAction &action, const SourceLedger &source,
                             bool unpaused)
{
  return action.effect == Effect::remove_source && action.event.policy == Policy::two_way &&
         source.allows_work(action.event.key, action.event.source_revision, unpaused);
}

}  // namespace bl::artist126::deletion
