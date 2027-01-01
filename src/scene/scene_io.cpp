// SPDX-License-Identifier: GPL-2.0-or-later
// Scene serialization (text, diff-friendly like Unity's YAML scenes) and
// Wavefront OBJ. Blender's equivalents: .blend writing
// (blender/source/blender/blenloader/intern/writefile.cc) and
// blender/source/blender/io/wavefront_obj.
#include "scene.h"
#include "migration_scene.h"
#include "reference_apply.h"
#include "vg124/save.h"
#include "pointcloud.h"  // (round 530, ADR 0147: the point clouds' datablocks)
#include "spring_bones.h"
#include "unity_scene.h"  // (round 455: Light Probe Groups kept as Engine Components)
#include "../texture/procedural_texture.h"
#include "../editor/artist126/identity/a126_identity.h"

#include "../core/collab_project.h"
#include "../core/core.h"
#include "../core/jobs.h"
#include "../core/profiling.h"
#include "../../extern/fast_float/fast_float.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <string_view>
#include <type_traits>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#ifdef BL_WITH_ZSTD
#  include <zstd.h>
#endif

namespace bl {

std::string Material::new_live_link_id()
{
  // One random process prefix distinguishes resources independently created by different runs.
  static const std::string prefix = "material-" + collab::new_collaboration_id() + "-";
  static std::atomic<uint64_t> sequence{1};
  return prefix + std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
}

namespace {

constexpr uint64_t kMaxLiveLinkOwnerFloor = 9007199254740992ULL;  // One past the greatest safe wire integer.

bool read_material_live_link_id(const std::vector<std::string> &tokens, std::string &id,
                                bool &seen)
{
  if (seen || tokens.size() != 2 || !artist126::identity::valid_token(tokens[1])) return false;
  id = tokens[1];
  seen = true;
  return true;
}

// Multiple fallbacks for the same file belong to one resource. Distinct inline materials
// or files with the same token may still load, but cannot send that token on Live Link.
struct MaterialClaims {
  void add(const Material &material) {
    if (material.live_link_id.empty()) return;
    const auto [claim, first] = paths.try_emplace(material.live_link_id, material.asset_path);
    if (!first && (claim->second.empty() || claim->second != material.asset_path))
      conflicts.insert(material.live_link_id);
  }

  bool ambiguous(const Material &material) const {
    return material.live_link_id_conflicted || conflicts.count(material.live_link_id) != 0;
  }

  std::unordered_map<std::string, std::string> paths;
  std::unordered_set<std::string> conflicts;
};

std::string quote(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else o += c;
  }
  return o + "\"";
}

/* One quoted word at `at` (as quote() writes it); `at` moves past it. */
std::string unquote_word(std::string_view line, size_t &at) {
  std::string s;
  while (at < line.size() && line[at] == ' ') at++;
  if (at >= line.size() || line[at] != '"') return s;
  for (at++; at < line.size() && line[at] != '"'; at++) {
    if (line[at] == '\\' && at + 1 < line.size()) {
      at++;
      s += line[at] == 'n' ? '\n' : line[at];
    }
    else s += line[at];
  }
  if (at < line.size()) at++;
  return s;
}

void tokenize(std::string_view line, std::vector<std::string> &t) {
  t.clear();
  size_t i = 0, n = line.size();
  while (i < n) {
    while (i < n && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) i++;
    if (i >= n) break;
    if (line[i] == '"') {
      std::string s;
      i++;
      while (i < n && line[i] != '"') {
        if (line[i] == '\\' && i + 1 < n) {
          i++;
          s += line[i] == 'n' ? '\n' : line[i];
        }
        else s += line[i];
        i++;
      }
      i++;
      t.push_back(std::move(s));
    }
    else {
      size_t s = i;
      while (i < n && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') i++;
      t.push_back(std::string(line.substr(s, i - s)));
    }
  }
}

std::vector<std::string> tokenize(std::string_view line) {
  std::vector<std::string> t;
  tokenize(line, t);
  return t;
}

std::string key_of(const char *name) {
  std::string k = name;
  for (char &c : k)
    if (c == ' ' || c == '(' || c == ')' || c == '-') c = '_';
  return k;
}

}  // namespace

/* Float formatting is the hot path of saving. std::to_chars gives the
 * shortest string that round-trips exactly and is several times faster
 * than printf (see docs/PERFORMANCE.md); fall back where unsupported. */
void append_float(std::string &s, float v) {
  char buf[32];
#if defined(__cpp_lib_to_chars) || (defined(_MSC_VER) && _MSC_VER >= 1924)
  auto r = std::to_chars(buf, buf + sizeof(buf), v);
  s.append(buf, r.ptr);
#else
  /* Apple's libc++ has no __cpp_lib_to_chars: the fewest digits that read back as the same
   * float, as to_chars writes them (so 0.7 is "0.7" on every platform, not "0.699999988"). */
  int n = 0;
  for (int prec = 6; prec <= 9; prec++) {
    n = std::snprintf(buf, sizeof(buf), "%.*g", prec, v);
    if (std::strtof(buf, nullptr) == v || !(v == v)) break;
  }
  s.append(buf, (size_t)n);
#endif
}

namespace {

std::string fmt(float v) {
  std::string s;
  append_float(s, v);
  return s;
}

/* Minimal string builder replacing std::ostringstream (no locale, no virtual calls). */
struct Out {
  std::string s;
  Out &operator<<(const char *t) { s += t; return *this; }
  Out &operator<<(const std::string &t) { s += t; return *this; }
  Out &operator<<(char c) { s += c; return *this; }
  template<class I, std::enable_if_t<std::is_integral<I>::value && !std::is_same<I, char>::value, int> = 0>
  Out &operator<<(I v) {
    char b[24];
    auto r = std::to_chars(b, b + sizeof(b), v);
    s.append(b, r.ptr);
    return *this;
  }
  const std::string &str() const { return s; }
};
struct F {
  float v;
};
Out &operator<<(Out &o, F f) {
  append_float(o.s, f.v);
  return o;
}

/* Task 0210: a big array's lines written on every core in pieces, joined in order - the same text one thread writes (a
 * 500k-face mesh's positions, faces and UVs, 5.5 million numbers, were most of a 266 ms save). */
constexpr size_t kLinePiece = 32768;
template<class Line> void lines_parallel(Out &os, size_t n, const Line &line) {
  if (n < 2 * kLinePiece) {
    for (size_t i = 0; i < n; i++) line(os, i);
    return;
  }
  const size_t pieces = (n + kLinePiece - 1) / kLinePiece;
  std::vector<Out> part(pieces);
  JobSystem::global().parallel_for((int64_t)pieces, 1, [&](int64_t a, int64_t b) {
    for (int64_t k = a; k < b; k++)
      for (size_t i = (size_t)k * kLinePiece; i < std::min(n, (size_t)(k + 1) * kLinePiece); i++) line(part[(size_t)k], i);
  });
  size_t bytes = 0;
  for (const Out &o : part) bytes += o.s.size();
  os.s.reserve(os.s.size() + bytes);
  for (const Out &o : part) os.s += o.s;
}

/* Round 417 (ADR 0111): a big mesh's arrays as one binary chunk inside the text - "mesh <id> <name> <smooth> <nv> <nf> bin
 * <bytes>", the bytes, a newline, then the mesh's remaining text lines (angle, seamsharp) and "end". The chunk: a magic,
 * a version, a section count, then sections of [tag u32][count u64][a name: u32 length + bytes, for groups and shape
 * keys][count elements], the elements as the Mesh holds them (little-endian; every platform Blendity builds on is).
 * A section this reader doesn't know is skipped by its count taken as a byte size: a later writer that adds a section
 * under version 1 writes that section's count in bytes.
 * The 500k-face sphere's 76 MB of text (88 ms to format, 48 to write, 66 to read and 71 to parse) is 32 MB copied. */
namespace binmesh {
constexpr uint32_t kMagic = 0x68736D62u;  // "bmsh"
constexpr uint32_t kEnd = 0x626D7368u;    // "hsmb": closes the chunk, so a chunk cut short or shifted is refused
constexpr uint32_t kVersion = 1;
constexpr uint32_t tag(const char (&s)[5]) {
  return (uint32_t)(uint8_t)s[0] | ((uint32_t)(uint8_t)s[1] << 8) | ((uint32_t)(uint8_t)s[2] << 16) | ((uint32_t)(uint8_t)s[3] << 24);
}
constexpr uint32_t kPos = tag("pos "), kFaceOff = tag("foff"), kCorners = tag("corn"), kUv = tag("uv  "), kFaceMat = tag("fmat"),
                   kFaceSmooth = tag("fsmo"), kFaceGroup = tag("fgrp"), kMask = tag("mask"), kSeams = tag("seam"), kSharp = tag("shrp"),
                   kLoose = tag("wire"), kGroup = tag("vgrp"), kNormals = tag("cnrm"), kShape = tag("skey");
struct ShapeEntry {
  uint32_t index;
  float x, y, z;
};
static_assert(sizeof(ShapeEntry) == 16, "a shape key's entry is 16 bytes in the file");
static_assert(sizeof(Vec3) == 12 && sizeof(Vec2) == 8 && sizeof(float) == 4, "the chunk holds the Mesh's arrays as they are: a layout change needs a chunk version");
/* (The bytes go out in the platform's order; every platform Blendity builds for is little-endian, and a big-endian
 * port would swap on read: ADR 0111.) */
inline bool little_endian() {
  const uint32_t one = 1;
  unsigned char b;
  std::memcpy(&b, &one, 1);
  return b == 1;
}

struct Writer {
  std::string &s;
  uint32_t sections = 0;
  template<class T> void put(const T &v) { s.append(reinterpret_cast<const char *>(&v), sizeof(T)); }
  template<class T> void section(uint32_t t, const std::vector<T> &v, const std::string *name = nullptr) {
    put(t);
    put((uint64_t)v.size());
    if (name) {
      put((uint32_t)name->size());
      s.append(*name);
    }
    if (!v.empty()) s.append(reinterpret_cast<const char *>(v.data()), v.size() * sizeof(T));
    sections++;
  }
};

struct Reader {
  const char *p, *e;
  bool ok = true;
  template<class T> bool get(T &v) {
    if ((size_t)(e - p) < sizeof(T)) return ok = false;
    std::memcpy(&v, p, sizeof(T));
    p += sizeof(T);
    return true;
  }
  template<class T> bool array(std::vector<T> &out, uint64_t n) {
    if (n > (uint64_t)(e - p) / sizeof(T)) return ok = false;
    out.resize((size_t)n);
    if (n) std::memcpy(out.data(), p, (size_t)n * sizeof(T));
    p += (size_t)n * sizeof(T);
    return true;
  }
  bool name(std::string &out) {
    uint32_t len = 0;
    if (!get(len) || (size_t)(e - p) < len) return ok = false;
    out.assign(p, len);
    p += len;
    return true;
  }
  bool skip(uint64_t n, size_t elem) {
    if (n > (uint64_t)(e - p) / elem) return ok = false;
    p += (size_t)n * elem;
    return true;
  }
};
}  // namespace binmesh

}  // namespace

static bool g_text_meshes_for_test = false;
void set_scene_text_meshes_for_test(bool text) { g_text_meshes_for_test = text; }
bool mesh_saved_binary(const Mesh &m) { return !g_text_meshes_for_test && m.vert_count() + m.corner_count() >= kBinaryMeshFrom; }

/* Colour attributes (ADR 0152, task 0525), as text lines after the mesh's chunk or its other lines: `ca "<name>" p|c`
 * then r g b a per element, and `cactive <active> <render>`. A layer that doesn't fit its domain isn't written. */
template <class O> static void write_colors(O &os, const Mesh &m) {
  int written = 0, active = -1, render = -1;  // (the choices as indices among the layers written)
  for (size_t i = 0; i < m.color_attributes.size(); i++) {
    const ColorAttribute &c = m.color_attributes[i];
    if (!m.color_fits(c)) continue;
    if ((int)i == m.active_color) active = written;
    if ((int)i == m.render_color) render = written;
    os << "ca " << quote(c.name) << (c.domain == ColorAttribute::Domain::Point ? " p" : " c");
    for (const Vec4 &v : c.rgba) os << ' ' << F{v.x} << ' ' << F{v.y} << ' ' << F{v.z} << ' ' << F{v.w};
    os << '\n';
    written++;
  }
  if (written) os << "cactive " << active << ' ' << render << '\n';
}

static void write_mesh_binary(Out &os, size_t id, const Mesh &m) {
  using namespace binmesh;
  /* The sections to write, their byte count first (the header line carries it), then the bytes straight into the text
   * (review 417: no 32 MB copy). */
  const bool groups_on = std::any_of(m.face_group.begin(), m.face_group.end(), [](int32_t g) { return g != 0; });
  const bool mask_on = m.mask_fits() && std::any_of(m.sculpt_mask.begin(), m.sculpt_mask.end(), [](float v) { return v != 0.0f; });
  std::vector<std::vector<ShapeEntry>> shapes;
  for (const ShapeKey &k : m.shape_keys) {
    if (k.delta.size() != m.vert_count()) continue;
    std::vector<ShapeEntry> moved;
    for (size_t i = 0; i < k.delta.size(); i++)
      if (k.delta[i].x != 0.0f || k.delta[i].y != 0.0f || k.delta[i].z != 0.0f) moved.push_back({(uint32_t)i, k.delta[i].x, k.delta[i].y, k.delta[i].z});
    shapes.push_back(std::move(moved));
  }
  auto section_bytes = [](size_t elements, size_t elem_size, size_t name_len = 0, bool named = false) { return 12 + (named ? 4 + name_len : 0) + elements * elem_size; };
  size_t bytes = 12 + 4;  // the magic, the version, the count; the end mark
  bytes += section_bytes(m.positions.size(), 12) + section_bytes(m.face_offsets.size(), 4) + section_bytes(m.corner_verts.size(), 4);
  if (m.has_uvs()) bytes += section_bytes(m.uvs.size(), 8);
  if (!m.face_material.empty()) bytes += section_bytes(m.face_material.size(), 4);
  if (!m.face_smooth.empty()) bytes += section_bytes(m.face_smooth.size(), 1);
  if (groups_on) bytes += section_bytes(m.face_group.size(), 4);
  if (mask_on) bytes += section_bytes(m.sculpt_mask.size(), 4);
  if (!m.seams.empty()) bytes += section_bytes(m.seams.size(), 8);
  if (!m.sharp_edges.empty()) bytes += section_bytes(m.sharp_edges.size(), 8);
  if (!m.loose_edges.empty()) bytes += section_bytes(m.loose_edges.size(), 8);
  for (const VertexGroup &vg : m.vertex_groups)
    if (vg.weights.size() == m.vert_count()) bytes += section_bytes(vg.weights.size(), 4, vg.name.size(), true);
  if (m.custom_normals_fit()) bytes += section_bytes(m.custom_normals.size(), 12);
  for (size_t s = 0, k = 0; k < m.shape_keys.size(); k++) {
    if (m.shape_keys[k].delta.size() != m.vert_count()) continue;
    bytes += section_bytes(shapes[s].size(), sizeof(ShapeEntry), m.shape_keys[k].name.size(), true);
    s++;
  }
  os << "mesh " << id << " " << quote(m.name) << " " << (m.smooth ? 1 : 0) << " " << m.vert_count() << " " << m.face_count() << " bin " << bytes
     << "\n";
  const size_t start = os.s.size();
  os.s.reserve(start + bytes + 1);
  Writer w{os.s};
  w.put(kMagic);
  w.put(kVersion);
  const size_t count_at = os.s.size();
  w.put((uint32_t)0);
  w.section(kPos, m.positions);
  w.section(kFaceOff, m.face_offsets);
  w.section(kCorners, m.corner_verts);
  if (m.has_uvs()) w.section(kUv, m.uvs);
  if (!m.face_material.empty()) w.section(kFaceMat, m.face_material);
  if (!m.face_smooth.empty()) w.section(kFaceSmooth, m.face_smooth);
  if (groups_on) w.section(kFaceGroup, m.face_group);
  if (mask_on) w.section(kMask, m.sculpt_mask);
  if (!m.seams.empty()) w.section(kSeams, m.seams);
  if (!m.sharp_edges.empty()) w.section(kSharp, m.sharp_edges);
  if (!m.loose_edges.empty()) w.section(kLoose, m.loose_edges);
  for (const VertexGroup &vg : m.vertex_groups)
    if (vg.weights.size() == m.vert_count()) w.section(kGroup, vg.weights, &vg.name);
  if (m.custom_normals_fit()) w.section(kNormals, m.custom_normals);
  for (size_t s = 0, k = 0; k < m.shape_keys.size(); k++) {
    if (m.shape_keys[k].delta.size() != m.vert_count()) continue;
    w.section(kShape, shapes[s], &m.shape_keys[k].name);
    s++;
  }
  w.put(kEnd);
  std::memcpy(&os.s[count_at], &w.sections, sizeof(uint32_t));
  if (os.s.size() - start != bytes) Log::error("Scene: a mesh chunk's size was counted wrong (%zu written, %zu announced)", os.s.size() - start, bytes);
  if (!little_endian()) Log::warn("Scene: this build writes mesh chunks in big-endian order; another platform won't read them (ADR 0111)");
  os.s += '\n';
  if (m.smooth_angle < 180.0f) os << "angle " << F{m.smooth_angle} << '\n';
  if (m.seams_sharp) os << "seamsharp 1\n";
  write_colors(os, m);  // (task 0525)
  os << "end\n";
}

/* The chunk read into the mesh: every section checked as the text lines are (indices in range, sizes as the counts, the
 * mask and weights clamped, nothing non-finite kept); an unknown section is skipped by its count (a newer file). */
static bool read_mesh_binary(const char *p, size_t bytes, size_t nv, size_t nf, Mesh &m, std::string &error) {
  using namespace binmesh;
  Reader r{p, p + bytes};
  uint32_t magic = 0, version = 0, sections = 0;
  if (!r.get(magic) || !r.get(version) || !r.get(sections) || magic != kMagic || version != kVersion) {
    error = "the mesh's binary chunk has the wrong magic or version";
    return false;
  }
  std::vector<std::string> names;  // (for the "which section" of an error)
  for (uint32_t s = 0; s < sections && r.ok; s++) {
    uint32_t t = 0;
    uint64_t n = 0;
    if (!r.get(t) || !r.get(n)) break;
    std::string name;
    switch (t) {
      case kPos: r.array(m.positions, n); break;
      case kFaceOff: r.array(m.face_offsets, n); break;
      case kCorners: r.array(m.corner_verts, n); break;
      case kUv: r.array(m.uvs, n); break;
      case kFaceMat: r.array(m.face_material, n); break;
      case kFaceSmooth: r.array(m.face_smooth, n); break;
      case kFaceGroup: r.array(m.face_group, n); break;
      case kMask: r.array(m.sculpt_mask, n); break;
      case kSeams: r.array(m.seams, n); break;
      case kSharp: r.array(m.sharp_edges, n); break;
      case kLoose: r.array(m.loose_edges, n); break;
      case kNormals: r.array(m.custom_normals, n); break;
      case kGroup: {
        VertexGroup vg;
        if (m.positions.size() != nv) {  // (the positions come first; a chunk claiming a huge nv doesn't get nv floats a group)
          r.ok = false;
          break;
        }
        if (!r.name(vg.name) || !r.array(vg.weights, n)) break;
        for (float &w : vg.weights) w = finite_bits(w) ? std::max(0.0f, std::min(w, 1.0f)) : 0.0f;
        if (!vg.name.empty() && vg.weights.size() == nv && m.find_group(vg.name) < 0) m.vertex_groups.push_back(std::move(vg));
        break;
      }
      case kShape: {
        ShapeKey k;
        std::vector<ShapeEntry> moved;
        if (m.positions.size() != nv) {
          r.ok = false;
          break;
        }
        if (!r.name(k.name) || !r.array(moved, n)) break;
        k.delta.assign(nv, Vec3(0.0f));
        for (const ShapeEntry &e : moved)
          if (e.index < nv && finite_bits(e.x) && finite_bits(e.y) && finite_bits(e.z)) k.delta[e.index] = Vec3(e.x, e.y, e.z);
        if (!k.name.empty() && m.find_shape(k.name) < 0) m.shape_keys.push_back(std::move(k));
        break;
      }
      default: r.skip(n, 1); break;  // (an unknown section: its count is its byte size)
    }
  }
  uint32_t end = 0;
  if (!r.ok || !r.get(end) || end != kEnd) {
    error = "the mesh's binary chunk ends early";
    return false;
  }
  if (m.positions.size() != nv || m.face_offsets.size() != nf + 1 || m.face_offsets.empty() || m.face_offsets[0] != 0 ||
      m.face_offsets.back() != m.corner_verts.size()) {
    error = "the mesh's binary chunk doesn't match its counts";
    return false;
  }
  /* The corners' vertices and the faces' offsets, checked on every core. */
  std::atomic<bool> bad{false};
  JobSystem::global().parallel_for((int64_t)m.corner_verts.size(), 65536, [&](int64_t a, int64_t b) {
    for (int64_t i = a; i < b && !bad.load(std::memory_order_relaxed); i++)
      if (m.corner_verts[(size_t)i] >= nv) bad = true;
  });
  if (bad) {
    error = "vertex index out of range";
    return false;
  }
  JobSystem::global().parallel_for((int64_t)nf, 65536, [&](int64_t a, int64_t b) {
    for (int64_t f = a; f < b && !bad.load(std::memory_order_relaxed); f++)
      if (m.face_offsets[(size_t)f + 1] < m.face_offsets[(size_t)f]) bad = true;
  });
  if (bad) {
    error = "a face's offsets run backwards";
    return false;
  }
  if (!m.uvs.empty() && m.uvs.size() != m.corner_verts.size()) m.uvs.clear();
  if (!m.face_material.empty()) {
    m.face_material.resize(nf, 0);
    for (int32_t &mi : m.face_material) mi = std::max(0, mi);  // (as the text form: a slot below 0 is 0)
  }
  if (!m.face_smooth.empty()) {
    m.face_smooth.resize(nf, m.smooth ? 1 : 0);
    for (uint8_t &s : m.face_smooth) s = s ? 1 : 0;
  }
  if (!m.face_group.empty()) {
    m.face_group.resize(nf, 0);
    for (int32_t &g : m.face_group) g = std::max(-Mesh::kMaxGroup, std::min(g, Mesh::kMaxGroup));
  }
  if (!m.sculpt_mask.empty()) {
    m.sculpt_mask.resize(nv, 0.0f);
    for (float &v : m.sculpt_mask) v = std::isfinite(v) ? std::max(0.0f, std::min(1.0f, v)) : 0.0f;
  }
  auto in_range = [nv](uint64_t k) { return (k >> 32) < nv && (k & 0xFFFFFFFF) < nv; };
  for (std::vector<uint64_t> *edges : {&m.seams, &m.sharp_edges, &m.loose_edges})
    edges->erase(std::remove_if(edges->begin(), edges->end(), [&](uint64_t k) { return !in_range(k) || (edges == &m.loose_edges && (k >> 32) == (k & 0xFFFFFFFF)); }),
                 edges->end());
  if (m.custom_normals.size() != nv) m.custom_normals.clear();
  return true;
}

/* Round 530 (ADR 0147): a point cloud as a datablock beside the meshes - "pointcloud <id> <name> <type> <sh_degree>
 * <count> bin <bytes>", the bytes, a newline. Always binary (a cloud is big or a test's; its text would be numbers no one
 * reads). The chunk is the mesh chunk's layout under its own magic: sections of [tag u32][count u64][elements], an
 * unknown one skipped by its count taken as bytes, then the end mark. */
namespace binpc {
using binmesh::tag;
constexpr uint32_t kMagic = 0x6C637062u;  // "bpcl"
constexpr uint32_t kEnd = 0x6270636Cu;    // "lcpb"
constexpr uint32_t kVersion = 1;
constexpr uint32_t kPos = tag("pos "), kColor = tag("colr"), kOpacity = tag("opac"), kScale = tag("scal"), kRot = tag("rotq"), kSh = tag("shrs");
static_assert(sizeof(Quat) == 16, "a splat's rotation is four floats in the file");
}  // namespace binpc

static void write_pointcloud_binary(Out &os, size_t id, const PointCloud &pc) {
  using namespace binpc;
  const bool splats = pc.is_splats();
  auto section_bytes = [](size_t elements, size_t elem_size) { return 12 + elements * elem_size; };
  size_t bytes = 12 + 4;
  bytes += section_bytes(pc.position.size(), 12) + section_bytes(pc.color.size(), 12);
  if (splats) bytes += section_bytes(pc.opacity.size(), 4) + section_bytes(pc.scale.size(), 12) + section_bytes(pc.rotation.size(), 16) + section_bytes(pc.sh_rest.size(), 12);
  os << "pointcloud " << id << " " << quote(pc.name) << " " << (int)pc.type << " " << pc.sh_degree << " " << pc.count() << " bin " << bytes << "\n";
  const size_t start = os.s.size();
  os.s.reserve(start + bytes + 1);
  binmesh::Writer w{os.s};
  w.put(kMagic);
  w.put(kVersion);
  const size_t count_at = os.s.size();
  w.put((uint32_t)0);
  w.section(kPos, pc.position);
  w.section(kColor, pc.color);
  if (splats) {
    w.section(kOpacity, pc.opacity);
    w.section(kScale, pc.scale);
    w.section(kRot, pc.rotation);
    w.section(kSh, pc.sh_rest);
  }
  w.put(kEnd);
  std::memcpy(&os.s[count_at], &w.sections, sizeof(uint32_t));
  if (os.s.size() - start != bytes) Log::error("Scene: a point cloud chunk's size was counted wrong (%zu written, %zu announced)", os.s.size() - start, bytes);
  if (!binmesh::little_endian()) Log::warn("Scene: this build writes point cloud chunks in big-endian order; another platform won't read them (ADR 0111)");
  os.s += '\n';
}

/* The chunk read into `pc` (its type, degree and count from the header line), then pointcloud_validate: a short array,
 * a count that doesn't match or an unknown type refuses the file; a NaN centre drops its point. */
static bool read_pointcloud_binary(const char *p, size_t bytes, size_t n, PointCloud &pc, std::string &error) {
  using namespace binpc;
  binmesh::Reader r{p, p + bytes};
  uint32_t magic = 0, version = 0, sections = 0;
  if (!r.get(magic) || !r.get(version) || !r.get(sections) || magic != kMagic || version != kVersion) {
    error = "the point cloud's binary chunk has the wrong magic or version";
    return false;
  }
  for (uint32_t s = 0; s < sections && r.ok; s++) {
    uint32_t t = 0;
    uint64_t c = 0;
    if (!r.get(t) || !r.get(c)) break;
    switch (t) {
      case kPos: r.array(pc.position, c); break;
      case kColor: r.array(pc.color, c); break;
      case kOpacity: r.array(pc.opacity, c); break;
      case kScale: r.array(pc.scale, c); break;
      case kRot: r.array(pc.rotation, c); break;
      case kSh: r.array(pc.sh_rest, c); break;
      default: r.skip(c, 1); break;
    }
  }
  uint32_t end = 0;
  if (!r.ok || !r.get(end) || end != kEnd) {
    error = "the point cloud's binary chunk ends early";
    return false;
  }
  if (pc.position.size() != n) {
    error = "the point cloud's binary chunk doesn't match its count";
    return false;
  }
  std::string why;
  if (pointcloud_validate(pc, &why) < 0) {
    error = "the point cloud's arrays don't fit: " + why;
    return false;
  }
  return true;
}

/* The mesh header line's "bin <bytes>" when it has one. */
static bool binary_chunk_size(std::string_view line, uint64_t &bytes) {
  if (line.size() < 12 || (line.compare(0, 5, "mesh ") != 0 && line.compare(0, 11, "pointcloud ") != 0)) return false;  // (round 530: a cloud's line has the same layout)
  const std::vector<std::string> t = tokenize(line);
  if (t.size() < 8 || t[6] != "bin") return false;
  bytes = std::strtoull(t[7].c_str(), nullptr, 10);
  return true;
}

std::vector<std::pair<size_t, size_t>> scene_binary_spans(const std::string &text) {
  std::vector<std::pair<size_t, size_t>> spans;
  const char *p = text.data(), *end = p + text.size();
  while (p < end) {
    const char *nl = (const char *)std::memchr(p, '\n', (size_t)(end - p));
    const char *le = nl ? nl : end;
    std::string_view line(p, (size_t)(le - p));
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    p = nl ? nl + 1 : end;
    uint64_t bytes = 0;
    if (!binary_chunk_size(line, bytes) || bytes > (uint64_t)(end - p)) continue;
    spans.push_back({(size_t)(p - text.data()), (size_t)(p - text.data()) + (size_t)bytes});
    p += (size_t)bytes;
  }
  return spans;
}

namespace {

struct WriteReflector : Reflector {
  bool all_fields() const override { return true; }
  bool serializing() const override { return true; }
  Out &os;
  const std::unordered_map<const Mesh *, int> &mesh_ids;
  const std::unordered_map<const Material *, int> *mat_ids = nullptr;
  const std::unordered_map<const PointCloud *, int> *cloud_ids = nullptr;  // (round 530)
  WriteReflector(Out &o, const std::unordered_map<const Mesh *, int> &m,
                 const std::unordered_map<const Material *, int> *mats = nullptr)
      : os(o), mesh_ids(m), mat_ids(mats) {}
  void line(const char *name, const std::string &v) { os << "  " << key_of(name) << " " << v << "\n"; }
  void field(const char *n, float &v, float, float, float) override { line(n, fmt(v)); }
  void field(const char *n, int &v, int, int) override { line(n, std::to_string(v)); }
  void field(const char *n, bool &v) override { line(n, v ? "1" : "0"); }
  void field(const char *n, Vec3 &v) override { line(n, fmt(v.x) + " " + fmt(v.y) + " " + fmt(v.z)); }
  void color(const char *n, Vec3 &v) override { field(n, v); }
  void enumeration(const char *n, int &v, const char *const *, int) override { line(n, std::to_string(v)); }
  void text(const char *n, std::string &v) override { line(n, quote(v)); }
  void mesh(const char *n, MeshPtr &m) override {
    auto it = mesh_ids.find(m.get());
    line(n, std::to_string(it == mesh_ids.end() ? -1 : it->second));
  }
  void point_cloud(const char *n, PointCloudPtr &pc) override {
    int id = -1;
    if (pc && cloud_ids) {
      auto it = cloud_ids->find(pc.get());
      if (it != cloud_ids->end()) id = it->second;
    }
    line(n, std::to_string(id));
  }
  void texture(const char *n, TextureRef &t) override { line(n, quote(t.path) + (t.non_color ? " 1" : " 0")); }
  void material_list(const char *n, std::vector<MaterialPtr> &mats) override {
    std::string v = std::to_string(mats.size());
    for (auto &m : mats) {
      int id = -1;
      if (m && mat_ids) {
        auto it = mat_ids->find(m.get());
        if (it != mat_ids->end()) id = it->second;
      }
      v += " " + std::to_string(id);
    }
    line(n, v);
  }
  void weight_list(const char *n, std::vector<std::pair<std::string, float>> &list) override {
    std::string v = std::to_string(list.size());
    for (auto &[name, w] : list) v += " " + quote(name) + " " + fmt(w);
    line(n, v);
  }
};

struct ReadReflector : Reflector {
  bool all_fields() const override { return true; }
  bool serializing() const override { return true; }
  std::map<std::string, std::vector<std::string>> values;
  const std::unordered_map<int, MeshPtr> &meshes;
  const std::unordered_map<int, MaterialPtr> *materials = nullptr;
  const std::unordered_map<int, PointCloudPtr> *clouds = nullptr;  // (round 530)
  bool matched_field = false;
  explicit ReadReflector(const std::unordered_map<int, MeshPtr> &m, const std::unordered_map<int, MaterialPtr> *mats = nullptr)
      : meshes(m), materials(mats) {}
  const std::vector<std::string> *get(const char *n, size_t count) {
    auto it = values.find(key_of(n));
    if (it == values.end() || it->second.size() < count) return nullptr;  // missing: keep default
    matched_field = true;
    return &it->second;
  }
  void field(const char *n, float &v, float, float, float) override {
    if (auto *t = get(n, 1)) v = std::strtof((*t)[0].c_str(), nullptr);
  }
  void field(const char *n, int &v, int, int) override {
    if (auto *t = get(n, 1)) v = std::atoi((*t)[0].c_str());
  }
  void field(const char *n, bool &v) override {
    if (auto *t = get(n, 1)) v = (*t)[0] != "0";
  }
  void field(const char *n, Vec3 &v) override {
    if (auto *t = get(n, 3)) v = {std::strtof((*t)[0].c_str(), nullptr), std::strtof((*t)[1].c_str(), nullptr), std::strtof((*t)[2].c_str(), nullptr)};
  }
  void color(const char *n, Vec3 &v) override { field(n, v); }
  void enumeration(const char *n, int &v, const char *const *, int count) override {
    if (auto *t = get(n, 1)) v = std::max(0, std::min(count - 1, std::atoi((*t)[0].c_str())));
  }
  void text(const char *n, std::string &v) override {
    if (auto *t = get(n, 1)) v = (*t)[0];
  }
  void mesh(const char *n, MeshPtr &m) override {
    if (auto *t = get(n, 1)) {
      auto it = meshes.find(std::atoi((*t)[0].c_str()));
      if (it != meshes.end()) m = it->second;
    }
  }
  void point_cloud(const char *n, PointCloudPtr &pc) override {
    auto *t = get(n, 1);
    if (!t || !clouds) return;
    auto it = clouds->find(std::atoi((*t)[0].c_str()));
    if (it != clouds->end()) pc = it->second;
  }
  void texture(const char *n, TextureRef &tr) override {
    if (auto *t = get(n, 1)) {
      tr.path = (*t)[0];
      tr.non_color = t->size() > 1 && (*t)[1] != "0";
    }
  }
  void material_list(const char *n, std::vector<MaterialPtr> &mats) override {
    auto *t = get(n, 1);
    if (!t || !materials) return;
    size_t count = std::strtoull((*t)[0].c_str(), nullptr, 10);
    mats.clear();
    for (size_t i = 0; i < count && i + 1 < t->size(); i++) {
      auto it = materials->find(std::atoi((*t)[i + 1].c_str()));
      mats.push_back(it == materials->end() ? nullptr : it->second);
    }
  }
  void weight_list(const char *n, std::vector<std::pair<std::string, float>> &list) override {
    auto *t = get(n, 1);
    if (!t) return;
    const size_t count = std::strtoull((*t)[0].c_str(), nullptr, 10);
    list.clear();
    for (size_t i = 0; i < count && 2 * i + 2 < t->size(); i++) {
      const float w = std::strtof((*t)[2 * i + 2].c_str(), nullptr);
      if (std::isfinite(w) && !(*t)[2 * i + 1].empty()) list.push_back({(*t)[2 * i + 1], w});
    }
  }
};

}  // namespace

/* A sketch's lines (task 0223), shared by the scene file and a paper's (round 324): its layers, the perspective guide,
 * and each stroke's corrected points then the pen's own. */
static void write_sketch_lines(Out &os, const Sketch &sk) {
  for (const SketchLayer &l : sk.layers) {
    os << "sketch_layer " << fmt(l.opacity) << " " << (l.visible ? 1 : 0) << " " << l.correct << " " << (l.name.empty() ? "Layer" : l.name) << "\n";  // (the name last: it may hold spaces)
    if (l.has_view)
      os << "sketch_layer_view " << fmt(l.view_yaw) << " " << fmt(l.view_pitch) << " " << fmt(l.view_fov) << " " << fmt(l.view_pivot.x) << " " << fmt(l.view_pivot.y) << " "
         << fmt(l.view_pivot.z) << " " << fmt(l.view_dist) << "\n";
    if (l.locked || l.blend != 0 || l.group >= 0 || l.is_group)  // (task 0234; an older build skips the line)
      os << "sketch_layer_ext " << (l.locked ? 1 : 0) << " " << l.blend << " " << l.group << " " << (l.is_group ? 1 : 0) << "\n";
    if (l.clip) os << "sketch_layer_clip 1\n";  // (round 388)
    if (l.mask.on) os << "sketch_layer_mask " << (l.mask.invert ? 1 : 0) << " " << (l.mask.enabled ? 1 : 0) << "\n";
    for (const std::vector<Vec2> &shape : l.mask.on ? l.mask.shapes : std::vector<std::vector<Vec2>>()) {
      os << "sketch_layer_mask_shape " << shape.size();
      for (Vec2 p : shape) os << " " << fmt(p.x) << " " << fmt(p.y);
      os << "\n";
    }
  }
  for (const SketchArtboard &a : sk.artboards)  // (round 390)
    os << "sketch_artboard " << fmt(a.lo.x) << " " << fmt(a.lo.y) << " " << fmt(a.hi.x) << " " << fmt(a.hi.y) << " " << (a.name.empty() ? "Artboard" : a.name) << "\n";
  os << "sketch_active " << sk.active_layer << " " << sk.active_canvas << " " << (sk.follow_camera ? 1 : 0) << "\n";
  if (sk.perspective > 0) {
    os << "sketch_perspective " << sk.perspective;
    for (int i = 0; i < 3; i++) os << " " << fmt(sk.vp[i].x) << " " << fmt(sk.vp[i].y);
    os << " " << (sk.follow_camera ? 1 : 0) << "\n";
  }
  for (const SketchCanvas &c : sk.canvases)
    os << "sketch_canvas " << c.id << " " << c.kind << " " << fmt(c.origin.x) << " " << fmt(c.origin.y) << " " << fmt(c.origin.z) << " " << fmt(c.u.x) << " "
       << fmt(c.u.y) << " " << fmt(c.u.z) << " " << fmt(c.v.x) << " " << fmt(c.v.y) << " " << fmt(c.v.z) << " " << (c.name.empty() ? "Canvas" : c.name) << "\n";
  for (const SketchCanvas &c : sk.canvases)
    if (c.object) os << "sketch_canvas_face " << c.id << " " << c.object << " " << c.face << "\n";  // (task 0226: a face canvas's face)
  for (const SketchStroke &st : sk.strokes) {
    os << "sketch_stroke " << st.layer << " " << st.canvas << " " << (int)st.kind << " " << st.color << " " << fmt(st.width) << " " << (st.closed ? 1 : 0) << " "
       << fmt(st.center.x) << " " << fmt(st.center.y) << " " << fmt(st.rx) << " " << fmt(st.ry) << " " << fmt(st.angle) << " " << fmt(st.start)
       << " " << fmt(st.sweep) << " " << st.pts.size();
    for (const SketchPoint &p : st.pts) os << " " << fmt(p.x) << " " << fmt(p.y) << " " << fmt(p.w);
    os << " " << st.raw.size();
    for (const SketchPoint &p : st.raw) os << " " << fmt(p.x) << " " << fmt(p.y) << " " << fmt(p.w);
    os << " " << st.brush << " " << fmt(st.opacity) << " " << fmt(st.soft) << " " << st.pressure_to << " " << fmt(st.min_size);  // (task 0297)
    if (st.fill) os << " fill " << st.fill;  // (round 390)
    if (st.bez.size() >= 6 && st.bez.size() % 3 == 0) {
      os << " bez " << st.bez.size() / 3;
      for (Vec2 p : st.bez) os << " " << fmt(p.x) << " " << fmt(p.y);
    }
    if (st.filled) os << " filled";  // (round 388, last: an older build reads only the line's last word)
    os << "\n";
  }
}

std::string save_scene_text(const Scene &scene, bool with_live_link_ids) {
  Out os;
  os.s.reserve(1 << 16);
  os << "blendity_scene 1\n";
  os << "scene " << quote(scene.name) << "\n";
  if (with_live_link_ids && scene.next_id() > 1 && !scene.find(scene.next_id() - 1))
    os << "owner_floor126 " << std::min(scene.next_id(), kMaxLiveLinkOwnerFloor) << "\n";
  const auto volumes = vg124::save_volumes(scene);
  if (volumes == "invalid") return {};
  if (!volumes.empty()) os << "volume_groups " << volumes << "\n";
  {
    /* World and render settings, written with the same reflection as components. */
    std::unordered_map<const Mesh *, int> none;
    WriteReflector wr(os, none);
    os << "world\n";
    const_cast<Scene &>(scene).environment.reflect(wr);
    os << "end\nrender\n";
    const_cast<Scene &>(scene).render.reflect(wr);
    os << "end\nlighting\n";
    const_cast<Scene &>(scene).lighting.reflect(wr);
    os << "end\n";
    if (!scene.unity.file.empty()) {  // (round 401: the Unity scene it came from)
      os << "unity\n";
      const_cast<Scene &>(scene).unity.reflect(wr);
      os << "end\n";
    }
  }
  const auto &e = scene.environment;
  os << "environment " << fmt(e.sky.x) << " " << fmt(e.sky.y) << " " << fmt(e.sky.z) << " " << fmt(e.equator.x) << " "
     << fmt(e.equator.y) << " " << fmt(e.equator.z) << " " << fmt(e.ground.x) << " " << fmt(e.ground.y) << " "
     << fmt(e.ground.z) << "\n";
  for (const auto &record : scene.reference_records) os << "engine_reference " << quote(record) << "\n";
  if (scene.active_camera) os << "active_camera " << scene.active_camera << "\n";
  if (!scene.sequence.empty()) os << "sequence \"" << scene.sequence << "\"\n";  // (task 0070; quoted, as paths are: a rename finds it)
  for (const GuideLine &gl : scene.guides)
    os << "guide " << fmt(gl.p.x) << " " << fmt(gl.p.y) << " " << fmt(gl.p.z) << " " << fmt(gl.d.x) << " " << fmt(gl.d.y) << " " << fmt(gl.d.z)
       << "\n";
  /* The sketch (task 0223): its layers, the perspective guide, and each stroke's corrected points then the pen's own. */
  // A blank page or a camera on the default layer still carries saved authoring data.
  const Sketch &art = scene.sketch;
  if (!art.empty() || !art.artboards.empty() || (!art.layers.empty() && art.layers.front().has_view))
    write_sketch_lines(os, art);
  /* Meshes first (shared between objects, like Blender's ID datablocks). */
  std::unordered_map<const Mesh *, int> mesh_ids;
  std::vector<const Mesh *> order;
  std::unordered_map<const Material *, int> mat_ids;
  std::vector<MaterialPtr> mat_order;
  std::unordered_map<const PointCloud *, int> cloud_ids;  // (round 530: shared between objects, as meshes)
  std::vector<const PointCloud *> cloud_order;
  scene.for_each_ordered([&](GameObject &g, int) {
    for (auto &c : g.components) {
      struct Collect : Reflector {
        bool all_fields() const override { return true; }
        std::vector<MeshPtr> found;
        void field(const char *, float &, float, float, float) override {}
        void field(const char *, int &, int, int) override {}
        void field(const char *, bool &) override {}
        void field(const char *, Vec3 &) override {}
        void color(const char *, Vec3 &) override {}
        void enumeration(const char *, int &, const char *const *, int) override {}
        void text(const char *, std::string &) override {}
        void mesh(const char *, MeshPtr &m) override { if (m) found.push_back(m); }
        void point_cloud(const char *, PointCloudPtr &pc) override { if (pc) found_clouds.push_back(pc); }
        std::vector<PointCloudPtr> found_clouds;
        void material_list(const char *, std::vector<MaterialPtr> &mats) override {
          for (auto &m : mats)
            if (m) found_mats.push_back(m);
        }
        std::vector<MaterialPtr> found_mats;
      } col;
      c->reflect(col);
      for (auto &m : col.found)
        if (!mesh_ids.count(m.get())) {
          mesh_ids[m.get()] = (int)order.size();
          order.push_back(m.get());
        }
      for (auto &m : col.found_mats)
        if (!mat_ids.count(m.get())) {
          mat_ids[m.get()] = (int)mat_order.size();
          mat_order.push_back(m);
        }
      for (auto &pc : col.found_clouds)
        if (!cloud_ids.count(pc.get())) {
          cloud_ids[pc.get()] = (int)cloud_order.size();
          cloud_order.push_back(pc.get());
        }
    }
  });
  MaterialClaims material_claims;
  if (with_live_link_ids)
    for (const auto &material : mat_order) material_claims.add(*material);
  for (size_t i = 0; i < mat_order.size(); i++) {
    os << "material " << i;
    if (!mat_order[i]->asset_path.empty()) os << " " << quote(mat_order[i]->asset_path);  // a Material asset (values kept as a fallback)
    os << "\n";
    WriteReflector wr(os, mesh_ids, &mat_ids);
    if (with_live_link_ids && !mat_order[i]->live_link_id.empty() && !material_claims.ambiguous(*mat_order[i]))
      os << "live_link_id126 " << mat_order[i]->live_link_id << "\n";
    mat_order[i]->reflect(wr);
    os << "end\n";
  }
  for (size_t i = 0; i < order.size(); i++) {
    const Mesh &m = *order[i];
    if (mesh_saved_binary(m)) {  // (round 417, ADR 0111)
      write_mesh_binary(os, i, m);
      continue;
    }
    os << "mesh " << i << " " << quote(m.name) << " " << (m.smooth ? 1 : 0) << " " << m.vert_count() << " "
       << m.face_count() << "\n";
    os.s.reserve(os.s.size() + m.vert_count() * 32 + m.corner_count() * 8);
    lines_parallel(os, m.positions.size(), [&](Out &o, size_t i) {
      const Vec3 &p = m.positions[i];
      o << "v " << F{p.x} << ' ' << F{p.y} << ' ' << F{p.z} << '\n';
    });
    lines_parallel(os, m.face_count(), [&](Out &o, size_t f) {
      o << "f " << m.face_size(f);
      for (uint32_t k = 0; k < m.face_size(f); k++) o << " " << m.face_verts(f)[k];
      o << "\n";
    });
    /* Attributes: corner UVs ("t"), face material slots ("g"), seams ("s"). */
    if (m.smooth_angle < 180.0f) os << "angle " << F{m.smooth_angle} << '\n';
    if (m.has_uvs()) lines_parallel(os, m.uvs.size(), [&](Out &o, size_t i) { o << "t " << F{m.uvs[i].x} << ' ' << F{m.uvs[i].y} << '\n'; });
    if (!m.face_material.empty())
      for (int32_t mi : m.face_material) os << "g " << mi << '\n';
    for (uint64_t k : m.seams) os << "s " << (uint32_t)(k >> 32) << ' ' << (uint32_t)(k & 0xFFFFFFFF) << '\n';
    /* Per-face smooth shading ("fs"), sharp edges ("e"), seams as hard edges. */
    if (!m.face_smooth.empty())
      for (uint8_t s : m.face_smooth) os << "fs " << (s ? 1 : 0) << '\n';
    /* Task 0238: polygroups ("pg", a negative one hidden) and the sculpt mask ("mk", only when some vertex is masked). */
    if (std::any_of(m.face_group.begin(), m.face_group.end(), [](int32_t g) { return g != 0; }))
      for (int32_t pg : m.face_group) os << "pg " << pg << '\n';
    if (m.mask_fits() && std::any_of(m.sculpt_mask.begin(), m.sculpt_mask.end(), [](float v) { return v != 0.0f; }))
      for (float v : m.sculpt_mask) os << "mk " << F{v} << '\n';
    for (uint64_t k : m.sharp_edges) os << "e " << (uint32_t)(k >> 32) << ' ' << (uint32_t)(k & 0xFFFFFFFF) << '\n';
    if (m.seams_sharp) os << "seamsharp 1\n";
    for (uint64_t k : m.loose_edges) os << "w " << (uint32_t)(k >> 32) << ' ' << (uint32_t)(k & 0xFFFFFFFF) << '\n';  // wire edges
    /* Vertex groups (ADR 0024): a name, then one weight per vertex. */
    for (const VertexGroup &vg : m.vertex_groups) {
      if (vg.weights.size() != m.vert_count()) continue;
      os << "vg " << quote(vg.name);
      for (float w : vg.weights) os << ' ' << F{w};
      os << '\n';
    }
    /* Custom normals (task 0149): one per vertex. */
    if (m.custom_normals_fit()) {
      os << "cn";
      for (const Vec3 &n : m.custom_normals) os << ' ' << F{n.x} << ' ' << F{n.y} << ' ' << F{n.z};
      os << '\n';
    }
    /* Shape keys (task 0135): a name, how many vertices move, then each one's index and offset (only those). */
    for (const ShapeKey &k : m.shape_keys) {
      if (k.delta.size() != m.vert_count()) continue;
      size_t moved = 0;
      for (const Vec3 &d : k.delta) moved += d.x != 0.0f || d.y != 0.0f || d.z != 0.0f;
      os << "sk " << quote(k.name) << ' ' << moved;
      for (size_t i = 0; i < k.delta.size(); i++)
        if (k.delta[i].x != 0.0f || k.delta[i].y != 0.0f || k.delta[i].z != 0.0f)
          os << ' ' << i << ' ' << F{k.delta[i].x} << ' ' << F{k.delta[i].y} << ' ' << F{k.delta[i].z};
      os << '\n';
    }
    write_colors(os, m);  // (task 0525)
    os << "end\n";
  }
  for (size_t i = 0; i < cloud_order.size(); i++) write_pointcloud_binary(os, i, *cloud_order[i]);
  scene.for_each_ordered([&](GameObject &g, int) {
    os << "object " << g.id << " " << (g.parent ? g.parent->id : 0) << " " << quote(g.name) << " " << (g.active ? 1 : 0);
    if (g.blockout_peer) os << " " << g.blockout_peer;
    os << "\n";
    const Transform &t = g.local();
    os << "transform " << fmt(t.position.x) << " " << fmt(t.position.y) << " " << fmt(t.position.z) << " "
       << fmt(t.rotation.x) << " " << fmt(t.rotation.y) << " " << fmt(t.rotation.z) << " " << fmt(t.rotation.w) << " "
       << fmt(t.scale.x) << " " << fmt(t.scale.y) << " " << fmt(t.scale.z) << " " << fmt(t.euler_hint.x) << " "
       << fmt(t.euler_hint.y) << " " << fmt(t.euler_hint.z) << "\n";
    for (auto &c : g.components) {
      os << "component " << c->type_name() << " " << (c->enabled ? 1 : 0);
      if (c->is_modifier()) os << " " << (c->show_in_editmode ? 1 : 0) << " " << (c->show_in_render ? 1 : 0);  // Blender's header toggles
      os << "\n";
      WriteReflector wr(os, mesh_ids, &mat_ids);
      wr.cloud_ids = &cloud_ids;
      c->reflect(wr);
      os << "end\n";
    }
    os << "end\n";
  });
  return os.str();
}

namespace {

/* Zero-copy line iteration over the file buffer (replaces istringstream + getline). */
struct LineReader {
  const char *p, *end;
  bool next(std::string_view &line) {
    if (p >= end) return false;
    const char *nl = (const char *)std::memchr(p, '\n', (size_t)(end - p));
    const char *e = nl ? nl : end;
    line = std::string_view(p, (size_t)(e - p));
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    p = nl ? nl + 1 : end;
    return true;
  }
};

/* Task 0210: a block of a mesh - this line and the ones after it that start with the same "c " (at most `limit`) - as
 * where each line starts and ends, the reader moved past them; the block is then read on every core. */
struct LineSpan {
  const char *p, *end;
};
std::vector<LineSpan> block_of(std::string_view first, LineReader &is, char c, size_t limit) {
  std::vector<LineSpan> lines{{first.data(), first.data() + first.size()}};
  while (lines.size() < limit && is.p + 1 < is.end && is.p[0] == c && is.p[1] == ' ') {
    const char *nl = (const char *)std::memchr(is.p, '\n', (size_t)(is.end - is.p));
    const char *e = nl ? nl : is.end;
    lines.push_back({is.p, e > is.p && e[-1] == '\r' ? e - 1 : e});
    is.p = nl ? nl + 1 : is.end;
  }
  return lines;
}
constexpr size_t kBlockLines = 65536;  // (smaller blocks are read line by line, as before)

const char *parse_float(const char *p, const char *end, float &out) {
  while (p < end && (*p == ' ' || *p == '\t')) p++;
  /* fast_float (blender/extern/fast_float): exact, locale-free, portable. */
  auto r = fast_float::from_chars(p, end, out);
  if (r.ec != std::errc()) {
    out = 0.0f;
    return end;
  }
  return r.ptr;
}

const char *parse_uint(const char *p, const char *end, uint64_t &out) {
  while (p < end && (*p == ' ' || *p == '\t')) p++;
  auto r = std::from_chars(p, end, out);
  if (r.ec != std::errc()) {
    out = UINT64_MAX;
    return end;
  }
  return r.ptr;
}

}  // namespace

/* A Pen path's anchors after "bez" (round 390): its count, then an anchor, its in- and out-handle each as x y. A group cut
 * short or with a broken number leaves the path out (the stroke keeps its points). The index of its last word. */
static size_t read_bez(const std::vector<std::string> &t, size_t k, SketchStroke &st) {
  const size_t n = std::min<size_t>(std::strtoul(t[k].c_str(), nullptr, 10), 300000);
  std::vector<Vec2> bez;
  for (size_t i = 0; i < 3 * n && k + 2 + 2 * i < t.size(); i++) bez.push_back({std::strtof(t[k + 1 + 2 * i].c_str(), nullptr), std::strtof(t[k + 2 + 2 * i].c_str(), nullptr)});
  const bool whole = n >= 2 && bez.size() == 3 * n && std::all_of(bez.begin(), bez.end(), [](Vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); });
  if (whole) st.bez = std::move(bez);
  return k + 6 * n;
}

/* A stroke line's words after its brush (round 390): "fill <argb>" and "bez ..."; "filled" (round 388) is last. */
static void read_stroke_extras(const std::vector<std::string> &t, size_t at, SketchStroke &st) {
  for (size_t k = at; k < t.size(); k++) {
    if (t[k] == "fill" && k + 1 < t.size()) st.fill = (uint32_t)std::strtoul(t[++k].c_str(), nullptr, 10);
    else if (t[k] == "bez" && k + 1 < t.size()) k = read_bez(t, k + 1, st);
  }
}

/* One line of a sketch (round 324: the scene's and a paper's); false when it isn't a sketch line. */
static bool read_sketch_line(const std::vector<std::string> &t, std::string_view line, Sketch &sk) {
  const std::string &k = t[0];
  if (k == "sketch_layer" && t.size() >= 5) {
    SketchLayer l;
    l.opacity = std::strtof(t[1].c_str(), nullptr), l.visible = t[2] != "0", l.correct = std::max(0, std::min(2, std::atoi(t[3].c_str())));
    /* The name: the rest of the line after the fourth field, spaces kept as written. */
    size_t at = 0;
    for (int field = 0; field < 4 && at < line.size(); field++) {
      while (at < line.size() && line[at] == ' ') at++;
      while (at < line.size() && line[at] != ' ') at++;
    }
    while (at < line.size() && line[at] == ' ') at++;
    l.name = at < line.size() ? line.substr(at) : "";
    while (!l.name.empty() && (l.name.back() == '\r' || l.name.back() == ' ')) l.name.pop_back();
    if (l.name.empty()) l.name = "Layer";
    sk.layers.push_back(l);
  }
  else if (k == "sketch_layer_view" && t.size() >= 8 && !sk.layers.empty()) {  // (the layer before it)
    SketchLayer &l = sk.layers.back();
    auto f = [&](size_t i) { return std::strtof(t[i].c_str(), nullptr); };
    l.has_view = true;
    l.view_yaw = f(1), l.view_pitch = f(2), l.view_fov = f(3), l.view_pivot = {f(4), f(5), f(6)}, l.view_dist = f(7);
  }
  else if (k == "sketch_layer_ext" && t.size() >= 5 && !sk.layers.empty()) {  // (task 0234: the layer before it)
    SketchLayer &l = sk.layers.back();
    l.locked = t[1] != "0", l.blend = std::max(0, std::min((int)kSketchBlendCount - 1, std::atoi(t[2].c_str()))), l.group = std::atoi(t[3].c_str()), l.is_group = t[4] != "0";
  }
  else if (k == "sketch_layer_clip" && !sk.layers.empty()) sk.layers.back().clip = t.size() < 2 || t[1] != "0";  // (round 388: the layer before it)
  else if (k == "sketch_layer_mask" && t.size() >= 3 && !sk.layers.empty()) {
    SketchMask &m = sk.layers.back().mask;
    m.on = true, m.invert = t[1] != "0", m.enabled = t[2] != "0";
  }
  else if (k == "sketch_artboard" && t.size() >= 6) {  // (round 390)
    SketchArtboard a;
    a.lo = {std::strtof(t[1].c_str(), nullptr), std::strtof(t[2].c_str(), nullptr)}, a.hi = {std::strtof(t[3].c_str(), nullptr), std::strtof(t[4].c_str(), nullptr)};
    for (size_t i = 5; i < t.size(); i++) a.name += (i > 5 ? " " : "") + t[i];
    const bool ok = std::isfinite(a.lo.x) && std::isfinite(a.lo.y) && std::isfinite(a.hi.x) && std::isfinite(a.hi.y) && a.hi.x > a.lo.x && a.hi.y > a.lo.y;
    if (ok) sk.artboards.push_back(std::move(a));
  }
  else if (k == "sketch_layer_mask_shape" && t.size() >= 2 && !sk.layers.empty()) {
    const size_t n = std::min<size_t>(std::strtoul(t[1].c_str(), nullptr, 10), 100000);
    std::vector<Vec2> shape;
    for (size_t i = 0; i < n && 3 + 2 * i < t.size(); i++) {
      const Vec2 p{std::strtof(t[2 + 2 * i].c_str(), nullptr), std::strtof(t[3 + 2 * i].c_str(), nullptr)};
      if (std::isfinite(p.x) && std::isfinite(p.y)) shape.push_back(p);  // (a broken number: the point left out)
    }
    if (shape.size() >= 3) sk.layers.back().mask.shapes.push_back(std::move(shape));
  }
  else if (k == "sketch_active" && t.size() >= 2) {
    sk.active_layer = std::atoi(t[1].c_str());
    if (t.size() >= 3) sk.active_canvas = std::atoi(t[2].c_str());
    if (t.size() >= 4) sk.follow_camera = t[3] != "0";
  }
  else if (k == "sketch_perspective" && t.size() >= 8) {
    sk.perspective = std::max(0, std::min(3, std::atoi(t[1].c_str())));
    for (int i = 0; i < 3; i++) sk.vp[i] = {std::strtof(t[(size_t)(2 + 2 * i)].c_str(), nullptr), std::strtof(t[(size_t)(3 + 2 * i)].c_str(), nullptr)};
    sk.vp_placed = true;
    if (t.size() >= 9) sk.follow_camera = t[8] != "0";
  }
  else if (k == "sketch_canvas_face" && t.size() >= 4) {
    if (SketchCanvas *c = sk.canvas_at(std::atoi(t[1].c_str()))) c->object = std::strtoull(t[2].c_str(), nullptr, 10), c->face = std::atoi(t[3].c_str());
  }
  else if (k == "sketch_canvas" && t.size() >= 12) {
    auto f = [&](size_t i) { return std::strtof(t[i].c_str(), nullptr); };
    SketchCanvas c;
    c.id = std::atoi(t[1].c_str()), c.kind = std::atoi(t[2].c_str());
    c.origin = {f(3), f(4), f(5)}, c.u = {f(6), f(7), f(8)}, c.v = {f(9), f(10), f(11)};
    c.name.clear();
    for (size_t i = 12; i < t.size(); i++) c.name += (i > 12 ? " " : "") + t[i];
    if (c.name.empty()) c.name = "Canvas";
    if (c.id > 0 && length(c.u) > 1e-6f && length(c.v) > 1e-6f) sk.canvases.push_back(c);
  }
  else if (k == "sketch_stroke" && t.size() >= 15) {
    auto f = [&](size_t i) { return std::strtof(t[i].c_str(), nullptr); };
    SketchStroke st;
    st.layer = std::atoi(t[1].c_str());
    st.canvas = std::atoi(t[2].c_str());
    st.kind = (StrokeKind)std::max(0, std::min(4, std::atoi(t[3].c_str())));
    st.color = (uint32_t)std::strtoul(t[4].c_str(), nullptr, 10);
    st.width = f(5), st.closed = t[6] != "0";
    st.center = {f(7), f(8)}, st.rx = f(9), st.ry = f(10), st.angle = f(11), st.start = f(12), st.sweep = f(13);
    size_t at = 14;
    for (int part = 0; part < 2 && at < t.size(); part++) {
      const size_t n = (size_t)std::max(0, std::atoi(t[at].c_str()));
      at++;
      std::vector<SketchPoint> &dst = part == 0 ? st.pts : st.raw;
      for (size_t i = 0; i < n && at + 2 < t.size() + 0; i++, at += 3) {
        if (at + 2 >= t.size()) break;
        dst.push_back({f(at), f(at + 1), f(at + 2)});
      }
    }
    if (at + 4 < t.size()) {  // (task 0297: the brush's fields; an older line has none - the Pen's)
      st.brush = std::atoi(t[at].c_str());
      st.opacity = std::max(0.0f, std::min(1.0f, f(at + 1)));
      st.soft = std::max(0.0f, std::min(1.0f, f(at + 2)));
      st.pressure_to = std::max(0, std::min(3, std::atoi(t[at + 3].c_str())));
      st.min_size = std::max(0.0f, std::min(1.0f, f(at + 4)));
    }
    if (at + 4 < t.size()) read_stroke_extras(t, at + 5, st);  // (round 390)
    st.filled = t.back() == "filled";  // (round 388)
    if (!st.pts.empty()) sk.strokes.push_back(std::move(st));
  }
  else return false;
  return true;
}

/* A paper's file (round 324): "blendity_paper 1", "paper <aspect> <colour>", then its sketch's lines. */
std::string save_paper_text(const Sketch &sk, float aspect, uint32_t color) {
  Out os;
  os << "blendity_paper 1\n";
  os << "paper " << fmt(aspect) << " " << color << "\n";
  write_sketch_lines(os, sk);
  return os.s;
}

bool load_paper_text(const std::string &text, Sketch &sk, float &aspect, uint32_t &color) {
  LineReader is{text.data(), text.data() + text.size()};
  std::string_view line;
  if (!is.next(line) || tokenize(line).empty() || tokenize(line)[0] != "blendity_paper") return false;
  Sketch fresh;
  fresh.follow_camera = false;  // (a paper has no camera)
  while (is.next(line)) {
    const auto t = tokenize(line);
    if (t.empty()) continue;
    if (t[0] == "paper") {
      if (t.size() < 3) return false;
      float a = 0;
      uint64_t rgba = 0;
      const char *ae = t[1].data() + t[1].size(), *ce = t[2].data() + t[2].size();
      if (parse_float(t[1].data(), ae, a) != ae || !(a > 0.05f && a < 20.0f) ||
          parse_uint(t[2].data(), ce, rgba) != ce || rgba > UINT32_MAX) return false;
      aspect = a;
      color = (uint32_t)rgba;
      continue;
    }
    read_sketch_line(t, line, fresh);
  }
  fresh.follow_camera = false;
  sk = std::move(fresh);
  return true;
}

bool load_scene_text(const std::string &text, Scene &scene, std::string &error) {
  BL_ZONE("load_scene_text");
  register_builtin_components();
  LineReader is{text.data(), text.data() + text.size()};
  std::string_view line;
  // Reuse token storage across ordinary lines, releasing exceptional rows promptly.
  std::vector<std::string> t;
  if (is.next(line)) tokenize(line, t);
  if (t.empty() || t[0] != "blendity_scene") {
    error = "Not a Blendity scene file";
    return false;
  }
  Scene fresh;
  std::unordered_map<int, MeshPtr> meshes;
  std::unordered_map<int, PointCloudPtr> clouds;  // (round 530, ADR 0147)
  std::unordered_map<int, MaterialPtr> materials;
  MaterialClaims material_claims;
  int lineno = 1;
  GameObject *cur = nullptr;
  Component *comp = nullptr;
  bool volumes_seen = false, invalid_object_ids = false, floor_seen = false;
  bool material_id_seen = false;
  bool compound_block = false;
  MaterialPtr pending_mat;
  std::function<void(Reflector &)> pending_block;
  std::unique_ptr<ReadReflector> rr;
  while (is.next(line)) {
    lineno++;
    // Bound compound rows before tokenization. Allow double escaping and field syntax.
    if (compound_block && line.size() > 2 * CompoundColliderComponent::kMaxDataBytes + 64) {
      error = "Oversized compound collider at line " + std::to_string(lineno);
      return false;
    }
    if (t.capacity() > 256) std::vector<std::string>().swap(t);
    tokenize(line, t);
    if (t.empty()) continue;
    const std::string &k = t[0];
    if (comp || pending_mat || pending_block) {
      if (k == "end") {
        if (compound_block && !rr->values.count("Parts")) {
          error = "Missing compound collider Parts at line " + std::to_string(lineno);
          return false;
        }
        compound_block = false;
        if (comp) comp->reflect(*rr);
        else if (pending_mat) pending_mat->reflect(*rr);
        else pending_block(*rr);
        /* Task 0164: an outline saved before Min Pixels existed draws as it did then (0); the file writes the key with
         * underscores, as key_of makes it. */
        if (comp && std::string(comp->type_name()) == "Outline" && !rr->values.count(key_of("Min Pixels"))) static_cast<Outline *>(comp)->min_pixels = 0.0f;
        /* Task 0168: a spring chain saved before Density and Air takes its label's (a tail is heavier than hair). */
        if (comp && std::string(comp->type_name()) == "SpringBone" && !rr->values.count(key_of("Density"))) spring::label_mass_defaults(*static_cast<SpringBone *>(comp));
        comp = nullptr;
        pending_mat = nullptr;
        pending_block = nullptr;
        continue;
      }
      if (compound_block && (k == "component" || k == "object")) {
        error = "Unterminated compound collider at line " + std::to_string(lineno);
        return false;
      }
      if (compound_block && k == "Parts" &&
          (rr->values.count(k) || t.size() != 2 || t[1].size() > CompoundColliderComponent::kMaxDataBytes)) {
        error = "Duplicate or malformed compound collider Parts at line " + std::to_string(lineno);
        return false;
      }
      if (pending_mat && k == "live_link_id126") {
        if (!read_material_live_link_id(t, pending_mat->live_link_id, material_id_seen)) {
          error = "Invalid material Live Link ID at line " + std::to_string(lineno);
          return false;
        }
        material_claims.add(*pending_mat);
        pending_mat->live_link_id_persisted = true;
        continue;
      }
      rr->values[k].assign(std::make_move_iterator(t.begin() + 1), std::make_move_iterator(t.end()));
      continue;
    }
    if ((k == "world" || k == "render" || k == "lighting" || k == "unity") && t.size() == 1) {
      if (k == "world") pending_block = [&fresh](Reflector &r) { fresh.environment.reflect(r); };
      else if (k == "lighting") pending_block = [&fresh](Reflector &r) { fresh.lighting.reflect(r); };
      else if (k == "unity") pending_block = [&fresh](Reflector &r) { fresh.unity.reflect(r); };  // (round 401)
      else pending_block = [&fresh](Reflector &r) { fresh.render.reflect(r); };
      rr = std::make_unique<ReadReflector>(meshes, &materials);
      continue;
    }
    if (k == "material" && t.size() >= 2) {
      pending_mat = std::make_shared<Material>();
      material_id_seen = false;
      if (t.size() >= 3) pending_mat->asset_path = t[2];
      materials[std::atoi(t[1].c_str())] = pending_mat;
      rr = std::make_unique<ReadReflector>(meshes, &materials);
      continue;
    }
    if (k == "volume_groups") {
      if (volumes_seen || t.size() != 2 || t[1].empty() || line.find('"') != std::string_view::npos) {
        error = "Invalid volume_groups record at line " + std::to_string(lineno);
        return false;
      }
      volumes_seen = true;
      if (!vg124::load_volumes(t[1], fresh, error)) return false;
    }
    else if (k == "scene" && t.size() >= 2) fresh.name = t[1];
    else if (k == "owner_floor126") {
      vg124::OwnerId floor = 0;
      if (floor_seen || t.size() != 2 || !vg124::parse_id(t[1], floor) || floor > kMaxLiveLinkOwnerFloor) {
        error = "Invalid Live Link object allocation floor";
        return false;
      }
      floor_seen = true;
      fresh.reserve_owner_floor(floor);
    }
    else if (k == "environment" && t.size() >= 10) {
      auto f = [&](int i) { return std::strtof(t[i].c_str(), nullptr); };
      fresh.environment.sky = {f(1), f(2), f(3)};
      fresh.environment.equator = {f(4), f(5), f(6)};
      fresh.environment.ground = {f(7), f(8), f(9)};
    }
    else if (k == "engine_reference") {
      if (t.size() != 2 || t[1].size() > 4096) { error = "Invalid reference checkpoint"; return false; }
      fresh.reference_records.push_back(t[1]);
    }
    else if (k == "active_camera" && t.size() >= 2) fresh.active_camera = std::strtoull(t[1].c_str(), nullptr, 10);
    else if (k == "sequence" && t.size() >= 2) {  // (a path may hold spaces; quoted since it was first written)
      std::string v(line.substr(line.find(' ') + 1));
      if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
      fresh.sequence = v;
    }
    else if (read_sketch_line(t, line, fresh.sketch)) {}
    else if (k == "guide" && t.size() >= 7) {
      auto f = [&](int i) { return std::strtof(t[i].c_str(), nullptr); };
      GuideLine gl{{f(1), f(2), f(3)}, {f(4), f(5), f(6)}};
      const float l = length(gl.d);
      if (l > 1e-9f && std::isfinite(l) && std::isfinite(gl.p.x + gl.p.y + gl.p.z)) {
        gl.d = gl.d / l;
        fresh.guides.push_back(gl);
      }
    }
    else if (k == "mesh" && t.size() >= 6) {
      auto m = std::make_shared<Mesh>();
      int id = std::atoi(t[1].c_str());
      m->name = t[2];
      m->smooth = t[3] != "0";
      size_t nv = std::strtoull(t[4].c_str(), nullptr, 10), nf = std::strtoull(t[5].c_str(), nullptr, 10);
      m->positions.reserve(nv);
      m->face_offsets.reserve(nf + 1);
      if (t.size() >= 8 && t[6] == "bin") {  // (round 417, ADR 0111: the arrays as one chunk, then the text lines as before)
        const uint64_t bytes = std::strtoull(t[7].c_str(), nullptr, 10);
        std::string why;
        if (bytes > (uint64_t)(is.end - is.p) || !read_mesh_binary(is.p, (size_t)bytes, nv, nf, *m, why)) {
          error = strprintf("line %d: %s", lineno, why.empty() ? "the mesh's binary chunk is longer than the file" : why.c_str());
          return false;
        }
        is.p += (size_t)bytes;
        if (is.p < is.end && *is.p == '\n') is.p++;
        lineno++;
      }
      while (is.next(line)) {
        lineno++;
        const char *p = line.data(), *le = line.data() + line.size();
        if (line.size() > 1 && p[0] == 'v' && p[1] == ' ' && m->positions.empty() && nv >= kBlockLines) {
          const std::vector<LineSpan> block = block_of(line, is, 'v', nv);
          m->positions.resize(block.size());
          JobSystem::global().parallel_for((int64_t)block.size(), 4096, [&](int64_t a, int64_t b) {
            for (int64_t i = a; i < b; i++) {
              Vec3 &v = m->positions[(size_t)i];
              const char *q = parse_float(block[(size_t)i].p + 2, block[(size_t)i].end, v.x);
              q = parse_float(q, block[(size_t)i].end, v.y);
              parse_float(q, block[(size_t)i].end, v.z);
            }
          });
          lineno += (int)block.size() - 1;
        }
        else if (line.size() > 1 && p[0] == 'v' && p[1] == ' ') {
          Vec3 v;
          p = parse_float(p + 2, le, v.x);
          p = parse_float(p, le, v.y);
          parse_float(p, le, v.z);
          m->positions.push_back(v);
        }
        else if (line.size() > 1 && p[0] == 'f' && p[1] == ' ' && m->corner_verts.empty() && nf >= kBlockLines) {
          /* Each piece's faces into its own lists, joined in order; a vertex out of range is reported at its line. */
          const std::vector<LineSpan> block = block_of(line, is, 'f', nf);
          const size_t pieces = (block.size() + kBlockLines - 1) / kBlockLines;
          struct Piece {
            std::vector<uint32_t> cv, sizes;
            size_t bad = SIZE_MAX;  // (the first line, in the block, with a vertex out of range)
          };
          std::vector<Piece> part(pieces);
          JobSystem::global().parallel_for((int64_t)pieces, 1, [&](int64_t a, int64_t b) {
            for (int64_t k = a; k < b; k++) {
              Piece &pc = part[(size_t)k];
              for (size_t i = (size_t)k * kBlockLines; i < std::min(block.size(), (size_t)(k + 1) * kBlockLines) && pc.bad == SIZE_MAX; i++) {
                const char *q = block[i].p + 2, *qe = block[i].end;
                uint64_t n;
                q = parse_uint(q, qe, n);
                uint32_t got = 0;
                for (uint64_t c = 0; c < n && n != UINT64_MAX; c++) {
                  uint64_t v;
                  q = parse_uint(q, qe, v);
                  if (v >= nv) {
                    pc.bad = i;
                    break;
                  }
                  pc.cv.push_back((uint32_t)v);
                  got++;
                }
                pc.sizes.push_back(got);
              }
            }
          });
          for (const Piece &pc : part) {
            if (pc.bad != SIZE_MAX) {
              error = strprintf("line %d: vertex index out of range", lineno + (int)pc.bad);
              return false;
            }
            for (uint32_t n : pc.sizes) m->face_offsets.push_back((uint32_t)(m->corner_verts.size() + n)), m->corner_verts.resize(m->corner_verts.size() + n);
          }
          size_t at = 0;
          for (const Piece &pc : part) {
            std::copy(pc.cv.begin(), pc.cv.end(), m->corner_verts.begin() + (ptrdiff_t)at);
            at += pc.cv.size();
          }
          lineno += (int)block.size() - 1;
        }
        else if (line.size() > 1 && p[0] == 'f' && p[1] == ' ') {
          uint64_t n;
          p = parse_uint(p + 2, le, n);
          for (uint64_t i = 0; i < n && n != UINT64_MAX; i++) {
            uint64_t v;
            p = parse_uint(p, le, v);
            if (v >= nv) { error = strprintf("line %d: vertex index out of range", lineno); return false; }
            m->corner_verts.push_back((uint32_t)v);
          }
          m->face_offsets.push_back((uint32_t)m->corner_verts.size());
        }
        else if (line.size() > 1 && p[0] == 't' && p[1] == ' ' && m->uvs.empty() && m->corner_verts.size() >= kBlockLines) {
          const std::vector<LineSpan> block = block_of(line, is, 't', m->corner_verts.size());
          m->uvs.resize(block.size());
          JobSystem::global().parallel_for((int64_t)block.size(), 4096, [&](int64_t a, int64_t b) {
            for (int64_t i = a; i < b; i++) {
              Vec2 &uv = m->uvs[(size_t)i];
              parse_float(parse_float(block[(size_t)i].p + 2, block[(size_t)i].end, uv.x), block[(size_t)i].end, uv.y);
            }
          });
          lineno += (int)block.size() - 1;
        }
        else if (line.size() > 1 && p[0] == 't' && p[1] == ' ') {
          Vec2 uv;
          p = parse_float(p + 2, le, uv.x);
          parse_float(p, le, uv.y);
          m->uvs.push_back(uv);
        }
        else if (line.size() > 1 && p[0] == 'g' && p[1] == ' ') {
          uint64_t mi;
          parse_uint(p + 2, le, mi);
          m->face_material.push_back(mi == UINT64_MAX ? 0 : (int32_t)mi);
        }
        else if (line.size() > 1 && p[0] == 's' && p[1] == ' ') {
          uint64_t a, b;
          p = parse_uint(p + 2, le, a);
          parse_uint(p, le, b);
          if (a < nv && b < nv) m->seams.push_back(Mesh::edge_key((uint32_t)a, (uint32_t)b));
        }
        else if (line.size() > 2 && p[0] == 'f' && p[1] == 's' && p[2] == ' ') {
          uint64_t s;
          parse_uint(p + 3, le, s);
          m->face_smooth.push_back(s == 1 ? 1 : 0);
        }
        else if (line.size() > 2 && p[0] == 'p' && p[1] == 'g' && p[2] == ' ') {  // (task 0238; a sign, then digits, clamped)
          const char *q = p + 3;
          const bool neg = q < le && *q == '-';
          if (q < le && (*q == '-' || *q == '+')) q++;
          uint64_t u = 0;
          parse_uint(q, le, u);
          const int64_t g = std::min<int64_t>(u == UINT64_MAX ? 0 : (int64_t)std::min<uint64_t>(u, (uint64_t)Mesh::kMaxGroup), Mesh::kMaxGroup);
          m->face_group.push_back((int32_t)(neg ? -g : g));
        }
        else if (line.size() > 2 && p[0] == 'm' && p[1] == 'k' && p[2] == ' ') {
          float v = 0.0f;
          parse_float(p + 3, le, v);
          m->sculpt_mask.push_back(std::isfinite(v) ? std::max(0.0f, std::min(1.0f, v)) : 0.0f);
        }
        else if (line.size() > 1 && p[0] == 'e' && p[1] == ' ') {
          uint64_t a, b;
          p = parse_uint(p + 2, le, a);
          parse_uint(p, le, b);
          if (a < nv && b < nv) m->sharp_edges.push_back(Mesh::edge_key((uint32_t)a, (uint32_t)b));
        }
        else if (line.size() > 1 && p[0] == 'w' && p[1] == ' ') {
          uint64_t a, b;
          p = parse_uint(p + 2, le, a);
          parse_uint(p, le, b);
          if (a < nv && b < nv && a != b) m->loose_edges.push_back(Mesh::edge_key((uint32_t)a, (uint32_t)b));
        }
        else if (line.substr(0, 3) == "vg ") {
          /* A vertex group: its quoted name, then a weight per vertex (clamped to 0..1, NaN to 0; short lines padded). */
          VertexGroup vg;
          size_t at = 3;
          vg.name = unquote_word(line, at);
          const char *q = line.data() + std::min(at, line.size());
          while (vg.weights.size() < nv) {
            float w = 0.0f;
            const char *q2 = parse_float(q, le, w);
            if (q2 == q) break;
            q = q2;
            vg.weights.push_back(finite_bits(w) ? std::max(0.0f, std::min(w, 1.0f)) : 0.0f);
          }
          vg.weights.resize(nv, 0.0f);
          if (!vg.name.empty() && m->find_group(vg.name) < 0) m->vertex_groups.push_back(std::move(vg));
        }
        else if (line.substr(0, 3) == "sk ") {
          /* A shape key: its quoted name, the count, then index dx dy dz for each vertex it moves (others 0). */
          ShapeKey k;
          size_t at = 3;
          k.name = unquote_word(line, at);
          k.delta.assign(nv, Vec3(0.0f));
          const char *q = line.data() + std::min(at, line.size());
          /* Counts and indices as integers (a float can't name a vertex past 2^24, and a huge one can't be cast). */
          auto index = [&](size_t &out) {
            while (q < le && (*q == ' ' || *q == '\t')) q++;
            if (q >= le || *q < '0' || *q > '9') return false;
            char *e = nullptr;
            const unsigned long long v = std::strtoull(q, &e, 10);
            if (!e || e == q || e > le) return false;
            q = e;
            out = v > (unsigned long long)nv ? nv : (size_t)v;  // (past the end: out of range below)
            return true;
          };
          size_t count = 0;
          if (!index(count)) count = 0;
          for (size_t n = 0; n < count; n++) {
            size_t idx = 0;
            if (!index(idx)) break;
            float x = 0.0f, y = 0.0f, z = 0.0f;
            q = parse_float(parse_float(parse_float(q, le, x), le, y), le, z);
            if (idx < nv && finite_bits(x) && finite_bits(y) && finite_bits(z)) k.delta[idx] = Vec3(x, y, z);
          }
          if (!k.name.empty() && m->find_shape(k.name) < 0) m->shape_keys.push_back(std::move(k));
        }
        else if (line.substr(0, 3) == "cn ") {  // custom normals (task 0149): x y z per vertex
          const char *q = line.data() + 3;
          char *e = nullptr;
          std::vector<Vec3> cn;
          for (;;) {
            Vec3 n;
            n.x = std::strtof(q, &e);
            if (e == q) break;
            q = e;
            n.y = std::strtof(q, &e);
            if (e == q) break;
            q = e;
            n.z = std::strtof(q, &e);
            if (e == q) break;
            q = e;
            cn.push_back(n);
          }
          if (cn.size() == m->vert_count()) m->custom_normals = std::move(cn);
        }
        else if (line.substr(0, 3) == "ca ") {
          /* A colour attribute (task 0525): its quoted name, p or c, then r g b a per element; NaN to 0. Kept only when
           * it has exactly one colour per vertex (p) or corner (c) - prune_colors checks once the mesh is read. */
          ColorAttribute c;
          size_t at = 3;
          c.name = unquote_word(line, at);
          while (at < line.size() && line[at] == ' ') at++;
          c.domain = at < line.size() && line[at] == 'c' ? ColorAttribute::Domain::Corner : ColorAttribute::Domain::Point;
          const char *q = line.data() + std::min(at + 1, line.size());
          const size_t cap = c.domain == ColorAttribute::Domain::Point ? nv : (size_t)-1;
          for (;;) {
            float v[4] = {0, 0, 0, 0};
            int k = 0;
            for (; k < 4; k++) {
              const char *q2 = parse_float(q, le, v[k]);
              if (q2 == q) break;
              q = q2;
              if (!finite_bits(v[k])) v[k] = 0.0f;
            }
            if (k < 4 || c.rgba.size() >= cap) break;
            c.rgba.push_back(Vec4(v[0], v[1], v[2], v[3]));
          }
          if (!c.name.empty() && m->find_color(c.name) < 0) m->color_attributes.push_back(std::move(c));
        }
        else if (line.substr(0, 8) == "cactive ") {
          const char *q = line.data() + 8;
          char *e = nullptr;
          m->active_color = (int)std::strtol(q, &e, 10);
          if (e && e != q) m->render_color = (int)std::strtol(e, nullptr, 10);
        }
        else if (line.substr(0, 10) == "seamsharp ") m->seams_sharp = true;
        else if (line.substr(0, 6) == "angle ") {
          parse_float(p + 6, le, m->smooth_angle);
        }
        else if (line.substr(0, 3) == "end") break;
      }
      std::sort(m->seams.begin(), m->seams.end());
      std::sort(m->sharp_edges.begin(), m->sharp_edges.end());
      std::sort(m->loose_edges.begin(), m->loose_edges.end());
      m->loose_edges.erase(std::unique(m->loose_edges.begin(), m->loose_edges.end()), m->loose_edges.end());
      if (!m->face_smooth.empty()) m->face_smooth.resize(m->face_count(), m->smooth ? 1 : 0);
      if (!m->uvs.empty() && m->uvs.size() != m->corner_verts.size()) m->uvs.clear();
      if (!m->face_material.empty()) m->face_material.resize(m->face_count(), 0);
      if (!m->face_group.empty()) m->face_group.resize(m->face_count(), 0);  // (task 0238)
      if (!m->sculpt_mask.empty()) m->sculpt_mask.resize(m->vert_count(), 0.0f);
      if (m->active_color >= (int)m->color_attributes.size() || m->active_color < -1) m->active_color = -1;  // (task 0525)
      if (m->render_color >= (int)m->color_attributes.size() || m->render_color < -1) m->render_color = -1;
      for (ColorAttribute &c : m->color_attributes)  // (a file's Corner colours belong to the corners it gave)
        if (c.domain == ColorAttribute::Domain::Corner) c.corners = m->corner_verts;
      m->prune_colors();  // (a layer of the wrong size from a damaged file goes)
      m->dropped_colors.clear();  // (not an edit's doing: nothing for the editor to report)
      m->touch();
      meshes[id] = m;
    }
    else if (k == "pointcloud" && t.size() >= 8 && t[6] == "bin") {  // (round 530, ADR 0147)
      auto pc = std::make_shared<PointCloud>();
      const int id = std::atoi(t[1].c_str());
      pc->name = t[2];
      const int type = std::atoi(t[3].c_str());
      pc->sh_degree = std::atoi(t[4].c_str());
      const uint64_t n = std::strtoull(t[5].c_str(), nullptr, 10), bytes = std::strtoull(t[7].c_str(), nullptr, 10);
      std::string why;
      if (type < 0 || type > 1) why = "an unknown point cloud type";
      else if (n > kPointCloudMaxPoints) why = "a point cloud with too many points";
      else if (bytes > (uint64_t)(is.end - is.p)) why = "the point cloud's binary chunk is longer than the file";
      if (why.empty()) {
        pc->type = (PointCloudType)type;
        if (pc->sh_degree < 0 || pc->sh_degree > kSplatMaxShDegree) why = "a point cloud's SH degree out of range";
      }
      if (why.empty()) read_pointcloud_binary(is.p, (size_t)bytes, (size_t)n, *pc, why);
      if (!why.empty()) {
        error = strprintf("line %d: %s", lineno, why.c_str());
        return false;
      }
      is.p += (size_t)bytes;
      if (is.p < is.end && *is.p == '\n') is.p++;
      lineno++;
      pc->touch();
      clouds[id] = pc;
    }
    else if (k == "object" && t.size() < 5) invalid_object_ids = true;
    else if (k == "object") {
      // The registry may come after the objects. Preserve the legacy reader for files without one.
      vg124::OwnerId owner;
      if (!vg124::parse_id(t[1], owner) || fresh.find(owner)) invalid_object_ids = true;
      uint64_t id = std::strtoull(t[1].c_str(), nullptr, 10), pid = std::strtoull(t[2].c_str(), nullptr, 10);
      auto go = std::make_unique<GameObject>();
      go->name = t[3];
      go->active = t[4] != "0";
      uint64_t peer = 0;
      if (t.size() == 6 && vg124::parse_id(t[5], peer)) go->blockout_peer = peer;
      cur = fresh.adopt(std::move(go), id);
      GameObject *parent = pid ? fresh.find(pid) : nullptr;
      cur->parent = parent;
      if (parent) parent->children.push_back(cur);
      else fresh.roots.push_back(cur);
    }
    else if (k == "transform" && cur && t.size() >= 14) {
      auto f = [&](int i) { return std::strtof(t[i].c_str(), nullptr); };
      Transform tr;
      tr.position = {f(1), f(2), f(3)};
      tr.rotation = Quat(f(4), f(5), f(6), f(7));
      /* Only repair real drift: renormalising unit quaternions would change
       * their last bits and break byte-exact save/load round-trips. */
      float l2 = tr.rotation.x * tr.rotation.x + tr.rotation.y * tr.rotation.y + tr.rotation.z * tr.rotation.z +
                 tr.rotation.w * tr.rotation.w;
      if (std::fabs(l2 - 1.0f) > 1e-3f) tr.rotation = normalize(tr.rotation);
      tr.scale = {f(8), f(9), f(10)};
      tr.euler_hint = {f(11), f(12), f(13)};
      cur->set_local(tr);
    }
    else if (k == "component" && cur && t.size() >= 2) {
      /* The type name may have spaces ("Retro Console Filter"): every word up to the first
       * number (the enabled flag) is part of it. */
      size_t fi = 2;
      std::string name = t[1];
      while (fi < t.size() && !t[fi].empty() && !std::isdigit((unsigned char)t[fi][0])) name += " " + t[fi++];
      if (name == "Retro Console Filter") {
        /* Task 0004 saved the PS1 filter as its own component; it is now an effect in the camera's
         * filter stack (ADR 0008), with the same field names. */
        auto *cf = cur->get<CameraFilters>();
        if (!cf) cf = cur->add<CameraFilters>();
        FilterEffect *e = cf->add(RetroConsoleFilter::kName);
        e->enabled = fi >= t.size() || t[fi] != "0";
        pending_block = [e](Reflector &r) { e->reflect(r); };
        rr = std::make_unique<ReadReflector>(meshes, &materials);
        continue;
      }
      compound_block = name == CompoundColliderComponent::kName;
      if (compound_block && cur->get<CompoundColliderComponent>()) {
        error = "Duplicate compound collider at line " + std::to_string(lineno);
        return false;
      }
      // Internal metadata is restored here only, never offered by Add Component.
      std::unique_ptr<Component> c;
      if (name == reference_apply::Marker::kName) c = std::make_unique<reference_apply::Marker>();
      else c = create_component(name);
      if (!c) {
        Log::warn("Scene: unknown component '%s' skipped (line %d)", name.c_str(), lineno);
        /* Skip its body. */
        while (is.next(line) && line.substr(0, 3) != "end") lineno++;
        continue;
      }
      auto flag = [&](size_t i) { return fi + i < t.size() ? (int)(t[fi + i] != "0") : -1; };
      c->enabled = flag(0) != 0;
      c->show_in_editmode = flag(1) != 0;
      c->show_in_render = flag(2) < 0 ? c->enabled : flag(2) == 1;  // older files: renders follow the viewport
      comp = cur->add_component(std::move(c));
      rr = std::make_unique<ReadReflector>(meshes, &materials);
      rr->clouds = &clouds;
    }
    else if (k == "end") {
      cur = nullptr;
    }
  }
  if (compound_block) {
    error = "Unterminated compound collider";
    return false;
  }
  if (volumes_seen && invalid_object_ids) {
    error = "Malformed or duplicate object ID in a scene with Volume Groups";
    return false;
  }
  if (floor_seen && invalid_object_ids) {
    error = "Malformed or duplicate object ID in a scene with a Live Link allocation floor";
    return false;
  }
  for (const auto &item : materials)
    item.second->live_link_id_conflicted = material_claims.ambiguous(*item.second);
  fresh.path = scene.path;
  if (fresh.active_camera && !fresh.find(fresh.active_camera)) fresh.active_camera = 0;  // a camera deleted after the id was written
  for (size_t i = 0; i < fresh.sketch.layers.size(); i++) {  // (task 0234: a layer's group names another layer that is a group, or none)
    SketchLayer &l = fresh.sketch.layers[i];
    const bool valid = l.group >= 0 && (size_t)l.group < fresh.sketch.layers.size() && (size_t)l.group != i && fresh.sketch.layers[(size_t)l.group].is_group;
    if (!valid) l.group = -1;
  }
  unity_probe_groups_from_engine(fresh);
  scene = std::move(fresh);
  return true;
}


/* ===================================================================== */
/* Material assets (.mat)                                                 */
/* ===================================================================== */

std::string save_material_text(Material &m, bool with_live_link_id) {
  Out os;
  os << "blendity_material 1\n";
  if (with_live_link_id && !m.live_link_id.empty()) os << "live_link_id126 " << m.live_link_id << "\n";
  const std::unordered_map<const Mesh *, int> no_meshes;
  WriteReflector wr(os, no_meshes);
  m.reflect(wr);
  return os.str();
}

namespace {
// Native materials can replace a scene fallback during Refresh. Validate the
// numbers before publishing any values. Keep the scene reader permissive.
struct MaterialReader final : ReadReflector {
  using ReadReflector::ReadReflector;
  bool valid = true;
  const std::vector<std::string> *numbers(const char *name, size_t count) {
    auto *t = get(name, 0);
    if (t && t->size() != count) {
      valid = false;
      return nullptr;
    }
    return t;
  }
  float real(const std::string &s) {
    float value = 0;
    const char *end = s.data() + s.size();
    const auto r = fast_float::from_chars(s.data(), end, value);
    if (r.ec != std::errc() || r.ptr != end || !finite_bits(value)) valid = false;
    return value;
  }
  int integer(const std::string &s) {
    int value = 0;
    const char *end = s.data() + s.size();
    const auto r = std::from_chars(s.data(), end, value);
    if (r.ec != std::errc() || r.ptr != end) valid = false;
    return value;
  }
  void field(const char *n, float &v, float, float, float) override {
    if (auto *t = numbers(n, 1)) v = real(t->front());
  }
  void field(const char *n, int &v, int, int) override {
    if (auto *t = numbers(n, 1)) v = integer(t->front());
  }
  void field(const char *n, bool &v) override {
    if (auto *t = numbers(n, 1)) {
      if (t->front() != "0" && t->front() != "1") valid = false;
      v = t->front() == "1";
    }
  }
  void field(const char *n, Vec3 &v) override {
    if (auto *t = numbers(n, 3)) v = {real((*t)[0]), real((*t)[1]), real((*t)[2])};
  }
  void enumeration(const char *n, int &v, const char *const *, int count) override {
    if (auto *t = numbers(n, 1)) v = std::clamp(integer(t->front()), 0, count - 1);
  }
  void texture(const char *n, TextureRef &tr) override {
    if (auto *t = get(n, 1)) {
      if (t->size() > 1 && (*t)[1] != "0" && (*t)[1] != "1") valid = false;
      ReadReflector::texture(n, tr);
    }
  }
};
}  // namespace

bool load_material_text(const std::string &text, Material &m) {
  LineReader is{text.data(), text.data() + text.size()};
  std::string_view line;
  if (!is.next(line)) return false;
  const auto header = tokenize(line);
  if (header.size() != 2 || header[0] != "blendity_material" || header[1] != "1") return false;
  const std::unordered_map<int, MeshPtr> no_meshes;
  MaterialReader rr(no_meshes);
  Material candidate = m;
  bool material_id_seen = false;
  while (is.next(line)) {
    auto t = tokenize(line);
    if (t.empty()) continue;
    if (t[0] == "live_link_id126") {
      if (!read_material_live_link_id(t, candidate.live_link_id, material_id_seen)) return false;
      candidate.live_link_id_persisted = true;
      candidate.live_link_id_conflicted = false;
      continue;
    }
    rr.values[t[0]] = std::vector<std::string>(t.begin() + 1, t.end());
  }
  if (rr.values.empty()) return false;  // a header alone cannot replace the scene's material
  candidate.reflect(rr);
  if (!rr.matched_field || !rr.valid) return false;
  m = std::move(candidate);
  m.touch();
  return true;
}

namespace {
struct AssetEntry {
  MaterialPtr m;
  mutable uint64_t saved_version = 0;
  mutable size_t disk_hash = 0;  // session-local change detector for a loaded native file
  uint64_t fallback_version = 0;  // a scene copy may acquire local edits before the file returns
  mutable std::string indexed_live_link_id;
};

class MaterialAssetLibrary {
 public:
  using Entries = std::unordered_map<std::string, AssetEntry>;
  using Catalog = std::vector<std::pair<std::string, MaterialPtr>>;

  const Entries &entries() const { return entries_; }

  void set(const std::string &path, AssetEntry entry) {
    auto [at, inserted] = entries_.try_emplace(path, std::move(entry));
    if (inserted) {
      if (at->second.m) {
        index(at->second);
        catalog_dirty_ = true;
      }
      return;
    }
    const MaterialPtr &previous = at->second.m;
    if (previous != entry.m || previous.owner_before(entry.m) || entry.m.owner_before(previous))
      catalog_dirty_ = true;
    unindex(at->second);
    at->second = std::move(entry);
    index(at->second);
  }

  void bind_identity(const AssetEntry &asset, const Material &source) {
    Material &material = *asset.m;
    if (asset.indexed_live_link_id != source.live_link_id || material.live_link_id != source.live_link_id) {
      unindex(asset);
      material.live_link_id = source.live_link_id;
      material.live_link_id_conflicted = source.live_link_id_conflicted;
      index(asset);
    }
    material.live_link_id_persisted = source.live_link_id_persisted;
  }

  Entries::const_iterator erase(Entries::const_iterator at) {
    if (at->second.m) {
      unindex(at->second);
      catalog_dirty_ = true;
    }
    return entries_.erase(at);
  }

  void clear() {
    if (!entries_.empty()) {
      identities_.clear();
      entries_.clear();
      catalog_dirty_ = true;
    }
  }

  const Catalog &catalog() {
    if (catalog_dirty_) {
      catalog_.clear();
      for (const auto &kv : entries_)
        if (kv.second.m) catalog_.push_back({kv.first, kv.second.m});
      std::sort(catalog_.begin(), catalog_.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
      catalog_dirty_ = false;
    }
    return catalog_;
  }

 private:
  void index(const AssetEntry &asset) {
    if (!asset.m || asset.m->live_link_id.empty()) return;
    asset.indexed_live_link_id = asset.m->live_link_id;
    auto &owners = identities_[asset.indexed_live_link_id];
    owners.insert(&asset);
    if (owners.size() == 2) {
      for (const AssetEntry *owner : owners) owner->m->live_link_id_conflicted = true;
    }
    else if (owners.size() > 2) asset.m->live_link_id_conflicted = true;
  }

  void unindex(const AssetEntry &asset) {
    if (asset.indexed_live_link_id.empty()) return;
    const auto found = identities_.find(asset.indexed_live_link_id);
    asset.indexed_live_link_id.clear();
    if (found == identities_.end()) return;
    auto &owners = found->second;
    owners.erase(&asset);
    if (owners.empty()) identities_.erase(found);
  }

  Entries entries_;
  std::unordered_map<std::string, std::unordered_set<const AssetEntry *>> identities_;
  Catalog catalog_;
  bool catalog_dirty_ = false;
};

MaterialAssetLibrary &asset_library() {
  static MaterialAssetLibrary lib;
  return lib;
}
std::string asset_key(const std::string &path) {
  std::string k = path;
  for (char &c : k)
    if (c == '\\') c = '/';
  return k;
}
/* Assets moved, renamed or deleted this session (to "" when deleted): an undo
 * can bring back a material with the old path, which must follow the file
 * rather than recreate it where it was. */
struct AssetRedirect {
  std::string from, to;
  uint64_t sequence;
};
uint64_t asset_redirect_sequence = 0;
std::vector<AssetRedirect> &asset_redirects() {
  static std::vector<AssetRedirect> r;
  return r;
}
std::unordered_map<std::string, uint64_t> &recreated_material_paths() {
  static std::unordered_map<std::string, uint64_t> paths;
  return paths;
}
uint64_t current_material_redirect_start(const std::string &key) {
  const auto &paths = recreated_material_paths();
  const auto it = paths.find(key);
  return it == paths.end() ? 0 : it->second;
}
bool path_under(const std::string &path, const std::string &prefix) {
  return path == prefix || (path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0 && path[prefix.size()] == '/');
}
std::string follow_redirects(std::string key, uint64_t after = 0) {
  for (const auto &r : asset_redirects())
    if (r.sequence > after && path_under(key, r.from)) {
      if (r.to.empty()) return std::string();
      key = r.to + key.substr(r.from.size());
    }
  return key;
}
std::string current_material_path(std::string key) {
  const uint64_t after = current_material_redirect_start(key);
  return follow_redirects(std::move(key), after);
}
}  // namespace

namespace {
ForeignMaterialLoader &foreign_loader() {
  static ForeignMaterialLoader f;
  return f;
}
std::function<bool(const std::string &)> &foreign_probe() {
  static std::function<bool(const std::string &)> f;
  return f;
}
std::unordered_set<std::string> skipped_preloads;

// A missing asset can be reconstructed from its scene, but only if the name is still free.
bool restore_missing_material(const std::string &path, const std::string &text) {
#ifdef _WIN32
  auto *file = _wfopen(std::filesystem::u8path(path).c_str(), L"wbx");
#else
  auto *file = std::fopen(path.c_str(), "wbx");
#endif
  if (!file) return false;
  const bool written = std::fwrite(text.data(), 1, text.size(), file) == text.size();
  if (std::fclose(file) == 0 && written) return true;
  std::error_code ec;
  std::filesystem::remove(std::filesystem::u8path(path), ec);
  return false;
}
}  // namespace

void set_foreign_material_loader(ForeignMaterialLoader loader, std::function<bool(const std::string &text)> is_foreign) {
  foreign_loader() = std::move(loader);
  foreign_probe() = std::move(is_foreign);
}

static MaterialPtr load_material_asset_at(const std::string &path) {
  if (path.empty()) return nullptr;
  const auto &lib = asset_library().entries();
  auto it = lib.find(path);
  if (it != lib.end()) return it->second.m;
  std::string text;
  if (!fs::read_file(resolve_asset_path(path), text)) return nullptr;
  auto m = std::make_shared<Material>();
  m->name = fs::stem(path);
  m->live_link_id.clear();
  const bool own = load_material_text(text, *m);
  m->foreign = !own && foreign_loader() && foreign_loader()(text, path, *m);  // (round 371: a Unity .mat)
  if (!own && !m->foreign) return nullptr;
  m->name = fs::stem(path);  // Unity: the file's name is the material's name (a copied file keeps the old one inside)
  m->asset_path = path;
  m->asset_redirect_start = current_material_redirect_start(path);
  m->ensure_live_link_id();
  asset_library().set(path, {m, m->version, std::hash<std::string>{}(text)});
  return m;
}

MaterialPtr material_asset(const std::string &path_in) {
  if (path_in.empty()) return nullptr;
  return load_material_asset_at(current_material_path(asset_key(path_in)));
}

void preload_material_assets(const std::vector<std::string> &paths) {
  const auto &lib = asset_library().entries();
  /* Files this preload couldn't take (a Unity .mat: material_asset's foreign loader runs on the calling thread), so
   * they aren't read again every frame the window is open (review 418); material_asset still loads them as before. */
  std::vector<std::string> todo;
  for (const std::string &p : paths) {
    const std::string path = current_material_path(asset_key(p));
    if (path.empty() || lib.find(path) != lib.end()) continue;
    if (skipped_preloads.count(path)) continue;
    todo.push_back(path);
  }
  if (todo.size() < 8) return;  // (a few: material_asset's own path is quick enough)
  std::vector<MaterialPtr> made(todo.size());
  std::vector<size_t> hashes(todo.size());
  JobSystem::global().parallel_for((int64_t)todo.size(), 4, [&](int64_t a, int64_t b) {
    for (int64_t i = a; i < b; i++) {
      std::string text;
      if (!fs::read_file(resolve_asset_path(todo[(size_t)i]), text)) continue;
      auto m = std::make_shared<Material>();
      m->name = fs::stem(todo[(size_t)i]);
      m->live_link_id.clear();
      if (!load_material_text(text, *m)) continue;  // (not Blendity's text: material_asset tries the foreign loader)
      m->name = fs::stem(todo[(size_t)i]);  // (as material_asset: the file's name is the material's - a copied file keeps the old one inside)
      m->asset_path = todo[(size_t)i];
      hashes[(size_t)i] = std::hash<std::string>{}(text);
      made[(size_t)i] = m;
    }
  });
  for (size_t i = 0; i < todo.size(); i++) {
    if (!made[i]) {
      skipped_preloads.insert(todo[i]);
      continue;
    }
    if (lib.find(todo[i]) == lib.end()) {
      made[i]->asset_redirect_start = current_material_redirect_start(todo[i]);
      made[i]->ensure_live_link_id();
      asset_library().set(todo[i], {made[i], made[i]->version, hashes[i]});
    }
  }
}

MaterialPtr create_material_asset(const Material &src, const std::string &path_in, bool promote_inline) {
  const std::string path = asset_key(path_in);
  auto m = std::make_shared<Material>(src);
  if (!promote_inline || !src.asset_path.empty() || src.live_link_token().empty()) m->renew_live_link_id();
  m->asset_path = path;
  m->foreign = false, m->import_outline = 0.0f;  // (review 371: a copy of a Unity material is Blendity's own - its edits are saved)
  if (m->name.empty() || m->name == "Material") m->name = fs::stem(path);
  const std::string file = resolve_asset_path(path);
  fs::make_dirs(fs::parent(file));
  const std::string text = save_material_text(*m, true);
  if (!fs::write_file(file, text)) return nullptr;
  m->live_link_id_persisted = true;
  // Only an exact deletion is superseded, and only for the new material and future path lookups.
  // Historical copies still see the original redirect. A rename or folder redirect keeps its meaning.
  m->asset_redirect_start = current_material_redirect_start(path);
  uint64_t exact_deletion = 0;
  for (const auto &r : asset_redirects()) {
    if (r.sequence <= m->asset_redirect_start || !path_under(path, r.from)) continue;
    if (r.from != path || !r.to.empty()) {
      exact_deletion = 0;
      break;
    }
    exact_deletion = r.sequence;
  }
  if (exact_deletion) {
    m->asset_redirect_start = exact_deletion;
    recreated_material_paths()[path] = exact_deletion;
  }
  asset_library().set(path, {m, m->version, std::hash<std::string>{}(text)});
  return m;
}

/* ---------------------------------------------------------- texture assets (ADR 0017) */

std::string save_texture_text(ProceduralTexture &t) {
  Out os;
  os << "blendity_texture 1\n";
  const std::unordered_map<const Mesh *, int> no_meshes;
  WriteReflector wr(os, no_meshes);
  t.reflect(wr);
  return os.str();
}

bool load_texture_text(const std::string &text, ProceduralTexture &t) {
  LineReader is{text.data(), text.data() + text.size()};
  std::string_view line;
  if (!is.next(line) || tokenize(line).empty() || tokenize(line)[0] != "blendity_texture") return false;
  const std::unordered_map<int, MeshPtr> no_meshes;
  ReadReflector rr(no_meshes);
  while (is.next(line)) {
    auto tk = tokenize(line);
    if (tk.empty()) continue;
    rr.values[tk[0]] = std::vector<std::string>(tk.begin() + 1, tk.end());
  }
  t.reflect(rr);
  t.version++;  // (not touch(): a first load happens inside a material's texture resolve, which must not bump the generation)
  return true;
}

namespace {
std::atomic<uint64_t> texture_registry_generation{1};
struct TexEntry {
  ProceduralTexturePtr t;
  uint64_t saved_version = 0;
};
std::unordered_map<std::string, TexEntry> &texture_library() {
  static std::unordered_map<std::string, TexEntry> lib;
  return lib;
}

ProceduralTexturePtr read_texture_asset(const std::string &path) {
  std::string text;
  if (!fs::read_file(resolve_asset_path(path), text)) return nullptr;
  auto texture = std::make_shared<ProceduralTexture>();
  if (!load_texture_text(text, *texture)) return nullptr;
  texture->name = fs::stem(path);
  texture->asset_path = path;
  return texture;
}
}  // namespace

uint64_t texture_assets_generation() { return texture_registry_generation.load(std::memory_order_relaxed); }

ProceduralTexturePtr texture_asset(const std::string &path_in) {
  if (path_in.empty()) return nullptr;
  const std::string path = follow_redirects(asset_key(path_in));
  if (path.empty()) return nullptr;
  auto &lib = texture_library();
  auto it = lib.find(path);
  if (it != lib.end()) return it->second.t;
  const auto t = read_texture_asset(path);
  if (t) {
    lib.emplace(path, TexEntry{t, t->version});
    ++texture_registry_generation;
  }
  return t;
}

std::vector<ProceduralTexturePtr> texture_assets_for_browser(const std::vector<std::string> &paths) {
  auto &lib = texture_library();
  std::vector<ProceduralTexturePtr> result(paths.size());
  std::unordered_map<std::string, size_t> pending;
  std::vector<std::string> keys;
  std::vector<std::pair<size_t, size_t>> missing;
  for (size_t i = 0; i < paths.size(); ++i) {
    std::string key = follow_redirects(asset_key(paths[i]));
    if (key.empty()) continue;
    const auto loaded = lib.find(key);
    if (loaded != lib.end()) {
      result[i] = loaded->second.t;
      continue;
    }
    const auto [entry, added] = pending.emplace(key, keys.size());
    if (added) keys.push_back(std::move(key));
    missing.emplace_back(i, entry->second);
  }
  std::vector<ProceduralTexturePtr> decoded(keys.size());
  // Workers read and decode independent assets. Redirects, aliases and cache publication
  // stay on the caller so every reference to one asset keeps the same identity.
  if (!keys.empty())
    JobSystem::global().parallel_for((int64_t)keys.size(), 8, [&](int64_t begin, int64_t end) {
      for (int64_t i = begin; i < end; ++i) decoded[(size_t)i] = read_texture_asset(keys[(size_t)i]);
    });
  for (size_t i = 0; i < keys.size(); ++i)
    if (decoded[i]) {
      lib.emplace(keys[i], TexEntry{decoded[i], decoded[i]->version});
      ++texture_registry_generation;
    }
  for (const auto &[row, index] : missing) result[row] = decoded[index];
  return result;
}

ProceduralTexturePtr create_texture_asset(const ProceduralTexture &src, const std::string &path_in) {
  const std::string path = asset_key(path_in);
  /* A texture made again under a name that was renamed or deleted this session: that name is its own again. */
  auto &red = asset_redirects();
  red.erase(std::remove_if(red.begin(), red.end(), [&](const AssetRedirect &r) { return path_under(path, r.from); }), red.end());
  auto t = std::make_shared<ProceduralTexture>(src);
  t->asset_path = path;
  if (t->name.empty() || t->name == "Texture") t->name = fs::stem(path);
  const std::string file = resolve_asset_path(path);
  fs::make_dirs(fs::parent(file));
  if (!fs::write_file(file, save_texture_text(*t))) return nullptr;
  if (texture_library().count(path)) procedural_texture_cache_forget(path);
  texture_library()[path] = {t, t->version};
  ++texture_registry_generation;
  return t;
}

size_t save_dirty_texture_assets() {
  size_t n = 0;
  for (auto &kv : texture_library()) {
    TexEntry &e = kv.second;
    if (!e.t || e.t->version == e.saved_version) continue;
    if (fs::write_file(resolve_asset_path(kv.first), save_texture_text(*e.t))) {
      e.saved_version = e.t->version;
      n++;
    }
  }
  return n;
}

const std::vector<std::pair<std::string, ProceduralTexturePtr>> &loaded_texture_assets() {
  static std::vector<std::pair<std::string, ProceduralTexturePtr>> out;
  static uint64_t signature = ~0ull;
  uint64_t sig = texture_library().size();
  for (auto &kv : texture_library()) sig += ((uint64_t)(uintptr_t)kv.second.t.get() ^ std::hash<std::string>()(kv.first)) * 0x9E3779B97F4A7C15ull;
  if (sig == signature) return out;
  signature = sig;
  out.clear();
  for (auto &kv : texture_library())
    if (kv.second.t) out.push_back({kv.first, kv.second.t});
  std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  return out;
}

size_t retarget_texture_assets(const std::string &from_in, const std::string &to_in) {
  const std::string from = asset_key(from_in), to = asset_key(to_in);
  auto &lib = texture_library();
  std::vector<std::pair<std::string, TexEntry>> moved;
  for (auto it = lib.begin(); it != lib.end();) {
    if (path_under(it->first, from)) {
      moved.push_back({to + it->first.substr(from.size()), it->second});
      it = lib.erase(it);
    }
    else ++it;
  }
  for (auto &kv : moved) {
    if (kv.second.t) {
      kv.second.t->asset_path = kv.first;
      if (fs::extension(kv.first) == ".ptex") kv.second.t->name = fs::stem(kv.first);
    }
    lib[kv.first] = kv.second;
  }
  if (!moved.empty()) {
    procedural_texture_cache_clear();  // outputs are cached by path
    ++texture_registry_generation;
  }
  return moved.size();
}

size_t forget_texture_assets(const std::string &path_in) {
  const std::string path = asset_key(path_in);
  auto &lib = texture_library();
  size_t n = 0;
  for (auto it = lib.begin(); it != lib.end();) {
    if (path_under(it->first, path)) {
      it = lib.erase(it);
      n++;
    }
    else ++it;
  }
  if (n) {
    procedural_texture_cache_clear();
    ++texture_registry_generation;
  }
  return n;
}

void clear_texture_assets() {
  texture_library().clear();
  ++texture_registry_generation;
  procedural_texture_cache_clear();
}

std::string material_history_path(const Material &m) {
  return follow_redirects(asset_key(m.asset_path), m.asset_redirect_start);
}

void refresh_native_material_assets(const std::function<void(const Material &, uint64_t)> &updated) {
  skipped_preloads.clear();
  for (const auto &[path, entry] : asset_library().entries()) {
    if (!entry.m || entry.m->foreign) continue;
    Material &m = *entry.m;
    const uint64_t previous = entry.saved_version ? entry.saved_version : entry.fallback_version;
    if (m.version != previous) continue;  // preserve intentional edits, including edits to a scene copy
    std::string text;
    if (!fs::read_file(resolve_asset_path(path), text)) continue;
    const size_t hash = std::hash<std::string>{}(text);
    if (entry.saved_version && entry.disk_hash == hash) continue;
    Material fresh;
    fresh.live_link_id.clear();
    if (!load_material_text(text, fresh)) continue;
    if (!fresh.live_link_id.empty()) asset_library().bind_identity(entry, fresh);
    fresh.live_link_id = m.live_link_id;
    fresh.live_link_id_persisted = m.live_link_id_persisted;
    fresh.live_link_id_conflicted = m.live_link_id_conflicted;
    fresh.name = fs::stem(path);
    fresh.asset_path = path;
    fresh.asset_redirect_start = m.asset_redirect_start;
    fresh.version = std::max(previous, fresh.version) + 1;
    m = std::move(fresh);
    entry.saved_version = m.version;
    entry.disk_hash = hash;
    updated(m, previous);
  }
}

size_t save_dirty_material_assets() {
  size_t n = 0;
  for (const auto &kv : asset_library().entries()) {
    const AssetEntry &e = kv.second;
    if (!e.m || e.m->version == e.saved_version) continue;
    if (e.m->foreign) continue;  // (round 371: Unity's own file stays Unity's - an edit lasts the session; Save As keeps it)
    const std::string path = resolve_asset_path(kv.first);
    const std::string text = save_material_text(*e.m, true);
    std::string current;
    const bool missing = !fs::exists(path);
    if (!missing && (!e.saved_version || !fs::read_file(path, current) || std::hash<std::string>{}(current) != e.disk_hash)) {
      if (e.saved_version || e.m->version != e.fallback_version)
        Log::warn("Material changed on disk. Use Materials > Duplicate as Asset to keep local edits: %s", kv.first.c_str());
      continue;
    }
    if (missing ? restore_missing_material(path, text) : fs::write_file(path, text)) {
      e.disk_hash = std::hash<std::string>{}(text);
      e.saved_version = e.m->version;
      e.m->live_link_id_persisted = true;
      n++;
    }
    else if (e.saved_version || e.m->version != e.fallback_version)
      Log::warn("Could not save %s. Use Materials > Duplicate as Asset to keep local edits.", kv.first.c_str());
  }
  return n;
}

void reconcile_live_link_material_ids(Scene &scene) {
  std::unordered_map<std::string_view, Material *> owners;
  scene.for_each([&](GameObject &object) {
    const auto *renderer = object.get<MeshRenderer>();
    if (!renderer) return;
    for (const auto &material : renderer->materials) {
      if (!material || material->live_link_id.empty()) continue;
      // Count ownership claims even when an earlier pass already fenced one claimant.
      const auto [owner, first] = owners.try_emplace(material->live_link_id, material.get());
      if (!first && owner->second != material.get()) {
        owner->second->live_link_id_conflicted = true;
        material->live_link_id_conflicted = true;
      }
    }
  });
}

void relink_material_assets(Scene &scene, bool take_scene_values) {
  BL_ZONE("relink_material_assets");
  const auto &lib = asset_library().entries();
  scene.for_each([&](GameObject &g) {
    auto *mr = g.get<MeshRenderer>();
    if (!mr) return;
    for (MaterialPtr &m : mr->materials) {
      if (!m || m->asset_path.empty()) continue;
      const std::string path = asset_key(m->asset_path);
      const std::string key = take_scene_values ? material_history_path(*m) : current_material_path(path);
      if (key.empty()) {  // its file was deleted: a scene material now
        m->asset_path.clear();
        continue;
      }
      m->asset_path = key;
      auto it = lib.find(key);
      if (it == lib.end()) {
        MaterialPtr loaded = load_material_asset_at(key);  // from disk if it's there
        if (!loaded) {
          if (!take_scene_values) m->asset_redirect_start = current_material_redirect_start(key);
          asset_library().set(key, {m, 0, 0, m->version});  // a missing file: this copy becomes the asset (saved on the next save)
          continue;
        }
        it = lib.find(key);
      }
      const MaterialPtr &shared = it->second.m;
      if (shared != m) {
        if (!take_scene_values && !shared->live_link_id_persisted && m->live_link_id_persisted &&
            !m->live_link_token().empty()) asset_library().bind_identity(it->second, *m);
        if (take_scene_values && shared->asset_redirect_start > m->asset_redirect_start) {
          // Package revival can remove a deletion redirect while a pre-deletion snapshot still exists.
          m->asset_path.clear();
          continue;
        }
        if (take_scene_values && shared->version != m->version) {
          /* An undo / redo brought back other values: the asset takes them. */
          const uint64_t v = std::max(shared->version, m->version) + 1;
          const auto asset_id = shared->live_link_id;
          const bool persisted = shared->live_link_id_persisted;
          const bool conflicted = shared->live_link_id_conflicted;
          *shared = *m;
          shared->live_link_id = asset_id;
          shared->live_link_id_persisted = persisted;
          shared->live_link_id_conflicted = conflicted;
          shared->version = v;
        }
        m = shared;
      }
    }
  });
  reconcile_live_link_material_ids(scene);
}

/* An undo or redo state being set aside (task 0081): its slots linked to a .mat get copies of their own. Restoring the
 * other state writes its values into the shared asset; without copies that would change this one too, and a redo
 * would bring back the undone values. */
void detach_material_assets(Scene &scene) {
  std::unordered_map<const Material *, MaterialPtr> copies;  // (slots sharing one material share its copy, as clone does)
  scene.for_each([&](GameObject &g) {
    auto *mr = g.get<MeshRenderer>();
    if (!mr) return;
    for (MaterialPtr &m : mr->materials) {
      if (!m || m->asset_path.empty()) continue;
      MaterialPtr &copy = copies[m.get()];
      if (!copy) copy = std::make_shared<Material>(*m);
      m = copy;
    }
  });
}

void clear_material_assets() {
  skipped_preloads.clear();
  asset_library().clear();
  asset_redirects().clear();
  recreated_material_paths().clear();
}

const std::vector<std::pair<std::string, MaterialPtr>> &loaded_material_assets() {
  return asset_library().catalog();
}

size_t retarget_material_assets(const std::string &from_in, const std::string &to_in) {
  const std::string from = asset_key(from_in), to = asset_key(to_in);
  if (from.empty() || from == to) return 0;
  auto &lib = asset_library();
  asset_redirects().push_back({from, to, ++asset_redirect_sequence});
  std::vector<std::pair<std::string, AssetEntry>> moved;
  for (auto it = lib.entries().begin(); it != lib.entries().end();) {
    if (path_under(it->first, from)) {
      moved.push_back({to + it->first.substr(from.size()), it->second});
      it = lib.erase(it);
    }
    else ++it;
  }
  for (auto &kv : moved) {
    if (kv.second.m) {
      kv.second.m->asset_path = kv.first;
      if (fs::extension(kv.first) == ".mat") kv.second.m->name = fs::stem(kv.first);  // Unity: the file name is the name
    }
    lib.set(kv.first, kv.second);
  }
  return moved.size();
}

size_t forget_material_assets(const std::string &path_in) {
  const std::string path = asset_key(path_in);
  auto &lib = asset_library();
  asset_redirects().push_back({path, std::string(), ++asset_redirect_sequence});
  size_t n = 0;
  for (auto it = lib.entries().begin(); it != lib.entries().end();) {
    if (path_under(it->first, path)) {
      if (it->second.m) it->second.m->asset_path.clear();
      it = lib.erase(it);
      n++;
    }
    else ++it;
  }
  return n;
}

size_t reload_foreign_materials(const std::string &under_in, std::vector<MaterialPtr> *changed_out, const std::set<std::string> *only,
                                std::vector<MaterialPtr> *reread) {
  const std::string under = asset_key(under_in);
  if (!foreign_loader()) return 0;
  size_t changed = 0;
  for (const auto &kv : asset_library().entries()) {
    const AssetEntry &e = kv.second;
    if (!e.m || !(under.empty() || path_under(kv.first, under)) || (only && !only->count(kv.first))) continue;
    /* A scene's copy standing in for a file that was missing when the scene opened: once the file is there and
     * foreign, it is the file that counts, as at any open (review 485: the import's end left such a copy as it was, and
     * the next save wrote it over the Unity .mat just unpacked). A Blendity .mat that came back is not this function's. */
    const bool stand_in = !e.m->foreign && e.saved_version == 0;
    if (!e.m->foreign && !stand_in) continue;
    std::string text;
    if (!fs::read_file(resolve_asset_path(kv.first), text)) continue;
    if (stand_in && !(foreign_probe() && foreign_probe()(text))) continue;
    Material fresh;
    fresh.name = fs::stem(kv.first);
    if (!foreign_loader()(text, kv.first, fresh)) continue;
    fresh.name = fs::stem(kv.first), fresh.asset_path = kv.first, fresh.foreign = true;
    fresh.asset_redirect_start = e.m->asset_redirect_start;  // Same asset, with its values replaced by the file.
    fresh.live_link_id = e.m->live_link_id;
    fresh.live_link_id_persisted = e.m->live_link_id_persisted;
    fresh.live_link_id_conflicted = e.m->live_link_id_conflicted;
    if (reread) reread->push_back(e.m);  // historical copies can differ even when the library asset matches the file
    if (!stand_in && save_material_text(fresh) == save_material_text(*e.m)) continue;  // (read as before: nothing to tell its users)
    const uint64_t version = std::max(e.m->version, fresh.version) + 1;
    *e.m = fresh;
    e.m->version = version;
    e.saved_version = version;  // (a foreign file is never written back)
    changed++;
    if (changed_out) changed_out->push_back(e.m);
  }
  return changed;
}

size_t revive_asset_paths(const std::string &under_in) {
  const std::string under = asset_key(under_in);
  if (under.empty()) return 0;
  /* (A mark on a folder `under` lies in goes too - the list has no way to say "deleted, except this" - so what else
   * was deleted with that folder is, from here on, a missing file like any other: nothing loads it.) */
  auto &red = asset_redirects();
  const size_t before = red.size();
  red.erase(std::remove_if(red.begin(), red.end(),
                           [&](const AssetRedirect &r) { return r.to.empty() && (path_under(r.from, under) || path_under(under, r.from)); }),
            red.end());
  return before - red.size();
}

bool scene_compression_available() {
#ifdef BL_WITH_ZSTD
  return true;
#else
  return false;
#endif
}

std::string scene_file_bytes(const Scene &scene) {
  std::string text = save_scene_text(scene, true);
  if (text.empty()) return {};
#ifdef BL_WITH_ZSTD
  if (scene.compress) {
    /* Level 3, as Blender's writefile.cc (ZSTD_COMPRESSION_LEVEL). */
    std::string packed(ZSTD_compressBound(text.size()), '\0');
    size_t n = ZSTD_compress(packed.data(), packed.size(), text.data(), text.size(), 3);
    if (!ZSTD_isError(n)) {
      packed.resize(n);
      return packed;
    }
  }
#endif
  return text;
}

bool save_scene(const Scene &scene, const std::string &path) {
  const auto bytes = scene_file_bytes(scene);
  return !bytes.empty() && fs::write_file(path, bytes);
}

static bool read_scene_file(const std::string &path, std::string &text, bool &compressed, std::string &error) {
  BL_ZONE("read_scene_file");
  if (!fs::read_file(path, text)) {
    error = "Cannot read " + path;
    return false;
  }
  /* Zstandard frame magic 28 B5 2F FD: a compressed scene. */
  compressed = text.size() >= 4 && (uint8_t)text[0] == 0x28 && (uint8_t)text[1] == 0xB5 && (uint8_t)text[2] == 0x2F &&
                          (uint8_t)text[3] == 0xFD;
  if (compressed) {
#ifdef BL_WITH_ZSTD
    unsigned long long size = ZSTD_getFrameContentSize(text.data(), text.size());
    if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN || size > (1ull << 34)) {
      error = "Corrupt compressed scene " + path;
      return false;
    }
    std::string plain((size_t)size, '\0');
    size_t n = ZSTD_decompress(plain.data(), plain.size(), text.data(), text.size());
    if (ZSTD_isError(n)) {
      error = std::string("Cannot decompress scene: ") + ZSTD_getErrorName(n);
      return false;
    }
    plain.resize(n);
    text.swap(plain);
#else
    error = "This scene is Zstandard-compressed; this build has no zstd (needs Blender's libraries)";
    return false;
#endif
  }
  return true;
}

bool validate_migration_scene(const std::string &file, std::string &error) {
  std::string text;
  bool compressed = false;
  if (!read_scene_file(file, text, compressed, error)) return false;
  if (text.find("blendity_scene 1\n") != 0 && text.find("blendity_scene 1\r\n") != 0)
    return error = "Unsupported Blendity scene version.", false;
  const auto start = text.find("\nscene \"");
  if (start == text.npos || text.find('"', start + 8) >= text.find('\n', start + 8))
    return error = "Missing or incomplete scene record.", false;
  Scene scene;
  return load_scene_text(text, scene, error);
}

bool load_scene(const std::string &path, Scene &scene, std::string &error) {
  std::string text;
  bool compressed = false;
  if (!read_scene_file(path, text, compressed, error)) return false;
  if (!load_scene_text(text, scene, error)) return false;
  scene.path = path;
  scene.compress = compressed;  // keep saving it the way it was (Blender does too)
  return true;
}

size_t retarget_scene_files(const std::string &dir, const std::string &from_in, const std::string &to_in) {
  const std::string from = asset_key(from_in), to = asset_key(to_in);
  if (from.empty() || from == to) return 0;
  size_t changed = 0;
  for (const DirEntry &de : fs::list(dir)) {
    const std::string p = fs::join(dir, de.name);
    if (de.is_dir) {
      changed += retarget_scene_files(p, from, to);
      continue;
    }
    if (fs::extension(de.name) != ".scene") continue;
    std::string text, err;
    bool compressed = false;
    if (!read_scene_file(p, text, compressed, err)) continue;
    /* "from" exactly, or "from/..." for a folder; written quoted by save_scene_text. */
    const std::string a = quote(from), b_ = quote(to);
    const std::string fa = a.substr(0, a.size() - 1) + "/", fb = b_.substr(0, b_.size() - 1) + "/";
    const std::string ha = a.substr(0, a.size() - 1) + "#", hb = b_.substr(0, b_.size() - 1) + "#";  // a texture's output
    /* Round 417: the replacements outside the binary mesh chunks (a path's bytes inside one would be geometry). */
    const std::vector<std::pair<size_t, size_t>> spans = scene_binary_spans(text);
    size_t n = 0, done = 0;
    std::string joined;
    auto text_part = [&](size_t b, size_t e) {
      std::string part = text.substr(b, e - b);
      for (const auto &rep : {std::make_pair(a, b_), std::make_pair(fa, fb), std::make_pair(ha, hb)})
        for (size_t at = part.find(rep.first); at != std::string::npos; at = part.find(rep.first, at + rep.second.size())) {
          part.replace(at, rep.first.size(), rep.second);
          n++;
        }
      joined += part;
    };
    for (const auto &span : spans) {
      text_part(done, span.first);
      joined.append(text, span.first, span.second - span.first);
      done = span.second;
    }
    text_part(done, text.size());
    if (!n) continue;
    text.swap(joined);
    std::string out = text;
#ifdef BL_WITH_ZSTD
    if (compressed) {
      std::string packed(ZSTD_compressBound(text.size()), '\0');
      const size_t k = ZSTD_compress(packed.data(), packed.size(), text.data(), text.size(), 3);
      if (ZSTD_isError(k)) continue;
      packed.resize(k);
      out.swap(packed);
    }
#endif
    if (fs::write_file(p, out)) changed++;
  }
  return changed;
}

/* ---------------------------------------------------------------- OBJ */

std::vector<MeshPtr> import_obj(const std::string &text, std::string &error) {
  std::vector<MeshPtr> out;
  std::vector<Vec3> verts;
  MeshPtr cur;
  std::unordered_map<uint32_t, uint32_t> remap;
  std::string pending_name = "Imported";
  bool smooth = false;
  auto start_mesh = [&]() {
    if (cur && cur->face_count() > 0) out.push_back(cur);
    cur = std::make_shared<Mesh>();
    cur->name = pending_name;
    cur->smooth = smooth;
    remap.clear();
  };
  std::istringstream is(text);
  std::string line;
  int lineno = 0;
  std::vector<uint32_t> face;
  while (std::getline(is, line)) {
    lineno++;
    if (line.size() < 2) continue;
    if (line[0] == 'v' && line[1] == ' ') {
      const char *p = line.c_str() + 2;
      char *end;
      float x = std::strtof(p, &end), y = std::strtof(end, &end), z = std::strtof(end, &end);
      verts.push_back({-x, y, z});  // right-handed -> left-handed
    }
    else if ((line[0] == 'o' || line[0] == 'g') && line[1] == ' ') {
      pending_name = line.substr(2);
      while (!pending_name.empty() && (pending_name.back() == '\r' || pending_name.back() == ' ')) pending_name.pop_back();
      start_mesh();
    }
    else if (line[0] == 's' && line[1] == ' ') {
      smooth = line.compare(2, 3, "off") != 0 && line.compare(2, 1, "0") != 0;
      if (cur) cur->smooth = smooth;
    }
    else if (line[0] == 'f' && line[1] == ' ') {
      if (!cur) start_mesh();
      face.clear();
      for (const std::string &tok : split_ws(line.substr(2))) {
        long idx = std::strtol(tok.c_str(), nullptr, 10);
        if (idx < 0) idx = (long)verts.size() + idx + 1;
        if (idx <= 0 || idx > (long)verts.size()) {
          error = strprintf("line %d: bad vertex index", lineno);
          return {};
        }
        uint32_t g = (uint32_t)(idx - 1);
        auto it = remap.find(g);
        if (it == remap.end()) it = remap.emplace(g, cur->add_vert(verts[g])).first;
        face.push_back(it->second);
      }
      if (face.size() >= 3) {
        std::reverse(face.begin(), face.end());  // mirroring flips winding
        cur->add_face(face.data(), face.size());
      }
    }
  }
  if (cur && cur->face_count() > 0) out.push_back(cur);
  for (auto &m : out) m->touch();
  if (out.empty()) error = "No faces found in OBJ";
  return out;
}

std::string export_obj(const std::vector<std::pair<const Mesh *, Mat4>> &meshes) {
  Out os;
  os << "# Exported by Blendity (left-handed Y-up converted to OBJ right-handed Y-up)\n";
  size_t base = 1;
  for (auto &[m, mat] : meshes) {
    os << "o " << m->name << "\n";
    for (const Vec3 &p : m->positions) {
      Vec3 w = mat.point(p);
      os << "v " << F{-w.x} << ' ' << F{w.y} << ' ' << F{w.z} << '\n';
    }
    os << "s " << (m->smooth ? "1" : "off") << "\n";
    for (size_t f = 0; f < m->face_count(); f++) {
      os << "f";
      for (int k = (int)m->face_size(f) - 1; k >= 0; k--) os << " " << base + m->face_verts(f)[k];
      os << "\n";
    }
    base += m->vert_count();
  }
  return os.str();
}

}  // namespace bl
