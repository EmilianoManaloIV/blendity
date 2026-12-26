// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_git_defaults.h"

#include <string_view>

namespace bl::artist126::git {

enum class Scope { All, Project, Feature };

std::optional<Scope> scope_from_setting(std::string_view value);
std::string_view scope_setting(Scope scope);

struct ScopeRequest {
  Scope scope = Scope::All;
  std::string project_prefix, feature;
  // Optional asset classifications and reference edges supplied by the editor.
  std::map<std::string, std::string> features;
  std::map<std::string, std::vector<std::string>> dependencies;
  std::vector<std::string> excluded;
};

struct ScopePreview {
  Selection selection;
  std::vector<std::string> related_metadata, dependencies, outside_project;
};

ScopePreview preview_scope(const project_git::Result& status, const ScopeRequest& request);

}  // namespace bl::artist126::git
