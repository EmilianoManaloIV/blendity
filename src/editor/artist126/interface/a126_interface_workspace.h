// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_interface_controls.h"

#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace bl::artist126::ui126 {

// Local preferences scoped by stable workspace and panel keys.
class WorkspaceLayout {
 public:
  bool pinned(const std::string &workspace, const std::string &panel, const std::string &id) const;
  bool hidden(const std::string &workspace, const std::string &panel, const std::string &id) const;
  bool set_pinned(const std::string &workspace, const std::string &panel, const std::string &id, bool pinned);
  bool set_hidden(const std::string &workspace, const std::string &panel, const std::string &id, bool hidden);
  bool reset(const std::string &workspace, const std::string &panel);

  // Pointers refer to the supplied controls. Missing controls keep their preferences.
  std::vector<const Control *> ordered(const std::string &workspace, const std::string &panel,
                                      const std::vector<Control> &controls) const;
  bool move(const std::string &workspace, const std::string &panel, const std::vector<Control> &controls,
            const std::string &id, int direction);

  // Empty is the legacy default. Invalid payloads leave the current layout intact.
  std::string save() const;
  bool load(std::string_view value);

 private:
  struct Panel {
    std::set<std::string> pins, hidden;
    std::vector<std::string> order;
    bool empty() const { return pins.empty() && hidden.empty() && order.empty(); }
  };
  using Key = std::pair<std::string, std::string>;
  std::map<Key, Panel> panels_;
  const Panel *find(const std::string &workspace, const std::string &panel) const;
  bool set_flag(const Key &key, const std::string &id, bool value, std::set<std::string> Panel::*flags);
};

}  // namespace bl::artist126::ui126
