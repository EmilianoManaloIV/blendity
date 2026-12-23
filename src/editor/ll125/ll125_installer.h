// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <string>

namespace bl::ll125 {

enum class BridgeAction { Preview, Install, Replace };
struct BridgeResult {
  bool ok;
  std::string message;
};

/* Blender takes the selected user extensions directory and actual engine version.
 * Other targets take an explicit project root. Activation runs inside rollback. */
BridgeResult install_bridge(const std::string &bridges, const std::string &engine, const std::string &root,
                            BridgeAction action, const std::string &version = "", const std::function<bool()> &activate = {});

}  // namespace bl::ll125
