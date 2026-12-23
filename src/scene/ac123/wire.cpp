// SPDX-License-Identifier: GPL-2.0-or-later
#include "wire.h"

#include "../../core/json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>

namespace bl::ac123 {
namespace {
using bl::Json;
using bl::JsonWriter;
constexpr uint64_t kMaxOwner = 9007199254740991ULL;
constexpr size_t kMaxLine = kWireBytes;
constexpr const char *kNames[] = {"box", "sphere", "capsule", "hull"};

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
  auto digit = [&](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
  for (size_t i = 0; i < s.size();) {
    char c = s[i++];
    if (c == ' ' || c == '\t') continue;
    if (c == '{' || c == '[') {
      if (++depth > 10) return false;
    } else if (c == '}' || c == ']') {
      if (--depth < 0) return false;
    } else if (c == '"') {
      const size_t begin = i - 1;
      if (!quoted(s, i)) return false;
      // Numeric IDs and limits must be integer tokens before binary64 conversion.
      // Array members inherit the key until the next field in these flat schemas.
      const size_t next = s.find_first_not_of(" \t", i);
      if (next != std::string::npos && s[next] == ':') {
        bl::JsonParser key{s.data() + begin, s.data() + i};
        const auto name = key.string();
        integral = name == "id" || name == "v" || name == "layer" || name == "mask" ||
                   name == "bytes" || name == "triangles" || name == "versions" || name == "parts" || name == "vertices";
        if (name == "vertices" && depth > 2) integral = false;  // Hull points, not hello limits.
      }
    } else if (c == '-' || digit(i - 1)) {
      if (c != '-') --i;
      if (!digit(i)) return false;
      if (s[i] == '0') {
        if (digit(++i)) return false;
      } else while (digit(i)) ++i;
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

bool unique_keys(const Json &j, bool parts = false) {
  if (j.obj.size() > 64 || j.size() > (parts ? kWireParts : 128)) return false;
  std::set<std::string> keys;
  for (const auto &kv : j.obj)
    if (!keys.insert(kv.first).second || !utf8(kv.first) || !unique_keys(kv.second, kv.first == "parts")) return false;
  for (const auto &v : j.arr) if (!unique_keys(v)) return false;
  return utf8(j.str);
}

bool parse(const std::string &s, Json &j) {
  if (s.empty() || s.size() > kMaxLine || !tokens(s)) return false;
  bl::JsonParser p{s.data(), s.data() + s.size()};
  j = p.value();
  p.ws();
  return p.ok && p.p == p.e && j.type == Json::Obj && unique_keys(j);
}

bool integer(const Json &v, double lo, double hi) {
  return v.type == Json::Num && v.num >= lo && v.num <= hi && std::floor(v.num) == v.num;
}

bool decimal(const Json &v, uint64_t &out) {
  const auto &s = v.str;
  if (s.empty() || s.size() > 20 || (s.size() > 1 && s.front() == '0')) return false;
  const auto r = std::from_chars(s.data(), s.data() + s.size(), out);
  return r.ec == std::errc() && r.ptr == s.data() + s.size();
}

bool reason_ok(const std::string &s) {
  return !s.empty() && s.size() <= 64 &&
         s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
}

bool supported(const WireEvent &e, const WireCaps &c) {
  if (e.parts.size() > kWireParts || (int)e.parts.size() > c.parts || (e.moving && !c.metadata && !c.moving)) return false;
  const Part &first = e.parts.front();
  for (const Part &p : e.parts) {
    if ((int)p.hull.vertices.size() > c.vertices || (int)p.hull.triangles.size() > c.triangles) return false;
    if (c.metadata) continue;
    if ((p.shape == Shape::Hull && !c.hull) || (p.trigger && !c.trigger) ||
        (!p.material.empty() && !c.material)) return false;
    const int layer = p.layer.value_or(0);
    const auto mask = p.mask.value_or(UINT32_MAX);
    if ((layer || mask != UINT32_MAX) && !c.filter) return false;
    if (!c.mixed && (p.trigger != first.trigger || p.material != first.material ||
                     layer != first.layer.value_or(0) || mask != first.mask.value_or(UINT32_MAX))) return false;
  }
  return true;
}

float clean(float v) { return v == 0 ? 0.f : v; }

#if !defined(__cpp_lib_to_chars) && !(defined(_MSC_VER) && _MSC_VER >= 1924)
// JsonWriter falls back to nine digits on older libc++. AC2 compares bytes,
// so find the first significant-digit count that round-trips through our reader.
std::string portable_float(float value) {
  const float magnitude = std::abs(value);
  const std::string sign = value < 0 ? "-" : "";
  char buffer[64];
  std::string digits;
  int exponent = 0;
  for (int places = 0; places < std::numeric_limits<float>::max_digits10; ++places) {
    std::snprintf(buffer, sizeof(buffer), "%.*e", places, (double)magnitude);
    const char *e = std::strchr(buffer, 'e');
    exponent = std::atoi(e + 1);
    // Take only the digits. The locale's decimal separator never enters JSON.
    digits.assign(1, buffer[0]);
    digits.append(e - places, (size_t)places);
    const std::string scale = "e" + std::to_string(exponent - places);
    auto reads_as = [&](const std::string &coefficient) {
      const std::string text = coefficient + scale;
      double parsed = 0;
      fast_float::from_chars(text.data(), text.data() + text.size(), parsed);
      return (float)parsed == magnitude;
    };
    if (reads_as(digits)) break;
    // An exact power of two has a wider rounding interval above it than below.
    // Its nearest shorter decimal may miss below while the next one fits.
    int power;
    if (std::frexp(magnitude, &power) == 0.5f) {
      const auto upper = std::to_string(std::atoi(digits.c_str()) + 1);
      if (upper.size() == digits.size() && reads_as(upper)) {
        digits = upper;
        break;
      }
    }
  }
  const int point = exponent + 1;
  std::string fixed = digits;
  if (point <= 0) fixed = "0." + std::string((size_t)-point, '0') + digits;
  else if (point < (int)digits.size()) fixed.insert((size_t)point, ".");
  else fixed.append((size_t)point - digits.size(), '0');
  std::string scientific = digits;
  if (digits.size() > 1) scientific.insert(1, ".");
  scientific += exponent < 0 ? "e-" : "e+";
  if (std::abs(exponent) < 10) scientific += '0';
  scientific += std::to_string(std::abs(exponent));
  return sign + (fixed.size() <= scientific.size() ? fixed : scientific);
}
#endif

void geometry_number(JsonWriter &w, float value) {
#if defined(__cpp_lib_to_chars) || (defined(_MSC_VER) && _MSC_VER >= 1924)
  w.num(clean(value));
#else
  // All geometry passed model validation and is bounded by one million.
  if (value == std::trunc(value) && std::abs(value) < 100000) w.integer((int64_t)value);
  else w.raw(portable_float(value));
#endif
}

void vector3(JsonWriter &w, Vec3 p, bool reflect) {
  w.arr();
  geometry_number(w, reflect ? -p.x : p.x);
  geometry_number(w, p.y);
  geometry_number(w, p.z);
  w.end();
}

bool wire_part(const Part &p, Part &out) {
  if (!canonical_part(p, out)) return false;
  // Preserve a unit quaternion already rounded to binary32. Repeated float
  // normalization otherwise changes valid snapshots by an ULP on every replay.
  Quat q = p.rotation;
  const double squared = double(q.x)*q.x + double(q.y)*q.y + double(q.z)*q.z + double(q.w)*q.w;
  if (std::abs(squared - 1) > 1.5e-7) {
    const double norm = std::sqrt(squared);
    q = {(float)(q.x/norm), (float)(q.y/norm), (float)(q.z/norm), (float)(q.w/norm)};
  }
  for (float n : {q.w, q.x, q.y, q.z}) {
    if (!n) continue;
    if (n < 0) q = {-q.x, -q.y, -q.z, -q.w};
    break;
  }
  out.rotation = {clean(q.x), clean(q.y), clean(q.z), clean(q.w)};
  return true;
}

void write_part(JsonWriter &w, const Part &p) {
  w.obj().key("part").str(std::to_string(p.id)).key("shape").str(kNames[(int)p.shape]).key("center");
  vector3(w, p.center, true);
  Quat q = p.rotation;
  if (q.w == 0 && q.x == 0 && (q.y > 0 || (q.y == 0 && q.z > 0))) q = {-q.x, -q.y, -q.z, -q.w};
  w.key("rotation").arr();
  for (float component : {q.x, -q.y, -q.z, q.w}) geometry_number(w, component);
  w.end();
  if (p.shape == Shape::Box) vector3(w.key("size"), p.size, false);
  else if (p.shape == Shape::Hull) {
    w.key("vertices").arr();
    for (Vec3 v : p.hull.vertices) vector3(w, v, true);
    w.end().key("triangles").arr();
    for (const auto &t : p.hull.triangles) w.arr().integer(t[0]).integer(t[2]).integer(t[1]).end();
    w.end();
  } else {
    geometry_number(w.key("radius"), p.radius);
    if (p.shape == Shape::Capsule) geometry_number(w.key("height"), p.height);
  }
  w.key("material").str(p.material).key("layer").integer(p.layer.value_or(0))
      .key("mask").integer(p.mask.value_or(UINT32_MAX)).key("trigger").boolean(p.trigger).end();
}

bool scalar(const Json &v, float &out) {
  if (v.type != Json::Num || !(std::abs(v.num) <= 1e6)) return false;
  out = (float)v.num;
  return out != 0 || v.num == 0;
}

bool vector3(const Json &v, Vec3 &out, bool reflect) {
  if (v.size() != 3 || !scalar(v[0], out.x) || !scalar(v[1], out.y) || !scalar(v[2], out.z)) return false;
  if (reflect) out.x = -out.x;
  return true;
}

bool read_hull(const Json &j, Hull &h) {
  const auto &vertices = j["vertices"], &faces = j["triangles"];
  if (vertices.size() < 4 || vertices.size() > kMaxHullVertices ||
      faces.size() < 4 || faces.size() > kMaxHullTriangles) return false;
  for (const Json &v : vertices.arr) {
    Vec3 point;
    if (!vector3(v, point, true)) return false;
    h.vertices.push_back(point);
  }
  for (const Json &f : faces.arr) {
    if (f.size() != 3) return false;
    for (const auto &i : f.arr) if (!integer(i, 0, (double)vertices.size() - 1)) return false;
    h.triangles.push_back({(uint32_t)f[0].num, (uint32_t)f[2].num, (uint32_t)f[1].num});
  }
  return true;
}

bool read_part(const Json &j, Part &out) {
  Part p;
  if (!decimal(j["part"], p.id) || !p.id || !vector3(j["center"], p.center, true) ||
      j["material"].type != Json::Str || !integer(j["layer"], 0, 31) ||
      !integer(j["mask"], 0, UINT32_MAX) || j["trigger"].type != Json::Bool) return false;
  p.material = j["material"].str;
  p.layer = (int)j["layer"].num;
  p.mask = (uint32_t)j["mask"].num;
  p.trigger = j["trigger"].b;
  const auto &r = j["rotation"];
  auto &q = p.rotation;
  if (r.size() != 4 || !scalar(r[0], q.x) || !scalar(r[1], q.y) ||
      !scalar(r[2], q.z) || !scalar(r[3], q.w)) return false;
  q.y = -q.y;
  q.z = -q.z;
  const auto &shape = j["shape"].str;
  if (shape == "box") {
    if (j.obj.size() != 9 || !vector3(j["size"], p.size, false)) return false;
  } else if (shape == "sphere") {
    p.shape = Shape::Sphere;
    if (j.obj.size() != 9 || !scalar(j["radius"], p.radius)) return false;
  } else if (shape == "capsule") {
    p.shape = Shape::Capsule;
    if (j.obj.size() != 10 || !scalar(j["radius"], p.radius) || !scalar(j["height"], p.height)) return false;
  } else if (shape == "hull") {
    p.shape = Shape::Hull;
    if (j.obj.size() != 10 || !read_hull(j, p.hull)) return false;
  } else return false;
  return wire_part(p, out);
}

bool valid_motion(const WireEvent &e) {
  return !e.moving || std::any_of(e.parts.begin(), e.parts.end(), [](const Part &p) { return !p.trigger; });
}

bool read_event(const Json &j, WireEvent &e) {
  if (j["t"].str != "colliderSet" || !integer(j["v"], 2, 2) || !integer(j["id"], 1, kMaxOwner) ||
      !decimal(j["seq"], e.seq) || !e.seq) return false;
  e.owner = (uint64_t)j["id"].num;
  const auto &op = j["op"].str;
  if (op == "remove") {
    e.op = WireOp::Remove;
    return j.obj.size() == 5;
  }
  if (op == "unavailable") {
    e.op = WireOp::Unavailable;
    e.reason = j["reason"].str;
    return j.obj.size() == 6 && reason_ok(e.reason);
  }
  const auto &parts = j["parts"];
  if (op != "set" || j.obj.size() != 8 || !decimal(j["source"], e.source) || !e.source ||
      !parts.size() || parts.size() > kWireParts) return false;
  e.moving = j["motion"].str == "moving";
  if (!e.moving && j["motion"].str != "static") return false;
  uint64_t last = 0;
  for (const auto &item : parts.arr) {
    Part p;
    if (!read_part(item, p) || p.id <= last) return false;
    last = p.id;
    e.parts.push_back(std::move(p));
  }
  return valid_motion(e);
}
}  // namespace

WireCaps wire_caps(const std::string &hello) {
  Json j;
  if (hello.size() > 511 || !parse(hello, j) || j["t"].str != "client") return {};
  const auto &ac = j["ac"];
  WireCaps c;
  for (const auto &v : ac["versions"].arr) {
    if (!integer(v, 1, 65535)) return {};
    if (v.num == 2) c.version = 2;
  }
  c.metadata = ac["mode"].str == "metadata";
  if (!c.version || (!c.metadata && ac["mode"].str != "native") ||
      ac["features"].type != Json::Arr || !integer(ac["parts"], 1, kWireParts) ||
      !integer(ac["vertices"], 0, 65535) || !integer(ac["triangles"], 0, 65535)) return {};
  for (const auto &field : ac.obj) {
    if (field.first != "bytes") continue;
    if (!integer(field.second, 256, UINT32_MAX)) return {};
    c.bytes = (int)std::min((double)kMaxLine, field.second.num);
  }
  c.parts = (int)ac["parts"].num;
  c.vertices = std::min(kMaxHullVertices, (int)ac["vertices"].num);
  c.triangles = std::min(kMaxHullTriangles, (int)ac["triangles"].num);
  for (const auto &f : ac["features"].arr) {
    if (f.type != Json::Str) return {};
    if (f.str == "hull") c.hull = true;
    if (f.str == "material") c.material = true;
    if (f.str == "trigger") c.trigger = true;
    if (f.str == "filter") c.filter = true;
    if (f.str == "mixed") c.mixed = true;
    if (f.str == "moving") c.moving = true;
  }
  return c;
}

WireResult wire_encode(const WireEvent &e, const WireCaps &caps) {
  if (!e.owner || e.owner > kMaxOwner || !e.seq) return {{}, "invalid identity", false};
  const bool set = e.op == WireOp::Set;
  const bool unavailable = e.op == WireOp::Unavailable;
  if ((!set && !unavailable && e.op != WireOp::Remove) || set == e.parts.empty() ||
      (set && (!e.source || !valid_motion(e))) || e.parts.size() > kMaxParts ||
      (unavailable ? !reason_ok(e.reason) : !e.reason.empty()))
    return {{}, "invalid event", false};
  std::vector<Part> parts;
  std::set<uint64_t> ids;
  size_t material_bytes = 0;
  bool oversized = e.parts.size() > kWireParts;
  for (const auto &p : e.parts) {
    oversized |= p.material.size() > kMaxLine - material_bytes;
    if (!oversized) material_bytes += p.material.size();
    Part canonical;
    // Validate even on refusal, without copying an unbounded material into staging.
    if (!ids.insert(p.id).second || !utf8(p.material) ||
        !(oversized ? valid_part(p) : wire_part(p, canonical)))
      return {{}, "invalid part " + std::to_string(p.id), false};
    if (!oversized) parts.push_back(std::move(canonical));
  }
  JsonWriter w;
  if (caps.version != 2) {
    w.obj().key("t").str("collider").key("id").integer((int64_t)e.owner).key("shape").str("none").end();
    return {w.out, set ? "unsupported" : "", set};
  }
  if (caps.bytes < 256) return {{}, "invalid byte limit", false};
  const size_t limit = std::min(kMaxLine, (size_t)caps.bytes);
  const bool refused = set && (oversized || !supported(e, caps));
  w.obj().key("t").str("colliderSet").key("v").integer(2).key("id").integer((int64_t)e.owner)
      .key("seq").str(std::to_string(e.seq)).key("op");
  const size_t prefix = w.out.size();
  if (refused || unavailable) w.str("unavailable").key("reason").str(refused ? "unsupported" : e.reason);
  else if (!set) w.str("remove");
  else {
    std::sort(parts.begin(), parts.end(), [](const Part &a, const Part &b) { return a.id < b.id; });
    w.str("set").key("source").str(std::to_string(e.source)).key("motion").str(e.moving ? "moving" : "static")
        .key("parts").arr();
    for (const auto &p : parts) write_part(w, p);
    w.end();
  }
  w.end();
  if (w.out.size() > limit) {
    // Apply the receiver budget to actual escaped UTF-8, retaining identity and sequence.
    w.out.resize(prefix);
    w.out += R"("unavailable","reason":"unsupported"})";
    return {std::move(w.out), "unsupported", true};
  }
  return {std::move(w.out), refused ? "unsupported" : "", refused};
}

bool wire_decode(const std::string &line, WireEvent &event, std::string &error) {
  Json j;
  WireEvent decoded;
  if (!parse(line, j) || !read_event(j, decoded)) {
    error = "invalid colliderSet v2";
    return false;
  }
  event = std::move(decoded);
  error.clear();
  return true;
}
}  // namespace bl::ac123
