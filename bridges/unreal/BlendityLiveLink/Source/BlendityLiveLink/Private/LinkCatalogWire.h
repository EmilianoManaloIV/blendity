// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityProjectWire.h"

namespace blendity_link::project126 {
// Omission cannot erase the revision barrier of a retained actor. Allow late
// tombstone replay only when neither the source nor the destination is live.
inline bool current_delete(const State& state, int64_t id, uint64_t revision, bool live) {
  auto found = state.records.find(id);
  if (found != state.records.end()) {
    const auto& r = found->second;
    if (r.unlinked || (live && r.missing)) return false;
    live = live || r.source;
  }
  return revision && (!live || revision > state.inventory);
}

inline void revoke(std::string& outbound, size_t sent, const std::string& request, const std::string& cancel) {
  if (!sent && !request.empty() && outbound.compare(0,request.size(),request) == 0)
    outbound.erase(0,request.size());
  else
    outbound += cancel;
}

// Private copies only. Recovery changes the logical directory in one commit.
struct MeshCopy {
  uint64_t revision = 0, removed = 0, since = 0;
  std::string bytes;
};

struct Catalog {
  std::string pair, destination;
  uint64_t epoch = 0, event = 0;
  std::map<int64_t, MeshCopy> meshes;
  std::map<int64_t, std::set<std::string>> users;
  static constexpr size_t limit = 32 * 1024 * 1024;

  std::string save() const {
    std::ostringstream out;
    out << "UE126v1 " << pair << ' ' << destination << ' ' << epoch << ' ' << event
        << ' ' << users.size() << ' ' << meshes.size() << '\n';
    for (const auto& item : users) {
      out << item.first << ' ' << item.second.size();
      for (const auto& key : item.second) out << ' ' << key;
      out << '\n';
    }
    for (const auto& item : meshes) {
      const auto& m = item.second;
      out << (m.removed ? "Recovery/Meshes/" : "Meshes/") << ' ' << item.first << ' '
          << m.revision << ' ' << m.removed << ' ' << m.since << ' ' << m.bytes.size() << '\n'
          << m.bytes << '\n';
    }
    return out.str();
  }

  bool load(const std::string& bytes, const std::string& local) {
    if (bytes.empty() || bytes.size() > limit) return false;
    std::istringstream in(bytes);
    Catalog next;
    std::string version;
    size_t count, copies;
    if (!(in >> version >> next.pair >> next.destination >> next.epoch >> next.event >> count >> copies)
        || version != "UE126v1" || !valid_pair(local) || next.pair != local || !token(next.destination)
        || !next.epoch || count > 65536 || copies > 65536) return false;
    for (size_t i = 0; i < count; ++i) {
      int64_t id;
      size_t n;
      if (!(in >> id >> n) || id <= 0 || id > 9007199254740991LL || next.users.count(id) || n > 65536) return false;
      auto& keys = next.users[id];
      for (size_t k = 0; k < n; ++k) {
        std::string key;
        if (!(in >> key) || key.size() > 512 || !keys.insert(key).second) return false;
      }
    }
    for (size_t i = 0; i < copies; ++i) {
      std::string folder;
      int64_t id;
      MeshCopy m;
      size_t n;
      if (!(in >> folder >> id >> m.revision >> m.removed >> m.since >> n) || in.get() != '\n'
          || id <= 0 || id > 9007199254740991LL || !m.revision || m.revision > next.epoch
          || bool(m.removed) != bool(m.since) || !n || n > bytes.size()) return false;
      m.bytes.resize(n);
      if (!in.read(m.bytes.data(), n) || in.get() != '\n' || !next.meshes.emplace(id,std::move(m)).second) return false;
    }
    if (next.save() != bytes) return false;
    *this = std::move(next);
    return true;
  }

  // Stage only after native enumeration. Omission alone leaves the copy untouched.
  bool reconcile(const State& s, uint64_t now, unsigned days, bool expire) {
    if (pair != s.pair || !valid_pair(pair) || !token(destination) || !now || !s.inventory ||
        s.inventory <= epoch || s.mode.empty() || days > 36500) return false;
    for (auto it = meshes.begin(); it != meshes.end();) {
      auto& m = it->second;
      auto found = s.records.find(it->first);
      if (found != s.records.end()) {
        const auto& r = found->second;
        if (!r.unlinked && !r.missing && r.deleted && r.root > m.revision && r.root <= s.inventory && !r.source && !users.count(it->first)) {
          if (!m.removed) {
            m.removed = r.root;
            m.since = now;
          } else if (expire && m.removed == r.root && now > m.since && now - m.since >= days * 86400ULL) {
            it = meshes.erase(it);
            continue;
          }
        } else if (m.removed && !r.deleted && r.source && !r.unlinked && !r.missing &&
                   r.root > m.removed && r.root <= s.inventory && users.count(it->first) &&
                   users.at(it->first).count("Meshes/" + std::to_string(it->first))) {
          m.removed = m.since = 0;
        }
      }
      ++it;
    }
    epoch = s.inventory;
    return true;
  }

  const std::string* history_mesh(const State& s, const Json& session, int64_t id,
                                  uint64_t revision, bool live) const {
    if (!revision || line(s,session).empty() || !s.pending.empty()) return nullptr;
    auto record = s.records.find(id);
    auto copy = meshes.find(id);
    if (record == s.records.end() || copy == meshes.end() || copy->second.revision != revision ||
        copy->second.bytes.empty()) return nullptr;
    const auto& r = record->second;
    if (r.unlinked || r.missing) return nullptr;
    if (copy->second.removed) {
      if (!r.deleted || r.source || live || users.count(id) || copy->second.removed != r.root) return nullptr;
    } else if (r.deleted || !r.source || !live || !users.count(id) ||
               !users.at(id).count("Meshes/" + std::to_string(id))) return nullptr;
    return &copy->second.bytes;
  }
  std::string line(const State& s, const Json& session, int64_t reverse = 0, bool cancel = false) const {
    const auto& peer = session["peer"].str;
    const auto& sid = session["session"].str;
    if (!epoch || epoch != s.inventory || s.mode.empty() || !valid_pair(pair) || pair != s.pair ||
        !token(destination) || !token(peer) || !token(sid) || session["scene"].str != pair.substr(66)) return {};
    std::string fields = "\"ready\"";
    if (reverse) {
      const auto it = s.records.find(reverse);
      if (s.mode != "two_way" || !event || !users.count(reverse) || it == s.records.end() ||
          !it->second.source || !it->second.missing || it->second.deleted || it->second.unlinked) return {};
      fields = std::string(cancel ? "\"cancel\"" : "\"reverse\"") + ",\"owner\":\"" + std::to_string(reverse) + "\",\"event\":\"" + std::to_string(event) + "\"";
    }
    return "{\"t\":\"catalog126\",\"v\":1,\"project\":\"" + pair.substr(0,32) + "\",\"branch\":\"" +
      pair.substr(33,32) + "\",\"scene\":\"" + pair.substr(66) + "\",\"peer\":\"" + peer +
      "\",\"session\":\"" + sid + "\",\"destination\":\"" + destination + "\",\"revision\":\"" +
      std::to_string(epoch) + "\",\"action\":" + fields + "}\n";
  }
};
} // namespace blendity_link::project126
