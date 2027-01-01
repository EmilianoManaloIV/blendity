// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityLinkProtocol.h"
#include <algorithm>
#include <map>
#include <set>
#include <sstream>

namespace blendity_link::project126 {
inline bool token(const std::string& s) {
  return !s.empty() && s.size() <= 128 &&
      s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == s.npos;
}
inline uint64_t decimal(const std::string& s) {
  if (s.empty() || s[0] == '0' || s.size() > 20) return 0;
  uint64_t n = 0;
  for (char c : s) {
    if (c < '0' || c > '9' || n > (UINT64_MAX - (c-'0')) / 10) return 0;
    n = 10*n + (c-'0');
  }
  return n;
}
inline bool unique(const Json& j) {
  std::set<std::string> names;
  for (const auto& field : j.obj)
    if (!names.insert(field.first).second) return false;
  return j.type == Json::Obj;
}
inline bool owner(const Json& id) {
  return id.integer_token && id.num >= 1 && id.num <= 9007199254740991.;
}
inline bool valid_pair(const std::string& s) {
  // Sender's three opaque, lowercase 128-bit identities. No path or Git spelling.
  return s.size() == 98 && s[32] == '/' && s[65] == '/' &&
      std::count(s.begin(), s.end(), '/') == 2 && s.find_first_not_of("0123456789abcdef/") == s.npos;
}
// A failed reconnect must not relabel actors inherited from an earlier receiver.
inline bool adopt(std::string& previous, bool populated, const std::string& requested) {
  if ((populated && previous != requested) || (!requested.empty() && !valid_pair(requested))) return false;
  previous = requested;
  return true;
}
inline std::string offer(ReceiverSession& session, const std::string& app, const std::string& peer,
                         ReceiverSession::Features features, const std::string& pair) {
  if (!valid_pair(pair)) return {};
  features.insert(features.end(), {{"geometry126",1},{"texture126",1},{"recovery126",1},{"managed127",1}});
  features.emplace_back("references127",1);
  features.emplace_back("save1549",1);
  const auto suffix = ",\"png126\":true,\"pair126\":\"" + pair + "\"}\n";
  features.emplace_back("auto127",1);
  features.emplace_back("enforce127",1);
  features.emplace_back("history127",1);
  auto paired = [&]() -> std::string {
    auto line = session.offer(app, peer, features);
    if ((line.empty() || line.size() - 2 + suffix.size() >= 512) && app.rfind("Unreal ",0) == 0)
      line = session.offer("Unreal", peer, features);
    if (line.empty()) return {};
    line.resize(line.size()-2);
    line += suffix;
    // The optional bridge version is display-only. Keep history, saved changes
    // and the actor reference channel available together on long pair codes.
    if (line.size() >= 512) {
      const auto label = std::string(",\"bridge\":\"") + kBridgeVersion + "\"";
      const auto at = line.find(label);
      if (at != std::string::npos) line.erase(at, label.size());
    }
    return line.size() < 512 ? line : std::string{};
  };
  auto line = paired();
  // Keep the session's actual permissions in sync with the bounded hello.
  for (const char* key : {"environment", "probes", "lights", "edits", "history127", "save1549", "references127", "bake127"}) {
    if (!line.empty()) break;
    auto it = std::find_if(features.begin(), features.end(), [&](const auto& f) { return f.first == key; });
    if (it == features.end()) continue;
    features.erase(it);
    line = paired();
  }
  return line;
}
struct Change {
  int64_t id = 0;
  uint64_t revision = 0;
  std::string component, op, material, channel;
};
using WaitingMaps = std::map<std::pair<int64_t,std::string>,Message>;
inline void defer(WaitingMaps& waiting, size_t& bytes, const Change& c, const Message& packet,
                  size_t limit = 64u<<20) {
  auto route = std::make_pair(c.id,c.component);
  auto prior = waiting.find(route);
  if (prior != waiting.end()) {
    if (decimal(prior->second.json["revision126"]["revision"].str) >= c.revision) return;
    bytes -= prior->second.bin.size();
    waiting.erase(prior);
  }
  if (waiting.size() >= 256 || bytes + packet.bin.size() > limit || packet.bin.empty()) return;
  waiting.emplace(route,packet);
  bytes += packet.bin.size();
}
struct Record {
  uint64_t root = 0;
  bool deleted = false, missing = false, unlinked = false, source = false;
  std::map<std::string,uint64_t> high;
};
struct State {
  std::string pair, mode;
  uint64_t inventory = 0;
  std::map<int64_t,Record> records;
  std::map<std::pair<int64_t,std::string>,uint64_t> pending;

  bool scope(const Json& j) const {
    return valid_pair(pair) && unique(j) && token(j["project"].str) && token(j["branch"].str) &&
        token(j["scene"].str) && pair == j["project"].str + "/" + j["branch"].str + "/" + j["scene"].str;
  }
  bool session(const Json& j, const Json& binding) const {
    return unique(j) && valid_pair(pair) && binding["scene"].str == pair.substr(66) &&
        !binding["peer"].str.empty() && !binding["session"].str.empty() &&
        binding["peer"].str == j["peer"].str && binding["session"].str == j["session"].str;
  }
  bool bind(const Json& j, const Json& binding) {
    const auto& m = j["mode"].str;
    if (!mode.empty() || !session(j,binding) || !scope(j) || j["t"].str != "sync126" ||
        (m != "protect" && m != "automatic" && m != "two_way")) return false;
    mode = m;
    return true;
  }
  bool reconcile(const Json& j, const Json& binding) {
    auto next = decimal(j["revision"].str);
    if (mode.empty() || !session(j,binding) || !scope(j) || j["mode"].str != mode ||
        j["t"].str != "inventory126" || next <= inventory || j["objects"].type != Json::Arr) return false;
    std::set<int64_t> ids;
    for (const auto& item : j["objects"].arr) {
      auto n = decimal(item.str);
      if (!n || n > 9007199254740991ULL || !ids.insert(int64_t(n)).second) return false;
    }
    for (auto& item : records) item.second.source = false;
    for (auto id : ids) records[id].source = true;
    inventory = next;
    return true;
  }
  bool read(const Json& j, const Json& binding, Change& out) const {
    const auto& r = j["revision126"];
    if (mode.empty() || !session(j,binding) || !scope(r) || r.obj.size() != 9 ||
        ((j.has("project") || j.has("branch") || j.has("scene")) && !scope(j)) || r["type"].str != "revision126" ||
        r["asset"].type != Json::Str || !token(r["component"].str)) return false;
    const auto id = decimal(r["object"].str);
    if (!id || id > 9007199254740991ULL) return false;
    Change c{int64_t(id), decimal(r["revision"].str), r["component"].str, r["op"].str, {}, {}};
    const auto& t = j["t"].str;
    const auto& a = r["asset"].str;
    if (!c.revision) return false;
    const Record empty;
    auto it = records.find(c.id);
    const Record& rec = it == records.end() ? empty : it->second;
    if (c.revision <= rec.root || (c.op == "restore" && !rec.deleted)) return false;
    for (const auto& route : rec.high)
      if (route.first != c.component && route.second == c.revision) return false;
    if (c.component == "root") {
      if (!owner(j["id"]) || j["id"].id() != c.id || !a.empty() || j["mode"].str != mode ||
          !((t == "delete" && c.op == "delete") || (t == "restore126" && c.op == "restore"))) return false;
      for (const auto& route : rec.high) if (c.revision <= route.second) return false;
    } else {
      if (rec.deleted || rec.unlinked || rec.missing ||
          (c.op != "preview" && c.op != "final" && c.op != "cancel")) return false;
      if (c.component == "mesh") {
        if (t != "mesh" || !a.empty() || !owner(j["id"]) || j["id"].id() != c.id) return false;
      } else {
        if (t != "texture" || !owner(j["key"]) || j["key"].num > INT32_MAX ||
            a.rfind("material_",0) != 0 || !token(a)) return false;
        c.material = a.substr(9);
        const auto prefix = "map_" + std::to_string(c.material.size()) + "_" + c.material + "_";
        if (!token(c.material) || c.component.rfind(prefix,0) != 0) return false;
        c.channel = c.component.substr(prefix.size());
        if (!token(c.channel)) return false;
      }
      auto high = rec.high.find(c.component);
      auto live = pending.find({c.id,c.component});
      bool advance = live != pending.end() && live->second == c.revision && c.op != "preview";
      if (high != rec.high.end() && c.revision <= high->second && !advance) return false;
    }
    out = std::move(c);
    return true;
  }
  void commit(const Change& c) {
    auto& rec = records[c.id];
    if (c.component == "root") {
      rec.root = c.revision;
      rec.deleted = c.op == "delete";
      rec.high.clear();
      for (auto it = pending.lower_bound({c.id,{}}); it != pending.end() && it->first.first == c.id;)
        it = pending.erase(it);
      return;
    }
    rec.high[c.component] = c.revision;
    if (c.op == "preview") pending[{c.id,c.component}] = c.revision;
    else pending.erase({c.id,c.component});
  }

  std::string save() const {
    std::ostringstream s;
    s << "v1 " << pair << ' ' << inventory << ' ' << records.size() << '\n';
    for (const auto& item : records) {
      const auto& r = item.second;
      s << item.first << ' ' << r.root << ' ' << r.deleted << ' ' << r.missing << ' '
        << r.unlinked << ' ' << r.source << ' ' << r.high.size();
      for (const auto& h : r.high) s << ' ' << h.first << ' ' << h.second;
      s << '\n';
    }
    return s.str();
  }
  bool load(const std::string& bytes) {
    std::istringstream s(bytes);
    State next;
    std::string v;
    size_t count;
    if (!(s >> v >> next.pair >> next.inventory >> count) || v != "v1" || !valid_pair(pair) ||
        next.pair != pair || count > 1000000) return false;
    while (count--) {
      int64_t id;
      Record r;
      size_t n;
      if (!(s >> id >> r.root >> r.deleted >> r.missing >> r.unlinked >> r.source >> n) ||
          id <= 0 || id > 9007199254740991LL || (r.deleted && !r.root) || n > 65536) return false;
      while (n--) {
        std::string name;
        uint64_t rev;
        if (!(s >> name >> rev) || !token(name) || rev <= r.root || !r.high.emplace(name,rev).second) return false;
      }
      if (!next.records.emplace(id,std::move(r)).second) return false;
    }
    if (next.save() != bytes) return false;
    *this = std::move(next);
    return true;
  }
};
} // namespace blendity_link::project126

namespace blendity_link::project126 {
inline bool map_matches(const Json& material, const Change& c, int32_t key) {
  if (!unique(material) || !unique(material["maps"]) || material["material126"].str != c.material) return false;
  int matches = 0;
  for (const auto& field : material["maps"].obj) {
    const auto& ref = field.second["texture"];
    if (ref.num != key) continue;
    auto label = field.first;
    std::replace(label.begin(), label.end(), ' ', '_');
    if (!unique(field.second) || !owner(ref) || label != c.channel) return false;
    ++matches;
  }
  return matches == 1;
}
inline bool png(const Message& m, const Change& c) {
  const auto& j = m.json;
  const auto& mode = j["import_mode"].str;
  if (!unique(j) || (j.has("import_mode") && (c.op != "final" ||
      (mode != "automatic" && mode != "enforce" && mode != "export_only")))) return false;
  if (j["format"].str != "png" || !owner(j["width"]) || !owner(j["height"]) ||
      j["width"].num > 16384 || j["height"].num > 16384 || j["width"].num*j["height"].num > 67108864 ||
      j["non_color"].type != Json::Bool || m.bin.empty()) return false;
  const bool color = c.channel == "Base_Map" || c.channel == "Emission_Map";
  if ((!color && c.channel != "Normal_Map" && c.channel != "Metallic_Map" && c.channel != "Roughness_Map" &&
       c.channel != "Occlusion_Map" && c.channel != "Opacity_Map") || j["non_color"].b == color) return false;
  uint64_t hash = 1469598103934665603ull;
  for (auto b : m.bin) hash = (hash ^ b)*1099511628211ull;
  std::string hex(16,'0');
  for (int i = 15; i >= 0; --i, hash >>= 4) hex[i] = "0123456789abcdef"[hash & 15];
  return j["hash"].str == hex;
}
} // namespace blendity_link::project126
