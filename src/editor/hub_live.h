// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "hub_shell.h"
#include "ll125/ll125_installer.h"

namespace bl::hub {

struct BridgeTarget {
  std::string bridges, engine, folder, blender_version;
  ll125::BridgeResult preview() const;
  ll125::BridgeResult apply(const ll125::BridgeResult &review, ll125::BridgeAction action) const;
};

std::string bridge_summary(const std::string &bridges, const std::string &engine);

}  // namespace bl::hub
