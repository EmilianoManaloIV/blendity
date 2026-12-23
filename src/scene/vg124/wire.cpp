// SPDX-License-Identifier: GPL-2.0-or-later
#include "wire.h"
#include "../../core/json.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <limits>
#include <locale>
#include <set>
#include <sstream>

namespace bl::vg124 {
namespace {
constexpr size_t kLine = 1024 * 1024, kTotal = 16 * kLine, kMembers = 65535;
constexpr int kChunks = 256;

// Same lexical checks as AC2, with vg1 integer keys.
bool utf8(const std::string &s) {
  for (size_t i = 0; i < s.size();) {
    unsigned c = (unsigned char)s[i++];
    if (c < 128) continue;
    if (c < 194 || c > 244) return false;
    int n = c < 224 ? 1 : c < 240 ? 2 : 3;
    unsigned code = c & (63u >> n);
    for (int j = 0; j < n; ++j) {
      if (i == s.size() || (s[i] & 192) != 128) return false;
      code = code * 64 + (s[i++] & 63);
    }
    if ((n == 2 && code < 2048) || (n == 3 && code < 65536) ||
        (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return false;
  }
  return true;
}

bool unicode_unit(const std::string &s, size_t &i, unsigned &code) {
  if (s.size() - i < 4) return false;
  const char *end = s.data() + i + 4;
  auto r = std::from_chars(s.data() + i, end, code, 16);
  i += 4;
  return r.ec == std::errc() && r.ptr == end;
}

bool quoted(const std::string &s, size_t &i) {
  while (i < s.size() && s[i] != '"') {
    if ((unsigned char)s[i] < 32) return false;
    if (s[i++] != '\\') continue;
    if (i == s.size() || !s[i] || !std::strchr("\"\\/bfnrtu", s[i])) return false;
    if (s[i++] != 'u') continue;
    unsigned code;
    if (!unicode_unit(s, i, code) || (code >= 0xdc00 && code <= 0xdfff)) return false;
    if (code < 0xd800 || code >= 0xdc00) continue;
    if (s.compare(i, 2, "\\u")) return false;
    i += 2;
    if (!unicode_unit(s, i, code) || code < 0xdc00 || code > 0xdfff) return false;
  }
  if (i == s.size()) return false;
  ++i;
  return true;
}

// Bound the tree before allocation. The shared reader accepts some non-JSON tokens and
// truncated containers, so require complete delimiters, valid escapes and JSON numbers here.
bool tokens(const std::string &s) {
  if (!utf8(s)) return false;
  // parse() already bounds the input by bytes. Counting punctuation as
  // tokens rejected valid large sets well before the negotiated byte limit.
  int depth = 0;
  bool integral = false;
  // A field object is five containers deep. Its tag can follow its value.
  bool type_key = false, int_tag = false, decimal_token = false;
  auto digit = [&](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
  for (size_t i = 0; i < s.size();) {
    char c = s[i++];
    if (c == ' ' || c == '\t') continue;
    if (c == '{' || c == '[') {
      if (++depth > 10) return false;
      if (depth == 5) type_key = int_tag = decimal_token = false;
    } else if (c == '}' || c == ']') {
      if (depth == 5 && int_tag && decimal_token) return false;
      if (--depth < 0) return false;
    } else if (c == '"') {
      const size_t begin = i - 1;
      if (!quoted(s, i)) return false;
      // Numeric IDs and limits must be integer tokens before binary64 conversion.

      const size_t next = s.find_first_not_of(" \t", i);
      if (next != std::string::npos && s[next] == ':') {
        bl::JsonParser key{s.data() + begin, s.data() + i};
        const auto name = key.string();
        integral = (depth == 1 && (name == "vg" || name == "index" || name == "count" ||
                                   name == "mask" || name == "priority")) ||
                   (depth == 3 && name == "version");
        type_key = depth == 5 && name == "type";
      } else if (type_key) {
        JsonParser tag{s.data() + begin, s.data() + i};
        int_tag = tag.string() == "int";
        type_key = false;
      }
    } else if (c == '-' || digit(i - 1)) {
      if (c != '-') --i;
      if (!digit(i)) return false;
      if (s[i] == '0') {
        if (digit(++i)) return false;
      } else while (digit(i)) ++i;
      if (depth == 5 && i < s.size() && (s[i] == '.' || s[i] == 'e' || s[i] == 'E')) decimal_token = true;
      if (i < s.size() && s[i] == '.') {
        if (integral || !digit(++i)) return false;
        while (digit(i)) ++i;
      }
      if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        ++i;
        if (integral) return false;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
        if (!digit(i)) return false;
        while (digit(i)) ++i;
      }
    } else if (c == 't' && !s.compare(i, 3, "rue")) i += 3;
    else if (c == 'f' && !s.compare(i, 4, "alse")) i += 4;
    else if (c == 'n' && !s.compare(i, 3, "ull")) i += 3;
    else if (c != ',' && c != ':') return false;
  }
  return depth == 0;
}



bool unique(const Json &j) {
  std::set<std::string> keys;
  if (j.obj.size() > 64 || j.size() > kMembers || j.str.find('\0') != std::string::npos) return false;
  for (const auto &kv : j.obj)
    if (kv.first.find('\0') != std::string::npos || !keys.insert(kv.first).second || !unique(kv.second)) return false;
  for (const auto &v : j.arr) if (!unique(v)) return false;
  return true;
}

bool parse(const std::string &line, Json &j) {
  if (line.empty() || line.size() > kLine || !tokens(line)) return false;
  JsonParser p{line.data(), line.data() + line.size()};
  j = p.value();
  p.ws();
  return p.ok && p.p == p.e && j.type == Json::Obj && unique(j);
}

bool integer(const Json &v, double lo, double hi) {
  return v.type == Json::Num && v.num >= lo && v.num <= hi && std::floor(v.num) == v.num;
}

bool real(const Json &v, float &f) {
  if (v.type != Json::Num || !(std::abs(v.num) <= std::numeric_limits<float>::max())) return false;
  f = static_cast<float>(v.num);
  return f || !v.num;
}

bool point(const Json &j, Vec3 &p) {
  return j.size() == 3 && real(j[0], p.x) && real(j[1], p.y) && real(j[2], p.z);
}

bool read_member(const Json &j, Member &m) {
  if (!parse_id(j["id"].str, m.id) || !parse_id(j["owner"].str, m.owner) ||
      (j["part"].str != "0" && !parse_id(j["part"].str, m.part)) ||
      (j["source"].str != "0" && !parse_id(j["source"].str, m.source_revision)) ||
      j["enabled"].type != Json::Bool) return false;
  m.enabled = j["enabled"].b;
  const auto &s = j["shape"].str;
  if (s == "part" || s == "all") {
    m.shape = s == "all" ? Shape::AllTriggers : Shape::TriggerPart;
    return m.source_revision && j.obj.size() == 6;
  }
  if (j.obj.size() != 8 || j["local"].size() != 16) return false;
  for (int i = 0; i < 16; ++i) if (!real(j["local"][i], m.local.m[i])) return false;
  if (s == "box") return point(j["half"], m.half_extents);
  if (s != "convex") return false;
  m.shape = Shape::Convex;
  for (const auto &v : j["vertices"].arr) if (!point(v, m.vertices.emplace_back())) return false;
  return true;
}

bool read_profile(const Json &j, Profile &p) {
  if (j.obj.size() != 6 || !parse_id(j["id"].str, p.id) || !integer(j["version"], 1, UINT32_MAX) ||
      j["label"].type != Json::Str || j["key"].type != Json::Str || j["purpose"].type != Json::Str ||
      j["fields"].type != Json::Obj) return false;
  p.version = static_cast<uint32_t>(j["version"].num);
  p.label = j["label"].str;
  p.key = j["key"].str;
  p.purpose = j["purpose"].str;
  for (const auto &[key, field] : j["fields"].obj) {
    if (field.obj.size() != 2) return false;
    const auto &t = field["type"].str;
    const auto &v = field["value"];
    if (t == "bool" && v.type == Json::Bool) p.fields[key] = v.b;
    else if (t == "int" && integer(v, INT32_MIN, INT32_MAX)) p.fields[key] = static_cast<int32_t>(v.num);
    else if (t == "number" && v.type == Json::Num) p.fields[key] = v.num;
    else if (t == "string" && v.type == Json::Str) p.fields[key] = v.str;
    else return false;
  }
  return true;
}

bool read_set(const Json &j, WireEvent &e) {
  auto &g = e.settings;
  g.id = e.group;
  auto &c = g.color;
  const auto &a = j["color"];
  if (j.obj.size() != 20 || j["name"].type != Json::Str || j["enabled"].type != Json::Bool ||
      !integer(j["priority"], INT32_MIN, INT32_MAX) || !integer(j["mask"], 0, UINT32_MAX) ||
      !real(j["weight"], g.weight) || !real(j["distance"], g.blend_distance) ||
      !real(j["transition"], g.transition_seconds) || j["actors"].type != Json::Bool ||
      j["listeners"].type != Json::Bool || j["cameras"].type != Json::Bool || a.size() != 4 ||
      !real(a[0], c.x) || !real(a[1], c.y) || !real(a[2], c.z) || !real(a[3], c.w) ||
      j["profiles"].type != Json::Arr || j["effects"].type != Json::Arr ||
      j["members"].type != Json::Arr) return false;
  g.label = j["name"].str;
  g.enabled = j["enabled"].b;
  g.priority = j["priority"].integer();
  g.layer_mask = static_cast<uint32_t>(j["mask"].num);
  g.actors = j["actors"].b;
  g.listeners = j["listeners"].b;
  g.cameras = j["cameras"].b;
  for (const auto &k : j["profiles"].arr) g.profile_keys.push_back(k.str);
  for (const auto &p : j["effects"].arr) if (!read_profile(p, e.effects.emplace_back())) return false;
  for (const auto &m : j["members"].arr) if (!read_member(m, e.members.emplace_back())) return false;
  return true;
}

bool valid(const WireEvent &e) {
  if (e.members.size() > kMembers || (e.settings.id && e.settings.id != e.group)) return false;
  if (!e.settings.members.empty()) {
    if (e.settings.members.size() != e.members.size()) return false;
    for (size_t i = 0; i < e.members.size(); ++i)
      if (e.settings.members[i] != e.members[i].id) return false;
  }
  std::map<Id, Id> sources;
  for (const auto &m : e.members) {
    if (m.shape == Shape::TriggerPart || m.shape == Shape::AllTriggers) {
      if (!m.source_revision || sources.emplace(m.owner, m.source_revision).first->second != m.source_revision)
        return false;
    }
    if (m.vertices.size() > kMembers) return false;
  }
  const auto &keys = e.settings.profile_keys;
  if (keys.size() > kMembers || e.settings.label.find('\0') != std::string::npos) return false;
  for (const auto &k : keys) if (k.find('\0') != std::string::npos) return false;
  std::set<std::string> remaining(keys.begin(), keys.end());
  for (const auto &p : e.effects)
    if (!remaining.erase(std::to_string(p.id)) || !valid_profile(p)) return false;
  Model model;
  model.members = e.members;
  model.groups.push_back(e.settings);
  model.groups.back().id = e.group;
  return valid_model(model);
}

void write_profile(JsonWriter &w, const Profile &p) {
  w.obj().key("id").str(std::to_string(p.id)).key("label").str(p.label)
      .key("purpose").str(p.purpose).key("version").integer(p.version).key("key").str(p.key)
      .key("fields").obj();
  for (const auto &[key, value] : p.fields) {
    w.key(key.c_str()).obj().key("type");
    if (auto b = std::get_if<bool>(&value)) w.str("bool").key("value").boolean(*b);
    else if (auto i = std::get_if<int32_t>(&value)) w.str("int").key("value").integer(*i);
    else if (auto d = std::get_if<double>(&value)) {
      std::ostringstream number;
      number.imbue(std::locale::classic());
      number.precision(std::numeric_limits<double>::max_digits10);
      number << *d;
      w.str("number").key("value").raw(number.str());
    } else w.str("string").key("value").str(std::get<std::string>(value));
    w.end();
  }
  w.end().end();
}

std::string metadata(const WireEvent &e) {
  JsonWriter w;
  const auto &g = e.settings;
  const auto &c = g.color;
  w.obj().key("t").str("vg1").key("group").str(std::to_string(e.group))
      .key("seq").str(std::to_string(e.seq)).key("op");
  if (e.op != WireOp::Set) return w.str(e.op == WireOp::Remove ? "remove" : "unavailable").end().out;
  w.str("set").key("name").str(g.label).key("enabled").boolean(g.enabled)
      .key("priority").integer(g.priority).key("weight").num(g.weight)
      .key("distance").num(g.blend_distance).key("transition").num(g.transition_seconds)
      .key("mask").integer(g.layer_mask).key("actors").boolean(g.actors)
      .key("cameras").boolean(g.cameras).key("listeners").boolean(g.listeners)
      .key("color").arr().num(c.x).num(c.y).num(c.z).num(c.w).end().key("profiles").arr();
  for (const auto &key : g.profile_keys) w.str(key);
  w.end().key("effects").arr();
  for (const auto &p : e.effects) write_profile(w, p);
  w.end();
  return w.out;
}

void write_point(JsonWriter &w, Vec3 v) {
  w.arr().num(v.x).num(v.y).num(v.z).end();
}

std::string member_json(const Member &m) {
  JsonWriter w;
  w.obj().key("id").str(std::to_string(m.id)).key("owner").str(std::to_string(m.owner))
      .key("part").str(std::to_string(m.part)).key("source").str(std::to_string(m.source_revision))
      .key("enabled").boolean(m.enabled).key("shape");
  if (m.shape == Shape::TriggerPart) w.str("part");
  else if (m.shape == Shape::AllTriggers) w.str("all");
  else {
    w.str(m.shape == Shape::Box ? "box" : "convex").key("local").nums(m.local.m, 16);
    if (m.shape == Shape::Box) write_point(w.key("half"), m.half_extents);
    else {
      w.key("vertices").arr();
      for (Vec3 v : m.vertices) write_point(w, v);
      w.end();
    }
  }
  return w.end().out;
}

std::string framing(size_t index, size_t count) {
  return ",\"index\":" + std::to_string(index) + ",\"count\":" + std::to_string(count) + ",\"members\":[";
}
} // namespace

bool wire_offered(const std::string &hello) {
  Json j;
  return hello.size() <= 511 && parse(hello, j) && j["t"].str == "client" && integer(j["vg"], 1, 1);
}

std::vector<std::string> wire_encode(const WireEvent &e) {
  if (!e.group || !e.seq) return {};
  if (e.op == WireOp::Remove || e.op == WireOp::Unavailable) return {metadata(e)};
  if (e.op != WireOp::Set || !valid(e)) return {};
  const auto prefix = metadata(e);
  if (!utf8(prefix)) return {};
  const size_t overhead = prefix.size() + framing(kChunks, kChunks).size() + 2;
  if (overhead > kLine) return {};
  std::vector<std::string> lines(1);
  size_t total = overhead;
  for (const auto &m : e.members) {
    auto part = member_json(m);
    if (part.size() + overhead > kLine) return {};
    if (overhead + lines.back().size() + 1 + part.size() > kLine && !lines.back().empty()) {
      if (lines.size() == kChunks) return {};
      lines.emplace_back();
      total += overhead;
    }
    if (!lines.back().empty()) {
      lines.back() += ',';
      ++total;
    }
    if ((total += part.size()) > kTotal) return {};
    lines.back() += part;
  }
  for (size_t i = 0; i < lines.size(); ++i)
    lines[i] = prefix + framing(i, lines.size()) + lines[i] + "]}";
  return lines;
}

void WireReceiver::interrupt() {
  active_ = false;
  next_ = count_ = 0;
  bytes_ = 0;
  pending_ = {};
  metadata_.clear();
}

WireStatus WireReceiver::accept(const std::string &line, WireEvent &out) {
  Json j;
  WireEvent e;
  auto reject = [&]() {
    if (next_) interrupt();
    return WireStatus::Rejected;
  };
  if (!parse(line, j) || j["t"].str != "vg1" || !parse_id(j["group"].str, e.group) ||
      !parse_id(j["seq"].str, e.seq)) return reject();
  if (e.group != group_ || e.seq < seq_ || (e.seq == seq_ && !next_)) return WireStatus::Rejected;
  if (e.seq > seq_) {
    interrupt();
    seq_ = e.seq;
  }
  const auto &op = j["op"].str;
  if (op == "remove" || op == "unavailable") {
    if (j.obj.size() != 4 || next_) return reject();
    e.op = op == "remove" ? WireOp::Remove : WireOp::Unavailable;
    out = std::move(e);
    return WireStatus::Complete;
  }
  if (op != "set" || !integer(j["index"], next_, next_) || !integer(j["count"], 1, kChunks) ||
      (bytes_ += line.size()) > kTotal || !read_set(j, e) || !valid(e)) return reject();
  const int count = j["count"].integer();
  if (count > 1 && e.members.empty()) return reject();
  if (!next_) {
    count_ = count;
    metadata_ = metadata(e);
    pending_ = std::move(e);
  } else {
    if (count_ != count || metadata_ != metadata(e) ||
        pending_.members.size() + e.members.size() > kMembers) return reject();
    pending_.members.insert(pending_.members.end(), std::make_move_iterator(e.members.begin()),
                            std::make_move_iterator(e.members.end()));
  }
  if (++next_ < count_) return WireStatus::Pending;
  if (count_ > 1 && !valid(pending_)) return reject();
  for (const auto &m : pending_.members) pending_.settings.members.push_back(m.id);
  out = std::move(pending_);
  interrupt();
  active_ = out.settings.enabled && std::any_of(out.members.begin(), out.members.end(),
                                               [](const Member &m) { return m.enabled; });
  return WireStatus::Complete;
}

} // namespace bl::vg124
