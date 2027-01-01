// SPDX-License-Identifier: GPL-2.0-or-later
// Blendity Live Link for Unreal (task 0277): the protocol without Unreal. See BlendityLinkProtocol.h.
#if __has_include("BlendityLinkProtocol.h")
#include "BlendityLinkProtocol.h"
#else  // (Blendity's own test suite compiles this file from its folder)
#include "../Public/BlendityLinkProtocol.h"
#endif

#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

namespace blendity_link {

/* ------------------------------------------------------------------------------------------------ JSON */

const Json &Json::operator[](const char *key) const {
  static const Json null;
  for (const auto &kv : obj)
    if (kv.first == key) return kv.second;
  return null;
}

const Json &Json::at(size_t i) const {
  static const Json null;
  return i < arr.size() ? arr[i] : null;
}

namespace {

struct Parser {
  const char *p, *e;
  bool ok = true, strict = true;

  void ws() {
    while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
  }
  bool lit(const char *s) {
    const size_t n = std::strlen(s);
    if ((size_t)(e - p) < n || std::memcmp(p, s, n) != 0) return false;
    p += n;
    return true;
  }
  static void utf8(std::string &s, uint32_t cp) {
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) s += (char)(0xC0 | (cp >> 6)), s += (char)(0x80 | (cp & 0x3F));
    else if (cp < 0x10000) s += (char)(0xE0 | (cp >> 12)), s += (char)(0x80 | ((cp >> 6) & 0x3F)), s += (char)(0x80 | (cp & 0x3F));
    else s += (char)(0xF0 | (cp >> 18)), s += (char)(0x80 | ((cp >> 12) & 0x3F)), s += (char)(0x80 | ((cp >> 6) & 0x3F)), s += (char)(0x80 | (cp & 0x3F));
  }
  uint32_t hex4() {
    if (e - p < 4) return ok = false, 0;
    char b[5] = {p[0], p[1], p[2], p[3], 0};
    for (int i = 0; i < 4; ++i)
      if (!std::isxdigit(static_cast<unsigned char>(p[i]))) strict = false;
    p += 4;
    return (uint32_t)std::strtoul(b, nullptr, 16);
  }
  void escape(std::string &s) {
    const char c = *p++;
    if (c == 'n') s += '\n';
    else if (c == 't') s += '\t';
    else if (c == 'r') s += '\r';
    else if (c == 'b') s += '\b';
    else if (c == 'f') s += '\f';
    else if (c != 'u') {
      if (c != '"' && c != '/' && c != '\\') strict = false;
      s += c;
    }
    else {
      uint32_t cp = hex4();
      if (cp >= 0xD800 && cp < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
        p += 2;
        const uint32_t lo = hex4();
        if (lo < 0xdc00 || lo > 0xdfff) strict = false;
        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
      }
      utf8(s, cp);
    }
  }
  std::string string() {
    std::string s;
    p++;  // (the opening quote)
    while (p < e && *p != '"') {
      if (*p != '\\') {
        if (static_cast<unsigned char>(*p) < 32) strict = false;
        s += *p++;
        continue;
      }
      p++;
      if (p >= e) break;
      escape(s);
    }
    if (p >= e) ok = false;
    else p++;
    return s;
  }
  Json value(int depth) {
    Json v;
    ws();
    if (p >= e || depth > 64) return ok = false, v;
    if (*p == '{') return object(depth);
    if (*p == '[') return array(depth);
    if (*p == '"') return v.type = Json::Str, v.str = string(), v;
    if (lit("true")) return v.type = Json::Bool, v.b = true, v;
    if (lit("false")) return v.type = Json::Bool, v.b = false, v;
    if (lit("null")) return v;
    char *end = nullptr;
    v.num = std::strtod(p, &end);
    if (end == p) return ok = false, v;
    v.integer_token = (end - p == 1 || *p != '0') &&
                      std::all_of(p, static_cast<const char *>(end), [](char c) { return c >= '0' && c <= '9'; });
    const char *digits = p + (*p == '-' ? 1 : 0);
    v.negative_integer_token = digits != p && digits < end &&
      std::all_of(digits, static_cast<const char *>(end), [](char c) { return c >= '0' && c <= '9'; });
    // strtod also accepts non-JSON spellings. Keep legacy parsing behaviour while
    // recording whether the line is eligible for the stricter vg1 contract.
    if (!v.integer_token) {
      const char *q = digits;
      auto digit = [&]() { return q < end && *q >= '0' && *q <= '9'; };
      if (!digit()) strict = false;
      else if (*q == '0') ++q;
      else while (digit()) ++q;
      if (q < end && *q == '.') {
        ++q;
        if (!digit()) strict = false;
        while (digit()) ++q;
      }
      if (q < end && (*q == 'e' || *q == 'E')) {
        ++q;
        if (q < end && (*q == '+' || *q == '-')) ++q;
        if (!digit()) strict = false;
        while (digit()) ++q;
      }
      if (q != end) strict = false;
    }
    p = end;
    v.type = Json::Num;
    return v;
  }
  Json object(int depth) {
    Json v;
    v.type = Json::Obj;
    p++;
    ws();
    if (p < e && *p == '}') return p++, v;
    while (ok && p < e) {
      ws();
      if (p >= e || *p != '"') return ok = false, v;
      std::string k = string();
      ws();
      if (p >= e || *p != ':') return ok = false, v;
      p++;
      v.obj.emplace_back(std::move(k), value(depth + 1));
      ws();
      if (p < e && *p == ',') {
        p++;
        continue;
      }
      if (p < e && *p == '}') return p++, v;
      return ok = false, v;
    }
    return ok = false, v;
  }
  Json array(int depth) {
    Json v;
    v.type = Json::Arr;
    p++;
    ws();
    if (p < e && *p == ']') return p++, v;
    while (ok && p < e) {
      v.arr.push_back(value(depth + 1));
      ws();
      if (p < e && *p == ',') {
        p++;
        continue;
      }
      if (p < e && *p == ']') return p++, v;
      return ok = false, v;
    }
    return ok = false, v;
  }
};

}  // namespace

// A 128-pixel reflection can carry 294912 numbers inline. Only that family
// shares the producer's larger line budget (a126_probes_1200.cpp).
static bool large_reflection(const Json &j) {
  if (j["t"].str != "ll125_lights" || j["feature"].str != "lights" || j["v"].number() != 1 ||
      j.has("bin") || j.has("revision126")) return false;
  const auto &body = j["body"];
  if (body["type"].str != "probe" || body["kind"].number() != 1 || body.has("retire") ||
      body["owner"].str.empty() || body["owner"].str != j["owner"].str ||
      body["revision"].str.empty() || body["revision"].str != j["revision"].str) return false;
  const auto &capture = body["capture"];
  if (capture["source"].str != "blendity" || capture["format"].str != "cube_rgb" ||
      capture["revision"].str != body["revision"].str) return false;
  const double side = capture["size"].number();
  if (side != 16 && side != 32 && side != 64 && side != 128) return false;
  const size_t count = 6 * size_t(side) * size_t(side);
  const auto &data = capture["data"];
  if (body["resolution"].number() != side || capture["count"].number() != double(count) ||
      data.size() != count * 3) return false;
  for (const auto &sample : data.arr)
    if (sample.type != Json::Num || !std::isfinite(sample.num)) return false;
  return true;
}

static bool parse_line(const char *text, size_t len, Json &out, bool &bad_frame) {
  Parser ps{text, text + len};
  out = ps.value(0);
  ps.ws();
  if (out["t"].str == "ll125" || out.has("feature") || out.has("session") || out.has("peer")) {
    if (!ps.strict || ps.p != ps.e || len > (4u << 20) ||
        (len > (1u << 20) && !large_reflection(out))) ps.ok = false;
    if (!ps.ok || (out.has("bin") && (!out["bin"].integer_token || out["bin"].num > (64u << 20))))
      bad_frame = true;
  }
  if (out["t"].str == "ll125_chunk" &&
      (!out["bin"].integer_token || out["bin"].num < 1 || out["bin"].num > 65536)) bad_frame = true;
  if (out["t"].str == "vg1") {
    // No binary payload exists in vg1. A declared attachment makes the next boundary
    // ambiguous, so require a fresh connection rather than parsing payload bytes as JSON.
    bad_frame = out.has("bin");
    if (bad_frame || !ps.strict || ps.p != ps.e || len > (1u << 20)) ps.ok = false;
  }
  if (out["t"].str == "colliderSet" && (ps.p != ps.e || len > (1u << 20))) ps.ok = false;
  if (bad_frame) ps.ok = false;
  if (!ps.ok) out = Json();
  return ps.ok;
}

bool parse_json(const char *text, size_t len, Json &out) {
  bool bad_frame = false;
  return parse_line(text, len, out, bad_frame);
}

/* ------------------------------------------------------------------------------------------------ framing */

void Stream::feed(const uint8_t *data, size_t n) {
  if (framing_error_) return;
  if (pos_ > 0 && pos_ >= buf_.size() / 2) {  // (what was read goes now and then: no copy per message)
    buf_.erase(buf_.begin(), buf_.begin() + (std::ptrdiff_t)pos_);
    pos_ = 0;
  }
  buf_.insert(buf_.end(), data, data + n);
}

bool Stream::next(Message &out) {
  if (framing_error_ || !pending()) return false;
  const uint8_t *start = buf_.data() + pos_, *end = buf_.data() + buf_.size();
  const uint8_t *nl = (const uint8_t *)std::memchr(start, '\n', (size_t)(end - start));
  if (!nl) return false;
  Json j;
  parse_line((const char *)start, (size_t)(nl - start), j, framing_error_);
  if (framing_error_) {
    buf_.clear();
    pos_ = 0;
    return false;
  }
  const double bn = j["bin"].number(0);
  const size_t n = bn > 0 ? (size_t)bn : 0;
  if ((size_t)(end - nl - 1) < n) return false;
  out.line_bytes = (size_t)(nl - start);
  out.json = std::move(j);
  out.type = out.json["t"].string();
  out.bin.assign(nl + 1, nl + 1 + n);
  pos_ = (size_t)(nl + 1 + n - buf_.data());
  return true;
}

/* ------------------------------------------------------------------------------------------------ axes */

namespace {
double at(const Json &a, size_t i, double d) { return a.size() > i ? a[i].number(d) : d; }
}  // namespace

Vec3 direction_to_unreal(double x, double y, double z) { return {z, -x, y}; }

Vec3 position_to_unreal(const Json &a) {
  const Vec3 d = direction_to_unreal(at(a, 0, 0), at(a, 1, 0), at(a, 2, 0));
  return {d.x * 100.0, d.y * 100.0, d.z * 100.0};
}

Quat rotation_to_unreal(const Json &a) {
  const double x = at(a, 0, 0), y = at(a, 1, 0), z = at(a, 2, 0), w = at(a, 3, 1);
  return {-z, x, -y, w};
}

Vec3 scale_to_unreal(const Json &a) { return {at(a, 2, 1), at(a, 0, 1), at(a, 1, 1)}; }

/* ------------------------------------------------------------------------------------------------ meshes */

namespace {

bool fail(std::string *error, const char *why) {
  if (error) *error = why;
  return false;
}

uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
float f32(const uint8_t *p) {
  const uint32_t v = u32(p);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

int components(const std::string &type) { return type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0; }

/* The Live Link exporter writes contiguous 32-bit accessors in GLB buffer zero. */
template<class T>
bool floats(const Json &doc, const std::vector<uint8_t> &bin, const Json &index,
            std::vector<T> &out, int n, int type = 5126) {
  const auto &accessors = doc["accessors"], &views = doc["bufferViews"];
  if (!index.integer_token || index.num >= accessors.size()) return false;
  const auto &a = accessors[(size_t)index.num];
  const auto &view_index = a["bufferView"];
  if (!view_index.integer_token || view_index.num >= views.size() ||
      components(a["type"].string()) != n || a["componentType"].number() != type ||
      !a["count"].integer_token || !a["count"].num || a.has("sparse")) return false;
  const auto &view = views[(size_t)view_index.num];
  const auto &length = view["byteLength"];
  if (view.type != Json::Obj || (view.has("buffer") && view["buffer"].number(-1) != 0) ||
      view.has("byteStride")) return false;
  const auto offset = [](const Json &v, size_t max) {
    return v.type == Json::Null || (v.integer_token && v.num <= max);
  };
  if (!offset(view["byteOffset"], bin.size())) return false;
  const size_t base = (size_t)view["byteOffset"].number();
  // Early replay fixtures omit view lengths. Enforce the BIN boundary for those streams.
  if (!offset(length, bin.size() - base)) return false;
  const size_t bytes = (size_t)length.number((double)(bin.size() - base));
  if (!offset(a["byteOffset"], bytes)) return false;
  const size_t inner = (size_t)a["byteOffset"].number();
  if (a["count"].num > (bytes - inner) / (4 * n)) return false;
  const size_t start = base + inner;
  out.resize((size_t)a["count"].num * n);
  for (size_t i = 0; i < out.size(); ++i) {
    const uint8_t *data = &bin[start + i * 4];
    const double value = type == 5126 ? (double)f32(data) : (double)u32(data);
    if (!std::isfinite(value)) return false;
    out[i] = (T)value;
  }
  return true;
}

/* Each vertex's group: the first vertex with its mesh vertex and its normal (a split by UV alone stays smooth across; a
 * split by normal, a hard edge, stays hard). */
void normal_groups(GlbMesh &m) {
  std::map<std::string, int> first;
  m.normal_group.resize(m.positions.size());
  char key[96];
  for (size_t i = 0; i < m.positions.size(); i++) {
    std::snprintf(key, sizeof(key), "%d:%.6g,%.6g,%.6g", m.vertex_of[i], m.normals[i].x, m.normals[i].y, m.normals[i].z);
    auto it = first.emplace(key, (int)i).first;
    m.normal_group[i] = it->second;
  }
}

bool read_primitive(const Json &doc, const std::vector<uint8_t> &bin, const Json &prim, GlbMesh &m, std::string *error) {
  const Json &attr = prim["attributes"];
  if (prim.has("mode") && prim["mode"].number() != 4) return fail(error, "not triangles");
  std::vector<float> p, nm, t, lightmap, v;
  std::vector<uint32_t> idx;
  if (!floats(doc, bin, attr["POSITION"], p, 3)) return fail(error, "invalid positions");
  const size_t verts = p.size() / 3, first = m.positions.size();
  if (verts > (size_t)std::numeric_limits<int>::max() - first) return fail(error, "too many vertices");
  if (!attr.has("NORMAL")) nm.assign(verts * 3, 0.0);
  else if (!floats(doc, bin, attr["NORMAL"], nm, 3) || nm.size() != verts * 3)
    return fail(error, "invalid normals");
  if (!attr.has("TEXCOORD_0")) t.assign(verts * 2, 0.0);
  else if (!floats(doc, bin, attr["TEXCOORD_0"], t, 2) || t.size() != verts * 2)
    return fail(error, "invalid texture UVs");
  if (attr.has("TEXCOORD_1") &&
      (!floats(doc, bin, attr["TEXCOORD_1"], lightmap, 2) || lightmap.size() != verts * 2))
    return fail(error, "invalid secondary UVs");
  if (attr.has("_VERT") && (!floats(doc, bin, attr["_VERT"], v, 1) || v.size() != verts))
    return fail(error, "invalid source vertices");
  if (!floats(doc, bin, prim["indices"], idx, 1, 5125) || idx.size() % 3)
    return fail(error, "incomplete triangles");
  for (uint32_t index : idx)
    if (index >= verts) return fail(error, "invalid triangle vertex");
  const auto &slot = prim["extras"]["slot"];
  if (slot.type != Json::Null && (!slot.integer_token || slot.num > std::numeric_limits<int>::max()))
    return fail(error, "invalid material slot");
  const double max_position = std::numeric_limits<float>::max() / 100.0;
  for (size_t i = 0; i < verts; ++i) {
    const Vec3 pos = direction_to_unreal(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
    if (std::max({std::abs(pos.x), std::abs(pos.y), std::abs(pos.z)}) > max_position)
      return fail(error, "vertex position outside Unreal range");
    if (!v.empty() && (!(v[i] >= 0 && (double)v[i] <= std::numeric_limits<int>::max()) ||
                       v[i] != std::floor(v[i]))) return fail(error, "invalid source vertex");
    m.positions.push_back({pos.x * 100.0, pos.y * 100.0, pos.z * 100.0});
    m.normals.push_back(direction_to_unreal(nm[i * 3], nm[i * 3 + 1], nm[i * 3 + 2]));
    m.vertex_of.push_back(v.empty() ? (int)(first + i) : (int)v[i]);
  }
  m.uvs.insert(m.uvs.end(), t.begin(), t.end());
  if (!lightmap.empty()) {
    m.uvs1.resize(first * 2, 0.0f);
    m.uvs1.insert(m.uvs1.end(), lightmap.begin(), lightmap.end());
  } else if (!m.uvs1.empty()) m.uvs1.resize((first + verts) * 2, 0.0f);
  std::vector<int> tris(idx.size());
  for (size_t i = 0; i < idx.size(); i += 3) {  // Mirror the winding.
    if (idx[i] == idx[i + 1] || idx[i] == idx[i + 2] || idx[i + 1] == idx[i + 2])
      return fail(error, "triangle repeats a vertex");
    tris[i] = (int)(first + (size_t)idx[i]);
    tris[i + 1] = (int)(first + (size_t)idx[i + 2]);
    tris[i + 2] = (int)(first + (size_t)idx[i + 1]);
  }
  m.sections.push_back(std::move(tris));
  m.slots.push_back((int)slot.number((double)m.slots.size()));
  return true;
}

}  // namespace

bool read_glb(const uint8_t *glb, size_t size, GlbMesh &out, std::string *error) {
  if (size < 20 || u32(glb) != 0x46546C67u || u32(glb + 4) != 2u || u32(glb + 8) != size)
    return fail(error, "not a complete glTF 2.0 binary");
  Json doc;
  std::vector<uint8_t> bin;
  bool have_bin = false;
  for (size_t off = 12; off < size;) {
    if (size - off < 8) return fail(error, "incomplete GLB chunk header");
    const size_t n = u32(glb + off);
    const uint32_t kind = u32(glb + off + 4);
    off += 8;
    if (n > size - off || n % 4) return fail(error, "incomplete GLB chunk");
    if (off == 20) {
      if (kind != 0x4E4F534Au) return fail(error, "a glTF binary without its JSON chunk");
      const char *text = (const char *)glb + off;
      Parser parser{text, text + n};
      doc = parser.value(0);
      parser.ws();
      if (!parser.ok || !parser.strict || parser.p != parser.e)
        return fail(error, "invalid GLB JSON chunk");
    } else if (kind == 0x4E4F534Au || (kind == 0x004E4942u && have_bin))
      return fail(error, "duplicate GLB chunk");
    else if (kind == 0x004E4942u) {
      bin.assign(glb + off, glb + off + n);
      have_bin = true;
    }
    off += n;
  }
  const auto &meshes = doc["meshes"];
  if (meshes.type != Json::Arr ||
      ((doc.has("asset") || meshes.arr.empty()) && doc["asset"]["version"].str != "2.0"))
    return fail(error, "invalid glTF mesh list");
  GlbMesh mesh;
  if (!meshes.arr.empty()) {
    const auto &prims = meshes[0]["primitives"];
    if (prims.type != Json::Arr || prims.arr.empty())
      return fail(error, "missing mesh primitives");
    for (const auto &prim : prims.arr)
      if (!read_primitive(doc, bin, prim, mesh, error)) return false;
    normal_groups(mesh);
  }
  out = std::move(mesh);  // An empty mesh list is the exporter's valid clear.
  return true;
}

bool apply_deform(GlbMesh &m, const uint8_t *data, size_t n) {
  if (n % 12) return false;
  const size_t count = n / 12;
  const double limit = std::numeric_limits<float>::max() / 100.0;
  std::vector<Vec3> moved(m.positions.size());
  for (size_t i = 0; i < m.vertex_of.size(); i++) {
    const int v = m.vertex_of[i];
    if (v < 0 || (size_t)v >= count) return false;
    const Vec3 d = direction_to_unreal(f32(data + v * 12), f32(data + v * 12 + 4), f32(data + v * 12 + 8));
    if (!std::isfinite(d.x) || !std::isfinite(d.y) || !std::isfinite(d.z) ||
        std::max({std::abs(d.x), std::abs(d.y), std::abs(d.z)}) > limit) return false;
    moved[i] = {d.x * 100.0, d.y * 100.0, d.z * 100.0};
  }
  m.positions = std::move(moved);
  /* The normals: the area-weighted face normals summed over each normal group. The mirror flips a cross product's
   * sign and the reversed winding flips it back: the outward normal of (a, b, c) is (b - a) x (c - a). */
  std::vector<Vec3> sum(m.positions.size());
  for (const auto &tris : m.sections)
    for (size_t t = 0; t + 2 < tris.size(); t += 3) {
      const Vec3 &a = m.positions[(size_t)tris[t]], &b = m.positions[(size_t)tris[t + 1]], &c = m.positions[(size_t)tris[t + 2]];
      const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
      const Vec3 f{uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
      for (int k = 0; k < 3; k++) {
        Vec3 &s = sum[(size_t)m.normal_group[(size_t)tris[t + (size_t)k]]];
        s.x += f.x, s.y += f.y, s.z += f.z;
      }
    }
  for (size_t i = 0; i < m.normals.size(); i++) {
    const Vec3 &s = sum[(size_t)m.normal_group[i]];
    const double len = std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z);
    if (len > 1e-20) m.normals[i] = {s.x / len, s.y / len, s.z / len};
  }
  return true;
}

/* ------------------------------------------------------------------------------------------------ discovery */

std::string discovery_path() {
  const char *env = std::getenv("BLENDITY_PREFS_DIR");
  std::string dir = env && *env ? env : "";
  if (dir.empty()) {
#ifdef _WIN32
    const char *home = std::getenv("USERPROFILE");
#else
    const char *home = std::getenv("HOME");
#endif
    dir = std::string(home ? home : ".") + "/.blendity";
  }
  return dir + "/livelink.json";
}

bool read_discovery(const std::string &path, Endpoint &out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  const std::string text = ss.str();
  Json j;
  if (!parse_json(text.data(), text.size(), j) || j["protocol"].string() != kProtocol) return false;
  const int port = (int)j["port"].number(0);
  if (port < 1 || port > 65535) return false;
  out.port = port;
  out.scene = j["scene"].string();
  out.app = j["app"].string();
  out.inbox = j["inbox"].string();
  return true;
}

namespace {

std::string quoted(const std::string &s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if ((unsigned char)c >= 32) out += c;
  }
  return out + "\"";
}

std::string num(double v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.9g", std::isfinite(v) ? v : 0.0);
  return buf;
}

std::string nums(std::initializer_list<double> v) {
  std::string s = "[";
  for (double d : v) s += (s.size() > 1 ? ", " : "") + num(d);
  return s + "]";
}

std::string light_json(const SnapActor &a) {
  static const char *kinds[] = {"", "directional", "point", "spot", "area"};
  const double pi = 3.14159265358979;
  const double i = a.light == 1 ? a.intensity / pi : a.intensity / 1000.0;  // (the applier's lux = pi x, candela = 1000 x)
  std::string s = "{\"type\": " + quoted(kinds[a.light]) + ", \"color\": " + nums({a.color[0], a.color[1], a.color[2]}) + ", \"intensity\": " + num(i);
  s += ", \"range\": " + num(a.radius_cm / 100.0) + ", \"spot_angle\": " + num(2.0 * a.outer_deg) + ", \"inner_spot_angle\": " + num(2.0 * a.inner_deg);
  return s + ", \"area\": " + nums({a.width_cm / 100.0, a.height_cm / 100.0}) + "}";
}

std::string camera_json(const SnapActor &a) {
  const double pi = 3.14159265358979, aspect = a.aspect > 0.01 ? a.aspect : 16.0 / 9.0;
  const double vfov = 2.0 * std::atan(std::tan(a.hfov_deg * pi / 360.0) / aspect) * 180.0 / pi;  // (Unreal's is across)
  std::string s = "{\"fov\": " + num(vfov) + ", \"near\": " + num(a.near_cm / 100.0) + ", \"far\": " + num(a.far_cm / 100.0);
  return s + ", \"orthographic\": " + (a.ortho ? "true" : "false") + ", \"ortho_size\": " + num(a.ortho_width_cm / 100.0 / aspect * 0.5) + "}";
}

}  // namespace

std::string snapshot_json(const std::string &source, const std::string &name, const std::string &model, const std::vector<SnapActor> &actors) {
  std::string s = "{\"snapshot\": 1, \"source\": " + quoted(source) + ", \"name\": " + quoted(name) + ", \"model\": " + quoted(model);
  s += ", \"model_rotation\": " + nums({kFbxModelRotation[0], kFbxModelRotation[1], kFbxModelRotation[2], kFbxModelRotation[3]}) + ", \"objects\": [";
  for (size_t k = 0; k < actors.size(); k++) {
    const SnapActor &a = actors[k];
    s += std::string(k ? "," : "") + "\n {\"name\": " + quoted(a.name) + ", \"path\": " + quoted(a.path.empty() ? a.name : a.path);
    if (!a.cls.empty()) s += ", \"class\": " + quoted(a.cls);
    s += ", \"transform\": {\"position\": " + nums({a.loc[1] / 100.0, a.loc[2] / 100.0, a.loc[0] / 100.0});
    s += ", \"rotation\": " + nums({a.quat[1], a.quat[2], a.quat[0], a.quat[3]}) + ", \"scale\": " + nums({a.scale[1], a.scale[2], a.scale[0]}) + "}";
    if (a.light >= 1 && a.light <= 4) s += ", \"light\": " + light_json(a);
    if (a.camera) s += ", \"camera\": " + camera_json(a);
    s += "}";
  }
  return s + "\n]}\n";
}

namespace {
bool receiver_token(const std::string &s, size_t limit, bool scene = false) {
  if (s.empty() || s.size() > limit) return false;
  for (char c : s)
    if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
        c != '-' && c != '_' && (scene || (c != '.' && c != ':'))) return false;
  return true;
}

bool unique_envelope(const Json &j) {
  for (const char *key : {"t", "v", "ready", "peer", "scene", "session", "feature", "version"}) {
    int count = 0;
    for (const auto &field : j.obj)
      if (field.first == key && ++count > 1) return false;
  }
  return true;
}
}  // namespace

std::string ReceiverSession::offer(const std::string &app, const std::string &peer, const Features &features) {
  *this = ReceiverSession{};
  if (!receiver_token(peer, 64)) return {};
  std::string line = hello(app);
  line.resize(line.size() - 2);  // replace closing brace and LF
  line += ",\"ll125\":\"1|" + peer + "|ready|";
  for (size_t i = 0; i < features.size(); ++i) {
    const auto &entry = features[i];
    if (!receiver_token(entry.first, 32) || entry.second < 1 || entry.second > 65535) return {};
    for (size_t k = 0; k < i; ++k)
      if (features[k].first == entry.first) return {};
    if (i) line += ',';
    line += entry.first + "=" + std::to_string(entry.second);
    if (line.size() >= 512) return {};
  }
  line += "\"}\n";
  if (line.size() >= 512) return {};
  peer_ = peer;
  features_ = features;
  return line;
}

void ReceiverSession::bind(const Json &j) {
  binding_ = {};
  if (!peer_.empty() && j["t"].str == "ll125" && j["v"].integer_token && j["v"].num == 1 &&
      j["ready"].boolean() && j["peer"].str == peer_ && receiver_token(j["scene"].str, 128, true) &&
      receiver_token(j["session"].str, 64) && unique_envelope(j) && sessions_.size() < 1024 &&
      std::find(sessions_.begin(), sessions_.end(), j["session"].str) == sessions_.end()) {
    sessions_.push_back(j["session"].str);
    binding_ = j;
  }
}

bool ReceiverSession::accepts(const Json &j) const {
  if (binding_.type != Json::Obj || j["peer"].str != peer_ || j["scene"].str != binding_["scene"].str ||
      j["session"].str != binding_["session"].str || !j["version"].integer_token || !unique_envelope(j)) return false;
  for (const auto &field : j.obj)
    if (field.first == "v" && (!field.second.integer_token || field.second.num != j["version"].num)) return false;
  for (const auto &entry : features_)
    if (entry.first == j["feature"].str && entry.second == j["version"].num) return true;
  return false;
}

std::string hello(const std::string &app) {
  std::string esc;
  for (char c : app) {
    if (c == '"' || c == '\\') esc += '\\';
    if ((unsigned char)c >= 32) esc += c;
  }
  return std::string("{\"t\":\"client\",\"app\":\"") + esc + "\",\"bridge\":\"" + kBridgeVersion +
         R"(","ac":{"versions":[2],"mode":"native","features":["hull","trigger","filter"],"parts":65535,"vertices":64,"triangles":124},"vg":1})" + "\n";
}

}  // namespace blendity_link
