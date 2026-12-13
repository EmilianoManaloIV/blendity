// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_scene.h"
#include "scene.h"

#include "../../extern/fast_float/fast_float.h"

#include <charconv>
#include <cstring>
#include <limits>
#include <random>
#include <set>
#include <sstream>
#include <string_view>
#include <unordered_map>

namespace bl::collab_scene {
namespace {
using Reverse = std::map<uint64_t, std::string>;
constexpr char layout_key[] = "scene/layout", settings_key[] = "scene/settings", opaque_key[] = "scene/opaque";
constexpr char obj[] = "scene/object/", tr[] = "scene/transform/";
constexpr char mat[] = "scene/material/", mesh[] = "scene/mesh/";

bool starts(std::string_view value, std::string_view prefix) {
  return value.substr(0, prefix.size()) == prefix;
}

bool uuid(std::string_view s) {
  if (s.size() != 36) return false;
  for (size_t i = 0; i < s.size(); ++i) {
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (s[i] != '-') return false;
    } else if (std::string_view("0123456789abcdef").find(s[i]) == s.npos) return false;
  }
  return true;
}

std::string new_uuid() {
  thread_local std::random_device entropy;
  std::uniform_int_distribution<unsigned> nibble(0, 15);
  std::string id = "00000000-0000-4000-8000-000000000000";
  constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < id.size(); ++i) {
    if (id[i] == '-' || i == 14) continue;
    unsigned value = nibble(entropy);
    id[i] = hex[i == 19 ? (8 | (value & 3)) : value];
  }
  return id;
}

bool valid_id(uint64_t n) { return n && n < std::numeric_limits<uint64_t>::max(); }

bool invert(const Ids &ids, Reverse &out) {
  for (const auto &[u, n] : ids)
    if (!uuid(u) || !valid_id(n) || !out.emplace(n, u).second) return false;
  return true;
}

bool number(std::string_view s, uint64_t &n) {
  auto end = s.data() + s.size();
  auto result = std::from_chars(s.data(), end, n);
  return result.ec == std::errc() && result.ptr == end;
}

struct Row { std::string key, parent; uint64_t native = 0; };
using Layout = std::vector<Row>;

std::string pack(const Layout &rows) {
  std::string out = "1\n";
  for (const Row &r : rows)
    out += r.key + " " + std::to_string(r.native) + " " + r.parent + "\n";
  return out;
}

bool unpack(const std::string &data, Layout &rows, Ids &hints, size_t limit = SIZE_MAX) {
  if (limit != SIZE_MAX && data.size() > 2 + 200 * limit) return false;
  if (!starts(data, "1\n")) return false;
  std::istringstream in(data.substr(2));
  std::set<std::string> keys;
  std::set<uint64_t> nums;
  size_t materials = 0, meshes = 0;
  std::string line;
  while (std::getline(in, line)) {
    if (rows.size() >= limit || line.size() > 200) return false;
    size_t a = line.find(' '), b = line.find(' ', a + 1);
    if (a == line.npos || b == line.npos) return false;
    Row r{line.substr(0, a), line.substr(b + 1)};
    if (!number(std::string_view(line).substr(a + 1, b-a-1), r.native) || !keys.insert(r.key).second) return false;
    if (starts(r.key, obj)) {
      std::string u = r.key.substr(sizeof(obj)-1);
      if (!uuid(u) || !valid_id(r.native) || !nums.insert(r.native).second ||
          (r.parent != "-" && !hints.count(r.parent))) return false;
      if (limit != SIZE_MAX && hints.size() >= 8192) return false;
      hints.emplace(u, r.native);
    } else {
      if ((!starts(r.key, mat) && !starts(r.key, mesh)) || r.parent != "-") return false;
      auto &count = starts(r.key,mat) ? materials : meshes;
      if (r.native != count++ || (limit != SIZE_MAX && count > 8192)) return false;
    }
    rows.push_back(std::move(r));
  }
  return pack(rows) == data;
}

// Keep the native writer's encounter order. A resource key identifies the first
// referring object and slot, including when several objects share the resource.
struct Resources {
  std::unordered_map<const void *, size_t> seen;
  Layout rows;
  void add(const void *ptr, const std::string &key) {
    if (ptr && seen.emplace(ptr, rows.size()).second) rows.push_back({key, "-", rows.size()});
  }
};

bool graph(const Scene &s, const Reverse &ids, const Ids &hints, Layout &layout) {
  if (!s.sketch.empty() || !s.sequence.empty() || !s.unity.file.empty()) return false;
  Resources mats, meshes;
  Layout objects;
  bool supported = !s.active_camera || s.find(s.active_camera);
  s.for_each_ordered([&](GameObject &g, int) {
    const auto &u = ids.at(g.id);
    auto hint = hints.find(u);
    objects.push_back({obj + u, g.parent ? ids.at(g.parent->id) : "-", hint == hints.end() ? g.id : hint->second});
    for (size_t i = 0; i < g.components.size(); ++i) {
      Component *c = g.components[i].get();
      std::string anchor = u + "-" + std::to_string(i);
      if (auto *f = dynamic_cast<MeshFilter *>(c)) meshes.add(f->mesh.get(), mesh + anchor);
      else if (auto *r = dynamic_cast<MeshRenderer *>(c)) {
        for (size_t j = 0; j < r->materials.size(); ++j)
          mats.add(r->materials[j].get(), mat + anchor + "-" + std::to_string(j));
      } else if (!dynamic_cast<Light *>(c) && !dynamic_cast<Camera *>(c)) supported = false;
    }
  });
  layout = std::move(mats.rows);
  layout.insert(layout.end(), meshes.rows.begin(), meshes.rows.end());
  layout.insert(layout.end(), objects.begin(), objects.end());
  return supported;
}

// Locate top-level native blocks without scanning arbitrary binary mesh payloads as text.
std::vector<size_t> boundaries(const std::string &text) {
  auto spans = scene_binary_spans(text);
  size_t span = 0;
  std::vector<size_t> offsets;
  for (size_t i = 0; i < text.size();) {
    if (span < spans.size() && i == spans[span].first) { i = spans[span++].second; continue; }
    auto end = text.find('\n', i);
    auto line = std::string_view(text).substr(i, end-i);
    if (starts(line,"material ") || starts(line,"mesh ") || starts(line,"object ")) offsets.push_back(i);
    if (end == text.npos) break;
    i = end + 1;
  }
  offsets.push_back(text.size());
  return offsets;
}

bool camera(std::string &settings, const std::map<std::string,std::string> &mapping) {
  const auto marker = settings.find("\nactive_camera ");
  if (marker == settings.npos) return true;
  auto first = marker + sizeof("\nactive_camera ")-1, end = settings.find('\n',first);
  auto mapped = mapping.find(settings.substr(first,end-first));
  if (mapped == mapping.end()) return false;
  settings.replace(first,end-first,mapped->second);
  return true;
}

bool split(const std::string &text, const Layout &rows, const Ids &ids, Records &out) {
  auto offsets = boundaries(text);
  if (offsets.size() != rows.size()+1) return false;
  std::map<std::string,std::string> cam;
  for (auto &[u,n] : ids) cam.emplace(std::to_string(n),u);
  auto settings = text.substr(0, offsets.front());
  if (!camera(settings,cam)) return false;
  out[settings_key] = std::move(settings);
  out[layout_key] = pack(rows);
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto &r = rows[i];
    auto block = text.substr(offsets[i], offsets[i+1]-offsets[i]);
    if (!starts(r.key,obj)) {
      std::string prefix = (starts(r.key,mat) ? "material " : "mesh ") + std::to_string(r.native);
      if (!starts(block,prefix) || block.size() <= prefix.size() ||
          (block[prefix.size()] != ' ' && block[prefix.size()] != '\n')) return false;
      out[r.key] = std::move(block);
      continue;
    }
    auto u = r.key.substr(sizeof(obj)-1);
    auto prefix = "object " + std::to_string(ids.at(u)) + " " + std::to_string(r.parent == "-" ? 0 : ids.at(r.parent)) + " ";
    auto eol = block.find('\n'), next = block.find('\n',eol+1);
    if (!starts(block,prefix) || eol == block.npos || next == block.npos || !starts(std::string_view(block).substr(eol+1),"transform ")) return false;
    out[tr + u] = block.substr(eol+1,next-eol);
    out[r.key] = block.substr(prefix.size(),eol+1-prefix.size()) + block.substr(next+1);
  }
  return true;
}

std::string opaque(const Ids &ids, const std::string &text) {
  std::string out = "1\n";
  for (const auto &[u,n] : ids) out += u + " " + std::to_string(n) + "\n";
  return out + "\n" + text;
}

bool read_opaque(const std::string &value, Ids &ids, std::string &native, size_t limit) {
  if (!starts(value,"1\n")) return false;
  size_t pos = 2;
  while (pos < value.size() && value[pos] != '\n') {
    auto end = value.find('\n',pos), sep = value.find(' ',pos);
    if (ids.size() >= limit || end == value.npos || end - pos > 57 || sep >= end) return false;
    std::string u = value.substr(pos,sep-pos);
    uint64_t n = 0;
    if (!number(std::string_view(value).substr(sep+1,end-sep-1),n) || !ids.emplace(u,n).second) return false;
    pos = end+1;
  }
  if (pos >= value.size()) return false;
  native = value.substr(pos+1);
  Reverse reverse;
  return invert(ids,reverse);
}

Ids allocate(const Ids &hints, const Ids &peer) {
  Ids out;
  std::set<uint64_t> used;
  for (auto &[u,n] : peer) if (hints.count(u)) { out.emplace(u,n); used.insert(n); }
  uint64_t next = 1;
  for (auto &[u,n] : hints) {
    if (out.count(u)) continue;
    while (used.count(next)) ++next;
    auto chosen = used.count(n) ? next : n;
    out.emplace(u,chosen);
    used.insert(chosen);
  }
  return out;
}

bool join(const Records &records, const Layout &rows, const Ids &ids, std::string &native) {
  auto settings = records.find(settings_key);
  if (settings == records.end()) return false;
  native = settings->second;
  std::map<std::string,std::string> cam;
  for (auto &[u,n] : ids) cam.emplace(u,std::to_string(n));
  if (!camera(native,cam)) return false;
  size_t used = 2;
  for (const Row &r : rows) {
    auto block = records.find(r.key);
    if (block == records.end()) return false;
    ++used;
    if (!starts(r.key,obj)) { native += block->second; continue; }
    auto u = r.key.substr(sizeof(obj)-1);
    auto transform = records.find(tr+u);
    const auto &body = block->second;
    auto end = body.find('\n');
    if (end == body.npos || transform == records.end()) return false;
    native += "object " + std::to_string(ids.at(u)) + " " + std::to_string(r.parent == "-" ? 0 : ids.at(r.parent)) + " ";
    native.append(body,0,end+1);
    native += transform->second;
    native.append(body,end+1,std::string::npos);
    ++used;
  }
  return used == records.size();
}

enum class RefKind { Image, Material, MeshMaps };

bool portable_ref(const std::string &s, RefKind kind) {
  if (s.empty()) return true;
  if (kind == RefKind::Image && (s == "generated:UV Grid" || s == "generated:Color Grid")) return true;
  if (s.size() > 1024 || s.find_first_of("\\:*?\"<>|#%") != s.npos) return false;
  for (unsigned char ch : s) if (ch < 32 || ch == 127) return false;
  std::string lower = s;
  for (char &ch : lower) if (ch >= 'A' && ch <= 'Z') ch += 'a'-'A';
  // Reject DOS device names even with a suffix, plus Win32-trimmed segments.
  size_t first = 0;
  for (;;) {
    auto end = lower.find('/',first);
    auto part = lower.substr(first,end-first);
    if (part.empty() || part.back() == '.' || part.back() == ' ') return false;
    auto stem = part.substr(0,part.find('.'));
    if (stem == "nul" || stem == "aux" || stem == "prn" || stem == "con" ||
        stem == "conin$" || stem == "conout$" ||
        ((starts(stem,"com") || starts(stem,"lpt")) &&
         ((stem.size() == 4 && stem[3] >= '0' && stem[3] <= '9') || stem.substr(3) == "\xc2\xb9" ||
          stem.substr(3) == "\xc2\xb2" || stem.substr(3) == "\xc2\xb3"))) return false;
    if (end == lower.npos) break;
    first = end+1;
  }
  if (kind == RefKind::MeshMaps) return true; // derived .png files checked individually
  auto dot = lower.rfind('.');
  if (dot == lower.npos) return false;
  auto ext = lower.substr(dot);
  if (kind == RefKind::Material) return ext == ".mat";
  static const std::set<std::string> images{".png",".jpg",".jpeg",".tga",".bmp",".hdr",".exr",".ppm",".pgm"};
  return images.count(ext) != 0;
}

struct DisplayRefs : Reflector {
  const AssetAdmission &admit;
  bool ok = true;
  explicit DisplayRefs(const AssetAdmission &fn) : admit(fn) {}
  bool all_fields() const override { return true; }
  bool serializing() const override { return true; }
  void check(const std::string &s, RefKind kind) {
    if (!ok || s.empty()) return;
    if (!portable_ref(s,kind)) { ok = false; return; }
    if (kind == RefKind::Image && starts(s,"generated:")) return;
    if (kind == RefKind::MeshMaps) {
      for (auto suffix : {"_normal.png","_position.png","_curvature.png","_ao.png","_thickness.png","_id.png"})
        if (!admit || !admit(s + suffix)) { ok = false; break; }
    } else ok = admit && admit(s);
  }
  void texture(const char *, TextureRef &v) override { check(v.path,RefKind::Image); }
  void material_ref(const char *, std::string &s) override { check(s,RefKind::Material); }
  void text(const char *, std::string &) override {}
  void field(const char *, float &v, float, float, float) override { ok &= finite_bits(v); }
  void field(const char *, int &v, int min, int max) override { ok &= v >= min && v <= max; }
  void field(const char *, bool &) override {}
  void field(const char *, Vec3 &v) override { ok &= finite_bits(v.x) && finite_bits(v.y) && finite_bits(v.z); }
  void color(const char *name, Vec3 &v) override { field(name,v); }
  void enumeration(const char *, int &, const char *const *, int) override {}
  void mesh(const char *, MeshPtr &) override {}
};

struct MaterialRefFields : DisplayRefs {
  std::map<std::string,RefKind,std::less<>> fields;
  explicit MaterialRefFields(const AssetAdmission &none) : DisplayRefs(none) {
    Material material;
    material.reflect(*this);
    fields.emplace("@asset",RefKind::Material);
  }
  void add(std::string name, RefKind kind) {
    for (char &c : name) if (c == ' ' || c == '(' || c == ')' || c == '-') c = '_';
    fields.emplace(std::move(name),kind);
  }
  void texture(const char *name,TextureRef &) override { add(name,RefKind::Image); }
  void material_ref(const char *name,std::string &) override { add(name,RefKind::Material); }
};

bool peer_field_ref_ok(std::string_view block, std::string_view field, const std::string &decoded) {
  if (block == "material") {
    static const AssetAdmission none;
    static const MaterialRefFields schema(none);
    auto it = schema.fields.find(field);
    return it == schema.fields.end() || portable_ref(decoded,it->second);
  }
  if ((block == "world" && field == "HDRI") || (block == "Light" && field == "Cookie"))
    return portable_ref(decoded,RefKind::Image);
  return block != "MeshRenderer" || field != "Mesh_Maps" || portable_ref(decoded,RefKind::MeshMaps);
}

bool display_ok(Scene &s, const AssetAdmission &admit) {
  if (s.render.engine == 2 || !s.sequence.empty() || !s.unity.file.empty() || !s.sketch.empty()) return false;
  DisplayRefs refs(admit);
  s.render.reflect(refs);
  s.environment.reflect(refs);
  s.lighting.reflect(refs);
  if (!refs.ok) return false;
  auto width = int64_t(s.render.width) * s.render.percent / 100;
  auto height = int64_t(s.render.height) * s.render.percent / 100;
  if (width * height > 16777216) return false;
  std::set<Material *> checked;
  s.for_each([&](GameObject &g) {
    for (auto &c : g.components) {
      if (!refs.ok) return;
      if (auto *r = dynamic_cast<MeshRenderer *>(c.get())) {
        refs.check(r->mesh_maps,RefKind::MeshMaps);
        for (auto &m : r->materials) {
          if (!m || !checked.insert(m.get()).second) continue;
          refs.check(m->asset_path,RefKind::Material);
          m->reflect(refs);
        }
      } else if (!dynamic_cast<MeshFilter *>(c.get()) && !dynamic_cast<Light *>(c.get()) &&
                 !dynamic_cast<Camera *>(c.get())) { refs.ok = false; return; }
      c->reflect(refs);
    }
  });
  return refs.ok;
}

namespace peer_admission {
// Peer files must use the native writer's spelling. Narrower grammar here keeps
// whitespace, quoted command names and ignored legacy commands out of the loader.
using PeerWords = std::vector<std::string_view>;
bool peer_words(std::string_view line, PeerWords &words) {
  words.clear();
  while (!line.empty()) {
    if (words.size() >= 65536 || line.front() == ' ') return false;
    size_t i = 0;
    if (line.front() == '"') {
      for (i = 1; i < line.size() && line[i] != '"'; ++i) {
        if (line[i] == '\\') {
          if (++i == line.size() || std::string_view("\\\"n").find(line[i]) == line.npos) return false;
        }
      }
      if (i == line.size()) return false;
      ++i;
    } else {
      i = line.find(' ');
      if (i == line.npos) i = line.size();
      if (line.substr(0,i).find_first_of("\"\\") != line.npos) return false;
    }
    words.push_back(line.substr(0,i));
    line.remove_prefix(i);
    if (line.empty()) break;
    if (line.front() != ' ' || line.size() == 1) return false;
    line.remove_prefix(1);
  }
  return !words.empty();
}

bool peer_quoted(std::string_view s) { return s.size() >= 2 && s.front() == '"' && s.back() == '"'; }

bool peer_float(std::string_view s) {
  float f = 0;
  auto end = s.data() + s.size();
  auto r = fast_float::from_chars(s.data(),end,f);
  return r.ec == std::errc() && r.ptr == end && finite_bits(f);
}

bool peer_floats(const PeerWords &w, size_t first) {
  for (size_t i = first; i < w.size(); ++i) {
    if (!peer_float(w[i])) return false;
  }
  return true;
}

struct PeerBudget {
  uint64_t remaining = 128ull << 20;
  bool take(uint64_t n) {
    if (n > remaining) return false;
    remaining -= n;
    return true;
  }
};

struct PeerMesh {
  uint64_t nv = 0, nf = 0, vertices = 0, faces = 0, corners = 0;
  bool binary = false;
};

template<class T> bool peer_take(std::string_view &bytes, T &value) {
  if (bytes.size() < sizeof(T)) return false;
  std::memcpy(&value,bytes.data(),sizeof(T));
  bytes.remove_prefix(sizeof(T));
  return true;
}

bool peer_binary_mesh(std::string_view bytes, PeerMesh &m, PeerBudget &budget) {
  uint32_t magic, version, sections;
  if (!peer_take(bytes,magic) || magic != 0x68736d62 || !peer_take(bytes,version) || version != 1 ||
      !peer_take(bytes,sections) || sections < 3 || sections > 256) return false;
  for (uint32_t i = 0; i < sections; ++i) {
    if (bytes.size() < 12) return false;
    const auto tag = bytes.substr(0,4);
    bytes.remove_prefix(4);
    uint64_t count;
    if (!peer_take(bytes,count) || count > 4000000) return false;
    size_t width = 0;
    if (tag == "pos " || tag == "cnrm") width = 12;
    if (tag == "foff" || tag == "corn" || tag == "fmat" || tag == "fgrp" || tag == "mask" || tag == "vgrp") width = 4;
    if (tag == "fsmo") width = 1;
    if (tag == "uv  " || tag == "seam" || tag == "shrp" || tag == "wire") width = 8;
    if (tag == "skey") width = 16;
    if (!width || (i == 0 && tag != "pos ") || (i == 1 && tag != "foff") || (i == 2 && tag != "corn")) return false;
    if ((tag == "pos " && (count != m.nv || i != 0)) ||
        (tag == "foff" && (count != m.nf + 1 || i != 1)) || (tag == "corn" && i != 2)) return false;
    if (tag == "skey" || tag == "vgrp") {
      uint32_t length;
      if (!peer_take(bytes,length) || length > 4096 || length > bytes.size()) return false;
      bytes.remove_prefix(length);
      if (tag == "skey" && !budget.take(m.nv * 12)) return false;
    }
    if (count > bytes.size() / width || !budget.take(count * width)) return false;
    auto values = bytes.substr(0,count * width);
    bytes.remove_prefix(values.size());
    if (tag == "corn") m.corners = count;
    if (tag == "pos " || tag == "cnrm" || tag == "uv  " || tag == "vgrp" || tag == "mask" || tag == "skey") {
      for (uint64_t item = 0; item < count; ++item) {
        if (tag == "skey") values.remove_prefix(4);
        for (size_t axis = tag == "skey" ? 4 : 0; axis < width; axis += 4) {
          float value;
          if (!peer_take(values,value) || !finite_bits(value)) return false;
        }
      }
    }
  }
  uint32_t end;
  if (!peer_take(bytes,end) || end != 0x626d7368 || !bytes.empty()) return false;
  m.vertices = m.nv;
  m.faces = m.nf;
  m.binary = true;
  return true;
}

bool peer_mesh_line(const PeerWords &w, PeerMesh &m, PeerBudget &budget) {
  const auto k = w.front();
  uint64_t n = 0;
  if (k == "angle" || k == "seamsharp") return w.size() == 2 && peer_floats(w,1);
  if (k == "cactive") return w.size() == 3 && peer_floats(w,1);
  if (k == "ca") {
    if (w.size() < 3 || !peer_quoted(w[1]) || (w[2] != "c" && w[2] != "p")) return false;
    n = w[2] == "c" ? m.corners : m.nv;
    return w.size() == 3 + n*4 && budget.take(n*20) && peer_floats(w,3);
  }
  if (m.binary) return false;
  if (k == "v") return w.size() == 4 && ++m.vertices <= m.nv && peer_floats(w,1);
  if (k == "f") {
    if (w.size() < 5 || !number(w[1],n) || n != w.size()-2 || n > 65534 || ++m.faces > m.nf) return false;
    m.corners += n;
    if (m.corners > 4000000 || !budget.take(n*4)) return false;
    for (size_t i = 2; i < w.size(); ++i) if (!number(w[i],n) || n >= m.nv) return false;
    return true;
  }
  if (k == "cn") return w.size() == 1 + 3*m.nv && budget.take(12*m.nv) && peer_floats(w,1);
  if (k == "vg") return w.size() == 2 + m.nv && peer_quoted(w[1]) && budget.take(4*m.nv) && peer_floats(w,2);
  if (k == "sk") {
    if (w.size() < 3 || !peer_quoted(w[1]) || !number(w[2],n) || n > m.nv || w.size() != 3+n*4) return false;
    return budget.take(12*m.nv) && peer_floats(w,3);
  }
  if (k == "t" || k == "s" || k == "e" || k == "w") return w.size() == 3 && budget.take(8) && peer_floats(w,1);
  if (k == "g" || k == "fs" || k == "pg" || k == "mk") return w.size() == 2 && budget.take(4) && peer_floats(w,1);
  return false;
}

bool peer_reference(std::string_view s, uint64_t size) {
  uint64_t index;
  return s == "-1" || (number(s,index) && index < size);
}

std::string peer_unquote(std::string_view token) {
  std::string value;
  for (size_t i = 1; i+1 < token.size(); ++i) {
    if (token[i] == '\\') { ++i; value += token[i] == 'n' ? '\n' : token[i]; }
    else value += token[i];
  }
  return value;
}

struct PeerGraph {
  std::map<uint64_t,unsigned> depth;
  uint64_t meshes = 0, materials = 0, active_camera = 0;
  std::set<uint64_t> cameras;
  std::string_view block;
  uint64_t object = 0;
  unsigned components = 0, fields = 0;
  bool transform = false;
};

bool peer_field(const PeerWords &w, const PeerGraph &g) {
  if (w.size() < 2 || w.size() > 8194 || w[0].size() > 256 || w[0] == "end" || peer_quoted(w[0])) return false;
  if (g.block == "MeshFilter" && w[0] == "Mesh")
    return w.size() == 2 && peer_reference(w[1],g.meshes);
  if (g.block == "MeshRenderer" && w[0] == "Materials") {
    uint64_t n;
    if (!number(w[1],n) || n != w.size()-2 || n > 4096) return false;
    for (size_t i = 2; i < w.size(); ++i) if (!peer_reference(w[i],g.materials)) return false;
    return true;
  }
  if (g.block == "MeshRenderer" && w[0] == "Shape_Weights") {
    uint64_t n;
    if (!number(w[1],n) || n > 4096 || w.size() != 2+n*2) return false;
  }
  for (size_t i = 1; i < w.size(); ++i) {
    if (peer_quoted(w[i])) {
      if (w[i].size() > 32768 || !peer_field_ref_ok(g.block,w[0],peer_unquote(w[i]))) return false;
    } else {
      if (!peer_float(w[i])) return false;
      if (i == 1 && !peer_field_ref_ok(g.block,w[0],std::string(w[i]))) return false;
    }
  }
  return true;
}

bool peer_header(const PeerWords &w, PeerGraph &g, PeerMesh &m, PeerBudget &budget, std::string_view &unread) {
  auto k = w.front();
  uint64_t id = 0, parent = 0;
  if (k == "world" || k == "render" || k == "lighting") {
    g.block = k;
    return w.size() == 1;
  }
  if (k == "scene") return w.size() == 2 && peer_quoted(w[1]);
  if (k == "environment" || k == "guide") return w.size() == (k == "guide" ? 7 : 10) && peer_floats(w,1);
  if (k == "active_camera") return w.size() == 2 && number(w[1],g.active_camera);
  if (k == "object") {
    if (w.size() != 5 || !number(w[1],id) || !valid_id(id) || !number(w[2],parent) ||
        !peer_quoted(w[3]) || (w[4] != "0" && w[4] != "1")) return false;
    auto it = g.depth.find(parent);
    if (parent && (it == g.depth.end() || it->second >= 128)) return false;
    if (g.depth.size() >= 8192 || !g.depth.emplace(id,parent ? it->second+1 : 1).second || !budget.take(4096)) return false;
    g.object = id; g.components = 0; g.transform = false;
    return true;
  }
  if (k == "material") {
    if ((w.size() != 2 && w.size() != 3) || !number(w[1],id) || id != g.materials++ || id >= 8192 ||
        !budget.take(4096)) return false;
    g.block = k;
    return w.size() == 2 || (peer_quoted(w[2]) && peer_field_ref_ok("material","@asset",peer_unquote(w[2])));
  }
  if (k != "mesh" || (w.size() != 6 && w.size() != 8) || !number(w[1],id) || id != g.meshes++ || id >= 8192 ||
      !peer_quoted(w[2]) || (w[3] != "0" && w[3] != "1")) return false;
  m = {};
  if (!number(w[4],m.nv) || !number(w[5],m.nf) || m.nv > 1000000 || m.nf > 1000000 ||
      !budget.take(m.nv*16 + m.nf*16 + 1024)) return false;
  g.block = k;
  if (w.size() == 6) return true;
  uint64_t size;
  if (w[6] != "bin" || !number(w[7],size) || size >= unread.size() || unread[size] != '\n' ||
      !peer_binary_mesh(unread.substr(0,size),m,budget)) return false;
  unread.remove_prefix(size+1);
  return true;
}

bool peer_scene(std::string_view unread) {
  constexpr std::string_view header = "blendity_scene 1\n";
  if (unread.size() > (64ull<<20) || !starts(unread,header)) return false;
  unread.remove_prefix(header.size());
  PeerGraph g;
  PeerMesh m;
  PeerWords words;
  PeerBudget budget;
  unsigned lines = 0;
  while (!unread.empty()) {
    auto eol = unread.find('\n');
    if (eol == unread.npos || eol > (1u<<20) || ++lines > 1000000) return false;
    auto line = unread.substr(0,eol);
    unread.remove_prefix(eol+1);
    // Native tokenize() treats tab/CR as whitespace. The writer only emits spaces.
    for (unsigned char c : line) if (c < 32 || c == 127) return false;
    if (line == "end") {
      if (g.block == "mesh" && (m.nv != m.vertices || m.nf != m.faces)) return false;
      if (g.block.empty()) {
        if (!g.object || !g.transform) return false;
        g.object = 0;
      }
      g.block = {}; g.fields = 0;
      continue;
    }
    if (!g.block.empty() && g.block != "mesh") {
      if (!starts(line,"  ") || !peer_words(line.substr(2),words) || ++g.fields > 1024 || !peer_field(words,g)) return false;
      continue;
    }
    if (!peer_words(line,words)) return false;
    if (g.block == "mesh") {
      if (!peer_mesh_line(words,m,budget)) return false;
      continue;
    }
    if (!g.object) {
      if (!peer_header(words,g,m,budget,unread)) return false;
      continue;
    }
    if (!g.transform) {
      if (words.size() != 14 || words[0] != "transform" || !peer_floats(words,1)) return false;
      g.transform = true;
      continue;
    }
    if (words.size() != 3 || words[0] != "component" || (words[2] != "0" && words[2] != "1") ||
        ++g.components > 32 || !budget.take(1024)) return false;
    const auto type = words[1];
    if (type != "MeshFilter" && type != "MeshRenderer" && type != "Camera" && type != "Light") return false;
    if (type == "Camera") g.cameras.insert(g.object);
    g.block = type;
  }
  return g.block.empty() && !g.object && (!g.active_camera || g.cameras.count(g.active_camera));
}
}  // namespace peer_admission

bool preflight_native(const std::string &native, std::string &error) {
  if (peer_admission::peer_scene(native)) return true;
  error = "Peer scene exceeds display limits or contains an unsupported or invalid record";
  return false;
}

bool fail(std::string &error, const char *message) { error = message; return false; }
}  // namespace

bool encode(std::unique_ptr<Scene> snapshot, const Records &base, Ids &ids, Records &records, std::string &error) {
  Reverse reverse;
  if (!snapshot || !invert(ids,reverse)) return fail(error,"Invalid scene snapshot or object identities");
  Ids current;
  snapshot->for_each([&](GameObject &g) {
    auto it = reverse.find(g.id);
    if (it == reverse.end()) {
      std::string u;
      do { u = new_uuid(); } while (ids.count(u) || current.count(u));
      it = reverse.emplace(g.id,std::move(u)).first;
    }
    current.emplace(it->second,g.id);
  });
  const auto native = save_scene_text(*snapshot);
  Records candidate;
  Layout rows, prior;
  Ids hints;
  const auto previous = base.find(layout_key);
  if (previous != base.end() && !unpack(previous->second,prior,hints)) return fail(error,"Invalid base scene layout");
  // A layout change first commits as a whole-scene edit. Once accepted, a
  // supported graph may publish its stable keys again under the same whole-scene lock.
  const bool compatible = graph(*snapshot,reverse,hints,rows) &&
      (base.empty() || base.count(opaque_key) || (previous != base.end() && previous->second == pack(rows)));
  if (!compatible || !split(native,rows,current,candidate)) {
    candidate.clear();
    candidate[opaque_key] = opaque(current,native);
  }
  ids.swap(current);
  records.swap(candidate);
  error.clear();
  return true;
}

static bool decode(const Records &records, Ids &ids, Scene &scene, std::string &error, const AssetAdmission *admit) {
  if (admit) {
    size_t remaining = 64u << 20;
    if (records.size() > 32768) return fail(error,"Peer scene exceeds the record limit");
    for (const auto &[key,value] : records) {
      if (key.size() > 128 || value.size() > remaining) return fail(error,"Peer scene exceeds the byte limit");
      remaining -= value.size();
    }
  }
  Reverse reverse;
  if (!invert(ids,reverse)) return fail(error,"Invalid local object identities");
  Ids current, hints;
  Layout rows;
  std::string native;
  auto whole = records.find(opaque_key);
  if (whole != records.end()) {
    if (records.size() != 1 || !read_opaque(whole->second,current,native,admit ? 8192 : SIZE_MAX)) return fail(error,"Invalid whole-scene record");
  } else {
    auto layout = records.find(layout_key);
    if (layout == records.end() || !unpack(layout->second,rows,hints,admit ? std::min<size_t>(24576,records.size()) : SIZE_MAX)) return fail(error,"Invalid scene layout");
    current = allocate(hints,ids);
    if (!join(records,rows,current,native)) return fail(error,"Incomplete or mixed scene records");
  }
  if (admit && !preflight_native(native,error)) return false;
  Scene loaded;
  loaded.path = scene.path;
  if (!load_scene_text(native,loaded,error)) return false;
  reverse.clear();
  invert(current,reverse);
  size_t count = 0;
  bool valid = true;
  loaded.for_each([&](GameObject &g) { ++count; valid &= reverse.count(g.id) && loaded.find(g.id) == &g; });
  if (!valid || count != current.size()) return fail(error,"Object identities disagree with the native scene");
  if (whole == records.end()) {
    Layout rebuilt;
    Records check;
    if (!graph(loaded,reverse,hints,rebuilt) || pack(rebuilt) != pack(rows) ||
        !split(native,rows,current,check) || check != records) return fail(error,"Scene records disagree with their graph");
  }
  if (admit && !display_ok(loaded,*admit)) return fail(error,"Peer scene requests an unadmitted display setting or project resource");
  loaded.compress = scene.compress;
  scene = std::move(loaded);
  ids.swap(current);
  error.clear();
  return true;
}
bool apply(const Records &records, Ids &ids, Scene &scene, std::string &error) {
  return decode(records,ids,scene,error,nullptr);
}

bool apply_remote(const Records &records, Ids &ids, Scene &scene, std::string &error, const AssetAdmission &admit) {
  return decode(records,ids,scene,error,&admit);
}
}  // namespace bl::collab_scene
