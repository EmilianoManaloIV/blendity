// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_protocol.h"
#include "../../core/json.h"

#include <charconv>
#include <cstring>
#include <set>

namespace bl::ll125 {
namespace {

// Adapted from vg124/wire.cpp. Validate independently of VG1 support.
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
  int depth = 0;
  auto digit = [&](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
  for (size_t i = 0; i < s.size();) {
    char c = s[i++];
    if (c == '\r' && i == s.size()) continue;
    if (c == ' ' || c == '\t') continue;
    if (c == '{' || c == '[') {
      if (++depth > 10) return false;
    } else if (c == '}' || c == ']') {
      if (--depth < 0) return false;
    } else if (c == '"') {
      if (!quoted(s, i)) return false;
    } else if (c == '-' || digit(i - 1)) {
      if (c != '-') --i;
      if (!digit(i)) return false;
      if (s[i] == '0') {
        if (digit(++i)) return false;
      } else while (digit(i)) ++i;
      if (i < s.size() && s[i] == '.') {
        if (!digit(++i)) return false;
        while (digit(i)) ++i;
      }
      if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        ++i;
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
  if (j.str.find('\0') != std::string::npos) return false;
  for (const auto &kv : j.obj)
    if (kv.first.find('\0') != std::string::npos || !keys.insert(kv.first).second || !unique(kv.second)) return false;
  for (const auto &v : j.arr) if (!unique(v)) return false;
  return true;
}

bool parse(const std::string &line, Json &j) {
  return line.size() < 512 && parse_document(line, j);
}

bool document(const std::string &line, Json &j) {
  if (line.empty() || !tokens(line)) return false;
  JsonParser p{line.data(), line.data() + line.size()};
  j = p.value();
  p.ws();
  return p.ok && p.p == p.e && j.type == Json::Obj && unique(j);
}

bool token(const std::string &s, size_t limit, bool scene = false) {
  if (s.empty() || s.size() > limit) return false;
  for (char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) continue;
    if (c == '_' || c == '-' || (!scene && (c == '.' || c == ':'))) continue;
    return false;
  }
  return true;
}

bool features(const std::string &list, Offer &offer) {
  if (list.empty()) return true;
  size_t start = 0;
  for (;;) {
    const auto comma = list.find(',', start);
    const auto item = list.substr(start, comma - start);
    const auto split = item.find('=');
    if (split == std::string::npos) return false;
    const auto name = item.substr(0, split);
    const auto number = item.substr(split + 1);
    if (!token(name, 32) || number.empty() || number.front() == '0') return false;
    int version = 0;
    const auto end = number.data() + number.size();
    const auto result = std::from_chars(number.data(), end, version);
    if (result.ec != std::errc() || result.ptr != end || version < 1 || version > 65535 ||
        !offer.features.emplace(name, version).second) return false;
    // A paired Unity hello has room for one compact reflection offer. Keep
    // explicit versions authoritative and reject duplicate aliases.
    if (name == "rp" && version == 1)
      for (const auto *feature : {"lights", "probes", "lighting126"})
        if (!offer.features.emplace(feature, 1).second) return false;
    if (comma == std::string::npos) return true;
    start = comma + 1;
  }
}

Offer denied(const char *reason) {
  Offer offer;
  offer.reason = reason;
  return offer;
}

bool valid(const Binding &b) {
  return token(b.peer, 64) && token(b.scene, 128, true) && token(b.session, 64);
}
}  // namespace

bool parse_document(const std::string &line, Json &j) {
  return document(line, j);
}

Offer parse_offer(const std::string &hello) {
  if (hello.empty()) return denied("Waiting for a client hello. Keep legacy sync active.");
  Json j;
  if (!parse(hello, j) || j["t"].str != "client")
    return denied("Invalid client hello. Reconnect with a complete line under 512 bytes.");
  const Json *field = nullptr;
  for (const auto &kv : j.obj) if (kv.first == "ll125") field = &kv.second;
  if (!field) return denied("Legacy peer. Update the bridge to negotiate additional features.");
  const auto &s = field->str;
  if (s.compare(0, 2, "1|")) return denied("Expected ll125 version 1. Check the bridge version.");
  const auto peer_end = s.find('|', 2);
  if (peer_end == std::string::npos) return denied("Incomplete offer. Reconnect with a peer ID and state.");
  const auto state_end = s.find('|', peer_end + 1);
  const auto state = s.substr(peer_end + 1, state_end - peer_end - 1);
  Offer offer;
  offer.peer = s.substr(2, peer_end - 2);
  if (!token(offer.peer, 64) || state_end == std::string::npos || (state != "ready" && state != "busy") ||
      !features(s.substr(state_end + 1), offer))
    return denied("Invalid ll125 offer. Check peer ID, readiness and unique feature versions.");
  offer.extended = true;
  offer.ready = state == "ready";
  if (!offer.ready) offer.reason = "Peer is busy. Reconnect when ready.";
  return offer;
}

Decision check(const Offer &offer, const std::string &feature, int version) {
  if (!offer.extended || !offer.ready || !token(offer.peer, 64))
    return {false, offer.reason.empty() ? "No ready peer. Reconnect." : offer.reason};
  if (!token(feature, 32) || version < 1 || version > 65535)
    return {false, "Invalid request. Check the feature name and version."};
  const auto found = offer.features.find(feature);
  if (found == offer.features.end())
    return {false, feature + " was not advertised. Use legacy sync or update the bridge."};
  if (found->second != version)
    return {false, feature + " version mismatch. Use a bridge offering version " + std::to_string(version) + "."};
  return {true, {}};
}

std::string session_line(const Offer &offer, const Binding &b) {
  if (!offer.extended || offer.peer != b.peer || !valid(b)) return {};
  JsonWriter w;
  w.obj().key("t").str("ll125").key("v").integer(1).key("peer").str(b.peer)
      .key("scene").str(b.scene).key("session").str(b.session).key("ready").boolean(offer.ready).end();
  return w.out;
}

bool matches(const Binding &active, const Binding &incoming) {
  return valid(active) && active.peer == incoming.peer && active.scene == incoming.scene &&
         active.session == incoming.session;
}

}  // namespace bl::ll125
