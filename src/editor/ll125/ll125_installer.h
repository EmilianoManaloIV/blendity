// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace bl::ll125 {

enum class BridgeAction { Preview, Install, Replace, Restore };
struct BridgeBackup {
  std::string id, label;
};
std::vector<BridgeBackup> bridge_history(const std::string &project, const std::string &engine);
struct BridgeResult {
  bool ok;
  std::string message;
  std::string plan_digest{};  // Only Preview issues a digest of the reviewed inputs.
};

/* Blender takes the selected user extensions directory and actual engine version.
 * Other targets take an explicit project root. Activation runs inside rollback. */
BridgeResult install_bridge(const std::string &bridges, const std::string &engine, const std::string &root,
                            BridgeAction action, const std::string &version = "", const std::function<bool()> &activate = {},
                            const BridgeResult *review = nullptr);
BridgeResult install_bridge(const std::string &bridges, const std::string &engine, const std::string &root,
                            BridgeAction action, const std::string &version, const std::function<bool()> &activate,
                            const BridgeResult *review, const std::string &backup_id);

}  // namespace bl::ll125
