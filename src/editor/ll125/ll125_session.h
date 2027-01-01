// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_protocol.h"
#include "ll125_transport.h"
#include "ll125_monitor.h"
#include "ll125_review_ui.h"
#include "ll125_presets.h"
#include "ll125_routing.h"

#include <functional>
#include <optional>
#include <memory>
#include <vector>

namespace bl { class Scene; class GameObject; struct LightingData; struct LightVolumeSH; struct Json; }

namespace bl::ll125 {

struct SessionStatus {
  int client;
  Binding binding;
  Offer offer;
  bool transport, paused;
  size_t depth, bytes;
  std::string app;
  uint64_t applied, rejected, pending;
  bool persistent;
  uint64_t bake_pending;
};

// Editor thread only. Connection IDs, never peer-supplied names, own transfer state.
class Sessions {
 public:
  void editor_context(Editor *editor, const std::string &directory);
  ReviewProject *review() const { return review_.get(); }
  const std::string &last_atlas_export(int client, const Binding &active) const;
  const monitor::Monitor *monitor(int client) const;
  bool preset(int client, const Binding &active, const presets::Preset &preset);
  std::string submit_bake(int client, const Binding &active, Scene &scene, const LightingData &data,
                          const BakeRequest &request, float density, uint32_t padding);
  void update(net::Server &server, Scene &scene, const LightingData *data, bool playing, bool compare);
  bool receive(int client, const std::string &line);
  int origin(const GameObject &object);
  bool wants_materials() const;
  bool policy_material(int client, bool active_only, bool alpha = false) const;
  bool resume_descriptors();
  void removed(uint64_t owner);
  bool material(net::Server &server, uint64_t owner, int slot, int key, uint64_t hash,
                const std::function<std::string(bool)> &fields, const std::function<void(int)> &before = {},
                bool alpha = false, const std::function<uint64_t(int)> &godot_surface = {});
  std::string observe(int client, const std::string &hello, const std::string &scene);
  void legacy_project(int client);
  bool allows(int client, const Binding &binding, const std::string &feature, int version) const;
  const Binding *binding(int client) const;
  std::string app(int client) const {
    const auto it = peers_.find(client);
    return it == peers_.end() ? std::string{} : it->second.app;
  }
  bool push(int client, const Binding &binding, const std::string &feature, int version,
            const std::string &key, uint64_t revision, const std::string &bytes, bool interactive);
  std::function<bool(int, const std::string &)> catalog_line;
  std::function<bool(uint64_t)> allow_probe_data, hybrid_probe;
  std::string volume_error(const GameObject &owner, const LightVolumeSH &bake,
                           std::optional<uint64_t> &scene_key) const;
  bool wants_lighting() const;
  void lighting(net::Server &server, Scene &scene, const std::vector<GameObject *> &owners);
  std::vector<SessionStatus> status() const;
  bool unpaused(int client) const;
  bool pause(int client, const Binding &active, bool paused);
  bool has_pending_transfer() const;
  void pump(net::Server &server);
  void forget(int client);
  void clear();

 private:
  struct Modules;
  struct Peer {
    std::shared_ptr<Modules> modules;
    std::string app;
    Offer offer;
    Binding binding;
    std::unique_ptr<TransferQueue> queue;
    std::map<std::pair<uint64_t, int>, std::string> lighting;
    uint64_t revision = 0;
    bool paused = false;
    bool can_pump() const { return !paused && queue && queue->depth(); }
    std::unique_ptr<monitor::Monitor> meter;
    presets::Preset filter;
    struct Descriptor {
      int key = 0;
      uint64_t hash = 0, surface = 0;
    };
    std::map<std::pair<uint64_t, int>, Descriptor> materials;
    std::map<uint64_t, std::pair<std::string, std::string>> pending;
    uint64_t applied = 0, rejected = 0;
    bool deferred = false;
    // Leave room in the 64-line return channel for edits, asset and bake receipts.
    bool available() {
      if (pending.size() < 48) return true;
      deferred = true;
      return false;
    }
    bool persistent() const { return !binding.scene.empty() && binding.scene.compare(0, 5, "live_") != 0; }
    void expect(const std::string &feature, uint64_t owner);
  };
  Editor *editor_ = nullptr;
  bool playing_ = false;
  std::string journal_, project_;
  std::unique_ptr<ReviewProject> review_;
  void refresh_edits(int client, Peer &peer, Scene &scene, net::Server &server);
  ReviewBinding resolve(int client);
  std::map<int, Peer> peers_;
};

}  // namespace bl::ll125
