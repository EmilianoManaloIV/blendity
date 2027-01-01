// SPDX-License-Identifier: GPL-2.0-or-later
// The rest of Blender 5.2's mesh importers (File > Import):
//   glTF 2.0 (.glb / .gltf)  scripts/addons_core/io_scene_gltf2/blender/imp
//   STL (binary / ASCII)     blender/source/blender/io/stl/importer
//   Stanford PLY             blender/source/blender/io/ply/importer
//   USD text (.usda)         blender/source/blender/io/usd/intern/usd_reader_mesh.cc
// Right-handed Y-up files mirror X into our left-handed space; Z-up files
// (STL and PLY as Blender writes them, USD stages with upAxis "Z") are first
// stood up, the inverse of Blender's forward -Z / up Y axis conversion.
#include "import.h"
#include "import_anim.h"
#include "import_splat.h"  // (round 531)

#include "../core/core.h"
#include "../core/json.h"
#include "../../extern/fast_float/fast_float.h"
#include "../core/jobs.h"
#include "../image/image.h"  // (task 0533: srgb_to_linear for PLY colour bytes)

#include <atomic>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <unordered_map>

namespace bl {

namespace {

Vec3 from_y_up(Vec3 v) { return {-v.x, v.y, v.z}; }
Vec3 from_z_up(Vec3 v) { return {-v.x, v.z, -v.y}; }

Quat quat_from_rotation(const float r[3][3]) {  // r[row][col], orthonormal
  Quat q;
  const float tr = r[0][0] + r[1][1] + r[2][2];
  if (tr > 0) {
    float s = std::sqrt(tr + 1.0f) * 2;
    q.w = 0.25f * s;
    q.x = (r[2][1] - r[1][2]) / s;
    q.y = (r[0][2] - r[2][0]) / s;
    q.z = (r[1][0] - r[0][1]) / s;
  }
  else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
    float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2;
    q.w = (r[2][1] - r[1][2]) / s;
    q.x = 0.25f * s;
    q.y = (r[0][1] + r[1][0]) / s;
    q.z = (r[0][2] + r[2][0]) / s;
  }
  else if (r[1][1] > r[2][2]) {
    float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2;
    q.w = (r[0][2] - r[2][0]) / s;
    q.x = (r[0][1] + r[1][0]) / s;
    q.y = 0.25f * s;
    q.z = (r[1][2] + r[2][1]) / s;
  }
  else {
    float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2;
    q.w = (r[1][0] - r[0][1]) / s;
    q.x = (r[0][2] + r[2][0]) / s;
    q.y = (r[1][2] + r[2][1]) / s;
    q.z = 0.25f * s;
  }
  return normalize(q);
}

/* A file-space (right-handed Y-up) TRS into a node, mirrored like the mesh:
 * the position negates x, the rotation keeps x and negates y and z. */
void set_node_trs(ImportedNode &n, Vec3 t, Quat r, Vec3 s) {
  n.position = from_y_up(t);
  n.rotation = normalize(Quat(r.x, -r.y, -r.z, r.w));
  n.scale = s;
}

}  // namespace

void weld_exact(Mesh &m, const std::vector<Vec3> *normals) {
  /* Round 417: an open-addressed table of the kept vertices (linear probing; a slot holds a kept index) in place of a
   * map of vectors - no allocation per position (a 50k sphere's weld was a third of its PLY import). */
  size_t slots = 64;
  while (slots < 2 * m.vert_count() + 1) slots *= 2;
  std::vector<uint32_t> table(slots, UINT32_MAX);
  const size_t mask = slots - 1;
  std::vector<uint32_t> remap(m.vert_count());
  std::vector<Vec3> kept;
  std::vector<uint32_t> first;  // each kept vertex's first original
  kept.reserve(m.vert_count()), first.reserve(m.vert_count());
  auto bits = [](float f) {
    uint32_t b;
    if (f == 0.0f) f = 0.0f;  // -0 == +0
    std::memcpy(&b, &f, 4);
    return b;
  };
  for (size_t i = 0; i < m.vert_count(); i++) {
    const Vec3 p = m.positions[i];
    uint64_t h = ((uint64_t)bits(p.x) * 73856093ull) ^ ((uint64_t)bits(p.y) * 19349663ull) ^ ((uint64_t)bits(p.z) * 83492791ull);
    h ^= h >> 29, h *= 0x9E3779B97F4A7C15ull, h ^= h >> 32;
    size_t slot = (size_t)h & mask;
    uint32_t found = UINT32_MAX;
    for (; table[slot] != UINT32_MAX; slot = (slot + 1) & mask) {
      const uint32_t k = table[slot];
      if (!(kept[k] == p)) continue;
      /* Vertices of a skin weld only with the same weights: lips and eyelids touch but must part. */
      bool same = true;
      for (const VertexGroup &g : m.vertex_groups)
        if (g.weights.size() == m.vert_count() && g.weights[i] != g.weights[first[k]]) same = false;
      for (const ShapeKey &s : m.shape_keys)  // (and with the same shape keys: a mouth's corners must part)
        if (s.delta.size() == m.vert_count() && !(s.delta[i] == s.delta[first[k]])) same = false;
      if (normals && normals->size() == m.vert_count() && dot((*normals)[i], (*normals)[first[k]]) < 0.9999f) same = false;  // (a hard edge)
      for (const ColorAttribute &c : m.color_attributes)  // (task 0533: and with the same colours - a painted edge must part)
        if (c.domain == ColorAttribute::Domain::Point && c.rgba.size() == m.vert_count() && std::memcmp(&c.rgba[i], &c.rgba[first[k]], sizeof(Vec4)) != 0) same = false;
      if (same) {
        found = k;
        break;
      }
    }
    if (found == UINT32_MAX) {
      found = (uint32_t)kept.size();
      kept.push_back(p);
      first.push_back((uint32_t)i);
      table[slot] = found;  // (the first empty slot the probe reached)
    }
    remap[i] = found;
  }
  /* Vertex groups (a skin's weights): a welded vertex keeps the first copy's (they were at the same place). */
  std::vector<VertexGroup> groups = std::move(m.vertex_groups);  // (moved, not copied: a character's can be large)
  for (VertexGroup &g : groups) {
    if (g.weights.size() != m.vert_count()) {
      g.weights.assign(kept.size(), 0.0f);
      continue;
    }
    std::vector<float> w(kept.size(), 0.0f);
    std::vector<uint8_t> set(kept.size(), 0);
    for (size_t i = 0; i < remap.size(); i++)
      if (!set[remap[i]]) w[remap[i]] = g.weights[i], set[remap[i]] = 1;
    g.weights = std::move(w);
  }
  std::vector<ShapeKey> shapes = std::move(m.shape_keys);  // (renumbered as the vertices: a welded vertex keeps the first copy's)
  for (ShapeKey &s : shapes) {
    std::vector<Vec3> d(kept.size(), Vec3(0.0f));
    for (size_t i = 0; i < remap.size() && s.delta.size() == m.vert_count(); i++)
      if (first[remap[i]] == i) d[remap[i]] = s.delta[i];
    s.delta = std::move(d);
  }
  std::vector<Vec3> cnorm;  // custom normals (task 0149): a welded vertex keeps the first copy's; copies that disagree (a hard edge) leave a zero, which keep_file_normals reads as "split"
  if (m.custom_normals.size() == m.vert_count()) {
    cnorm.assign(kept.size(), Vec3(0.0f));
    for (size_t i = 0; i < remap.size(); i++) {
      if (first[remap[i]] == i) cnorm[remap[i]] = m.custom_normals[i];
      else if (dot(cnorm[remap[i]], m.custom_normals[i]) < 0.9999f * length(cnorm[remap[i]]) * length(m.custom_normals[i])) cnorm[remap[i]] = Vec3(0.0f);
    }
  }
  /* Task 0533: Point colour layers renumbered as the groups (a welded vertex had the same colour); the others go. The
   * chosen layers' names are read first: the layers are moved below. */
  auto colour_name = [&](int i) { return i >= 0 && i < (int)m.color_attributes.size() ? m.color_attributes[(size_t)i].name : std::string(); };
  const std::string active_name = colour_name(m.active_color), render_name = colour_name(m.render_color);
  std::vector<ColorAttribute> colours;
  for (ColorAttribute &c : m.color_attributes) {
    if (c.domain != ColorAttribute::Domain::Point || c.rgba.size() != m.vert_count()) continue;
    std::vector<Vec4> d(kept.size(), Vec4(1, 1, 1, 1));
    for (size_t i = 0; i < remap.size(); i++)
      if (first[remap[i]] == i) d[remap[i]] = c.rgba[i];
    c.rgba = std::move(d);
    colours.push_back(std::move(c));
  }
  m.positions = kept;
  for (uint32_t &v : m.corner_verts) v = remap[v];
  /* Triangles that collapsed (degenerate in the file) would break topology tools. */
  Mesh clean;
  clean.positions = m.positions;
  clean.color_attributes = std::move(colours);
  clean.active_color = clean.find_color(active_name);
  clean.render_color = clean.find_color(render_name);
  clean.vertex_groups = std::move(groups);
  clean.shape_keys = std::move(shapes);
  clean.custom_normals = std::move(cnorm);
  clean.smooth = m.smooth;
  clean.smooth_angle = m.smooth_angle;
  clean.name = m.name;
  if (m.has_uvs()) clean.uvs.reserve(m.uvs.size());
  const bool uv = m.has_uvs();
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const uint32_t n = m.face_size(f);
    bool degenerate = false;
    for (uint32_t a = 0; a < n && !degenerate; a++)
      for (uint32_t b = a + 1; b < n; b++)
        if (v[a] == v[b]) degenerate = true;
    if (degenerate) continue;
    clean.add_face(v, n, uv ? m.uvs.data() + m.face_offsets[f] : nullptr, m.material_of(f));
  }
  m = std::move(clean);
}

/* Vertex normals weighted by each face's angle at the vertex (what Blender, Maya and most exporters write), beside
 * the area-weighted ones Blendity computes: a file's normals that match either are nobody's edit. */
static std::vector<Vec3> angle_weighted_normals(const Mesh &m) {
  std::vector<Vec3> out(m.vert_count(), Vec3(0.0f));
  for (size_t f = 0; f < m.face_count(); f++) {
    const uint32_t *v = m.face_verts(f);
    const uint32_t n = m.face_size(f);
    if (n < 3) continue;
    const Vec3 fn = m.face_normal(f);
    for (uint32_t c = 0; c < n; c++) {
      const Vec3 a = normalize(m.positions[v[(c + n - 1) % n]] - m.positions[v[c]]), b = normalize(m.positions[v[(c + 1) % n]] - m.positions[v[c]]);
      const float ang = std::acos(clampf(dot(a, b), -1.0f, 1.0f));
      if (finite_bits(ang)) out[v[c]] += fn * ang;
    }
  }
  for (Vec3 &n : out) {
    const float len = length(n);
    n = finite_bits(len) && len > 1e-12f ? n / len : Vec3(0, 1, 0);
  }
  return out;
}

bool keep_file_normals(Mesh &m, const std::vector<Vec3> &file_normals) {
  if (file_normals.size() != m.vert_count() || m.vert_count() == 0) return false;
  /* A zero: a vertex whose copies disagreed in the file (a hard edge) or a primitive without normals. Such normals
   * aren't an edited smooth field: the smooth angle and the sharp edges give a better result. */
  for (const Vec3 &n : file_normals) {
    const float lf = length(n);
    if (!finite_bits(lf) || lf < 1e-6f) return false;
  }
  const std::vector<Vec3> area = meshops::vertex_normals(m), angle = angle_weighted_normals(m);
  size_t differ = 0;
  const float cos2 = std::cos(2.0f * kDeg2Rad);
  for (size_t i = 0; i < area.size(); i++) {
    const Vec3 n = file_normals[i] / length(file_normals[i]);
    if (dot(n, area[i]) < cos2 && dot(n, angle[i]) < cos2) differ++;
  }
  if (differ * 100 < area.size()) return false;  // (under 1 % of the vertices differ: the file just stored the smooth normals)
  m.custom_normals = file_normals;
  for (Vec3 &n : m.custom_normals) {
    const float l = length(n);
    n = finite_bits(l) && l > 1e-6f ? n / l : Vec3(0.0f);
  }
  m.touch();
  return true;
}

namespace {

std::string base64_decode(const std::string &s) {
  static int8_t t[256];
  static bool init = false;
  if (!init) {
    std::memset(t, -1, sizeof(t));
    const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; i++) t[(unsigned char)a[i]] = (int8_t)i;
    init = true;
  }
  std::string out;
  uint32_t acc = 0;
  int bits = 0;
  for (unsigned char c : s) {
    if (t[c] < 0) continue;
    acc = (acc << 6) | (uint32_t)t[c];
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += (char)((acc >> bits) & 0xFF);
    }
  }
  return out;
}

std::string uri_decode(const std::string &s) {
  std::string r;
  for (size_t i = 0; i < s.size(); i++)
    if (s[i] == '%' && i + 2 < s.size()) {
      r += (char)std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    }
    else r += s[i];
  return r;
}

}  // namespace

/* ===================================================================== */
/* glTF 2.0                                                               */
/* ===================================================================== */

static bool decode_gltf(const std::string &path, std::string data, ImportResult &out, bool history);

bool import_history_glb(std::string bytes, ImportResult &out) {
  if (bytes.compare(0, 4, "glTF")) return false;
  return decode_gltf({}, std::move(bytes), out, true);
}

bool import_gltf_file(const std::string &path, ImportResult &out) {
  if (out.source.empty()) out.source = path;
  std::string data;
  if (!fs::read_file(path, data)) {
    out.error = "cannot read " + path;
    return false;
  }
  return decode_gltf(path, std::move(data), out, false);
}

static bool decode_gltf(const std::string &path, std::string data, ImportResult &out, bool history) {
  const std::string dir = fs::parent(path);
  std::string json_text, glb_bin;
  if (data.size() >= 12 && std::memcmp(data.data(), "glTF", 4) == 0) {
    size_t at = 12;
    while (at + 8 <= data.size()) {
      uint32_t len, type;
      std::memcpy(&len, data.data() + at, 4);
      std::memcpy(&type, data.data() + at + 4, 4);
      if (at + 8 + len > data.size()) break;
      if (type == 0x4E4F534Au) json_text.assign(data, at + 8, len);
      else if (type == 0x004E4942u) glb_bin.assign(data, at + 8, len);
      at += 8 + ((len + 3) & ~3u);
    }
  }
  else json_text = std::move(data);
  JsonParser jp{json_text.data(), json_text.data() + json_text.size()};
  const Json doc = jp.value();
  if (!jp.ok || doc.type != Json::Obj) {
    out.error = "glTF: the JSON could not be parsed";
    return false;
  }
  if (history && (glb_bin.empty() || doc["buffers"].arr.size() != 1 ||
                  !doc["buffers"][size_t(0)]["uri"].str.empty() || !doc["images"].arr.empty() ||
                  !doc["skins"].arr.empty() || !doc["animations"].arr.empty() ||
                  doc["meshes"].arr.size() != 1 || doc["nodes"].arr.size() != 1)) return false;
  /* Buffers */
  std::vector<std::string> buffers;
  for (const Json &b : doc["buffers"].arr) {
    const std::string uri = b["uri"].str;
    std::string bytes;
    if (uri.empty()) bytes = glb_bin;
    else if (starts_with(uri, "data:")) {
      size_t comma = uri.find(',');
      if (comma != std::string::npos) bytes = base64_decode(uri.substr(comma + 1));
    }
    else if (!fs::read_file(fs::join(dir, uri_decode(uri)), bytes)) Log::warn("glTF: buffer not found: %s", uri.c_str());
    buffers.push_back(std::move(bytes));
  }
  /* Accessors: everything is read as floats or indices. */
  auto read_accessor = [&](int index, int &components) -> std::vector<float> {
    std::vector<float> r;
    components = 0;
    const Json &a = doc["accessors"][(size_t)index];
    if (a.type != Json::Obj) return r;
    const std::string type = a["type"].str;
    components = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 0;
    const size_t count = (size_t)a["count"].number();
    const int ct = a["componentType"].integer();
    const bool normalized = a["normalized"].b;
    const size_t csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
    r.assign(count * (size_t)components, 0.0f);
    const int vi = a["bufferView"].integer();
    if (vi < 0 || !components) return r;  // all zeros (sparse-only accessors are not supported)
    const Json &v = doc["bufferViews"][(size_t)vi];
    const int bi = v["buffer"].integer();
    if (bi < 0 || bi >= (int)buffers.size()) return r;
    const std::string &buf = buffers[(size_t)bi];
    const size_t base = (size_t)v["byteOffset"].number() + (size_t)a["byteOffset"].number();
    const size_t stride = v["byteStride"].number() > 0 ? (size_t)v["byteStride"].number() : csize * (size_t)components;
    for (size_t i = 0; i < count; i++)
      for (int c = 0; c < components; c++) {
        const size_t at = base + i * stride + (size_t)c * csize;
        if (at + csize > buf.size()) return r;
        const char *src = buf.data() + at;
        float f = 0;
        switch (ct) {
          case 5126: std::memcpy(&f, src, 4); break;
          case 5125: { uint32_t x; std::memcpy(&x, src, 4); f = (float)x; break; }
          case 5123: { uint16_t x; std::memcpy(&x, src, 2); f = normalized ? x / 65535.0f : (float)x; break; }
          case 5122: { int16_t x; std::memcpy(&x, src, 2); f = normalized ? std::max(x / 32767.0f, -1.0f) : (float)x; break; }
          case 5121: { uint8_t x = (uint8_t)*src; f = normalized ? x / 255.0f : (float)x; break; }
          case 5120: { int8_t x = (int8_t)*src; f = normalized ? std::max(x / 127.0f, -1.0f) : (float)x; break; }
          default: break;
        }
        r[i * (size_t)components + (size_t)c] = f;
      }
    return r;
  };
  /* Images: files beside the model, or embedded ones extracted to the cache. */
  int normals_kept = 0;  // meshes whose own normals differ from the recomputed ones (task 0149)
  std::vector<std::string> image_paths;
  {
    const std::string cache = fs::join(fs::join(fs::home_dir(), ".blendity"), fs::join("cache", "gltf_images"));
    size_t i = 0;
    for (const Json &im : doc["images"].arr) {
      std::string p;
      const std::string uri = im["uri"].str;
      std::string ext = im["mimeType"].str == "image/jpeg" ? ".jpg" : ".png";
      std::string bytes;
      if (!uri.empty() && !starts_with(uri, "data:")) p = fs::join(dir, uri_decode(uri));
      else if (!uri.empty()) {
        if (uri.find("image/jpeg") != std::string::npos) ext = ".jpg";
        bytes = base64_decode(uri.substr(uri.find(',') + 1));
      }
      else if (im["bufferView"].integer() >= 0) {
        const Json &v = doc["bufferViews"][(size_t)im["bufferView"].integer()];
        const int bi = v["buffer"].integer();
        if (bi >= 0 && bi < (int)buffers.size()) {
          const size_t off = (size_t)v["byteOffset"].number(), len = (size_t)v["byteLength"].number();
          if (off + len <= buffers[(size_t)bi].size()) bytes = buffers[(size_t)bi].substr(off, len);
        }
      }
      if (!bytes.empty()) {
        fs::make_dirs(cache);
        p = fs::join(cache, fs::stem(path) + "_" + std::to_string(i) + ext);
        if (!fs::write_file(p, bytes)) p.clear();
      }
      image_paths.push_back(p);
      i++;
    }
  }
  auto texture = [&](const Json &info, bool non_color) -> TextureRef {
    const int ti = info["index"].integer();
    if (ti < 0) return {};
    const int src = doc["textures"][(size_t)ti]["source"].integer();
    if (src < 0 || src >= (int)image_paths.size() || image_paths[(size_t)src].empty()) return {};
    out.textures.push_back(image_paths[(size_t)src]);
    return TextureRef{image_paths[(size_t)src], non_color};
  };
  /* Materials */
  std::vector<MaterialPtr> mats;
  for (const Json &jm : doc["materials"].arr) {
    auto m = std::make_shared<Material>();
    m->name = jm["name"].str.empty() ? "Material" : jm["name"].str;
    const Json &pbr = jm["pbrMetallicRoughness"];
    if (pbr["baseColorFactor"].size() >= 3) {
      m->base_color = {(float)pbr["baseColorFactor"][0].number(), (float)pbr["baseColorFactor"][1].number(), (float)pbr["baseColorFactor"][2].number()};
      m->alpha = (float)pbr["baseColorFactor"][3].number(1.0);
    }
    m->metallic = clampf((float)pbr["metallicFactor"].number(1.0), 0, 1);
    m->roughness = clampf((float)pbr["roughnessFactor"].number(1.0), 0, 1);
    m->base_map = texture(pbr["baseColorTexture"], false);
    /* glTF packs roughness in green and metallic in blue; Blendity reads each map's red: split into two (task 0134). */
    const TextureRef mr = texture(pbr["metallicRoughnessTexture"], true);
    if (!mr.empty()) {
      const std::string rough = derive_channel(mr.path, 1, false, "rough", out), metal = derive_channel(mr.path, 2, false, "metal", out);
      if (!rough.empty()) m->roughness_map = TextureRef{rough, true}, out.textures.push_back(rough);
      if (!metal.empty()) m->metallic_map = TextureRef{metal, true}, out.textures.push_back(metal);
    }
    m->normal_map = texture(jm["normalTexture"], true);
    m->emission_map = texture(jm["emissiveTexture"], false);
    if (jm["emissiveFactor"].size() >= 3) {
      const Vec3 e((float)jm["emissiveFactor"][0].number(), (float)jm["emissiveFactor"][1].number(), (float)jm["emissiveFactor"][2].number());
      const float strength = (float)jm["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"].number(1.0);
      if (e.x + e.y + e.z > 0) {
        m->emission = e;
        m->emission_strength = strength;
      }
    }
    const std::string mode = jm["alphaMode"].str;
    if (mode == "BLEND") m->surface = (int)MaterialSurface::Transparent;
    else if (mode == "MASK") {
      m->surface = (int)MaterialSurface::Cutout;
      m->alpha_clip = (float)jm["alphaCutoff"].number(0.5);
    }
    m->double_sided = jm["doubleSided"].b;
    mats.push_back(m);
    out.materials.push_back(m);
  }
  /* Meshes: every primitive becomes material slots of one mesh. */
  std::vector<MeshPtr> meshes;
  std::vector<std::vector<MaterialPtr>> mesh_mats;
  std::vector<PointCloudPtr> mesh_clouds;  // (round 531: each mesh's point cloud, by mesh index; shorter when the last have none)
  /* Round 531 (review): whether an accessor's elements all lie inside its buffer view and the view inside its buffer -
   * checked before read_accessor allocates count x components floats. No buffer view (Draco, sparse-only): no. */
  auto points_accessor_fits = [&](int index) {
    const Json &a = doc["accessors"][(size_t)std::max(0, index)];
    if (index < 0 || a.type != Json::Obj || a["bufferView"].integer() < 0) return false;
    const Json &v = doc["bufferViews"][(size_t)a["bufferView"].integer()];
    const int bi = v["buffer"].integer();
    if (v.type != Json::Obj || bi < 0 || bi >= (int)buffers.size()) return false;
    const std::string type = a["type"].str;
    const int ct = a["componentType"].integer();
    const double comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
    const double csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : ct == 5121 || ct == 5120 ? 1 : 0;
    const double count = a["count"].number(-1.0), elem = comps * csize;
    const double stride = v["byteStride"].number() > 0 ? v["byteStride"].number() : elem;
    const double view_off = v["byteOffset"].number(), view_len = v["byteLength"].number(-1.0), off = a["byteOffset"].number();
    if (!(count >= 1.0) || elem <= 0.0 || view_len < 0.0 || view_off < 0.0 || off < 0.0) return false;
    if (view_off + view_len > (double)buffers[(size_t)bi].size()) return false;
    return off + (count - 1.0) * stride + elem <= view_len;
  };
  size_t verts = 0, faces = 0;
  for (const Json &jm : doc["meshes"].arr) {
    auto m = std::make_shared<Mesh>();
    m->name = jm["name"].str.empty() ? "Mesh" : jm["name"].str;
    std::vector<MaterialPtr> slots;
    bool any_uv = false, any_colour = false;
    std::vector<Vec4> gltf_colours;  // (task 0533) COLOR_0 per vertex, over all the primitives
    for (const Json &pr : jm["primitives"].arr) any_uv = any_uv || pr["attributes"]["TEXCOORD_0"].integer() >= 0;
    /* Round 531: POINTS primitives - KHR_gaussian_splatting's or plain ones - become the mesh's point cloud (the first
     * such primitive; Blender joins them, which a later round can). An accessor whose count the buffer can't hold is
     * left out before it is read (its floats would be allocated from the count). */
    for (const Json &pr : jm["primitives"].arr) {
      if (pr["mode"].integer(4) != 0) continue;
      if (mesh_clouds.size() > meshes.size()) {
        out.notes.push_back("glTF: a mesh with more than one point primitive - only its first is imported");
        continue;
      }
      std::map<std::string, std::vector<float>> attrs;
      std::map<std::string, int> comps;
      bool unread = false;
      for (const auto &kv : pr["attributes"].obj) {
        /* Only what a cloud reads (review 531: every attribute of a hostile file was allocated at once). */
        if (kv.first != "POSITION" && kv.first != "COLOR_0" && kv.first.rfind("KHR_gaussian_splatting:", 0) != 0) continue;
        if (!points_accessor_fits(kv.second.integer())) {
          unread = true;
          continue;
        }
        int c = 0;
        std::vector<float> f = read_accessor(kv.second.integer(), c);
        comps[kv.first] = c;
        attrs[kv.first] = std::move(f);
      }
      if (unread) out.notes.push_back("glTF: a point attribute whose data lies outside its buffer (or is compressed, or sparse) was left out");
      if (pr["indices"].integer() >= 0) out.notes.push_back("glTF: a point primitive's indices are ignored - every point of its attributes is imported");
      const bool splats = pr["extensions"]["KHR_gaussian_splatting"].type == Json::Obj;
      SplatReadReport report;
      PointCloudPtr cloud = gltf_point_cloud(attrs, comps, splats, report);
      for (std::string &n : report.notes) out.notes.push_back(std::move(n));
      if (!cloud) {
        out.notes.push_back(report.error);
        continue;
      }
      cloud->name = m->name;
      mesh_clouds.resize(meshes.size() + 1);
      mesh_clouds.back() = cloud;
    }
    for (const Json &pr : jm["primitives"].arr) {
      const int mode = pr["mode"].integer(4);
      if (mode != 4 && mode != 5 && mode != 6) continue;  // points and lines have no faces
      int pc = 0, tc = 0, ic = 0;
      const std::vector<float> pos = read_accessor(pr["attributes"]["POSITION"].integer(), pc);
      if (pc != 3) continue;
      std::vector<float> uv;
      if (pr["attributes"]["TEXCOORD_0"].integer() >= 0) uv = read_accessor(pr["attributes"]["TEXCOORD_0"].integer(), tc);
      std::vector<float> idxf;
      if (pr["indices"].integer() >= 0) idxf = read_accessor(pr["indices"].integer(), ic);
      std::vector<uint32_t> idx;
      const size_t nv = pos.size() / 3;
      if (idxf.empty())
        for (size_t i = 0; i < nv; i++) idx.push_back((uint32_t)i);
      else
        for (float f : idxf) idx.push_back((uint32_t)f);
      std::vector<uint32_t> tris;
      if (mode == 4) tris = idx;
      else
        for (size_t i = 2; i < idx.size(); i++) {
          if (mode == 6) tris.insert(tris.end(), {idx[0], idx[i - 1], idx[i]});
          else if (i % 2) tris.insert(tris.end(), {idx[i - 1], idx[i - 2], idx[i]});
          else tris.insert(tris.end(), {idx[i - 2], idx[i - 1], idx[i]});
        }
      const uint32_t base = (uint32_t)m->vert_count();
      for (size_t i = 0; i < nv; i++) m->add_vert(from_y_up({pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]}));
      /* Task 0533: COLOR_0 (linear; VEC3 or VEC4, float or normalized bytes / shorts) - white where a primitive has none. */
      {
        int cc = 0;
        /* (An accessor its buffer can't hold reads as zeros past the end: no colours rather than black, see-through ones.) */
        const int ci = pr["attributes"]["COLOR_0"].integer();
        const std::vector<float> col = ci >= 0 && points_accessor_fits(ci) ? read_accessor(ci, cc) : std::vector<float>();
        const bool ok = (cc == 3 || cc == 4) && col.size() >= nv * (size_t)cc;
        any_colour = any_colour || ok;
        gltf_colours.resize(base, Vec4(1, 1, 1, 1));
        for (size_t i = 0; i < nv; i++) {
          Vec4 c(1, 1, 1, 1);
          if (ok) c = Vec4(col[i * cc], col[i * cc + 1], col[i * cc + 2], cc == 4 ? col[i * cc + 3] : 1.0f);
          auto f = [](float v, float hi) { return finite_bits(v) ? std::max(0.0f, std::min(v, hi)) : 0.0f; };
          gltf_colours.push_back(Vec4(f(c.x, 1e6f), f(c.y, 1e6f), f(c.z, 1e6f), finite_bits(c.w) ? f(c.w, 1.0f) : 1.0f));  // (NaN alpha: opaque, as FBX's)
        }
      }
      /* The file's normals (task 0149), alongside the vertices (a primitive without them leaves zeros); kept as custom
       * normals after the weld when they differ from the recomputed ones. */
      int ncomp = 0;
      const std::vector<float> nrm = pr["attributes"]["NORMAL"].integer() >= 0 ? read_accessor(pr["attributes"]["NORMAL"].integer(), ncomp) : std::vector<float>();
      m->custom_normals.resize(m->vert_count(), Vec3(0.0f));
      for (size_t i = 0; i < nv && ncomp == 3 && i * 3 + 2 < nrm.size(); i++) m->custom_normals[base + i] = from_y_up({nrm[i * 3], nrm[i * 3 + 1], nrm[i * 3 + 2]});
      /* A skin's weights (task 0047): groups "J<k>" for the skin's k-th joint, renamed after the joints' nodes below. */
      if (pr["attributes"]["JOINTS_0"].integer() >= 0 && pr["attributes"]["WEIGHTS_0"].integer() >= 0) {
        int jc = 0, wc = 0;
        const std::vector<float> js = read_accessor(pr["attributes"]["JOINTS_0"].integer(), jc);
        const std::vector<float> ws = read_accessor(pr["attributes"]["WEIGHTS_0"].integer(), wc);
        if (jc == 4 && wc == 4 && js.size() >= nv * 4 && ws.size() >= nv * 4)
          for (size_t i = 0; i < nv; i++)
            for (int k = 0; k < 4; k++) {
              const float w = ws[i * 4 + k];
              if (!(w > 0.0f) || !finite_bits(w)) continue;
              const std::string gname = "J" + std::to_string((int)js[i * 4 + k]);
              int gi = m->find_group(gname);
              if (gi < 0) {
                m->vertex_groups.push_back({gname, {}});
                gi = (int)m->vertex_groups.size() - 1;
              }
              m->vertex_groups[(size_t)gi].weights.resize(m->vert_count(), 0.0f);
              m->vertex_groups[(size_t)gi].weights[base + i] = std::min(1.0f, w);
            }
      }
      for (VertexGroup &vg : m->vertex_groups) vg.weights.resize(m->vert_count(), 0.0f);
      /* Morph targets (task 0135): the k-th target's POSITION offsets into shape key k, named by the mesh's
       * extras.targetNames (Blender writes them), mirrored like the vertices. */
      const Json &targets = pr["targets"];
      for (size_t ti = 0; ti < targets.size(); ti++) {
        if (m->shape_keys.size() <= ti) {
          const Json &names = jm["extras"]["targetNames"];
          m->shape_keys.push_back({ti < names.size() && !names[ti].str.empty() ? names[ti].str : "Key " + std::to_string(ti + 1), {}});
        }
        ShapeKey &k = m->shape_keys[ti];
        k.delta.resize(m->vert_count(), Vec3(0.0f));
        int dc = 0;
        const std::vector<float> d = read_accessor(targets[ti]["POSITION"].integer(), dc);
        if (dc == 3 && d.size() >= nv * 3)
          for (size_t i = 0; i < nv; i++) k.delta[base + i] = from_y_up({d[i * 3], d[i * 3 + 1], d[i * 3 + 2]});
      }
      for (ShapeKey &k : m->shape_keys) k.delta.resize(m->vert_count(), Vec3(0.0f));
      int slot = (int)slots.size();
      const int mi = pr["material"].integer();
      MaterialPtr mp = mi >= 0 && mi < (int)mats.size() ? mats[(size_t)mi] : nullptr;
      auto found = std::find(slots.begin(), slots.end(), mp);
      if (found != slots.end()) slot = (int)(found - slots.begin());
      else slots.push_back(mp);
      // Live Link sends slot numbers separately from material resources.
      if (history) {
        const double saved = pr["extras"]["slot"].number(-1);
        if (!(saved >= 0 && saved <= 65535) || saved != int(saved)) return false;
        slot = int(saved);
      }
      for (size_t t = 0; t + 2 < tris.size(); t += 3) {
        /* Mirrored: reverse the winding so the faces still point out. */
        const uint32_t loc[3] = {tris[t + 2], tris[t + 1], tris[t]};
        if (loc[0] >= nv || loc[1] >= nv || loc[2] >= nv) continue;
        const uint32_t fv[3] = {base + loc[0], base + loc[1], base + loc[2]};
        Vec2 fuv[3];
        for (int k = 0; k < 3; k++)
          fuv[k] = tc == 2 && loc[k] * 2 + 1 < uv.size() ? Vec2(uv[loc[k] * 2], 1.0f - uv[loc[k] * 2 + 1]) : Vec2(0.0f, 0.0f);
        m->add_face(fv, 3, any_uv ? fuv : nullptr, slot);
      }
    }
    if (any_colour && gltf_colours.size() == m->vert_count()) {  // (task 0533) Blender names it "Color"
      ColorAttribute c = m->make_color("Color", ColorAttribute::Domain::Point, Vec4(1, 1, 1, 1));
      c.rgba = std::move(gltf_colours);
      m->color_attributes.push_back(std::move(c));
      m->active_color = m->render_color = 0;
    }
    weld_exact(*m);  // (as before the file's normals came along: the smooth angle makes the hard edges; copies that disagree leave a zero)
    {
      std::vector<Vec3> fn = std::move(m->custom_normals);
      m->custom_normals.clear();
      if (keep_file_normals(*m, fn)) normals_kept++;
    }
    m->smooth = true;
    m->smooth_angle = 60.0f;  // like the FBX importer: keep the hard edges of hard-surface models
    m->sync_attributes();
    m->touch();
    verts += m->vert_count();
    faces += m->face_count();
    for (MaterialPtr &s : slots)
      if (!s) s = make_material("Material", Vec3(0.8f));
    meshes.push_back(m);
    mesh_mats.push_back(slots);
  }
  /* Nodes */
  const Json &jn = doc["nodes"];
  std::vector<int> node_index(jn.size(), -1);
  std::function<void(int, int)> visit = [&](int ni, int parent) {
    if (ni < 0 || ni >= (int)jn.size() || node_index[(size_t)ni] >= 0) return;
    const Json &n = jn[(size_t)ni];
    ImportedNode node;
    node.name = n["name"].str.empty() ? "Node" : n["name"].str;
    node.parent = parent;
    Vec3 t(0.0f), s(1.0f);
    Quat r;
    if (n["matrix"].size() == 16) {
      float mm[16];
      for (int i = 0; i < 16; i++) mm[i] = (float)n["matrix"][(size_t)i].number();
      t = {mm[12], mm[13], mm[14]};
      Vec3 c[3];
      for (int k = 0; k < 3; k++) {
        c[k] = {mm[k * 4], mm[k * 4 + 1], mm[k * 4 + 2]};
        s[k] = length(c[k]);
        if (s[k] > 0) c[k] = c[k] / s[k];
      }
      float rm[3][3];
      for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++) rm[row][col] = c[col][row];
      r = quat_from_rotation(rm);
    }
    else {
      if (n["translation"].size() == 3) t = {(float)n["translation"][0].number(), (float)n["translation"][1].number(), (float)n["translation"][2].number()};
      if (n["rotation"].size() == 4)
        r = Quat((float)n["rotation"][0].number(), (float)n["rotation"][1].number(), (float)n["rotation"][2].number(), (float)n["rotation"][3].number());
      if (n["scale"].size() == 3) s = {(float)n["scale"][0].number(), (float)n["scale"][1].number(), (float)n["scale"][2].number()};
    }
    set_node_trs(node, t, r, s);
    const int mi = n["mesh"].integer();
    if (mi >= 0 && mi < (int)meshes.size()) {
      node.mesh = meshes[(size_t)mi];
      node.materials = mesh_mats[(size_t)mi];
      if ((size_t)mi < mesh_clouds.size() && mesh_clouds[(size_t)mi]) {  // (round 531: a mesh of points only has no mesh of its own)
        node.points = mesh_clouds[(size_t)mi];
        if (!node.mesh->face_count()) node.mesh = nullptr, node.materials.clear();
      }
      /* The morph weights: the node's, else the mesh's defaults (task 0135). */
      const Json &w = n["weights"].size() ? n["weights"] : doc["meshes"][(size_t)mi]["weights"];
      for (size_t k = 0; node.mesh && k < node.mesh->shape_keys.size() && k < w.size(); k++) node.shape_weights.push_back({node.mesh->shape_keys[k].name, (float)w[k].number()});
    }
    node_index[(size_t)ni] = (int)out.nodes.size();
    out.nodes.push_back(std::move(node));
    const int me = node_index[(size_t)ni];
    for (const Json &c : n["children"].arr) visit(c.integer(), me);
  };
  bool warned_binds = false;
  auto skins_and_bones = [&] {
    /* Skins (task 0047): joints become bones; a skinned mesh's "J<k>" groups take its joints' names. */
    for (const Json &sk : doc["skins"].arr)
      for (const Json &j : sk["joints"].arr)
        if (j.integer() >= 0 && j.integer() < (int)node_index.size() && node_index[(size_t)j.integer()] >= 0)
          out.nodes[(size_t)node_index[(size_t)j.integer()]].is_bone = true;
    for (size_t ni = 0; ni < jn.size(); ni++) {
      const int si = jn[ni]["skin"].integer(), oi = node_index[ni];
      if (si < 0 || oi < 0 || !out.nodes[(size_t)oi].mesh) continue;
      const Json &joints = doc["skins"][(size_t)si]["joints"];
      ImportedSkin skin;
      skin.mesh_node = oi;
      Mesh &m = *out.nodes[(size_t)oi].mesh;
      /* The bind pose (task 0056): a joint's inverse bind matrix takes the mesh to the joint as bound, so the joint was
       * at mesh world x IBM^-1 (in the import's space; mirrored like everything else). No matrices: no bind. */
      int ibc = 0;
      const int ibi = doc["skins"][(size_t)si]["inverseBindMatrices"].integer();
      const std::vector<float> ibm = ibi >= 0 ? read_accessor(ibi, ibc) : std::vector<float>();
      Mat4 mesh_world;
      for (int p = oi; p >= 0; p = out.nodes[(size_t)p].parent)
        mesh_world = Mat4::trs(out.nodes[(size_t)p].position, out.nodes[(size_t)p].rotation, out.nodes[(size_t)p].scale) * mesh_world;
      for (size_t k = 0; k < joints.size(); k++) {
        const int jni = joints[k].integer();
        const int jo = jni >= 0 && jni < (int)node_index.size() ? node_index[(size_t)jni] : -1;
        if (jo < 0) continue;
        skin.joints.push_back(jo);
        if (ibc == 16 && ibm.size() >= (k + 1) * 16) {
          Mat4 ib;
          std::memcpy(ib.m, &ibm[k * 16], sizeof(ib.m));  // column-major, as Mat4
          const Mat4 bind = mesh_world * mirror_x(ib).inverse();
          bool finite = std::fabs(dot(cross(ib.column(0), ib.column(1)), ib.column(2))) > 1e-12f;  // (all zeros: a broken accessor)
          for (float f : bind.m) finite = finite && finite_bits(f);
          ImportedNode &jn_ = out.nodes[(size_t)jo];
          if (finite && !jn_.has_bind) jn_.has_bind = true, jn_.bind_world = bind;
          else if (finite && !warned_binds) {
            /* One rest per bone: a second mesh bound in another pose deforms from the first one's. */
            float d = 0.0f;
            for (int e = 0; e < 16; e++) d = std::max(d, std::fabs(bind.m[e] - jn_.bind_world.m[e]));
            if (d > 1e-4f * (1.0f + length(bind.translation()))) {
              Log::warn("glTF: joint '%s' was bound in different poses by different meshes; '%s' follows the first", jn_.name.c_str(),
                        out.nodes[(size_t)oi].name.c_str());
              warned_binds = true;
            }
          }
        }
        const int gi = m.find_group("J" + std::to_string(k));
        if (gi >= 0) m.vertex_groups[(size_t)gi].name = out.nodes[(size_t)jo].name;
      }
      out.skins.push_back(std::move(skin));
    }
  };
  const int scene = doc["scene"].integer(0);
  const Json &roots = doc["scenes"][(size_t)std::max(0, scene)]["nodes"];
  if (roots.size())
    for (const Json &r : roots.arr) visit(r.integer(), -1);
  else
    for (size_t i = 0; i < jn.size(); i++) visit((int)i, -1);
  if (out.nodes.empty() && !meshes.empty()) {  // meshes without nodes
    for (size_t i = 0; i < meshes.size(); i++) {
      ImportedNode node;
      node.name = meshes[i]->name;
      node.mesh = meshes[i];
      node.materials = mesh_mats[i];
      if (i < mesh_clouds.size() && mesh_clouds[i]) {  // (round 531)
        node.points = mesh_clouds[i];
        if (!node.mesh->face_count()) node.mesh = nullptr, node.materials.clear();
      }
      out.nodes.push_back(node);
    }
  }
  if (out.nodes.empty()) {
    out.error = "glTF: no meshes or nodes";
    return false;
  }
  const bool vrm = vrm_present(doc);  // (task 0138: the humanoid's names before the skins take them for the groups)
  if (vrm) vrm_name_bones(doc, node_index, out);
  skins_and_bones();
  if (vrm) vrm_complete(doc, node_index, meshes, mats, image_paths, out);
  gltf_import_clips(doc, node_index, read_accessor, out);  // (task 0139)
  out.summary = strprintf("%zu node(s), %zu vertices, %zu faces, %zu material(s)", out.nodes.size(), verts, faces, out.materials.size());
  if (normals_kept) out.notes.push_back(strprintf("%d mesh(es) keep the file's own normals as custom normals (they differ from the recomputed ones)", normals_kept));
  return true;
}

/* ===================================================================== */
/* STL                                                                    */
/* ===================================================================== */

bool import_stl_file(const std::string &path, ImportResult &out) {
  std::string data;
  if (!fs::read_file(path, data)) {
    out.error = "cannot read " + path;
    return false;
  }
  auto m = std::make_shared<Mesh>();
  m->name = fs::stem(path);
  auto tri = [&](Vec3 a, Vec3 b, Vec3 c) {
    /* Blender writes STL Z up; mirrored, so the winding is reversed. */
    const uint32_t i = m->add_vert(from_z_up(c)), j = m->add_vert(from_z_up(b)), k = m->add_vert(from_z_up(a));
    m->add_face({i, j, k});
  };
  bool binary = data.size() >= 84;
  if (binary) {
    uint32_t n;
    std::memcpy(&n, data.data() + 80, 4);
    binary = 84 + (size_t)n * 50 == data.size();
    if (binary)
      for (uint32_t t = 0; t < n; t++) {
        float f[12];
        std::memcpy(f, data.data() + 84 + (size_t)t * 50, 48);
        tri({f[3], f[4], f[5]}, {f[6], f[7], f[8]}, {f[9], f[10], f[11]});
      }
  }
  if (!binary) {
    const char *p = data.data(), *e = p + data.size();
    std::vector<Vec3> loop;
    while (p < e) {
      while (p < e && std::isspace((unsigned char)*p)) p++;
      const char *w = p;
      while (p < e && !std::isspace((unsigned char)*p)) p++;
      if (p - w == 6 && std::memcmp(w, "vertex", 6) == 0) {
        Vec3 v;
        for (int k = 0; k < 3; k++) {
          while (p < e && std::isspace((unsigned char)*p)) p++;
          auto r = fast_float::from_chars(p, e, v[k]);
          if (r.ec != std::errc()) break;
          p = r.ptr;
        }
        loop.push_back(v);
      }
      else if (p - w == 7 && std::memcmp(w, "endloop", 7) == 0) {
        for (size_t k = 2; k < loop.size(); k++) tri(loop[0], loop[k - 1], loop[k]);
        loop.clear();
      }
    }
  }
  if (!m->face_count()) {
    out.error = "STL: no triangles";
    return false;
  }
  weld_exact(*m);
  m->smooth_angle = 30.0f;
  m->sync_attributes();
  m->touch();
  ImportedNode node;
  node.name = m->name;
  node.mesh = m;
  out.summary = strprintf("%zu vertices, %zu triangles", m->vert_count(), m->face_count());
  out.nodes.push_back(node);
  return true;
}

/* ===================================================================== */
/* PLY                                                                    */
/* ===================================================================== */

bool import_ply_file(const std::string &path, ImportResult &out) {
  std::string data;
  if (const auto imported = try_import_binary_ply_point_cloud(path, data, out)) return *imported;
  if (data.empty() && !fs::read_file(path, data)) {
    out.error = "cannot read " + path;
    return false;
  }
  size_t hend = data.find("end_header");
  if (data.compare(0, 3, "ply") != 0 || hend == std::string::npos) {
    out.error = "PLY: not a PLY file";
    return false;
  }
  if (ply_is_point_cloud(data)) return import_ply_point_cloud(path, data, out);  // (round 531: splats or points, not a refusal)
  size_t body = data.find('\n', hend);
  body = body == std::string::npos ? data.size() : body + 1;
  /* Task 0209: each property's type as a code, worked out once from its name (it was compared as a string for every
   * value read: some 24 compares for each of a 50k-face sphere's 800,000 numbers). */
  enum Ty : int { I8, U8, I16, U16, I32, U32, F32, F64 };
  auto ty_of = [](const std::string &t) {
    if (t == "char" || t == "int8") return I8;
    if (t == "uchar" || t == "uint8") return U8;
    if (t == "short" || t == "int16") return I16;
    if (t == "ushort" || t == "uint16") return U16;
    if (t == "int" || t == "int32") return I32;
    if (t == "uint" || t == "uint32") return U32;
    if (t == "double" || t == "float64") return F64;
    return F32;
  };
  struct Prop { std::string name, type, count_type; bool list = false; Ty ty = F32, count_ty = U8; };
  struct Elem { std::string name; size_t count = 0; std::vector<Prop> props; };
  std::vector<Elem> elems;
  int format = 0;  // 0 ascii, 1 binary little endian, 2 big endian
  {
    std::string header = data.substr(0, hend);
    size_t at = 0;
    while (at < header.size()) {
      size_t nl = header.find('\n', at);
      std::string line = header.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
      at = nl == std::string::npos ? header.size() : nl + 1;
      auto t = split_ws(line);
      if (t.empty()) continue;
      if (t[0] == "format" && t.size() > 1) format = t[1] == "ascii" ? 0 : t[1] == "binary_little_endian" ? 1 : 2;
      else if (t[0] == "element" && t.size() > 2) elems.push_back({t[1], (size_t)std::strtoull(t[2].c_str(), nullptr, 10), {}});
      else if (t[0] == "property" && !elems.empty()) {
        Prop p;
        if (t.size() > 4 && t[1] == "list") p.list = true, p.count_type = t[2], p.type = t[3], p.name = t[4];
        else if (t.size() > 2) p.type = t[1], p.name = t[2];
        p.ty = ty_of(p.type), p.count_ty = ty_of(p.count_type);
        elems.back().props.push_back(p);
      }
    }
  }
  auto type_size = [](Ty t) -> size_t { return t == I8 || t == U8 ? 1 : t == I16 || t == U16 ? 2 : t == F64 ? 8 : 4; };
  /* Round 417: the body read whole - a binary file's vertex records on every core, its faces found in one pass and read
   * on every core; an ASCII file's lines (one record each, as every writer puts them) parsed on every core; the mesh's
   * arrays filled directly. (It was read a value at a time through a lambda and a vertex and a face at a time into the
   * mesh: 29 ms on the 50k sphere for Blender's 6.) A record's scalar from the bytes, by its type: */
  auto scalar = [&](const char *q, Ty t) -> double {
    unsigned char b[8];
    const size_t n = type_size(t);
    std::memcpy(b, q, n);
    if (format == 2) std::reverse(b, b + n);
    switch (t) {
      case I8: return (int8_t)b[0];
      case U8: return b[0];
      case I16: { int16_t v; std::memcpy(&v, b, 2); return v; }
      case U16: { uint16_t v; std::memcpy(&v, b, 2); return v; }
      case I32: { int32_t v; std::memcpy(&v, b, 4); return v; }
      case U32: { uint32_t v; std::memcpy(&v, b, 4); return v; }
      case F64: { double v; std::memcpy(&v, b, 8); return v; }
      default: { float v; std::memcpy(&v, b, 4); return v; }
    }
  };
  auto skip_ws = [](const char *q, const char *qe) {
    while (q < qe && std::isspace((unsigned char)*q)) q++;
    return q;
  };
  /* An ASCII number: the pointer after it, or `q` itself when there is none. */
  auto ascii_number = [&](const char *q, const char *qe, double &v) -> const char * {
    q = skip_ws(q, qe);
    auto r = fast_float::from_chars(q, qe, v);
    return r.ec == std::errc() ? r.ptr : q;
  };
  struct Layout {
    int ix = -1, iy = -1, iz = -1, is = -1, it = -1, ilist = -1;
    int ir = -1, ig = -1, ib = -1, ia = -1;  // (task 0533) the vertex colours
    bool lists = false;
    size_t stride = 0;
    std::vector<size_t> off;  // (binary, no lists) each property's byte offset in a record
  };
  auto layout_of = [&](const Elem &el, bool face) {
    Layout L;
    for (size_t k = 0; k < el.props.size(); k++) {
      const Prop &pr = el.props[k];
      const std::string &n = pr.name;
      L.off.push_back(L.stride);
      if (pr.list) {
        L.lists = true;
        if (face && (n == "vertex_indices" || n == "vertex_index")) L.ilist = (int)k;  // (the last such list, as before)
        continue;
      }
      L.stride += type_size(pr.ty);
      if (n == "x") L.ix = (int)k;
      else if (n == "y") L.iy = (int)k;
      else if (n == "z") L.iz = (int)k;
      else if (n == "s" || n == "u" || n == "texture_u" || n == "texture_s") L.is = (int)k;
      else if (n == "t" || n == "v" || n == "texture_v" || n == "texture_t") L.it = (int)k;
      else if (n == "red" || n == "r") L.ir = (int)k;
      else if (n == "green" || n == "g") L.ig = (int)k;
      else if (n == "blue" || n == "b") L.ib = (int)k;
      else if (n == "alpha" || n == "a") L.ia = (int)k;
    }
    return L;
  };
  /* Task 0533: a colour channel as stored: integer types are bytes (or shorts) of sRGB colour - as Blendity and Blender
   * write them, alpha linear - floats are linear 0..1. */
  auto colour_of = [&](double v, Ty t, bool rgb) {
    float f = (float)v;
    if (t == U8) f = (float)(v / 255.0);
    else if (t == I8) f = (float)(v / 127.0);  // (signed: as glTF normalises them)
    else if (t == U16) f = (float)(v / 65535.0);
    else if (t == I16) f = (float)(v / 32767.0);
    else if (t == U32) f = (float)(v / 4294967295.0);
    else if (t == I32) f = (float)(v / 2147483647.0);
    if (!finite_bits(f)) f = rgb ? 0.0f : 1.0f;  // (NaN alpha: opaque, as the other importers)
    f = std::max(0.0f, f);
    if (rgb && t != F32 && t != F64) f = srgb_to_linear(std::min(f, 1.0f));
    return rgb ? f : std::min(f, 1.0f);
  };
  std::vector<Vec4> vcol;
  bool has_col = false;
  auto colour_from = [&](const Elem &el, const Layout &L, auto value_at) {
    Vec4 c(1, 1, 1, 1);
    if (L.ir >= 0) c.x = colour_of(value_at(L.ir), el.props[(size_t)L.ir].ty, true);
    if (L.ig >= 0) c.y = colour_of(value_at(L.ig), el.props[(size_t)L.ig].ty, true);
    if (L.ib >= 0) c.z = colour_of(value_at(L.ib), el.props[(size_t)L.ib].ty, true);
    if (L.ia >= 0) c.w = colour_of(value_at(L.ia), el.props[(size_t)L.ia].ty, false);
    return c;
  };
  auto m = std::make_shared<Mesh>();
  m->name = fs::stem(path);
  std::vector<Vec2> vuv;
  bool has_uv = false;
  /* A face record as found: where its index list starts and how many it holds; `index(rec, j)` reads one. */
  struct FaceRec {
    const char *list = nullptr;
    uint32_t n = 0;
  };
  JobSystem &js = JobSystem::global();
  auto take_faces = [&](const std::vector<FaceRec> &recs, const std::function<uint32_t(const FaceRec &, uint32_t)> &index) {
    const size_t nv = m->positions.size(), nrec = recs.size();
    std::vector<uint8_t> keep(nrec, 0);
    js.parallel_for((int64_t)nrec, 4096, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++) {
        const FaceRec &r = recs[(size_t)i];
        bool ok = r.n >= 3;
        for (uint32_t j = 0; j < r.n && ok; j++) ok = index(r, j) < nv;
        keep[(size_t)i] = ok;
      }
    });
    std::vector<uint32_t> corner_at(nrec + 1, 0);
    size_t faces = 0;
    for (size_t i = 0; i < nrec; i++) corner_at[i + 1] = corner_at[i] + (keep[i] ? recs[i].n : 0), faces += keep[i];
    const size_t first_face = m->face_count(), first_corner = m->corner_verts.size();
    m->face_offsets.resize(first_face + faces + 1);
    m->corner_verts.resize(first_corner + corner_at[nrec]);
    for (size_t i = 0, f = first_face; i < nrec; i++)
      if (keep[i]) m->face_offsets[++f] = (uint32_t)(first_corner + corner_at[i + 1]);
    js.parallel_for((int64_t)nrec, 4096, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++) {
        if (!keep[(size_t)i]) continue;
        const FaceRec &r = recs[(size_t)i];
        uint32_t *c = &m->corner_verts[first_corner + corner_at[(size_t)i]];
        for (uint32_t j = 0; j < r.n; j++) c[r.n - 1 - j] = index(r, j);  // mirrored: the list reversed
      }
    });
  };
  const char *p = data.data() + body, *e = data.data() + data.size();
  bool bad = false;
  if (format != 0) {
    for (const Elem &el : elems) {
      const bool vert = el.name == "vertex", face = el.name == "face";
      const Layout L = layout_of(el, face);
      if (!L.lists) {
        if ((size_t)(e - p) / std::max<size_t>(1, L.stride) < el.count) {
          bad = true;
          break;
        }
        if (vert && L.ix >= 0 && L.iy >= 0 && L.iz >= 0) {
          has_uv = L.is >= 0 && L.it >= 0;
          has_col = L.ir >= 0 && L.ig >= 0 && L.ib >= 0;
          const size_t first = m->positions.size();
          m->positions.resize(first + el.count);
          if (has_uv) vuv.resize(first + el.count);
          if (has_col) vcol.resize(first + el.count);
          const Ty tx = el.props[(size_t)L.ix].ty, ty_ = el.props[(size_t)L.iy].ty, tz = el.props[(size_t)L.iz].ty;
          const size_t ox = L.off[(size_t)L.ix], oy = L.off[(size_t)L.iy], oz = L.off[(size_t)L.iz];
          js.parallel_for((int64_t)el.count, 8192, [&](int64_t a, int64_t b) {
            for (int64_t i = a; i < b; i++) {
              const char *q = p + (size_t)i * L.stride;
              m->positions[first + (size_t)i] = from_z_up({(float)scalar(q + ox, tx), (float)scalar(q + oy, ty_), (float)scalar(q + oz, tz)});
              if (has_uv) vuv[first + (size_t)i] = {(float)scalar(q + L.off[(size_t)L.is], el.props[(size_t)L.is].ty), (float)scalar(q + L.off[(size_t)L.it], el.props[(size_t)L.it].ty)};
              if (has_col) vcol[first + (size_t)i] = colour_from(el, L, [&](int k) { return scalar(q + L.off[(size_t)k], el.props[(size_t)k].ty); });
            }
          });
        }
        p += el.count * L.stride;
        continue;
      }
      /* Records with lists: one pass over the bytes finds each record (its lists' counts say how long it is); a vertex
       * element with a list (rare) still gives its position and UV from the scalars found on the way. */
      std::vector<FaceRec> recs;
      if (face) recs.reserve(el.count);
      const bool vert_here = vert && L.ix >= 0 && L.iy >= 0 && L.iz >= 0;
      if (vert_here) has_uv = L.is >= 0 && L.it >= 0;
      for (size_t i = 0; i < el.count && !bad; i++) {
        FaceRec r;
        const char *sp[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};  // x y z s t, as met
        for (size_t k = 0; k < el.props.size() && !bad; k++) {
          const Prop &pr = el.props[k];
          if (!pr.list) {
            if ((size_t)(e - p) < type_size(pr.ty)) { bad = true; break; }
            if ((int)k == L.ix) sp[0] = p;
            else if ((int)k == L.iy) sp[1] = p;
            else if ((int)k == L.iz) sp[2] = p;
            else if ((int)k == L.is) sp[3] = p;
            else if ((int)k == L.it) sp[4] = p;
            p += type_size(pr.ty);
            continue;
          }
          if ((size_t)(e - p) < type_size(pr.count_ty)) { bad = true; break; }
          const double cnt = scalar(p, pr.count_ty);
          p += type_size(pr.count_ty);
          if (!(cnt >= 0) || cnt > 1000000 || (size_t)(e - p) / type_size(pr.ty) < (size_t)cnt) { bad = true; break; }
          if ((int)k == L.ilist) r = {p, (uint32_t)cnt};
          p += (size_t)cnt * type_size(pr.ty);
        }
        if (face && !bad) recs.push_back(r);
        if (vert_here && !bad && sp[0] && sp[1] && sp[2]) {
          m->positions.push_back(from_z_up({(float)scalar(sp[0], el.props[(size_t)L.ix].ty), (float)scalar(sp[1], el.props[(size_t)L.iy].ty), (float)scalar(sp[2], el.props[(size_t)L.iz].ty)}));
          if (has_uv && sp[3] && sp[4]) vuv.push_back({(float)scalar(sp[3], el.props[(size_t)L.is].ty), (float)scalar(sp[4], el.props[(size_t)L.it].ty)});
        }
      }
      if (face && L.ilist >= 0 && !recs.empty()) {  // (a file cut short keeps the faces read, as before)
        const Ty ti = el.props[(size_t)L.ilist].ty;
        const size_t sz = type_size(ti);
        take_faces(recs, [&](const FaceRec &r, uint32_t j) {
          const double v = scalar(r.list + (size_t)j * sz, ti);
          return v >= 0 && v < 4294967295.0 ? (uint32_t)v : UINT32_MAX;
        });
      }
      if (bad) break;
    }
  }
  else {
    /* ASCII: the body's lines (empty ones skipped); one record a line when there are enough, else the records read one
     * number after another as before. */
    std::vector<std::pair<const char *, const char *>> lines;
    size_t records = 0;
    for (const Elem &el : elems) records += el.count;
    lines.reserve(records);
    for (const char *q = p; q < e;) {
      const char *nl = (const char *)std::memchr(q, '\n', (size_t)(e - q));
      const char *le = nl ? nl : e;
      const char *a = skip_ws(q, le);
      if (a < le) lines.push_back({a, le});
      q = nl ? nl + 1 : e;
    }
    bool simple = lines.size() >= records;
    for (const Elem &el : elems) {
      const Layout L = layout_of(el, el.name == "face");
      if (L.lists && !(el.name == "face" && L.ilist >= 0)) simple = false;
      if (el.props.size() > 64) simple = false;  // (the per-line parse holds 64 values a record)
    }
    bool line_failed = false;
    if (simple) {
      size_t at = 0;
      for (const Elem &el : elems) {
        const bool vert = el.name == "vertex", face = el.name == "face";
        const Layout L = layout_of(el, face);
        const size_t first_line = at;
        at += el.count;
        std::atomic<bool> fail{false};
        if (vert && !L.lists && L.ix >= 0 && L.iy >= 0 && L.iz >= 0) {
          has_uv = L.is >= 0 && L.it >= 0;
          has_col = L.ir >= 0 && L.ig >= 0 && L.ib >= 0;  // (a line holds 64 values at most: `simple` is off for more properties)
          const size_t first = m->positions.size();
          m->positions.resize(first + el.count);
          if (has_uv) vuv.resize(first + el.count);
          if (has_col) vcol.resize(first + el.count);
          js.parallel_for((int64_t)el.count, 4096, [&](int64_t a, int64_t b) {
            double vals[64];
            for (int64_t i = a; i < b; i++) {
              const char *q = lines[first_line + (size_t)i].first, *qe = lines[first_line + (size_t)i].second;
              for (size_t k = 0; k < el.props.size() && k < 64; k++) {
                const char *q2 = ascii_number(q, qe, vals[k]);
                if (q2 == q) { fail = true; vals[k] = 0; }
                q = q2;
              }
              m->positions[first + (size_t)i] = from_z_up({(float)vals[L.ix], (float)vals[L.iy], (float)vals[L.iz]});
              if (has_uv) vuv[first + (size_t)i] = {(float)vals[L.is], (float)vals[L.it]};
              if (has_col) vcol[first + (size_t)i] = colour_from(el, L, [&](int k) { return vals[k]; });
            }
          });
        }
        else if (face && L.ilist >= 0) {
          /* Each line's index list found (the scalars and other lists before it stepped over) and its count taken, then
           * the indices decoded once into one flat array on every core (review 417: re-parsing a record from its
           * start for each index was quadratic in a face's corners), then taken in parallel. */
          std::vector<FaceRec> recs(el.count);
          std::vector<uint32_t> counts(el.count, 0);
          js.parallel_for((int64_t)el.count, 4096, [&](int64_t a, int64_t b) {
            for (int64_t i = a; i < b; i++) {
              const char *q = lines[first_line + (size_t)i].first, *qe = lines[first_line + (size_t)i].second;
              FaceRec r;
              bool ok = true;
              for (size_t k = 0; k < el.props.size() && ok; k++) {
                double v = 0;
                const char *q2 = ascii_number(q, qe, v);
                if (q2 == q) { ok = false; break; }
                q = q2;
                if (!el.props[k].list) continue;
                if (!(v >= 0) || v > 1000000) { ok = false; break; }
                if ((int)k == L.ilist) r = {q, (uint32_t)v};
                for (uint32_t j = 0; j < (uint32_t)v && ok; j++) {  // (stepped over here; decoded below)
                  double w = 0;
                  const char *q3 = ascii_number(q, qe, w);
                  if (q3 == q) ok = false;
                  q = q3;
                }
              }
              if (!ok) fail = true;
              recs[(size_t)i] = ok ? r : FaceRec{};
              counts[(size_t)i] = ok ? r.n : 0;
            }
          });
          std::vector<size_t> at(el.count + 1, 0);
          for (size_t i = 0; i < el.count; i++) at[i + 1] = at[i] + counts[i];
          std::vector<uint32_t> flat(at[el.count], UINT32_MAX);
          js.parallel_for((int64_t)el.count, 4096, [&](int64_t a, int64_t b) {
            for (int64_t i = a; i < b; i++) {
              FaceRec &r = recs[(size_t)i];
              const char *q = r.list;
              for (uint32_t j = 0; j < r.n; j++) {
                double v = 0;
                const char *q2 = ascii_number(q, lines[first_line + (size_t)i].second, v);
                if (q2 == q) break;
                q = q2;
                flat[at[(size_t)i] + j] = v >= 0 && v < 4294967295.0 ? (uint32_t)v : UINT32_MAX;
              }
              r.list = r.n ? reinterpret_cast<const char *>(&flat[at[(size_t)i]]) : nullptr;
            }
          });
          take_faces(recs, [&](const FaceRec &r, uint32_t j) {
            uint32_t v;
            std::memcpy(&v, r.list + (size_t)j * 4, 4);
            return v;
          });
        }
        if (fail) line_failed = true;
      }
    }
    if (!simple || line_failed) {
      /* Records across lines, or a line that didn't hold its record (rare): one number after another, as before. */
      m->positions.clear();
      m->face_offsets.assign(1, 0);
      m->corner_verts.clear();
      vuv.clear();
      has_uv = false;
      vcol.clear();
      has_col = false;
      bad = false;
      auto read_value = [&](double &v) {
        const char *q2 = ascii_number(p, e, v);
        if (q2 == p) { bad = true; return false; }
        p = q2;
        return true;
      };
      std::vector<double> vals;
      std::vector<uint32_t> list;
      for (const Elem &el : elems) {
        const bool vert = el.name == "vertex", face = el.name == "face";
        const Layout L = layout_of(el, face);
        if (vert) has_uv = L.is >= 0 && L.it >= 0;
        if (vert) has_col = L.ir >= 0 && L.ig >= 0 && L.ib >= 0;
        for (size_t i = 0; i < el.count && !bad; i++) {
          vals.assign(el.props.size(), 0.0);
          list.clear();
          for (size_t k = 0; k < el.props.size() && !bad; k++) {
            if (!el.props[k].list) { read_value(vals[k]); continue; }
            double cnt = 0;
            if (!read_value(cnt) || !(cnt >= 0) || cnt > 1000000) { bad = true; break; }
            const bool wanted = (int)k == L.ilist;
            if (wanted) list.clear();
            for (size_t j = 0; j < (size_t)cnt && !bad; j++) {
              double item = 0;
              if (read_value(item) && wanted) list.push_back(item >= 0 && item < 4294967295.0 ? (uint32_t)item : UINT32_MAX);
            }
          }
          if (vert && L.ix >= 0 && L.iy >= 0 && L.iz >= 0) {
            m->add_vert(from_z_up({(float)vals[(size_t)L.ix], (float)vals[(size_t)L.iy], (float)vals[(size_t)L.iz]}));
            if (has_uv) vuv.push_back({(float)vals[(size_t)L.is], (float)vals[(size_t)L.it]});
            if (has_col) vcol.push_back(colour_from(el, L, [&](int k) { return vals[(size_t)k]; }));
          }
          else if (face && list.size() >= 3) {
            bool valid = true;
            for (uint32_t v : list) valid = valid && v < m->vert_count();
            if (!valid) continue;
            std::reverse(list.begin(), list.end());  // mirrored
            m->add_face(list.data(), list.size());
          }
        }
      }
    }
  }
  if (has_uv && vuv.size() == m->positions.size() && m->corner_verts.size()) {
    m->uvs.resize(m->corner_verts.size());
    js.parallel_for((int64_t)m->corner_verts.size(), 16384, [&](int64_t a, int64_t b) {
      for (int64_t c = a; c < b; c++) m->uvs[(size_t)c] = vuv[m->corner_verts[(size_t)c]];
    });
  }
  if (bad && !m->face_count()) {
    out.error = "PLY: the data ends early or is malformed";
    return false;
  }
  if (!m->face_count()) {
    out.error = "PLY: no faces (point clouds are not supported)";
    return false;
  }
  if (has_col && vcol.size() == m->positions.size()) {  // (task 0533) Blender's PLY importer names the layer "Col"
    ColorAttribute c = m->make_color("Col", ColorAttribute::Domain::Point, Vec4(1, 1, 1, 1));
    c.rgba = std::move(vcol);
    m->color_attributes.push_back(std::move(c));
    m->active_color = m->render_color = 0;
  }
  weld_exact(*m);  // PLY exporters split vertices at normals and UVs
  m->smooth = true;
  m->smooth_angle = 30.0f;
  m->sync_attributes();
  m->touch();

  ImportedNode node;
  node.name = m->name;
  node.mesh = m;
  out.summary = strprintf("%zu vertices, %zu faces", m->vert_count(), m->face_count());
  out.nodes.push_back(node);
  return true;
}

/* ===================================================================== */
/* USD text (.usda)                                                       */
/* ===================================================================== */

namespace {

/* Just enough of the USDA grammar for mesh stages: prims with nested
 * blocks, typed attributes with array / tuple values, and metadata. */
struct UsdaPrim {
  std::string type, name;
  std::map<std::string, std::string> attrs;  // "point3f[] points" -> value text
  std::vector<UsdaPrim> children;
};

struct UsdaParser {
  const char *p, *e;
  void ws() {
    for (;;) {
      while (p < e && std::isspace((unsigned char)*p)) p++;
      if (p < e && *p == '#') {
        while (p < e && *p != '\n') p++;
        continue;
      }
      break;
    }
  }
  /* Skips a balanced (...) / [...] / {...} group or a string. */
  void skip_group() {
    const char open = *p, close = open == '(' ? ')' : open == '[' ? ']' : '}';
    int depth = 0;
    while (p < e) {
      if (*p == '"') {
        p++;
        while (p < e && *p != '"') p += *p == '\\' ? 2 : 1;
      }
      else if (*p == open) depth++;
      else if (*p == close && --depth == 0) {
        p++;
        return;
      }
      p++;
    }
  }
  std::string value_text() {
    ws();
    const char *s = p;
    if (p < e && (*p == '[' || *p == '(' || *p == '{')) skip_group();
    else if (p < e && *p == '"') {
      p++;
      while (p < e && *p != '"') p++;
      p++;
    }
    else if (p < e && *p == '<') {
      while (p < e && *p != '>') p++;
      p++;
    }
    else
      while (p < e && *p != '\n' && *p != '(') p++;
    return std::string(s, p);
  }
  void body(UsdaPrim &prim) {
    /* After '{' : until the matching '}'. */
    while (p < e) {
      ws();
      if (p >= e) return;
      if (*p == '}') {
        p++;
        return;
      }
      const char *ls = p;
      while (p < e && !std::isspace((unsigned char)*p) && *p != '"') p++;
      std::string word(ls, p);
      if (word == "def" || word == "over" || word == "class") {
        UsdaPrim child;
        ws();
        if (p < e && *p != '"') {
          const char *ts = p;
          while (p < e && !std::isspace((unsigned char)*p)) p++;
          child.type.assign(ts, p);
          ws();
        }
        if (p < e && *p == '"') {
          p++;
          const char *ns = p;
          while (p < e && *p != '"') p++;
          child.name.assign(ns, p);
          p++;
        }
        ws();
        if (p < e && *p == '(') skip_group();
        ws();
        if (p < e && *p == '{') {
          p++;
          body(child);
        }
        prim.children.push_back(std::move(child));
        continue;
      }
      /* An attribute or relationship line: [uniform|custom] type name [= value] [(meta)] */
      std::string line_head = word;
      while (p < e && *p != '=' && *p != '\n' && *p != '(' && *p != '{' && *p != '}') p++;
      line_head += std::string(ls + word.size(), p);
      if (p < e && *p == '=') {
        p++;
        std::string v = value_text();
        auto t = split_ws(line_head);
        if (!t.empty()) {
          std::string name = t.back();
          std::string type = t.size() >= 2 ? t[t.size() - 2] : "";
          prim.attrs[name] = v;
          prim.attrs["@type:" + name] = type;
        }
      }
      ws();
      if (p < e && *p == '(') skip_group();
      else if (p < e && *p == '{') {
        p++;
        UsdaPrim dummy;
        body(dummy);  // variant sets and the like
      }
    }
  }
};

std::vector<double> usda_numbers(const std::string &s) {
  std::vector<double> r;
  const char *p = s.data(), *e = p + s.size();
  while (p < e) {
    if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+' || *p == '.') {
      double v;
      auto res = fast_float::from_chars(p + (*p == '+'), e, v);
      if (res.ec == std::errc()) {
        r.push_back(v);
        p = res.ptr;
        continue;
      }
    }
    p++;
  }
  return r;
}

}  // namespace

bool import_usda_file(const std::string &path, ImportResult &out) {
  std::string text;
  if (!fs::read_file(path, text)) {
    out.error = "cannot read " + path;
    return false;
  }
  if (text.compare(0, 5, "#usda") != 0) {
    out.error = "USD: only the text form (.usda) can be read; save .usda from Blender (File > Export > USD, file name ending .usda)";
    return false;
  }
  UsdaParser up{text.data(), text.data() + text.size()};
  bool z_up = false;
  float meters = 1.0f;
  {
    /* Stage metadata: the first ( ... ) after the header line. */
    size_t nl = text.find('\n');
    up.p = text.data() + (nl == std::string::npos ? text.size() : nl);
    up.ws();
    if (up.p < up.e && *up.p == '(') {
      const char *s = up.p;
      up.skip_group();
      std::string meta(s, up.p);
      size_t u = meta.find("upAxis");
      if (u != std::string::npos) z_up = meta.find("\"Z\"", u) != std::string::npos && meta.find("\"Z\"", u) < meta.find('\n', u);
      size_t mp = meta.find("metersPerUnit");
      if (mp != std::string::npos) {
        auto n = usda_numbers(meta.substr(mp, meta.find('\n', mp) - mp));
        if (!n.empty() && n[0] > 0) meters = (float)n[0];
      }
    }
  }
  UsdaPrim root;
  up.body(root);
  auto conv = [&](Vec3 v) { return (z_up ? from_z_up(v) : from_y_up(v)) * meters; };
  /* Materials by path (UsdPreviewSurface inputs). */
  std::map<std::string, MaterialPtr> mats;
  std::function<void(const UsdaPrim &, const std::string &)> find_mats = [&](const UsdaPrim &pr, const std::string &at) {
    const std::string me = at + "/" + pr.name;
    if (pr.type == "Material") {
      auto m = std::make_shared<Material>();
      m->name = pr.name;
      for (const UsdaPrim &sh : pr.children) {
        auto num3 = [&](const char *k, Vec3 &v) {
          auto it = sh.attrs.find(k);
          if (it == sh.attrs.end()) return;
          auto n = usda_numbers(it->second);
          if (n.size() >= 3) v = {(float)n[0], (float)n[1], (float)n[2]};
        };
        auto num1 = [&](const char *k, float &v) {
          auto it = sh.attrs.find(k);
          if (it == sh.attrs.end()) return;
          auto n = usda_numbers(it->second);
          if (!n.empty()) v = (float)n[0];
        };
        num3("inputs:diffuseColor", m->base_color);
        num1("inputs:metallic", m->metallic);
        num1("inputs:roughness", m->roughness);
        num1("inputs:opacity", m->alpha);
        Vec3 em(0.0f);
        num3("inputs:emissiveColor", em);
        if (em.x + em.y + em.z > 0) {
          m->emission = em;
          m->emission_strength = 1.0f;
        }
      }
      mats[me] = m;
      out.materials.push_back(m);
    }
    for (const UsdaPrim &c : pr.children) find_mats(c, me);
  };
  for (const UsdaPrim &c : root.children) find_mats(c, "");
  size_t verts = 0, faces = 0;
  std::function<void(const UsdaPrim &, int, const std::string &)> visit = [&](const UsdaPrim &pr, int parent, const std::string &at) {
    const std::string me = at + "/" + pr.name;
    if (pr.type == "Material" || pr.type == "Shader" || pr.type == "GeomSubset") return;
    if (pr.type != "Xform" && pr.type != "Mesh" && pr.type != "Scope" && !pr.type.empty()) return;
    ImportedNode node;
    node.name = pr.name;
    node.parent = parent;
    /* Transform: a full matrix, or translate / rotateXYZ / scale ops. */
    Vec3 t(0.0f), s(1.0f);
    Quat r;
    auto get = [&](const char *k) {
      auto it = pr.attrs.find(k);
      return it == pr.attrs.end() ? std::vector<double>() : usda_numbers(it->second);
    };
    if (auto mtx = get("xformOp:transform"); mtx.size() == 16) {
      /* USD matrices are row-vector: rows are the basis vectors, the last row the translation. */
      t = {(float)mtx[12], (float)mtx[13], (float)mtx[14]};
      Vec3 rows[3];
      for (int k = 0; k < 3; k++) {
        rows[k] = {(float)mtx[k * 4], (float)mtx[k * 4 + 1], (float)mtx[k * 4 + 2]};
        s[k] = length(rows[k]);
        if (s[k] > 0) rows[k] = rows[k] / s[k];
      }
      float rm[3][3];
      for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++) rm[row][col] = rows[col][row];
      r = quat_from_rotation(rm);
    }
    else {
      if (auto v = get("xformOp:translate"); v.size() == 3) t = {(float)v[0], (float)v[1], (float)v[2]};
      if (auto v = get("xformOp:scale"); v.size() == 3) s = {(float)v[0], (float)v[1], (float)v[2]};
      if (auto v = get("xformOp:rotateXYZ"); v.size() == 3)  // X first, then Y, then Z
        r = Quat::axis_angle({0, 0, 1}, (float)v[2] * kDeg2Rad) * Quat::axis_angle({0, 1, 0}, (float)v[1] * kDeg2Rad) *
            Quat::axis_angle({1, 0, 0}, (float)v[0] * kDeg2Rad);
    }
    if (z_up) {
      /* Stand the transform up with the stage: conjugate by the axis change. */
      const Vec3 tt = from_z_up(t);
      const Quat qr = normalize(Quat(r.x, r.z, -r.y, r.w));  // rotation axes follow (x, y, z) -> (x, z, -y)
      node.position = tt * meters;
      node.rotation = normalize(Quat(qr.x, -qr.y, -qr.z, qr.w));
      node.scale = {s.x, s.z, s.y};
    }
    else {
      set_node_trs(node, t * meters, r, s);
    }
    if (pr.type == "Mesh") {
      auto m = std::make_shared<Mesh>();
      m->name = pr.name;
      const auto pts = get("points"), counts = get("faceVertexCounts"), idx = get("faceVertexIndices");
      for (size_t i = 0; i + 2 < pts.size(); i += 3) m->add_vert(z_up ? from_z_up({(float)pts[i], (float)pts[i + 1], (float)pts[i + 2]}) * meters
                                                                       : from_y_up({(float)pts[i], (float)pts[i + 1], (float)pts[i + 2]}) * meters);
      std::vector<double> st;
      for (const char *k : {"primvars:st", "primvars:UVMap", "primvars:uv"}) {
        st = get(k);
        if (st.empty()) continue;
        /* Indexed primvar (Blender writes these): values[indices[i]]. */
        const std::vector<double> sti = get((std::string(k) + ":indices").c_str());
        if (!sti.empty()) {
          std::vector<double> expanded;
          for (double i : sti) {
            const size_t at = (size_t)i * 2;
            expanded.push_back(at + 1 < st.size() ? st[at] : 0.0);
            expanded.push_back(at + 1 < st.size() ? st[at + 1] : 0.0);
          }
          st = std::move(expanded);
        }
        break;
      }
      const bool face_varying = st.size() == idx.size() * 2;
      const bool vertex_uv = !face_varying && st.size() == pts.size() / 3 * 2 && !st.empty();
      std::vector<int> face_slot(counts.size(), 0);
      std::vector<MaterialPtr> slots;
      auto binding = [&](const UsdaPrim &x) -> MaterialPtr {
        auto it = x.attrs.find("material:binding");
        if (it == x.attrs.end()) return nullptr;
        std::string path = it->second;
        path.erase(std::remove_if(path.begin(), path.end(), [](char c) { return c == '<' || c == '>' || std::isspace((unsigned char)c); }), path.end());
        auto f = mats.find(path);
        return f == mats.end() ? nullptr : f->second;
      };
      slots.push_back(binding(pr));
      for (const UsdaPrim &c : pr.children)
        if (c.type == "GeomSubset") {
          MaterialPtr mp = binding(c);
          auto it = c.attrs.find("indices");
          if (it == c.attrs.end()) continue;
          int slot = (int)slots.size();
          slots.push_back(mp);
          for (double f : usda_numbers(it->second))
            if (f >= 0 && f < (double)face_slot.size()) face_slot[(size_t)f] = slot;
        }
      // A complete material partition needs no synthetic unbound slot before the first subset.
      if (!slots.front() && slots.size() > 1 && std::find(face_slot.begin(), face_slot.end(), 0) == face_slot.end()) {
        slots.erase(slots.begin());
        for (int &slot : face_slot) --slot;
      }
      size_t at_corner = 0;
      std::vector<uint32_t> fv;
      std::vector<Vec2> fuv;
      for (size_t f = 0; f < counts.size(); f++) {
        const size_t n = (size_t)counts[f];
        if (at_corner + n > idx.size()) break;
        fv.clear();
        fuv.clear();
        bool ok = n >= 3;
        for (size_t k = 0; k < n; k++) {
          const size_t v = (size_t)idx[at_corner + k];
          ok = ok && v < m->vert_count();
          fv.push_back((uint32_t)v);
          if (face_varying) fuv.push_back({(float)st[(at_corner + k) * 2], (float)st[(at_corner + k) * 2 + 1]});
          else if (vertex_uv && v * 2 + 1 < st.size()) fuv.push_back({(float)st[v * 2], (float)st[v * 2 + 1]});
        }
        at_corner += n;
        if (!ok) continue;
        std::reverse(fv.begin(), fv.end());  // mirrored
        std::reverse(fuv.begin(), fuv.end());
        m->add_face(fv.data(), fv.size(), fuv.size() == fv.size() ? fuv.data() : nullptr, face_slot[f]);
      }
      if (pr.attrs.count("orientation") && pr.attrs.at("orientation").find("leftHanded") != std::string::npos) meshops::flip_normals(*m);
      m->smooth = pr.attrs.count("normals") || pr.attrs.count("primvars:normals");
      m->smooth_angle = 60.0f;
      m->sync_attributes();
      m->touch();
      verts += m->vert_count();
      faces += m->face_count();
      for (MaterialPtr &s2 : slots)
        if (!s2) s2 = make_material(pr.name, Vec3(0.8f));
      node.mesh = m;
      node.materials = slots;
    }
    const int me_index = (int)out.nodes.size();
    out.nodes.push_back(std::move(node));
    for (const UsdaPrim &c : pr.children) visit(c, me_index, me);
  };
  for (const UsdaPrim &c : root.children) visit(c, -1, "");
  if (!faces) {
    out.error = "USD: no meshes found";
    return false;
  }
  out.summary = strprintf("%zu prim(s), %zu vertices, %zu faces, %zu material(s)", out.nodes.size(), verts, faces, out.materials.size());
  return true;
}

}  // namespace bl
