// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_workspace.h"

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

bool Workspace::preset(const SessionStatus &peer, bool save) {
  notice = "Requires a ready peer bound to this saved scene.";
  if (token.empty() || peer.binding.scene != token || !peer.offer.ready || peer.offer.peer != peer.binding.peer ||
      !matches(peer.binding, peer.binding)) return false;
  if (save) {
    if (token != read_token(marker(*this)) || preset_session != peer.binding.session ||
        !presets::save(project, peer.binding.peer, draft, notice)) return false;
    notice = "Project preset saved.";
    return true;
  }
  preset_session.clear();
  auto state = presets::load(project, peer.binding.peer, draft, notice);
  if (state == presets::Status::Error) return false;
  preset_session = peer.binding.session;
  notice = state == presets::Status::Saved ? "Loaded project preset." : "Using inherited settings.";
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
