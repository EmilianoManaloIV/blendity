// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../core/project_git.h"
#include "a126_branch_barrier.h"

namespace bl::artist126::branch {

using Execute = std::function<project_git::Result(const project_git::Request &, const std::atomic<bool> *)>;

struct ActionPreview {
  bool ok = false, stale = false;
  std::string error, source, target;
  AssetDelta delta;
};

// Decode Git diff --name-status -z --no-renames. On failure leave delta untouched.
bool parse_asset_delta(std::string_view data, AssetDelta &delta);
ActionPreview preview_action(project_git::Request request, const Execute &execute, const std::atomic<bool> *cancel);
ActionPreview actual_delta(project_git::Request request, std::string source, const Execute &execute,
                           const std::atomic<bool> *cancel);

}  // namespace bl::artist126::branch
