// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../app/startup_route.h"
#include "../core/hub_editors.h"

namespace bl::startup {

enum class Prompt { None, Recovery, Installations };
struct Dispatch {
  Result result;
  Prompt prompt = Prompt::None;
  std::string error;
};

// The shell consumes prompts in its existing window. Only direct launches call run_prompt.
Dispatch dispatch_target(const Request &request);
Result run_prompt(const Request &request, Prompt prompt);

using StartEditor = bool (*)(const std::vector<std::string> &);
Dispatch dispatch_installed(const Request &request, const std::vector<hub_editors::Editor> &installed,
                            StartEditor start, bool handed_off);

}  // namespace bl::startup
