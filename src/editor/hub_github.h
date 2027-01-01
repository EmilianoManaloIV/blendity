// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_github.h"
#include "../core/repository_state.h"

namespace bl::hub::github {

project_github::Result clone(const project_github::Request &request, const std::atomic<bool> *cancel,
                             const project_github::Commands *commands = nullptr);
std::optional<project_git::Request> checkout(const project_git::RepositoryState &state,
                                             const std::string &unopened_clone, size_t index);
std::string summary(const project_git::RepositoryState &state);

}  // namespace bl::hub::github
