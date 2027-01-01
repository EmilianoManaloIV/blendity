// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_session.h"
#include "../artist126/capabilities/a126_capabilities_exchange.h"
#include "ll125_emitters.h"
#include "ll125_asset_adapter.h"
#include "ll125_bake_adapter.h"
#include "../editor.h"
#include "../livelink.h"
#include "../../core/json.h"
#include "../../core/net_server.h"
#include "../../scene/scene.h"
#include "../../scene/reference_exclusion.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <set>

namespace bl::ll125 {

struct Sessions::Modules {
  using Clock = std::chrono::steady_clock;
  Clock::time_point next_compare{}, next_chunk{};
  AssetAdapter assets;
  BakeAdapter bake;
  EditContext edit;
  std::map<std::string, IdentityRecord> records;
  std::map<std::string, uint64_t> objects;
  std::vector<EditAck> replies;
  std::map<uint64_t, std::string> echo;
  uint64_t receipts = 0, scene_serial = 0;
  std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
  uint64_t sequence = 1;
  bool connected = false, announce = true, review_only = false;
};

void Sessions::editor_context(Editor *editor, const std::string &directory) {
  if (editor != editor_ || directory != journal_) clear();
  editor_ = editor;
  journal_ = directory;
}

void Sessions::forget(int client) {
  auto it = peers_.find(client);
  if (it == peers_.end()) return;
  const auto &p = it->second;
  if (review_ && p.modules && p.modules->connected) review_->disconnect(p.binding.peer);
  peers_.erase(it);
  if (peers_.empty()) review_.reset();
}

void Sessions::clear() {
  review_.reset();
  peers_.clear();
  project_.clear();
}

std::string Sessions::observe(int client, const std::string &hello, const std::string &scene) {
  // The server exposes one immutable line. A silent client may still send it after sync.
  if (hello.empty()) return {};
  auto [it, inserted] = peers_.try_emplace(client);
  Peer &p = it->second;
  if (inserted) {
    p.offer = parse_offer(hello);
    JsonParser parser{hello.data(), hello.data() + hello.size()};
    p.app = parser.value()["app"].str.substr(0, 80);
  }
  if (!p.offer.extended || p.binding.scene == scene) return {};
  if (review_ && p.modules && p.modules->connected) review_->disconnect(p.binding.peer);
  auto offer = std::move(p.offer);
  auto app = std::move(p.app);
  p = Peer{};
  p.offer = std::move(offer);
  p.app = std::move(app);
  if (scene.empty() || scene.size() > 128 ||
      scene.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
    return {};

  // Unique across Link restarts in this process. A correlation ID, never an authorization token.
  static std::atomic<uint64_t> serial{0};
  static const auto epoch = std::chrono::system_clock::now().time_since_epoch().count();
  Binding next{p.offer.peer, scene, "s" + std::to_string(epoch) + "_" + std::to_string(++serial)};
  std::string line = session_line(p.offer, next);
  if (!line.empty()) {
    p.binding = std::move(next);
    p.modules = std::make_shared<Modules>();
    p.meter = std::make_unique<monitor::Monitor>(p.binding);
    if (check(p.offer, "transport", 1).supported) p.queue = std::make_unique<TransferQueue>(p.binding);
  }
  return line;
}

const Binding *Sessions::binding(int client) const {
  auto it = peers_.find(client);
  return it == peers_.end() || it->second.binding.session.empty() ? nullptr : &it->second.binding;
}

// Retain unrelated lighting, collision and legacy offers on an unpaired connection.
void Sessions::legacy_project(int client) {
  auto it = peers_.find(client);
  if (it == peers_.end()) return;
  for (auto feature : {"geometry126", "texture126", "material126", "recovery126"})
    it->second.offer.features.erase(feature);
}

bool Sessions::allows(int client, const Binding &active, const std::string &feature, int version) const {
  auto it = peers_.find(client);
  if (it == peers_.end()) return false;
  const auto &peer = it->second;
  if (feature.size() >= 3 && feature.compare(feature.size() - 3, 3, "126") == 0) {
    return artist126::capabilities::preflight(peer.offer, peer.binding, active, feature, version).supported;
  }
  return matches(peer.binding, active) && check(peer.offer, feature, version).supported;
}

bool Sessions::push(int client, const Binding &active, const std::string &feature, int version,
                    const std::string &key, uint64_t revision, const std::string &bytes, bool interactive) {
  // push computes a checksum synchronously. Limit editor submissions to one raw chunk.
  if (bytes.size() > TransferLimits{}.chunk || feature == "transport" || !allows(client, active, feature, version))
    return false;
  auto &queue = peers_.at(client).queue;
  return queue && queue->push(key, revision, bytes, interactive);
}

const std::string &Sessions::last_atlas_export(int client, const Binding &active) const {
  static const std::string empty;
  const auto p = peers_.find(client);
  if (p == peers_.end() || !matches(active, p->second.binding) || !p->second.modules) return empty;
  return p->second.modules->bake.last_export();
}

std::vector<SessionStatus> Sessions::status() const {
  std::vector<SessionStatus> rows;
  for (const auto &[id, p] : peers_) {
    const auto &q = p.queue;
    const auto bake = p.modules ? p.modules->bake.pending() : 0;
    rows.push_back({id, p.binding, p.offer, bool(q), p.paused, q ? q->depth() : 0, q ? q->bytes() : 0,
                    p.app, p.applied, p.rejected, p.pending.size() + (bake ? 1u : 0u) +
                    (p.modules && p.modules->assets.pending() ? 1u : 0u), p.persistent(), bake});
  }
  return rows;
}

bool Sessions::unpaused(int client) const {
  auto it = peers_.find(client);
  return it != peers_.end() && it->second.persistent() && !it->second.paused;
}

bool Sessions::pause(int client, const Binding &active, bool paused) {
  if (!allows(client, active, "transport", 1)) return false;
  auto &p = peers_.at(client);
  if (paused) p.meter->pause(active);
  else p.meter->resume(active);
  p.paused = paused;
  return true;
}

std::string Sessions::volume_error(const GameObject &owner, const LightVolumeSH &bake,
                                   std::optional<uint64_t> &scene_key) const {
  if (!editor_) return "Rebake in Blendity to verify the Light Volume placement.";
  if (!scene_key) scene_key = editor_->linked_probe_key(false);
  const auto &proofs = editor_->linked_volumes();
  auto found = proofs.find(owner.id);
  const auto *proof = found == proofs.end() ? nullptr : &found->second;
  return artist126::probes::validate_light_volume_transfer(
      true, true, owner, *scene_key, &bake, proof).reason;
}

bool Sessions::wants_lighting() const {
  for (const auto &[id, peer] : peers_)
    if (allows(id, peer.binding, "lights", 1)) return true;
  return false;
}

void Sessions::lighting(net::Server &server, Scene &scene, const std::vector<GameObject *> &owners) {
  std::vector<int> clients;
  bool groups = false, godot_groups_needed = false, probes = false, environment = false;
  for (const auto &[id, peer] : peers_) {
    if (!allows(id, peer.binding, "lights", 1)) continue;
    const bool wants_probes = peer.filter.allows("probes") && allows(id, peer.binding, "probes", 1);
    if (!peer.filter.allows("lights") && !wants_probes) continue;
    clients.push_back(id);
    probes |= wants_probes;
    if (wants_probes && allows(id, peer.binding, "lighting126", 1)) {
      groups = true;
      godot_groups_needed |= peer.app.find("Godot") != std::string::npos;
    }
    environment |= peer.filter.allows("lights") && allows(id, peer.binding, "environment", 1);
  }
  if (clients.empty()) return;

  // Evaluate once across peers. Never transmit captures without matching provenance.
  enum { Emitter, Reflection, Irradiance, Environment, Group };
  std::map<std::pair<uint64_t, int>, std::string> current;
  std::map<std::pair<uint64_t, int>, ProbePlacement> placements;
  // The legacy world already goes to every receiver. Some light adapters only
  // support resolved panoramas and cannot consume a general sky preview.
  if (environment) current[{0, Environment}] = environment_body(scene, 0);
  std::map<uint64_t, std::string> godot_groups;
  auto source_allowed = [&](uint64_t owner) {
    return editor_ && editor_->linked_lighting_transfer(owner) && (!allow_probe_data || allow_probe_data(owner));
  };
  const uint64_t reflection_key = probes && editor_ && !editor_->linked_reflections().empty()
      ? editor_->linked_probe_key(true) : 0;
  auto reflection = [&](const ProbePlacement &p) -> const artist126::probes::ReflectionCapture * {
    if (!reflection_key || !source_allowed(p.owner)) return nullptr;
    const auto &cubes = editor_->linked_reflections();
    auto found = cubes.find(p.owner);
    return found == cubes.end() ? nullptr : &found->second;
  };
  const uint64_t group_key = groups && editor_ && !editor_->linked_groups().empty()
      ? editor_->linked_probe_key(false) : 0;
  for (GameObject *owner : owners) {
    GameObject &g = *owner;
    if (g.light()) current[{g.id, Emitter}] = emitter_body(g, false);
    if (!probes) continue;
    if (groups && g.probe_group() && g.probe_group()->enabled && g.active_in_hierarchy()) {
      const artist126::probes::LightProbeGroupBake *bake = nullptr;
      if (group_key && source_allowed(g.id)) {
        const auto &records = editor_->linked_groups();
        auto found = records.find(g.id);
        if (found != records.end()) bake = &found->second;
      }
      current[{g.id, Group}] = artist126::probes::light_probe_group_body(
          *g.probe_group(), g.world_matrix(), scene.lighting, group_key, bake);
      if (godot_groups_needed && g.probe_group()->positions.size() <= 4096)
        godot_groups[g.id] = bake ? artist126::probes::light_probe_group_body(
            *g.probe_group(), g.world_matrix(), scene.lighting, 0, nullptr) : current[{g.id, Group}];
    }
    auto probe = [&](ProbeKind kind, int role) {
      // Compare with a normalized revision. Only send a freshly numbered placement.
      if (auto p = probe_placement(g, kind, 1)) {
        current[{g.id, role}] = probe_body(*p);
        placements.emplace(std::make_pair(g.id, role), *p);
      }
    };
    if (auto *r = g.get<ReflectionProbeComponent>(); r && r->enabled && g.active_in_hierarchy()) {
      current[{g.id, Reflection}] = {};  // malformed placement leaves previous copy intact
      probe(ProbeKind::Reflection, Reflection);
    }
    if (g.get<ProbeVolume>()) probe(ProbeKind::Irradiance, Irradiance);
  }
  for (int client : clients) {
    auto &peer = peers_.at(client);
    const Binding &b = peer.binding;
    const bool godot = peer.app.find("Godot") != std::string::npos;
    const bool accepts_probes = peer.filter.allows("probes") && allows(client, b, "probes", 1);
    const bool reflections_only = allows(client, b, "rp", 1);
    auto enabled = [&](int role) {
      if (reflections_only && role != Reflection) return false;
      if (role == Group) return accepts_probes && allows(client, b, "lighting126", 1);
      if (role == Environment) return peer.filter.allows("lights") && allows(client, b, "environment", 1);
      return role == Reflection || role == Irradiance ? accepts_probes : peer.filter.allows("lights");
    };
    auto send = [&](uint64_t owner, const std::string &body) {
      JsonWriter w;
      w.obj().key("t").str("ll125_lights").key("feature").str("lights").key("v").integer(1)
          .key("version").integer(1).key("peer").str(b.peer).key("scene").str(b.scene)
          .key("session").str(b.session).key("owner").str(std::to_string(owner))
          .key("revision").str(std::to_string(++peer.revision)).key("body").raw(body).end();
      server.send_to(client, w.out);
      peer.expect("lights", owner);
    };
    for (auto it = peer.lighting.begin(); it != peer.lighting.end();) {
      if (!peer.available()) break;
      if (!enabled(it->first.second) || current.count(it->first)) ++it;
      else {
        const auto [owner, role] = it->first;
        if (role == Group) send(owner, artist126::probes::light_probe_group_retire_body());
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
      if (!peer.available()) break;
      if (body.empty() || !enabled(key.second)) continue;
      const auto placement = placements.find(key);
      if (godot && key.second == Group) {
        auto group = godot_groups.find(key.first);
        if (group == godot_groups.end() || group->second.empty()) continue;
        auto &last = peer.lighting[key];
        if (last != group->second) {
          send(key.first, group->second);
          last = group->second;
        }
        continue;
      }
      auto &last = peer.lighting[key];
      const bool enhanced = !godot && key.second == Reflection && allows(client, b, "lighting126", 1);
      const auto *cube = enhanced ? reflection(placement->second) : nullptr;
      std::string signature;
      if (cube && cube->matches(reflection_key, body))
        signature = body + "#" + std::to_string(editor_->linked_reflection_generation());
      const auto &comparison = signature.empty() ? body : signature;
      if (last == comparison) continue;
      if (placement == placements.end()) send(key.first, body);
      else if (enhanced) send(key.first, artist126::probes::reflection_probe_transfer(
          placement->second, reflection_key, peer.revision + 1, cube).body);
      else {
        auto p = placement->second;
        p.spec.revision = peer.revision + 1;
        send(key.first, probe_body(p));
      }
      last = comparison;
    }
  }
}

const monitor::Monitor *Sessions::monitor(int client) const {
  auto it = peers_.find(client);
  return it == peers_.end() ? nullptr : it->second.meter.get();
}

bool Sessions::preset(int client, const Binding &active, const presets::Preset &preset) {
  auto it = peers_.find(client);
  if (it == peers_.end() || !matches(it->second.binding, active) ||
      preset.cpu_percent < 0 || preset.cpu_percent > 100 || preset.memory_mib < 0 ||
      preset.bandwidth_kib_s < 0) return false;
  auto &peer = it->second;
  if (!peer.modules || !peer.offer.ready) return false;
  auto &m = *peer.modules;
  const bool regional = preset.scope != "scene";
  if ((regional || preset.cpu_percent || preset.memory_mib || preset.bandwidth_kib_s) &&
      !peer.queue) return false;
  if (regional && (!peer.persistent() || !preset.allows("assets") ||
                   !allows(client, active, "assets", 1) || !allows(client, active, "ack", 1)))
    return false;
  if (preset.scope == "selected" && !editor_) return false;
  if ((preset.scope == "room" || preset.scope == "collection") &&
      (!editor_ || !editor_->scene().find(preset.scope_id))) return false;
  if (m.assets.pending() || m.bake.pending() || (peer.queue && peer.queue->depth())) return false;

  // Reserve independent halves so queue pressure cannot consume the asset
  // cache or prevent a small retirement packet from being queued.
  TransferLimits limits;
  if (preset.memory_mib) limits.bytes = size_t(std::min(128, preset.memory_mib)) << 19;
  if (preset.bandwidth_kib_s)
    limits.chunk = size_t(std::min(256, preset.bandwidth_kib_s)) << 8;
  if (!m.assets.configure(preset, limits.bytes)) return false;
  if (peer.queue) peer.queue = std::make_unique<TransferQueue>(active, limits);
  peer.filter = preset;
  peer.deferred = true;
  return true;
}

std::string Sessions::submit_bake(int client, const Binding &active, Scene &scene, const LightingData &data,
                                  const BakeRequest &request, float density, uint32_t padding) {
  if (!allows(client, active, "atlas", 1) || !allows(client, active, "ack", 1))
    return "Reconnect a receiver supporting atlas import and application receipts.";
  Peer &p = peers_.at(client);
  if (!p.persistent() || !p.queue || p.paused || !p.filter.allows("atlas") || playing_)
    return "A saved, active scene and an unpaused transfer queue are required.";
  const auto allow = [&](uint64_t id) { return !editor_ || !scene.find(id) || editor_->linked_lighting_transfer(id); };
  return p.modules->bake.submit(scene, data, request, density, padding, active, p.offer, *p.queue, allow);
}

void Sessions::Peer::expect(const std::string &feature, uint64_t owner) {
  if (!check(offer, "ack", 1).supported) return;
  pending.emplace(revision, std::make_pair(feature, std::to_string(owner)));
}

static uint64_t decimal_id(const std::string &value) {
  if (value.empty() || value.front() == '0') return 0;
  uint64_t n = 0;
  const auto end = value.data() + value.size();
  const auto parsed = std::from_chars(value.data(), end, n);
  return parsed.ec == std::errc{} && parsed.ptr == end ? n : 0;
}

static void envelope(JsonWriter &w, const Binding &b, const char *type, const char *feature) {
  w.obj().key("t").str(type).key("feature").str(feature).key("v").integer(1).key("version").integer(1)
      .key("peer").str(b.peer).key("scene").str(b.scene).key("session").str(b.session);
}

bool Sessions::receive(int client, const std::string &line) {
  const Binding *b = binding(client);
  if (!b || !valid_return_line(line, *b)) return false;
  JsonParser parser{line.data(), line.data() + line.size()};
  const Json j = parser.value();
  const auto &feature = j["feature"].str;
  if (!parser.ok || !allows(client, *b, feature, 1)) return false;
  Peer &p = peers_.at(client);
  Modules &m = *p.modules;
  if (j["t"].str == "ll125_proposal") {
    if (!review_ || playing_ || !m.connected || feature != "edits" || j["kind"].str != "proposal" ||
        j["project"].str != b->scene || j["origin"].str != b->peer || j["version"].number() != 1 ||
        !j["changes"].size() || j["changes"].size() > 64) return false;
    EditProposal proposal{1, b->scene, b->peer, decimal_id(j["sequence"].str), {}};
    if (!proposal.sequence || proposal.sequence != m.sequence) return false;
    for (const auto &row : j["changes"].arr) {
      if (row["field"].str != "transform") return false;
      proposal.changes.push_back({row["target"].str, "transform", decimal_id(row["base"].str), row["value"].str});
    }
    const auto result = review_->stage(proposal);
    if (result.status != EditStatus::Applied && result.status != EditStatus::Unchanged &&
        result.status != EditStatus::Review)
      m.replies.push_back({1, b->scene, b->peer, proposal.sequence, result.status, m.edit.revision});
    return result.status == EditStatus::Review || result.status == EditStatus::Applied ||
           result.status == EditStatus::Unchanged;
  }
  if (j["t"].str != "ll125_ack" || !allows(client, *b, "ack", 1)) return false;
  const uint64_t revision = decimal_id(j["revision"].str);
  const bool applied = j["status"].str == "applied";
  if (!revision || (!applied && j["status"].str != "rejected")) return false;
  if (feature == "atlas") {
    if (j["owner"].str != "0" || !m.bake.receipt(revision, applied)) return false;
  }
  else if (feature == "assets") {
    if (!m.assets.ack(j)) return false;
  }
  else {
    auto it = p.pending.find(revision);
    if (it == p.pending.end() || it->second.first != feature || it->second.second != j["owner"].str) return false;
    p.pending.erase(it);
  }
  if (applied) ++p.applied;
  else ++p.rejected;
  return true;
}

bool Sessions::resume_descriptors() {
  bool resume = false;
  for (auto &entry : peers_) {
    auto &peer = entry.second;
    if (peer.deferred && peer.available()) {
      peer.deferred = false;
      resume = true;
    }
  }
  return resume;
}

void Sessions::removed(uint64_t owner) {
  for (auto &entry : peers_) {
    auto &slots = entry.second.materials;
    auto it = slots.lower_bound({owner, 0});
    while (it != slots.end() && it->first.first == owner) it = slots.erase(it);
  }
}

bool Sessions::policy_material(int client, bool active_only, bool alpha) const {
  auto it = peers_.find(client);
  if (it == peers_.end()) return false;
  const auto &p = it->second;
  return (!active_only || (!p.paused && p.filter.allows("materials"))) &&
         allows(client, p.binding, "materials", 1) && allows(client, p.binding, "material126", 1) &&
         allows(client, p.binding, "texture126", 1) &&
         (!alpha || allows(client, p.binding, "alpha126", 1));
}

bool Sessions::wants_materials() const {
  for (const auto &[id, p] : peers_)
    if (allows(id, p.binding, "materials", 1) && p.filter.allows("materials")) return true;
  return false;
}

bool Sessions::material(net::Server &server, uint64_t owner, int slot, int key, uint64_t hash,
                        const std::function<std::string(bool)> &fields, const std::function<void(int)> &before,
                        bool alpha, const std::function<uint64_t(int)> &godot_surface) {
  std::string payloads[2];
  bool sent = false;
  for (auto &[id, p] : peers_) {
    if (!allows(id, p.binding, "materials", 1) || !p.filter.allows("materials")) continue;
    if (before && !policy_material(id, true, alpha)) continue;
    const bool godot = p.app.find("Godot") != std::string::npos;
    const uint64_t surface = godot && godot_surface ? godot_surface(id) : 1;
    if (!surface || !p.available()) continue;
    auto &last = p.materials[{owner, slot}];
    if (last.key == key && last.hash == hash && last.surface == surface) continue;
    auto &payload = payloads[godot ? 1 : 0];
    if (payload.empty()) payload = fields(godot);
    if (payload.size() < 3) continue;
    JsonWriter w;
    envelope(w, p.binding, "ll125_materials", "materials");
    w.key("owner").str(std::to_string(owner)).key("id").integer(int64_t(owner))
        .key("revision").str(std::to_string(++p.revision)).end();
    w.out.back() = ',';
    w.out.append(payload, 1, std::string::npos);
    if (before) before(id);
    server.send_to(id, w.out);
    p.expect("materials", owner);
    last = {key, hash, surface};
    sent = true;
  }
  return sent;
}

static std::string local_transform(const Transform &t) {
  JsonWriter w;
  const auto &p = t.position;
  const auto &q = t.rotation;
  const auto &s = t.scale;
  return w.arr().num(p.x).num(p.y).num(p.z).num(q.x).num(q.y).num(q.z).num(q.w)
      .num(s.x).num(s.y).num(s.z).end().out;
}

ReviewBinding Sessions::resolve(int client) {
  auto it = peers_.find(client);
  if (!editor_ || playing_ || it == peers_.end() || !editor_->volume_editable()) return {};
  Peer &p = it->second;
  Modules &m = *p.modules;
  if (!m.connected || !p.filter.allows("edits") || journal_.empty() || m.scene_serial != editor_->scene().serial)
    return {};
  auto target = [&m](const std::string &key) -> IncomingTarget {
    auto record = m.records.find(key);
    if (record == m.records.end()) return {};
    return {&record->second, m.objects.at(key)};
  };
  auto journal = [this, &m, &p](const EditAck &ack, const std::vector<EditWrite> &writes) {
    // Only sender-generated identifiers enter the filename. Commit a complete record before changing the scene.
    JsonWriter w;
    envelope(w, p.binding, "ll125_ack", "edits");
    w.key("sequence").str(std::to_string(ack.sequence)).key("revision").str(std::to_string(ack.revision))
        .key("status").str(edit_status_name(ack.status)).key("writes").arr();
    for (const auto &write : writes)
      w.obj().key("target").str(write.target).key("field").str(write.field).key("before").str(write.before)
          .key("after").str(write.after).end();
    w.end().end();
    const std::string file = fs::join(journal_, p.binding.session + "_" + std::to_string(++m.receipts) + ".json");
    const std::string temp = file + ".part";
    std::string readback;
    if ((!fs::is_dir(journal_) && !fs::make_dirs(journal_)) || fs::exists(temp) || fs::exists(file) ||
        !fs::write_file(temp, w.out) || !fs::read_file(temp, readback) || readback != w.out ||
        !fs::move(temp, file)) return false;
    if (ack.sequence) {
      m.replies.push_back(ack);
      m.sequence = ack.sequence + 1;
      m.announce = true;
      for (const auto &write : writes) m.echo[m.objects.at(write.target)] = write.after;
    }
    return true;
  };
  return {&m.edit, incoming_transforms(*editor_, m.edit, true, "blendity", target, journal)};
}

int Sessions::origin(const GameObject &object) {
  for (auto &[client, p] : peers_) {
    if (!p.modules || p.modules->echo.empty()) continue;
    auto &echo = p.modules->echo;
    auto found = echo.find(object.id);
    if (found == echo.end()) continue;
    Transform expected;
    const bool same = incoming_transform(found->second, expected) && local_transform(expected) == local_transform(object.local());
    echo.erase(found);
    if (same) return client;
  }
  return 0;
}

void Sessions::refresh_edits(int client, Peer &p, Scene &scene, net::Server &server) {
  Modules &m = *p.modules;
  const Binding &b = p.binding;
  const bool eligible = editor_ && !playing_ && (&editor_->scene() == &scene || (editor_->livelink_for_test() && editor_->livelink_for_test()->saved_view(scene))) && p.persistent() &&
      p.filter.allows("edits") && !journal_.empty() && allows(client, b, "edits", 1);
  if (!eligible) {
    if (m.connected && review_) review_->disconnect(b.peer);
    m.connected = false;
    return;
  }
  if (!review_) {
    project_ = b.scene;
    review_ = std::make_unique<ReviewProject>(project_);
  }
  if (project_ != b.scene) return;
  if (!m.connected) {
    for (const auto &[other, peer] : peers_)
      if (other != client && peer.modules && peer.modules->connected && peer.binding.peer == b.peer) return;
    m.connected = review_->connect(b.peer, [this, client] { return resolve(client); });
    if (!m.connected) return;
    // A new connection cannot inherit trust granted before it joined, even if it reuses the same name.
    m.review_only = review_->policy() == ReviewPolicy::TrustedTransforms;
    m.edit = {true, b.scene, b.peer, m.edit.revision + 1, m.sequence - 1, {}};
    m.announce = true;
  }
  m.scene_serial = editor_->scene().serial;
  if (review_->policy() != ReviewPolicy::TrustedTransforms) m.review_only = false;
  if (review_->policy() == ReviewPolicy::Stopped) {
    m.announce = true;
    return;
  }
  if (!editor_->volume_editable()) return;
  auto &context = m.edit;
  std::set<std::string> live;
  scene.for_each_ordered([&](GameObject &g, int) {
    if (!g.id || live.size() >= 1024 || reference_exclusion::excluded(g)) return;
    IdentityKey id{b.scene, "object", std::to_string(g.id), "root"};
    const auto key = identity_key(id);
    if (key.empty()) return;
    auto &field = context.fields[{key, "transform"}];
    const auto authority = m.review_only ? EditAuthority::Review : EditAuthority::Trusted;
    field.authority = authority;
    const auto value = local_transform(g.local());
    live.insert(key);
    if (!m.announce && field.value == value && field.revision) return;
    if (field.value != value || !field.revision)
      field = {++context.revision, value, authority, false};
    m.records[key] = {{id, "blendity", "object_" + id.instance, field.revision, false}, {}};
    m.objects[key] = g.id;
    JsonWriter w;
    envelope(w, b, "ll125_edit_base", "edits");
    w.key("project").str(b.scene).key("origin").str(b.peer).key("id").str(id.instance)
        .key("target").str(key).key("field").str("transform").key("base").str(std::to_string(field.revision))
        .key("bases").obj().key("transform").str(std::to_string(field.revision)).end()
        .key("topology").str(std::to_string(field.revision))
        .key("sequence").str(std::to_string(m.sequence)).key("value").str(value).end();
    server.send_to(client, w.out);
  });
  m.announce = false;
  for (auto it = m.objects.begin(); it != m.objects.end();) {
    if (live.count(it->first)) ++it;
    else {
      m.records.erase(it->first);
      context.fields.erase({it->first, "transform"});
      it = m.objects.erase(it);
    }
  }
}

void Sessions::update(net::Server &server, Scene &scene, const LightingData *data, bool playing, bool compare) {
  playing_ = playing;
  for (auto &entry : peers_) {
    const int client = entry.first;
    auto &peer = entry.second;
    if (!peer.modules || !peer.offer.ready) continue;
    Modules &m = *peer.modules;
    if (compare) m.echo.clear();
    auto reply = [&] {
      for (const auto &ack : m.replies) {
        JsonWriter w;
        envelope(w, peer.binding, "ll125_ack", "edits");
        w.key("kind").str("ack").key("project").str(ack.project).key("origin").str(ack.origin)
            .key("sequence").str(std::to_string(ack.sequence)).key("revision").str(std::to_string(ack.revision))
            .key("status").str(edit_status_name(ack.status)).end();
        server.send_to(client, w.out);
      }
      m.replies.clear();
    };
    // A decision made in the UI must arrive before a new baseline resets the receiver's pending batch.
    reply();
    if (compare || playing || m.announce) refresh_edits(client, peer, scene, server);
    for (const auto &line : server.take_lines(client))
      if (!catalog_line || !catalog_line(client, line)) receive(client, line);
    reply();
    if (!compare || !peer.persistent() || !peer.queue || peer.paused || playing ||
        !allows(client, peer.binding, "ack", 1)) continue;
    const auto start = Modules::Clock::now();
    const int duty = peer.filter.cpu_percent;
    if (duty && start < m.next_compare) continue;
    if (peer.filter.allows("assets") && allows(client, peer.binding, "assets", 1)) {
      if (peer.filter.scope == "selected" && editor_)
        m.assets.selection(editor_->volume_selection());
      m.assets.tick(scene, data, peer.offer, peer.binding, server, client, peer.queue.get());
    }
    if (peer.filter.allows("atlas") && allows(client, peer.binding, "atlas", 1))
      m.bake.tick(scene, data, peer.offer, peer.binding, server, client, peer.queue.get(), [&](uint64_t id) {
        return !editor_ || !scene.find(id) || editor_->linked_lighting_transfer(id);
      });
    // Charge measured work, never sleep the editor or delay application receipts.
    if (duty) m.next_compare = start + (Modules::Clock::now() - start) * 100 / duty;
  }
}

bool Sessions::has_pending_transfer() const {
  return std::any_of(peers_.begin(), peers_.end(), [](const auto &entry) {
    return entry.second.can_pump();
  });
}

void Sessions::pump(net::Server &server) {
  for (auto &[client, peer] : peers_) {
    if (peer.can_pump()) {
      if (editor_ && peer.modules->bake.pending())
        peer.modules->bake.check_pending(*peer.queue, [this](uint64_t id) {
          return editor_->linked_lighting_transfer(id);
        });
      auto &next = peer.modules->next_chunk;
      const auto rate = uint64_t(peer.filter.bandwidth_kib_s) * 1024;
      size_t wire = 0;
      if ((!rate || Modules::Clock::now() >= next) && peer.queue->pump(server, client, &wire) && rate) {
        const auto delay = std::chrono::nanoseconds((wire * 1000000000ULL + rate - 1) / rate);
        next = Modules::Clock::now() + std::chrono::ceil<Modules::Clock::duration>(delay);
      }
    }
    if (!peer.meter) continue;
    const auto stats = server.client_stats(client);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - peer.modules->started).count();
    peer.meter->observe(peer.binding, {uint64_t(ms), stats.bytes, peer.queue ? peer.queue->depth() : 0,
                                       stats.dropped, false});
  }
}

}  // namespace bl::ll125
