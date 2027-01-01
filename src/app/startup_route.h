// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/core.h"

#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace bl::hub { struct MeshReview; }

namespace bl::startup {

struct Request {
  std::string project, scene;
  float scale = 0.0f;
  std::string layout = {};
  // Only the Hub can supply this. Command-line arguments carry no restore intent.
  std::shared_ptr<const hub::MeshReview> review = {};
};

enum class Action { Cancel, Open, Handled, Error };
struct Result {
  Action action = Action::Cancel;
  std::string project, scene;
};

// The Projects window and direct file resolver both finish before Editor construction.
// Open means this process owns the selected project. Handled means another editor took it.
Result run_projects(const Request &request);
Result open_target(const Request &request);

using Resolve = Result (*)(const Request &);

// Only interactive launches reach this point. Rebuild the editor arguments so a
// recovery choice cannot be overridden by a stale --scene or --project-home.
inline Action route(const std::vector<std::string> &args, Resolve projects, Resolve direct,
                    std::vector<std::string> &editor_args) {
  editor_args.clear();
  if (args.empty()) return Action::Error;
  std::vector<std::string> options{args.front()};
  Request request;
  bool home = false, handoff = false, named_project = false;
  for (size_t i = 1; i < args.size(); ++i) {
    const auto &arg = args[i];
    if (arg == "--editor-handoff") {
      if (handoff) return Action::Error;
      handoff = true;
      continue;  // H8 reads the original launch arguments to prevent a second handoff.
    }
    if (arg == "--project-home") {
      home = true;
      continue;
    }
    if (arg == "--libs" || arg == "--no-libs") continue;  // consumed by launch::hand_over
    if (arg == "--layout" || arg == "--scale" || arg == "--lesson" || arg == "--hci-log") {
      if (++i == args.size() || args[i].rfind("--", 0) == 0) return Action::Error;
      if (arg == "--layout") {
        if (args[i].empty() || args[i].find('\0') != std::string::npos) return Action::Error;
        request.layout = args[i];  // Keep both named workspaces and raw dock layouts.
      }
      options.push_back(arg);
      options.push_back(args[i]);
      if (arg == "--scale") {
        request.scale = (float)std::atof(args[i].c_str());
        if (!std::isfinite(request.scale) || request.scale <= 0) return Action::Error;
      }
      continue;
    }
    if (arg == "--project") named_project = true;
    const bool named = arg == "--project" || arg == "--scene";
    if (named && ++i == args.size()) return Action::Error;
    const auto &path = args[i];
    if (path.empty() || path.rfind("--", 0) == 0) return Action::Error;
    const auto ext = to_lower(fs::extension(path));
    if (!named && ext != ".project" && ext != ".scene") return Action::Error;
    auto &target = (named ? arg == "--scene" : ext == ".scene") ? request.scene : request.project;
    if (!target.empty()) return Action::Error;
    target = path;
  }

  if (handoff && (!named_project || home)) return Action::Error;
  const bool show = home || (request.project.empty() && request.scene.empty());
  const Result result = (show ? projects : direct)(request);
  if (result.action != Action::Open) return result.action;
  if (result.project.empty() || !fs::is_dir(result.project)) return Action::Error;
  options.insert(options.end(), {"--project", result.project});
  if (!result.scene.empty()) {
    if (!fs::exists(result.scene) || fs::is_dir(result.scene)) return Action::Error;
    options.insert(options.end(), {"--scene", result.scene});
  }
  editor_args.swap(options);
  return Action::Open;
}

}  // namespace bl::startup
