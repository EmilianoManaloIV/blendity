// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../deletion/a126_deletion_clip.h"
#include <algorithm>

namespace bl::artist126::recoverywire {

// Under the clip mutex. The worker owns its immutable snapshot through the send check.
template<class Job, class Queue, class Pending, class Deferred, class Cache>
void retire_clips(uint64_t id, const Job *&active, Queue &order, Pending &pending,
                  Deferred &deferred, Cache &clips) {
  auto invalidate = [&](const Job &job) {
    if (!deletion::clip_references(job, id)) return false;
    auto seen = clips.find(job.root);
    if (seen != clips.end()) seen->second.clip.reset();
    return true;
  };
  if (active && invalidate(*active)) active = nullptr;
  deferred.erase(std::remove_if(deferred.begin(), deferred.end(), invalidate), deferred.end());
  order.erase(std::remove_if(order.begin(), order.end(), [&](uint64_t root) {
    auto job = pending.find(root);
    if (job == pending.end()) return true;
    if (!invalidate(job->second)) return false;
    pending.erase(job);
    return true;
  }), order.end());
}

}  // namespace bl::artist126::recoverywire
