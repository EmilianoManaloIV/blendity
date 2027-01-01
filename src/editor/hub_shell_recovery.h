// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "common_controls.h"
#include "history_session.h"
#include "hub_recovery.h"
#include "ll125/ll125_workspace.h"
#include "reference_session.h"
#include "artist126/revisionwire/a126_revisionwire_provider.h"
#include "../core/hash.h"
#include "../core/net.h"
#include "../core/hub_projects.h"
#include "../core/project_files.h"
#include "../scene/scene.h"

#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <future>
#include <mutex>

namespace bl::hub::closed_scene {
namespace disk = std::filesystem;
namespace wire = artist126::revisionwire;

// Provider::open advances the revision ceiling. Keep that private and stage
// immutable reference files so a live replacement cannot change the input.
struct Visit {
  using Copies = std::map<disk::path, std::string>;
  disk::path scratch, live;
  Copies staged;
  std::string registry, snapshot;
  wire::Provider provider;

  ~Visit() {
    if (scratch.empty()) return;
    std::error_code ec;
    disk::remove_all(scratch, ec);
  }

  bool prepare(const std::string &storage, const std::string &root, const std::string &file) {
    ll125::Workspace ws;
    ws.scope(root, file, 1);
    if (ws.token.empty()) return false;
    const auto base = disk::u8path(storage);
    if (!disk::is_directory(disk::symlink_status(base))) return false;
    // Same canonical root bucket as revisionwire::Provider::open.
    const auto bucket = std::to_string(fnv1a(root.data(), root.size()));
    registry = (base / bucket).u8string();
    if (!disk::is_directory(disk::symlink_status(base / bucket)) ||
        !project_files::read_artist_settings(registry, snapshot, true) || snapshot.empty()) return false;
    const auto path = base / ("hub-recovery-" + bucket);
    if (!disk::create_directory(path)) return false;  // One closed-scene transaction per project.
    scratch = path;
    const auto copy = scratch / bucket;
    if (!disk::create_directory(copy) ||
        !project_files::save_artist_settings(copy.u8string(), {}, snapshot, true) ||
        !provider.open({scratch.u8string(), root, file, ws.token, 1})) return false;
    // reference_session::directory uses the complete scope, including branch.
    const auto code = artist126::syncsender::code(provider.scope());
    if (code.empty()) return false;
    const auto name = "references-" + std::to_string(fnv1a(code.data(), code.size()));
    if (!disk::is_directory(disk::symlink_status(base / name)) || !disk::create_directory(scratch / name))
      return false;
    live = base / name;
    for (const auto &item : disk::directory_iterator(live)) {
      if (item.path().extension() != ".blref") continue;
      const auto copy_path = scratch / name / item.path().filename();
      if (!disk::is_regular_file(item.symlink_status()) || !disk::copy_file(item.path(), copy_path)) return false;
      const auto digest = net::sha256_file(copy_path.u8string());
      if (digest.empty()) return false;
      staged.emplace(item.path().filename(), digest);
    }
    return true;
  }

  // Restoring changes the scene checkpoint and leaves the R7 file intact.
  // Other cache entries may have changed since the artist reviewed the list.
  bool reviewed_copy(const Copies &reviewed, const disk::path &selected) const {
    const auto before = reviewed.find(selected);
    const auto copy = staged.find(selected);
    return before != reviewed.end() && copy != staged.end() && before->second == copy->second &&
           net::sha256_file((scratch / live.filename() / selected).u8string()) == copy->second;
  }

  bool still_present(const disk::path &name) const {
    const auto path = live / name;
    return disk::is_directory(disk::symlink_status(live)) && disk::is_regular_file(disk::symlink_status(path)) &&
           net::sha256_file(path.u8string()) == staged.at(name);
  }

  bool current() const {
    std::string bytes;
    return provider.current() && project_files::read_artist_settings(registry, bytes, true) && bytes == snapshot;
  }
};

struct Pinned {
  std::string root, file, storage, original, pinned_scope, pinned_registry;
  Visit::Copies reviewed;
  std::mutex gate;

  bool current() const {
    std::string bytes;
    return project_files::inside_assets(root, file) && fs::read_file(file, bytes) && bytes == original;
  }

  bool visit(const RecoveryAccess::References &visitor) {
    std::lock_guard<std::mutex> lock(gate);
    Visit txn;
    if (!visitor || !current() || !txn.prepare(storage, root, file)) return false;
    const auto scope = artist126::syncsender::code(txn.provider.scope());
    if (pinned_scope.empty()) {
      pinned_scope = scope;
      pinned_registry = txn.snapshot;
    }
    if (scope != pinned_scope || txn.snapshot != pinned_registry) return false;
    Scene scene;
    std::string error;
    if (!load_scene(file, scene, error) || !current() || !txn.current()) return false;
    const auto count = scene.object_count();
    bool changed = false;
    disk::path selected;
    auto capture = [&](reference_recovery::Store &store, const RecoveryAccess::Size &size) {
      if (!visitor(store, size)) return false;
      selected = disk::u8path(store.restored_file()).filename();
      return true;
    };
    if (!reference_session::visit(scene, txn.scratch.u8string(), txn.provider.scope(), capture, changed, false))
      return false;
    if (!changed) {
      if (scene.object_count() != count || !current() || !txn.current()) return false;
      reviewed = std::move(txn.staged);
      return true;
    }
    if (scene.object_count() != count + 1 || !txn.reviewed_copy(reviewed, selected) ||
        !txn.still_present(selected)) return false;
    auto bytes = scene_file_bytes(scene);
    // Do not publish if another writer changed the scene or claimed the registry.
    if (bytes.empty() || !current() || !txn.current() ||
        !project_files::checkpoint(root, "Before reference restore", original, error)) return false;
    if (!txn.still_present(selected) || !current() || !txn.current() ||
        !project_files::replace_scene(file, bytes)) return false;
    reviewed.clear();
    original.swap(bytes);
    return true;
  }
};

inline RecoveryAccess select(const std::string &prefs, const std::string &path) try {
  const auto file = disk::u8path(path);
  if (!file.is_absolute() || !disk::is_regular_file(disk::symlink_status(file))) return {};
  for (auto dir = file.parent_path(); dir.has_relative_path(); dir = dir.parent_path()) {
    if (dir.filename() != "Assets") continue;
    const auto root = disk::canonical(dir.parent_path());
    if (!disk::is_regular_file(disk::symlink_status(root / "Blendity.project")) ||
        !project_files::inside_assets(root.u8string(), path)) return {};
    auto pin = std::make_shared<Pinned>();
    pin->root = root.u8string();
    pin->file = disk::canonical(file).u8string();
    pin->storage = fs::join(prefs, "ll126-revisions");
    if (!fs::read_file(pin->file, pin->original) || pin->original.empty()) return {};
    RecoveryAccess access;
    access.destination = pin->file;
    access.scene_digest = net::sha256(pin->original);
    access.cache = history_session::cache(prefs, pin->root);
    if (access.cache.empty()) return {};
    access.references = [pin](const RecoveryAccess::References &visitor) { return pin->visit(visitor); };
    return access;
  }
  return {};
} catch (const std::exception &) {
  return {};
}

struct Binding {
  DrawPage page = recovery_page();
  std::future<RecoveryAccess> pending;
  std::string selected, error, last_prompt;
  bool stale = false;

  // A dismissed picker leaves the current page intact. An accepted path
  // invalidates both its target and the old page's actionable rows immediately.
  void choose(const std::string &path) {
    if (path.empty()) return;
    selected.clear();
    error.clear();
    page = recovery_page();
    pending = std::async(std::launch::async, [path] {
      try { return select(hub_projects::preferences(), path); }
      catch (const std::exception &) { return RecoveryAccess{}; }
    });
  }

  void draw(Page &p) {
    if (p.request.scene != last_prompt) {
      last_prompt = p.request.scene;
      stale = pending.valid();
      error.clear();
      if (!selected.empty()) {
        selected.clear();
        page = recovery_page();
      }
    }
    if (pending.valid()) {
      if (pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        p.ui.label(p.layout.row(), "Reading the selected scene...");
        p.ui.next_wakeup = now_seconds() + 0.05;
        return;
      }
      auto access = pending.get();
      if (stale) { stale = false; p.ui.redraw = true; return; }
      if (access.destination.empty()) error = "Choose a saved scene inside a Blendity project's Assets folder.";
      else {
        selected = access.destination;
        error.clear();
        // Startup has no engine transaction owner. L4 retains reference access
        // and cache browsing while keeping native restore controls unavailable.
        history_session::bind(std::move(access), {}, {});
        page = recovery_page();
      }
    }
    if (p.window) {
      if (p.ui.button(p.layout.row(), "Choose a closed scene for recovery")) {
        std::string path;
        if (platform::open_file_dialog(p.window, "Close the project first, then select its scene", {},
                                       {{"Blendity scene", {".scene"}}}, path)) {
          choose(path);
          p.ui.redraw = true;
          return;
        }
      }
      if (!selected.empty()) ui::common::status(p.ui, p.layout, ui::common::Status::Info, selected);
      if (!error.empty()) ui::common::status(p.ui, p.layout, ui::common::Status::Error, error);
    }
    if (selected.empty()) page(p);
    else {
      // A chosen closed scene must never inherit an earlier loose-scene prompt.
      const startup::Request closed{{}, {}, p.request.scale};
      Page local{p.ui, p.layout, p.section, p.advanced, closed, p.window, p.shell};
      page(local);
    }
  }
};

}  // namespace bl::hub::closed_scene
