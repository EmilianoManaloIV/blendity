// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_workspace.h"

namespace bl::ll125 {

static std::string lower_ascii(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return s;
}

bool Workspace::select(const std::string &key) {
  for (size_t i = 0; i < apps.size(); ++i) {
    if (lower_ascii(key) != lower_ascii(apps[i])) continue;
    active = i;
    return true;
  }
  return false;
}

std::array<WorkspaceCard, 4> Workspace::cards(const std::vector<std::string> &names, size_t queued_bytes,
                                               const std::string &listener_error) {
  std::array<WorkspaceCard, 4> result;
  for (size_t i = 0; i < apps.size(); ++i) {
    auto &card = result[i];
    card.app = apps[i];
    for (const auto &name : names) {
      if (lower_ascii(name.substr(0, name.find(' '))) != lower_ascii(card.app)) continue;
      card.clients.push_back(lower_ascii(name) == lower_ascii(card.app) ? "Version unknown" : name);
    }
    if (!listener_error.empty()) card.error = "Listener: " + listener_error;
    if (card.clients.empty()) continue;
    // The legacy sender measures only the combined transport queue, never receiver completion.
    if (names.size() == 1 || queued_bytes == 0)
      card.pending = "All: " + std::to_string(queued_bytes) + " B queued";
    else
      card.pending = "Per-peer queue unknown";
    if (card.error.empty()) card.error = "Errors: unreported";
  }
  return result;
}

}  // namespace bl::ll125
