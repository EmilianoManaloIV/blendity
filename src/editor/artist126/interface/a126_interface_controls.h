// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

namespace bl::artist126::ui126 {

enum class Mode { Simple, Advanced };

struct Control {
  std::string id, label, detail;
  bool advanced = false, critical = false, enabled = true;
};

bool visible(const Control &control, Mode mode, bool expanded, bool pinned = false, bool hidden = false);

// The caller supplies the displayed controls in drawing order.
std::string next_focus(const std::vector<Control> &displayed, const std::string &current, bool reverse = false);

}  // namespace bl::artist126::ui126
