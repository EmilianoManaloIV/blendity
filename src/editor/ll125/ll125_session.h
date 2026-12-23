// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_protocol.h"
#include "ll125_transport.h"

#include <memory>
#include <vector>

namespace bl { class Scene; class GameObject; }

namespace bl::ll125 {

struct SessionStatus {
  int client;
  Binding binding;
  Offer offer;
  bool transport, paused;
  size_t depth, bytes;
};

// Editor thread only. Connection IDs, never peer-supplied names, own transfer state.
class Sessions {
 public:
  std::string observe(int client, const std::string &hello, const std::string &scene);
  bool allows(int client, const Binding &binding, const std::string &feature, int version) const;
  const Binding *binding(int client) const;
  bool push(int client, const Binding &binding, const std::string &feature, int version,
            const std::string &key, uint64_t revision, const std::string &bytes, bool interactive);
  bool wants_lighting() const;
  void lighting(net::Server &server, Scene &scene, const std::vector<GameObject *> &owners);
  std::vector<SessionStatus> status() const;
  bool pause(int client, const Binding &active, bool paused);
  void pump(net::Server &server);
  void forget(int client) { peers_.erase(client); }
  void clear() { peers_.clear(); }

 private:
  struct Peer {
    Offer offer;
    Binding binding;
    std::unique_ptr<TransferQueue> queue;
    std::map<std::pair<uint64_t, int>, std::string> lighting;
    uint64_t revision = 0;
    bool paused = false;
  };
  std::map<int, Peer> peers_;
};

}  // namespace bl::ll125
