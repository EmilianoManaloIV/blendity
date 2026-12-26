// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "BlendityColliderSet.h"
#include <algorithm>
#include <locale>
#include <sstream>
#include <chrono>
#include <map>
#include <limits>

namespace blendity_link::vg1 {

// Preserve typed field objects as data for the runtime's local profile resolver.
inline std::string quoted_text(const std::string &s) {
  std::string result = "\"";
  constexpr char hex[] = "0123456789abcdef";
  for (unsigned char c : s) {
    if (c < 32) {
      result += "\\u00";
      result += hex[c >> 4];
      result += hex[c & 15];
    } else {
      if (c == '"' || c == '\\') result += '\\';
      result += char(c);
    }
  }
  return result + '"';
}

inline std::string encode(const Json &j) {
  if (j.type == Json::Str) return quoted_text(j.str);
  if (j.type == Json::Bool) return j.b ? "true" : "false";
  if (j.type == Json::Num) {
    std::ostringstream number;
    number.imbue(std::locale::classic());
    number.precision(std::numeric_limits<double>::max_digits10);
    number << j.num;
    return number.str();
  }
  if (j.type == Json::Null) return "null";
  std::string s = j.type == Json::Obj ? "{" : "[";
  for (const auto &kv : j.obj) {
    if (s.size() > 1) s += ',';
    s += quoted_text(kv.first) + ':' + encode(kv.second);
  }
  for (const auto &v : j.arr) {
    if (s.size() > 1) s += ',';
    s += encode(v);
  }
  return s + (j.type == Json::Obj ? '}' : ']');
}

inline bool text_ok(const Json &j, size_t limit) {
  const auto &s = j.str;
  if (j.type != Json::Str || s.size() > limit) return false;
  for (size_t i = 0; i < s.size();) {
    unsigned c = (unsigned char)s[i++];
    if (!c) return false;
    if (c < 128) continue;
    if (c < 194 || c > 244) return false;
    int n = c < 224 ? 1 : c < 240 ? 2 : 3;
    unsigned cp = c & (63u >> n);
    for (int k = 0; k < n; ++k) {
      if (i == s.size() || (s[i] & 192) != 128) return false;
      cp = cp * 64 + (s[i++] & 63);
    }
    if ((n == 2 && cp < 2048) || (n == 3 && cp < 65536) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return false;
  }
  return true;
}

inline bool signed_int(const Json &v) {
  return (v.integer_token || v.negative_integer_token) && v.num >= INT32_MIN && v.num <= INT32_MAX;
}

inline bool identifier(const std::string &s) {
  return !s.empty() && s.size() <= 64 && !(s[0] >= '0' && s[0] <= '9') &&
    s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") == std::string::npos;
}

inline bool profile(const Json &p) {
  const auto &fields = p["fields"];
  if (!ac2::unique(p) || p.obj.size() != 6 || !ac2::decimal(p["id"]) ||
      !text_ok(p["label"], 256) || !identifier(p["purpose"].str) ||
      !ac2::integer(p["version"], UINT32_MAX) || !p["version"].num ||
      !text_ok(p["key"], 128) ||
      p["key"].str.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:-") != std::string::npos ||
      fields.type != Json::Obj || fields.obj.size() > 64 || !ac2::unique(fields)) return false;
  for (const auto &kv : fields.obj) {
    const auto &f = kv.second;
    if (!identifier(kv.first) || f.obj.size() != 2) return false;
    const auto &t = f["type"].str;
    const auto &v = f["value"];
    if (t == "bool" && v.type == Json::Bool) continue;
    if (t == "int" && signed_int(v)) continue;
    if (t == "number" && v.type == Json::Num && std::isfinite(v.num)) continue;
    if (t == "string" && text_ok(v, 1024)) continue;
    return false;
  }
  return true;
}

// Native vg1 values use the model's float range, independent of AC2 shape limits.
inline bool real(const Json &v) {
  return v.type == Json::Num && std::abs(v.num) <= (std::numeric_limits<float>::max)() &&
         (!v.num || static_cast<float>(v.num) != 0);
}

inline bool vector_ok(const Json &v, size_t size) {
  return v.size() == size && std::all_of(v.arr.begin(), v.arr.end(), real);
}

inline bool settings(const Json &j) {
  if (j.obj.size() != 20 || !text_ok(j["name"], 1u << 20) || !signed_int(j["priority"]) ||
      !ac2::integer(j["mask"], UINT32_MAX) || j["profiles"].type != Json::Arr ||
      j["profiles"].size() > 65535 || j["effects"].type != Json::Arr || j["members"].type != Json::Arr ||
      !ac2::integer(j["index"], 255) || !ac2::integer(j["count"], 256) ||
      j["index"].num >= j["count"].num || (!j["members"].size() && j["count"].num != 1) ||
      !vector_ok(j["color"], 4)) return false;
  for (const auto &v : j["color"].arr) if (v.num < 0 || v.num > 1) return false;
  for (auto key : {"actors", "listeners", "cameras", "enabled"})
    if (j[key].type != Json::Bool) return false;
  for (auto key : {"weight", "distance", "transition"})
    if (!real(j[key]) || j[key].num < 0) return false;
  if (j["weight"].num > 1) return false;
  std::set<std::string> ids;
  for (const auto &k : j["profiles"].arr)
    if (!text_ok(k, 1u << 20) || k.str.empty() || !ids.insert(k.str).second) return false;
  for (const auto &p : j["effects"].arr)
    if (!profile(p) || !ids.erase(p["id"].str)) return false;
  return true;
}

inline bool member(const Json &m) {
  if (!ac2::unique(m) || !ac2::decimal(m["id"]) || !ac2::decimal(m["owner"]) ||
      m["enabled"].type != Json::Bool) return false;
  const auto &shape = m["shape"].str;
  if (shape == "part" || shape == "all")
    return m.obj.size() == 6 && ac2::decimal(m["source"]) &&
      (shape == "part" ? ac2::decimal(m["part"]) : m["part"].str == "0");
  const auto &a = m["local"];
  if (m.obj.size() != 8 || m["part"].str != "0" ||
      (m["source"].str != "0" && !ac2::decimal(m["source"])) ||
      !vector_ok(a, 16) || a[3].num || a[7].num || a[11].num || a[15].num != 1) return false;
  if (shape == "box") {
    if (!vector_ok(m["half"], 3)) return false;
    for (const auto &v : m["half"].arr) if (v.num <= 0) return false;
    return true;
  }
  if (shape != "convex" || m["vertices"].size() < 4 || m["vertices"].size() > 65535) return false;
  for (const auto &v : m["vertices"].arr) if (!vector_ok(v, 3)) return false;
  return true;
}

// ColliderMsgs stores validated AC2 sets sorted by numeric part ID. Binary search keeps
// a group of many distinct subsets on one compound from scanning every hull per member.
inline bool parts(const Json &m, const Json &set, std::vector<const Json *> &out, bool validated = false) {
  out.clear();
  if (!member(m) || (m["shape"].str != "part" && m["shape"].str != "all") ||
      set["t"].str != "colliderSet" || set["op"].str != "set" ||
      !ac2::integer(set["id"], 9007199254740991.) || std::to_string(set["id"].id()) != m["owner"].str ||
      m["source"].str != set["source"].str || (!validated && !ac2::supported(set))) return false;
  const auto &pieces = set["parts"].arr;
  if (m["shape"].str == "all") {
    for (const auto &p : pieces) if (p["trigger"].b) out.push_back(&p);
  } else {
    const auto &id = m["part"].str;
    auto it = std::lower_bound(pieces.begin(), pieces.end(), id,
      [](const Json &p, const std::string &key) { return ac2::before(p["part"].str, key); });
    if (it != pieces.end() && (*it)["part"].str == id && (*it)["trigger"].b) out.push_back(&*it);
  }
  return !out.empty();
}

class Receiver {
  using Clock = std::chrono::steady_clock;
  struct Pending {
    Clock::time_point touched;
    size_t bytes = 0, next = 0;
    std::set<std::string> ids;
    Json data;
  };
  std::map<std::string, Pending> pending;
  std::map<std::string, std::string> latest;

  static bool append(Pending &p, const Json &j, size_t bytes) {
    if (!settings(j) || j["index"].num != double(p.next) ||
        bytes > (1u << 20) || (p.bytes += bytes) > (16u << 20) ||
        p.ids.size() + j["members"].size() > 65535) return false;
    for (const auto &m : j["members"].arr)
      if (!member(m) || !p.ids.insert(m["id"].str).second) return false;
    if (!p.next) {
      p.data = j;
    } else {
      for (auto &kv : p.data.obj) {
        if (kv.first == "members") {
          const auto &more = j["members"].arr;
          kv.second.arr.insert(kv.second.arr.end(), more.begin(), more.end());
        } else if (kv.first != "index" && !ac2::same(kv.second, j[kv.first.c_str()])) return false;
      }
    }
    ++p.next;
    return true;
  }

 public:
  std::map<std::string, Json> groups;
  std::set<std::string> retired;

  // Shared IDs denote one scene member. Do not choose a winner by arrival order
  // while two groups still describe different versions of the same member.
  std::set<std::string> conflicts() const {
    std::map<std::string, const Json *> seen;
    std::set<std::string> inconsistent, result;
    for (const auto &entry : groups) {
      for (const auto &m : entry.second["members"].arr) {
        auto pair = seen.emplace(m["id"].str, &m);
        if (!pair.second && !ac2::same(*pair.first->second, m))
          inconsistent.insert(m["id"].str);
      }
    }
    if (!inconsistent.empty())
      for (const auto &entry : groups)
        for (const auto &m : entry.second["members"].arr)
          if (inconsistent.count(m["id"].str)) result.insert(entry.first);
    return result;
  }

  bool has_pending() const { return !pending.empty(); }
  // Retain sequence watermarks after a stalled transfer. Only a newer set can resume it.
  void expire(Clock::time_point now = Clock::now()) {
    for (auto it = pending.begin(); it != pending.end();) {
      if (now - it->second.touched >= std::chrono::seconds(30)) it = pending.erase(it);
      else ++it;
    }
  }

  bool remove_owner(const std::string &owner) {
    const auto references_owner = [&](const Json &group) {
      for (const auto &member : group["members"].arr)
        if (member["owner"].str == owner) return true;
      return false;
    };
    bool changed = false;
    for (auto it = groups.begin(); it != groups.end();) {
      if (references_owner(it->second)) {
        it = groups.erase(it);
        changed = true;
      } else ++it;
    }
    for (auto it = pending.begin(); it != pending.end();) {
      if (references_owner(it->second.data)) it = pending.erase(it);
      else ++it;
    }
    return changed;
  }

  void reset() {
    pending.clear();
    latest.clear();
    groups.clear();
    retired.clear();
  }

  void apply(const Message &message) {
    const auto &j = message.json;
    if (j["t"].str != "vg1" || !ac2::unique(j) ||
        !ac2::decimal(j["group"]) || !ac2::decimal(j["seq"])) return;
    const auto &id = j["group"].str;
    const auto &seq = j["seq"].str;
    auto &last = latest[id];
    const auto now = Clock::now();
    auto previous = pending.find(id);
    if (previous != pending.end() && now - previous->second.touched >= std::chrono::seconds(30))
      pending.erase(previous);
    if (ac2::before(seq, last) || (seq == last && !pending.count(id))) return;
    if (last != seq) {
      pending.erase(id);
      groups.erase(id);
      retired.erase(id);
      last = seq;
    }
    const auto &op = j["op"].str;
    if (op != "set" || !message.bin.empty()) {
      if (!pending.erase(id) && (op == "remove" || op == "unavailable") &&
          j.obj.size() == 4 && message.bin.empty()) retired.insert(id);
      return;
    }
    auto &p = pending[id];
    p.touched = now;
    if (append(p, j, message.line_bytes ? message.line_bytes : encode(j).size())) {
      if (double(p.next) < j["count"].num) return;
      groups.emplace(id, std::move(p.data));
    }
    pending.erase(id);
  }
};

}  // namespace blendity_link::vg1
