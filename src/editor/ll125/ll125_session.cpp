// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_session.h"
#include "ll125_emitters.h"
#include "../../core/json.h"
#include "../../core/net_server.h"
#include "../../scene/scene.h"

#include <atomic>
#include <chrono>

namespace bl::ll125 {

std::string Sessions::observe(int client, const std::string &hello, const std::string &scene) {
  // The server exposes one immutable line. A silent client may still send it after sync.
  if (hello.empty()) return {};
  auto [it, inserted] = peers_.try_emplace(client);
  Peer &p = it->second;
  if (inserted) p.offer = parse_offer(hello);
  if (!p.offer.extended || p.binding.scene == scene) return {};
  p.queue.reset();
  p.paused = false;
  p.lighting.clear();
  p.binding = {};
  if (scene.empty() || scene.size() > 64 ||
      scene.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
    return {};

  // Unique across Link restarts in this process. A correlation ID, never an authorization token.
  static std::atomic<uint64_t> serial{0};
  static const auto epoch = std::chrono::system_clock::now().time_since_epoch().count();
  Binding next{p.offer.peer, scene, "s" + std::to_string(epoch) + "_" + std::to_string(++serial)};
  std::string line = session_line(p.offer, next);
  if (!line.empty()) {
    p.binding = std::move(next);
    if (check(p.offer, "transport", 1).supported) p.queue = std::make_unique<TransferQueue>(p.binding);
  }
  return line;
}

const Binding *Sessions::binding(int client) const {
  auto it = peers_.find(client);
  return it == peers_.end() || it->second.binding.session.empty() ? nullptr : &it->second.binding;
}

bool Sessions::allows(int client, const Binding &active, const std::string &feature, int version) const {
  auto it = peers_.find(client);
  return it != peers_.end() && matches(it->second.binding, active) && check(it->second.offer, feature, version).supported;
}

bool Sessions::push(int client, const Binding &active, const std::string &feature, int version,
                    const std::string &key, uint64_t revision, const std::string &bytes, bool interactive) {
  // push computes a checksum synchronously. Limit editor submissions to one raw chunk.
  if (bytes.size() > TransferLimits{}.chunk || feature == "transport" || !allows(client, active, feature, version))
    return false;
  auto &queue = peers_.at(client).queue;
  return queue && queue->push(key, revision, bytes, interactive);
}

std::vector<SessionStatus> Sessions::status() const {
  std::vector<SessionStatus> rows;
  for (const auto &[id, p] : peers_) {
    const auto &q = p.queue;
    rows.push_back({id, p.binding, p.offer, bool(q), p.paused, q ? q->depth() : 0, q ? q->bytes() : 0});
  }
  return rows;
}

bool Sessions::pause(int client, const Binding &active, bool paused) {
  if (!allows(client, active, "transport", 1)) return false;
  peers_.at(client).paused = paused;
  return true;
}

bool Sessions::wants_lighting() const {
  for (const auto &[id, peer] : peers_)
    if (allows(id, peer.binding, "lights", 1)) return true;
  return false;
}

void Sessions::lighting(net::Server &server, Scene &scene, const std::vector<GameObject *> &owners) {
  std::vector<int> clients;
  bool probes = false;
  for (const auto &[id, peer] : peers_) {
    if (!allows(id, peer.binding, "lights", 1)) continue;
    clients.push_back(id);
    probes |= allows(id, peer.binding, "probes", 1);
  }
  if (clients.empty()) return;

  // Evaluate once across peers. Never transmit captures without matching provenance.
  enum { Emitter, Reflection, Irradiance, Environment };
  std::map<std::pair<uint64_t, int>, std::string> current;
  std::map<std::pair<uint64_t, int>, ProbePlacement> placements;
  current[{0, Environment}] = environment_body(scene, 0);
  for (GameObject *owner : owners) {
    GameObject &g = *owner;
    if (g.light()) current[{g.id, Emitter}] = emitter_body(g, false);
    if (!probes) continue;
    auto probe = [&](ProbeKind kind, int role) {
      // Compare with a normalized revision. Only send a freshly numbered placement.
      if (auto p = probe_placement(g, kind, 1)) {
        current[{g.id, role}] = probe_body(*p);
        placements.emplace(std::make_pair(g.id, role), *p);
      }
    };
    if (g.get<ReflectionProbeComponent>()) probe(ProbeKind::Reflection, Reflection);
    if (g.get<ProbeVolume>()) probe(ProbeKind::Irradiance, Irradiance);
  }
  for (int client : clients) {
    auto &peer = peers_.at(client);
    const Binding &b = peer.binding;
    const bool accepts_probes = allows(client, b, "probes", 1);
    auto send = [&](uint64_t owner, const std::string &body) {
      JsonWriter w;
      w.obj().key("t").str("ll125_lights").key("feature").str("lights").key("v").integer(1)
          .key("version").integer(1).key("peer").str(b.peer).key("scene").str(b.scene)
          .key("session").str(b.session).key("owner").str(std::to_string(owner))
          .key("revision").str(std::to_string(++peer.revision)).key("body").raw(body).end();
      server.send_to(client, w.out);
    };
    for (auto it = peer.lighting.begin(); it != peer.lighting.end();) {
      if (current.count(it->first)) ++it;
      else {
        const auto [owner, role] = it->first;
        if (role == Emitter) send(owner, R"({"type":"lights","lights":[]})");
        if (role == Reflection || role == Irradiance) {
          JsonWriter retire;
          retire.obj().key("type").str("probe").key("kind").integer(role == Reflection ? 1 : 0)
              .key("owner").str(std::to_string(owner)).key("revision").str(std::to_string(peer.revision + 1))
              .key("retire").boolean(true).end();
          send(owner, retire.out);
        }
        it = peer.lighting.erase(it);
      }
    }
    for (const auto &[key, body] : current) {
      if (body.empty()) continue;
      const auto placement = placements.find(key);
      if (placement != placements.end() && !accepts_probes) continue;
      auto &last = peer.lighting[key];
      if (last == body) continue;
      if (placement == placements.end()) send(key.first, body);
      else {
        auto p = placement->second;
        p.spec.revision = peer.revision + 1;
        send(key.first, probe_body(p));
      }
      last = body;
    }
  }
}

void Sessions::pump(net::Server &server) {
  for (auto &[client, peer] : peers_)
    if (!peer.paused && peer.queue && peer.queue->depth()) peer.queue->pump(server, client);
}

}  // namespace bl::ll125
