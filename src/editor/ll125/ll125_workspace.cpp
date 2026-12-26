// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_workspace.h"
#include "ll125_streaming.h"
#include "../../scene/scene.h"

#include <filesystem>
#include <fstream>
#include <random>

namespace bl::ll125 {
namespace {
namespace disk = std::filesystem;

// An explicit opt-in beside a saved project scene. Never adopt a linked marker,
// overwrite an existing identity or create anything on discovery.
disk::path marker(const Workspace &ws) {
  if (ws.path.empty() || ws.project.empty()) return {};
  std::error_code ec;
  const auto file = disk::canonical(disk::u8path(ws.path), ec);
  if (ec || !disk::is_regular_file(file, ec)) return {};
  const auto root = disk::canonical(disk::u8path(ws.project), ec);
  if (ec || !disk::is_directory(root, ec)) return {};
  const auto rel = file.lexically_relative(root);
  if (rel.empty() || *rel.begin() == "..") return {};
  auto dir = file;
  dir += ".ll125";
  return dir;
}

std::string read_token(const disk::path &dir) {
  std::error_code ec;
  if (dir.empty() || !disk::is_directory(disk::symlink_status(dir, ec))) return {};
  const auto path = dir / "identity";
  if (!disk::is_regular_file(disk::symlink_status(path, ec)) || disk::file_size(path, ec) != 32) return {};
  std::string id(32, ' ');
  std::ifstream input(path, std::ios::binary);
  if (!input.read(id.data(), 32) || id.find_first_not_of("0123456789abcdef") != std::string::npos) return {};
  return id;
}
}  // namespace

void Workspace::scope(const std::string &root, const std::string &file, uint64_t id) {
  if (generation == id && project == root && path == file) return;
  if (loading) loading->cancel = true;
  const auto selected = active;
  *this = Workspace{};
  active = selected;
  project = root;
  path = file;
  generation = id;
  token = read_token(marker(*this));
}

bool Workspace::enable_identity() {
  if (!token.empty()) {
    const bool valid = token == read_token(marker(*this));
    if (!valid) notice = "Scene identity changed outside the editor. Reopen this scene.";
    return valid;
  }
  const auto dir = marker(*this);
  notice = "Save inside the project before enabling persistent identity.";
  if (dir.empty()) return false;
  notice = "Cannot create scene identity. Existing markers are never overwritten.";
  std::error_code ec;
  if (!disk::create_directory(dir, ec)) return false;
  std::string id;
  std::random_device random;
  for (int i = 0; i < 32; ++i) id += "0123456789abcdef"[random() & 15];
  std::ofstream out(dir / "identity", std::ios::binary);
  out << id;
  out.close();
  if (!out || read_token(dir) != id) return false;
  token = id;
  notice.clear();
  return true;
}

bool Workspace::editing(const SessionStatus &peer) const {
  return !token.empty() && peer.binding.scene == token && peer.offer.ready &&
         peer.binding.peer == peer.offer.peer && matches(peer.binding, peer.binding) &&
         preset_session == peer.binding.session && preset_peer == peer.binding.peer;
}

std::string Workspace::preset_blocker(const SessionStatus &peer, const Scene &scene) const {
  if (!editing(peer)) return "Load the preset again for this connection.";
  if (!draft.valid()) return "Check the scope, filters, renderer, quality and budgets.";
  if (!peer.transport && (draft.cpu_percent || draft.memory_mib || draft.bandwidth_kib_s))
    return "Budgets require transport v1. Use zero to inherit.";
  if (draft.scope == "scene") return {};
  if (!peer.persistent || !peer.transport || !check(peer.offer, "assets", 1).supported ||
      !check(peer.offer, "ack", 1).supported || !draft.allows("assets"))
    return "Regions require a persistent scene, enabled assets and transport, assets and ack v1.";
  if (draft.scope == "room" || draft.scope == "collection") {
    if (reselect_root) return "Object IDs are scene-local. Select a root and click Room root or Collection root.";
    if (!scene.find(draft.scope_id)) return "Root missing. Select another hierarchy root.";
  }
  int x, z;
  if (draft.scope == "cell" && !streaming::cell_coordinates(draft.scope_id, x, z))
    return "Invalid cell. Choose new coordinates.";
  return {};
}

bool Workspace::apply_preset(Sessions &sessions, const SessionStatus &peer, const Scene &scene) {
  notice = preset_blocker(peer, scene);
  if (!notice.empty()) return false;
  if (token != read_token(marker(*this))) {
    notice = "Scene identity changed. Reopen the scene.";
    return false;
  }
  if (!sessions.preset(peer.client, peer.binding, draft)) {
    notice = "Preset declined. Check the connection, finish pending transfers or raise the memory limit.";
    return false;
  }
  notice = "Sender accepted " + draft.scope + " for " + preset_peer + " this session. Legacy sync continues.";
  return true;
}

bool Workspace::preset(const SessionStatus &peer, bool save) {
  notice = "Requires a ready peer bound to this saved scene.";
  if (token.empty() || peer.binding.scene != token || !peer.offer.ready || peer.offer.peer != peer.binding.peer ||
      !matches(peer.binding, peer.binding)) return false;
  if (save) {
    if (token != read_token(marker(*this)) || !editing(peer) ||
        !presets::save(project, peer.binding.peer, draft, notice)) return false;
    notice = "Saved to project. Apply separately to change this session.";
    return true;
  }
  preset_session.clear();
  auto state = presets::load(project, peer.binding.peer, draft, notice);
  if (state == presets::Status::Error) return false;
  preset_session = peer.binding.session;
  preset_peer = peer.binding.peer;
  reselect_root = draft.scope == "room" || draft.scope == "collection";
  cell_x = cell_z = 0;
  if (draft.scope == "cell") streaming::cell_coordinates(draft.scope_id, cell_x, cell_z);
  notice = state == presets::Status::Saved ? "Loaded draft. Apply to change this session." : "Inherited draft. Apply to change this session.";
  return true;
}

bool Workspace::transfer(Sessions &sessions, const SessionStatus &peer, bool pause) const {
  return peer.transport && peer.paused != pause && sessions.pause(peer.client, peer.binding, pause);
}


static std::string lower_ascii(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return s;
}

bool Workspace::select(const std::string &key) {
  for (size_t i = 0; i < apps.size(); ++i) {
    if (lower_ascii(key) != lower_ascii(apps[i])) continue;
    if (active != i) {
      notice.clear();
      preset_session.clear();
      confirm_bake = false;
    }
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
