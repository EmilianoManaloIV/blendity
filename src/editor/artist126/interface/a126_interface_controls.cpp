// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_interface_controls.h"

namespace bl::artist126::ui126 {

bool visible(const Control &control, Mode mode, bool expanded, bool pinned, bool hidden) {
  return control.critical || (!hidden && (!control.advanced || mode == Mode::Advanced || expanded || pinned));
}

std::string next_focus(const std::vector<Control> &displayed, const std::string &current, bool reverse) {
  const Control *first = nullptr, *previous = nullptr;
  bool found = false;
  for (const Control &control : displayed) {
    if (!control.enabled || control.id.empty()) continue;
    if (!first) first = &control;
    if (found && !reverse) return control.id;
    if (control.id == current) {
      if (reverse && previous) return previous->id;
      found = true;
    }
    previous = &control;
  }
  const Control *wrap = reverse ? previous : first;
  return wrap ? wrap->id : std::string{};
}

}  // namespace bl::artist126::ui126
