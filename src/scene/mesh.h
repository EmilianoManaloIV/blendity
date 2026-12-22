// SPDX-License-Identifier: GPL-2.0-or-later
// Polygon mesh using Blender's own memory layout (blender/source/blender/
// makesdna/DNA_mesh_types.h): a flat `positions` array, `face_offsets`
// (face i spans corners [face_offsets[i], face_offsets[i+1])) and
// `corner_verts`. N-gons are first-class, like Blender; triangulation only
// happens for rendering, like Unity's MeshFilter would require.
// Theory: Fundamentals of Computer Graphics ch. 12.1 "Triangle Meshes".
#pragma once

#include "../core/edit_epoch.h"
#include "../core/math.h"
#include "../render/raster.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bl {

struct SkinPose;  // skin_render.h (round 518)

/* A named vertex group (Blender's vertex groups, ADR 0024): one weight per vertex, 0 = not in the group. */
struct VertexGroup {
  std::string name;
  std::vector<float> weights;
};

/* A shape key (Blender) / blend shape (Unity, FBX) / morph target (glTF) / vertex morph (MMD), task 0135: a named
 * offset of every vertex from the basis; a renderer's weight adds that much of it, before any modifier (the skin
 * included). Sparse in files, dense here. A key whose size isn't the vertex count (the mesh's topology edited since)
 * is skipped. */
struct ShapeKey {
  std::string name;
  std::vector<Vec3> delta;  // one per vertex
};

/* A colour attribute (ADR 0152, task 0525; Blender's colour attributes, Unity's Mesh.colors): a named layer of linear
 * RGBA, one per vertex (Point) or one per face corner (Corner, so a seam can change colour sharply). A layer that no
 * longer matches the mesh is dropped, never read (Mesh::color_fits): a Point layer by its size; a Corner layer also by
 * `corners`, the corner list it belongs to - an operator that rebuilt the corners (even to the same count) didn't carry
 * it, so its colours would land on the wrong corners. */
struct ColorAttribute {
  enum class Domain : uint8_t { Point, Corner };
  std::string name = "Color";
  Domain domain = Domain::Point;
  std::vector<Vec4> rgba;
  std::vector<uint32_t> corners;  // (Corner only) the mesh's corner_verts these colours were made for
};

struct MeshRenderer;
/* Task 0533: Mesh::render_vertex_colors without the cache (any thread). False, `out` empty, without a render layer. */
bool render_vertex_colors_into(const struct Mesh &m, const RenderMesh &rm, std::vector<Vec4> &out);

/* Round 406: the mesh as it would be with its open shape edit folded - the basis as the positions, the edited key's
 * delta what the positions hold over it; the mesh itself when no shape is open. Exporters and Live Link read this, so
 * a file never carries a shape half folded. */
struct Mesh shape_edit_folded(const struct Mesh &m);
/* The renderer's shape keys on `positions` (the basis's), and a hash of the weights in use (0: none). */
void apply_shape_keys(const struct Mesh &m, const MeshRenderer *mr, std::vector<Vec3> &positions, bool view = false);
uint64_t shape_key_hash(const struct Mesh &m, const MeshRenderer *mr, bool view = false);  // (view: the camera view's weights added, round 339)

/* What a Mesh works out about itself and keeps (task 0185 moved them here, unchanged, from Mesh's private part): the
 * render meshes, the edge table, the topology snapshot and the tables built per topology. A plain copy carries them
 * (a mesh copied for a drag keeps following in place, ADR 0034); a copy made inside a MeshCopyBare scope leaves them
 * behind - an operator's copy whose topology changes would only throw them away (a 50k-face mesh's were most of its
 * copy). */
struct MeshCacheFields {
  struct VertexFaces {
    std::vector<uint32_t> offsets, faces;
  };

 protected:
  /* Task 0099: what corner_normals last worked out for a render cache (from the positions that cache drew), so an
   * in-place update works out again only what a drag moved. */
  struct NormalState {
    uint64_t topo = 0;
    bool flat = false, valid = false;
    std::vector<Vec3> fnormal, fweighted, cnormal;  // per face; per face (smooth only); per corner
    std::vector<uint32_t> vfirst;                   // per vertex: the render vertex of its first corner
    /* A copy starts empty (a mesh copied for an edit doesn't carry it, nor pay for it): its first in-place frame
     * works the whole mesh out again and keeps it from there. */
    NormalState() = default;
    NormalState(const NormalState &) {}
    NormalState &operator=(const NormalState &) {
      reset();
      return *this;
    }
    void reset() {
      topo = 0;
      flat = valid = false;
      std::vector<Vec3>().swap(fnormal), std::vector<Vec3>().swap(fweighted), std::vector<Vec3>().swap(cnormal);
      std::vector<uint32_t>().swap(vfirst);
    }
    bool fits(uint64_t topology, bool is_flat, size_t faces, size_t corners) const {
      return valid && topo == topology && flat == is_flat && fnormal.size() == faces && cnormal.size() == corners &&
             (is_flat || fweighted.size() == faces);
    }
    size_t bytes() const {
      return (fnormal.capacity() + fweighted.capacity() + cnormal.capacity()) * sizeof(Vec3) + vfirst.capacity() * 4;
    }
  };
  /* What the render and edge caches were built from besides positions (ADR 0034): when a new `version` has the
   * same, they can follow in place. `topology_serial()` changes whenever this does. */
  struct Topology {
    size_t verts = 0;
    std::vector<uint32_t> face_offsets, corner_verts;
    std::vector<Vec2> uvs;
    std::vector<int32_t> face_material;
    std::vector<uint8_t> face_smooth;
    std::vector<int32_t> face_group;  // (task 0238: a hidden face has no triangles)
    std::vector<uint64_t> seams, sharp_edges, loose_edges;
    bool smooth = false, seams_sharp = false;
    float smooth_angle = 180.0f;
  };
  mutable Topology topo_;
  mutable uint64_t topo_version_ = 0, topo_serial_ = 0;
  /* The manifold edges' two sides, for smooth fans (corner_normals): built once per topology, not every call. */
  struct EdgeSides {
    uint32_t sf, sca, scb, tf, tca, tcb;
    bool hard;  // marked sharp, or a seam when seams are sharp, or a face beside it shaded flat
  };
  mutable std::vector<EdgeSides> sides_;
  mutable uint64_t sides_topo_ = 0;
  mutable std::vector<uint32_t> vside_off_, vside_;  // sides_ at each vertex (CSR), per topology (task 0099)
  mutable uint64_t vside_topo_ = 0;
  mutable NormalState nstate_[2];
  /* Where each face's triangles start in a build (n - 2 per face, in face order), and whether any face has more than
   * three corners: per topology, for retriangulate(). */
  mutable VertexFaces vf_;
  mutable uint64_t vf_topo_ = 0;
  mutable std::vector<uint32_t> tri_start_;
  mutable bool tri_big_ = false;
  mutable uint64_t tri_topo_ = 0;
  mutable uint64_t edges_topo_ = 0;
  mutable std::vector<std::pair<uint32_t, uint32_t>> edges_;
  mutable uint64_t edges_version_ = 0;
  /* One cache per variant (0 = as shaded, 1 = forced flat for Edit Mode) so a
   * renderer holding pointers to one never sees it rebuilt as the other. */
  mutable RenderMesh cache_[2];
  mutable uint64_t cache_version_[2] = {0, 0};
  mutable bool cache_tangents_[2] = {false, false};
  mutable uint64_t cache_deform_[2] = {0, 0};
  mutable uint64_t cache_topo_[2] = {0, 0};
  mutable bool cache_flat_[2] = {false, false};
  mutable bool cache_approx_[2] = {false, false};  // tangents made the quick way while following a drag
  mutable bool cache_split_[2] = {false, false};   // (round 470) corners got render vertices of their own in place: a build would share them again
  mutable std::vector<uint32_t> corner_rv_[2];  // each corner's render vertex in cache_[i]
  /* Round 518 (ADR 0146): cache_[i] holds the rest render mesh posed by the skin (Mesh::skin_pose) - its triangles are
   * the rest's (which build of it: skin_build_, which state: skin_rest_), its vertices the kernel's; skin_rv_ is each
   * render vertex's mesh vertex. A cache made this way never moves in place (cache_topo_ is left 0). */
  mutable bool cache_skinned_[2] = {false, false};
  mutable uint64_t skin_build_[2] = {0, 0}, skin_rest_[2] = {0, 0};
  mutable std::vector<uint32_t> skin_rv_[2];
  /* What both caches' full builds share (task 0185: an Edit Mode operator rebuilt the flat one and the shaded one in
   * the same frame, each from scratch): the triangles (three corners and the face each, in face order) per version,
   * and the corners at each vertex (CSR, in corner order) per topology. */
  struct BuildShare {
    std::vector<uint32_t> tess;
    uint64_t tess_version = 0, tess_deform = 0;
    std::vector<uint32_t> cv_off, cv_by, cv_face;  // (cv_face: each listed corner's face)
    uint64_t cv_topo = 0;
    /* A copy starts empty, as NormalState does: made again from the data in a fraction of a build, not worth copying
     * with every mesh (a drag's copy, an undo snapshot). */
    BuildShare() = default;
    BuildShare(const BuildShare &) {}
    BuildShare &operator=(const BuildShare &) {
      std::vector<uint32_t>().swap(tess), std::vector<uint32_t>().swap(cv_off), std::vector<uint32_t>().swap(cv_by);
      std::vector<uint32_t>().swap(cv_face);
      tess_version = tess_deform = cv_topo = 0;
      return *this;
    }
    size_t bytes() const { return (tess.capacity() + cv_off.capacity() + cv_by.capacity() + cv_face.capacity()) * 4; }
  };
  mutable BuildShare share_;
  /* Round 508 (task 0492, part D): which vertices a run of deform_version bumps moved, when the one who bumped said so
   * (Mesh::note_moved) - a sculpt dab. The render cache then compares only those vertices to what it drew instead of
   * all of them. Entry `to` is the deform_version after that bump; entries are consecutive, and a bump nobody noted
   * breaks the chain (the cache falls back to the whole scan). A copy starts without it, as NormalState does. */
  struct MovedLog {
    struct Entry {
      uint64_t to = 0;
      std::vector<uint32_t> ids;
    };
    std::vector<Entry> entries;
    size_t ids = 0;  // (the ids held, over all entries)
    MovedLog() = default;
    MovedLog(const MovedLog &) {}
    MovedLog &operator=(const MovedLog &) {
      entries.clear(), ids = 0;
      return *this;
    }
  };
  mutable MovedLog moved_log_;
  /* Task 0533: the render colour layer per render vertex (Mesh::render_vertex_colors), keyed on the render mesh's
   * build, the mesh's version and the layer - one slot per render cache variant, as cache_[2], so a renderer holding
   * one variant's colours never sees them refilled for the other (review of round 545b: the flat Edit Mode variant and
   * the shaded one took turns in one vector under a render job's reads). A copy starts empty, as NormalState does. */
  struct ColourCache {
    std::vector<Vec4> rgba;
    uint64_t build = 0, version = ~0ull;
    int layer = -2;
    ColourCache() = default;
    ColourCache(const ColourCache &) {}
    ColourCache &operator=(const ColourCache &) {
      std::vector<Vec4>().swap(rgba);
      build = 0, version = ~0ull, layer = -2;
      return *this;
    }
  };
  mutable ColourCache colour_cache_[2];
};

/* While one is open on this thread, a copied Mesh starts with empty caches (see MeshCacheFields). */
inline thread_local bool g_mesh_copy_bare = false;
struct MeshCopyBare {
  bool was = g_mesh_copy_bare;
  MeshCopyBare() { g_mesh_copy_bare = true; }
  ~MeshCopyBare() { g_mesh_copy_bare = was; }
};

/* Round 518 (review): Mesh::skin_pose's holder. A copy made under MeshCopyBare - an operator's, or a worker's that builds
 * its own render meshes (Bake Textures, a lightmap bake, an export) - starts without it, as it starts without the
 * caches: it never reaches the rest mesh the editor's frames pose from. */
struct SkinPoseRef {
  std::shared_ptr<const SkinPose> p;
  SkinPoseRef() = default;
  SkinPoseRef(const SkinPoseRef &o) : p(g_mesh_copy_bare ? nullptr : o.p) {}
  SkinPoseRef(SkinPoseRef &&) = default;
  SkinPoseRef &operator=(const SkinPoseRef &o) {
    p = g_mesh_copy_bare ? nullptr : o.p;
    return *this;
  }
  SkinPoseRef &operator=(SkinPoseRef &&) = default;
  SkinPoseRef &operator=(std::shared_ptr<const SkinPose> q) {
    p = std::move(q);
    return *this;
  }
  const SkinPose *operator->() const { return p.get(); }
  const SkinPose &operator*() const { return *p; }
  explicit operator bool() const { return p != nullptr; }
};

struct MeshCaches : MeshCacheFields {
  MeshCaches() = default;
  MeshCaches(const MeshCaches &o) : MeshCacheFields(g_mesh_copy_bare ? MeshCacheFields() : static_cast<const MeshCacheFields &>(o)) {}
  MeshCaches(MeshCaches &&) = default;
  MeshCaches &operator=(const MeshCaches &o) {
    MeshCacheFields::operator=(g_mesh_copy_bare ? MeshCacheFields() : static_cast<const MeshCacheFields &>(o));
    return *this;
  }
  MeshCaches &operator=(MeshCaches &&) = default;
};

struct Mesh : MeshCaches {
  std::shared_ptr<const MaterialContacts> contacts;  // derived, discarded on edit
  std::string name = "Mesh";
  std::vector<Vec3> positions;
  std::vector<uint32_t> face_offsets{0};  // size faces + 1
  std::vector<uint32_t> corner_verts;
  bool smooth = false;  // Blender's "Shade Smooth" / Unity's smoothing angle
  /* Blender 4.1+ "Smooth by Angle": with smooth shading, edges sharper than
   * this (degrees) stay hard. 180 = fully smooth. */
  float smooth_angle = 180.0f;

  /* --- attributes (Blender stores these as named attributes on the mesh) --- */
  /* Corner-domain UV map ("UVMap"); empty = mesh has no UVs. Unity: Mesh.uv. */
  std::vector<Vec2> uvs;
  /* Face-domain material slot index ("material_index"); empty = all slot 0.
   * Unity: one sub-mesh per material. */
  std::vector<int32_t> face_material;
  /* UV seams as sorted edge keys (lo << 32 | hi) - Blender's ".uv_seam" edge attribute. */
  std::vector<uint64_t> seams;
  /* Face-domain smooth shading (Blender stores the inverse, "sharp_face"); empty =
   * every face follows `smooth`. Shade Smooth / Flat on selected faces fills it. */
  std::vector<uint8_t> face_smooth;
  /* Hard edges as sorted edge keys (Blender: Mark Sharp, "sharp_edge"): smooth
   * shading stops at them. */
  std::vector<uint64_t> sharp_edges;
  /* UV seams also act as hard edges (a Unity-style habit; Blender keeps them apart). */
  bool seams_sharp = false;
  /* Edges with no face (Blender's wire / loose edges), sorted edge keys: what
   * extruding a lone vertex makes. Edit Mode selects and extrudes them like
   * any edge; edge_cache() includes them; extruding one gives a face. */
  std::vector<uint64_t> loose_edges;
  /* Sculpt Mode's mask (task 0238; ZBrush's mask, Blender's "mask" attribute): a float per vertex, 0 free, 1 held;
   * empty = no mask. Every brush's weight is multiplied by 1 - mask. Saved with the mesh ("mk" lines); a mask stroke
   * is a delta undo step written in place, as a brush stroke is (ADR 0074). */
  std::vector<float> sculpt_mask;
  /* Polygroups (task 0238; ZBrush's): a group number per face, empty = every face group 0. A negative value is a
   * hidden face keeping its group as -(group + 1): hidden faces leave the render mesh (and with it the picture, the
   * id plane and the brush). Part of the topology the render caches follow. Saved with the mesh ("pg" lines). */
  std::vector<int32_t> face_group;
  /* Vertex groups (task 0045, ADR 0024). Operators that renumber vertices keep them through remove_loose_verts;
   * Mirror, Array and Join copy them; anything else that changes the vertex count leaves them the wrong size, and
   * the editor (and the modifier stack) then carry them over from the mesh before by position
   * (meshops::transfer_vertex_groups). */
  std::vector<VertexGroup> vertex_groups;
  std::vector<ShapeKey> shape_keys;  // (task 0135)
  /* Round 406: while a shape key is being edited (MeshRenderer::edit_shape), the positions the mesh had before the
   * key went onto them - kept in the mesh so undo and redo carry it with the positions; empty otherwise. Never in a
   * file: the editor folds the edit before a save. */
  std::vector<Vec3> edit_basis;
  std::string edit_shape;  // the key the edit is for (the MeshRenderer carries it too, for the Inspector and undo)
  bool edit_show_full = false;  // Edit Mode or Sculpt on this mesh: the open key shown in full, not at its weight
  /* Custom normals (task 0149): an artist's shading normals, one per vertex (empty: none) - an anime face's smoothed
   * or proxy-transferred normals, or a file's own when they differ from the recomputed ones. They replace what
   * corner_normals works out (smooth, flat, sharp edges); saved with the mesh, carried through edits by position
   * like shape keys. */
  std::vector<Vec3> custom_normals;
  /* --- colour attributes (ADR 0152, task 0525) ---
   * Point layers travel as vertex_groups do (copy_vertex_weights, remove_loose_verts, Mirror / Array / Join, and by
   * position through meshops::transfer_vertex_groups); Corner layers as uvs do. normalize() drops a layer of the wrong
   * size. active_color is the painted layer, render_color the shown and exported one; -1: none. */
  std::vector<ColorAttribute> color_attributes;
  int active_color = -1, render_color = -1;
  /* The layers prune_colors (or Join / Separate) dropped since the editor last looked, as "'name' (per vertex|corner)":
   * the editor reports them, so an edit never loses paint silently. Never saved. */
  std::vector<std::string> dropped_colors;
  bool color_fits(const ColorAttribute &c) const {
    if (c.domain == ColorAttribute::Domain::Point) return c.rgba.size() == positions.size();
    return c.rgba.size() == corner_verts.size() && c.corners == corner_verts;
  }
  /* A new layer of `domain`, every element `fill`, belonging to the mesh as it is (ADR 0152). */
  ColorAttribute make_color(const std::string &name, ColorAttribute::Domain domain, Vec4 fill) const;
  int find_color(const std::string &name) const;
  /* The layer to render or export, when it fits (nullptr: none). */
  const ColorAttribute *render_colors() const;
  /* Task 0533: the render layer per render vertex of `rm` (one of this mesh's render meshes) - a Point layer's colour, a
   * Corner layer's mean over the corners that share the render vertex; nullptr without a render layer. Kept while the
   * build, the version and the layer stay. Not for worker threads (it fills a cache): they use
   * render_vertex_colors_into. */
  const std::vector<Vec4> *render_vertex_colors(const RenderMesh &rm) const;
  /* Drops layers that no longer fit their domain (Corner ones only, unless points_too) and keeps active / render in
   * range. */
  void prune_colors(bool points_too = true);
  /* After a vertex renumbering (`remap`: old -> new, UINT32_MAX gone; `new_count` vertices left; corner_verts already
   * remapped): Point colours that fitted follow, Corner ones keep their corners (ADR 0152). */
  void remap_color_vertices(const std::vector<uint32_t> &remap, size_t new_count);
  /* Face f's corner layers (the UVs and Corner colours that fit) reversed, as its corners are when its winding flips. */
  void reverse_corner_layers(size_t f);
  int find_shape(const std::string &name) const;
  int find_group(const std::string &group) const;
  bool groups_fit() const;               // every group has one weight per vertex
  bool keys_fit() const;                 // every shape key has one offset per vertex (round 357)
  bool custom_normals_fit() const { return !custom_normals.empty() && custom_normals.size() == positions.size(); }
  void copy_vertex_weights(uint32_t from);  // a weight for a vertex just added as a copy of `from`
  void add_loose_edge(uint32_t a, uint32_t b);
  /* Drops loose edges that a face now uses, or whose vertices are gone. */
  void prune_loose_edges();

  size_t vert_count() const { return positions.size(); }
  size_t face_count() const { return face_offsets.size() - 1; }
  size_t corner_count() const { return corner_verts.size(); }
  uint32_t face_size(size_t f) const { return face_offsets[f + 1] - face_offsets[f]; }
  const uint32_t *face_verts(size_t f) const { return corner_verts.data() + face_offsets[f]; }
  bool has_uvs() const { return !uvs.empty() && uvs.size() == corner_verts.size(); }
  int material_of(size_t f) const { return f < face_material.size() ? face_material[f] : 0; }
  int material_count() const;  // highest slot index + 1
  static uint64_t edge_key(uint32_t a, uint32_t b) { return a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a; }
  bool is_seam(uint32_t a, uint32_t b) const;
  void set_seam(uint32_t a, uint32_t b, bool on);
  bool is_sharp(uint32_t a, uint32_t b) const;
  void set_sharp(uint32_t a, uint32_t b, bool on);
  bool smooth_of(size_t f) const { return f < face_smooth.size() ? face_smooth[f] != 0 : smooth; }
  bool any_smooth() const;  // any face shaded smooth
  /* Task 0238: the mask and the polygroups. */
  bool mask_fits() const { return !sculpt_mask.empty() && sculpt_mask.size() == positions.size(); }
  int group_of(size_t f) const {
    const int32_t g = f < face_group.size() ? face_group[f] : 0;
    return g < 0 ? -(g + 1) : g;
  }
  static constexpr int32_t kMaxGroup = 1 << 30;  // (a group number from a file is clamped to this)
  bool face_hidden(size_t f) const { return f < face_group.size() && face_group[f] < 0; }
  bool any_hidden() const;
  void set_face_hidden(size_t f, bool hidden);
  void set_face_smooth(size_t f, bool on);  // fills face_smooth from `smooth` the first time

  void clear();
  uint32_t add_vert(Vec3 p) { positions.push_back(p); return (uint32_t)positions.size() - 1; }
  void add_face(std::initializer_list<uint32_t> verts);
  /* uv may be null (zeros are added when the mesh has a UV map); mat < 0 = slot 0. */
  void add_face(const uint32_t *verts, size_t n, const Vec2 *uv = nullptr, int mat = -1);
  /* Keeps attribute arrays the right size after topology edits. */
  void sync_attributes();

  Vec3 face_normal(size_t f) const;  // Newell's method, robust for n-gons
  Vec3 face_center(size_t f) const;
  AABB bounds() const;
  size_t edge_count() const;
  /* Unique undirected edges (v0 < v1). */
  void edges(std::vector<std::pair<uint32_t, uint32_t>> &out) const;
  size_t memory_bytes() const;

  /* Triangulated, render-ready cache. Rebuilt lazily when `version` changes.
   * Vertices are split where normals or UVs differ (like a Unity mesh). When only the positions changed since it
   * was built - an Edit Mode drag, a deforming modifier - it follows them in place instead (ADR 0034): the same
   * triangles and the same picture as a rebuild, without the cost. */
  const RenderMesh &render_mesh(bool force_flat = false) const;
  bool render_cache_warm(bool force_flat = false) const;  // (round 418: the next render_mesh returns at once)
  /* Same, plus MikkTSpace tangents for normal mapping (blender/intern/mikktspace). */
  const RenderMesh &render_mesh_tangents(bool force_flat = false) const;
  /* Round 520: the triangles of the mesh as it is (three corners and the face each, in face order), triangulated from its own
   * positions: for a reader that needs only where the surface is (a ray, a snap) - on a posed skin, not the render mesh, which
   * would run the CPU skin kernel. */
  const std::vector<uint32_t> &tessellation() const;
  /* Unique edges, cached per version (wireframe & edit-mode overlays). */
  const std::vector<std::pair<uint32_t, uint32_t>> &edge_cache() const;
  /* The faces at each vertex, in face order (faces[offsets[v]] to faces[offsets[v + 1]], a face listed once per
   * corner on the vertex), kept per topology: what a drag looks edges up in every frame (task 0087). Like the other
   * caches, for the main thread: not safe to call from jobs while the mesh changes. */
  const VertexFaces &vertex_faces() const;
  void touch() {
    contacts.reset();
    version++;
    edit_epoch::bump();  // (ADR 0115: the views' scene hash)
  }
  /* After a drag (ADR 0034): tangents that followed it the quick way (Lengyel's, while the render mesh moved in
   * place) are made again with MikkTSpace on the next read, as a rebuild would. Changes how the mesh is drawn, not
   * what it is: `version` stays (an F9 adjustment and modifier caches still hold), `looks` moves (the views redraw).
   * True when there was something to settle. */
  bool settle() const;
  /* Whether a render mesh's tangents are the quick ones (settle() redoes them). */
  bool tangents_approximate() const { return cache_approx_[0] || cache_approx_[1]; }
  /* Round 470: what settle() puts right - quick tangents, or corners split one by one while the mesh moved in place. */
  bool needs_settle() const;  // (round 518: and the skin's rest mesh, which follows a shape key in place)
  /* Drops the render and edge caches: the next render_mesh() builds from scratch (tests compare the two). */
  void forget_caches() const;
  /* The caches of `before`, when this mesh (an operator's bare copy of it, MeshCopyBare) still has its topology:
   * what a plain copy would have carried, so the render meshes follow the moved positions in place. False (nothing
   * taken) when the topology differs. */
  bool adopt_caches(const Mesh &before);
  uint64_t version = 1;
  /* An id of its own: a copy gets a new one (task 0088: a render cache's `shape` is this mesh at this version). */
  struct Uid {
    uint64_t v = next();
    Uid() = default;
    Uid(const Uid &) noexcept : v(next()) {}
    Uid &operator=(const Uid &) noexcept {
      v = next();
      return *this;
    }
    static uint64_t next() noexcept;
  };
  Uid uid;
  /* Bumped by settle(): the same mesh, drawn a little differently (the views' scene hash mixes it in). */
  mutable uint64_t looks = 0;
  /* Bumped instead of `version` when only the positions changed (a deforming modifier, ADR 0022): the
   * render mesh then moves its vertices in place rather than being rebuilt. Code that caches positions
   * on `version` alone must check this too. */
  uint64_t deform_version = 0;
  /* Round 518 (ADR 0146): on an evaluated mesh whose last modifier is a Skin, the pose it was skinned by and the mesh
   * before the skin. While it holds for this version and deform_version, render_mesh() is the rest's render mesh
   * posed by skin_render_vertices - normals and tangents turned by the bones, as Unity does - not this mesh's own
   * built or moved in place. Set by GameObject::evaluated_mesh only; anything that changes the mesh ends it. */
  SkinPoseRef skin_pose;
  /* Round 519: whether skin_pose holds for this mesh as it is now (the kernel's own checks) - what the card's skin pass
   * asks, so a posed mesh is never given the CPU's render mesh to find out. */
  bool skin_pose_holds() const;
  /* Call right after `deform_version++` for a bump that moved only `ids` (any order, repeats fine): the render mesh then
   * follows by looking at those vertices alone. Not calling it is always safe (the render mesh scans every vertex). */
  void note_moved(const std::vector<uint32_t> &ids);
  /* Changes whenever what the render and edge caches are built from besides positions changes (ADR 0034): faces,
   * UVs, materials, smoothing, seams and sharp edges. Caches elsewhere key on it too (the GPU cage's edge colours). */
  uint64_t topology_serial() const;

 private:
  /* Per-corner shading normals (flat, smooth, smooth by angle, sharp edges): what render_mesh splits by. `keep`
   * receives the faces' normals and the result, for corner_normals_moved. */
  void corner_normals(bool flat, std::vector<Vec3> &out, NormalState *keep = nullptr) const;
  /* The same after only `faces` (ascending) moved: their normals and the corners at their vertices are worked out
   * again, each sum in corner_normals' order, so the result is the same to the bit. `verts` receives those vertices.
   * False when `st` isn't from this topology and shading, or too much moved (the caller then does the whole mesh). */
  bool corner_normals_moved(NormalState &st, bool flat, const std::vector<uint32_t> &faces, std::vector<uint32_t> &verts) const;
  Vec3 face_weighted(size_t f) const;  // the face's area-weighted normal (Newell), as corner_normals sums it
  void build_vertex_sides() const;
  /* The faces with a vertex whose position differs from the one cache ci drew, ascending. */
  struct BoundsGrowth {  // (round 508) the render mesh's old box grown by the moved vertices' new positions - the new box when `exact`
    bool exact = false;
    AABB box;
  };
  void moved_faces(int ci, std::vector<uint32_t> &faces, BoundsGrowth *grown = nullptr) const;
  /* The vertices noted as moved since cache ci was made (note_moved), without repeats; false when the notes don't cover
   * every bump since (the caller scans all vertices). */
  bool noted_moved(int ci, std::vector<uint32_t> &verts) const;
  AABB positions_bounds() const;  // bounds(), on every thread (a render cache's bounds follow a sculpt dab)
  /* Positions and corner normals into cache ci's render vertices: every corner, or only those at `verts`. The changed
   * render vertices are added to `changed`. A corner whose normal no longer matches its render vertex (the build
   * would split it) gets a render vertex of its own, appended (round 470, ADR 0124): `split` lists those corners,
   * whose index slots split_slots() then rewrites. False when the cache's indices don't fit the mesh. */
  bool write_corners(int ci, const std::vector<Vec3> &cnormal, std::vector<uint32_t> &changed, std::vector<uint32_t> &split) const;
  bool write_corners_at(int ci, const std::vector<Vec3> &cnormal, const std::vector<uint32_t> &verts, std::vector<uint32_t> &changed,
                        std::vector<uint32_t> &split) const;
  void split_slots(int ci, const std::vector<uint32_t> &split) const;
  /* Round 470: the quick tangents (update_in_place's) of the render vertices at `verts` alone, each summed over its
   * triangles in the whole pass's order (the same bits); those whose tangent changed are added to `changed`. */
  void quick_tangents_at(int ci, const std::vector<uint32_t> &verts, std::vector<uint32_t> &changed) const;
  void record_moved(RenderMesh &rm, std::vector<uint32_t> &changed, const std::vector<uint32_t> &faces) const;
  /* A full build's render vertices and triangles (corner_rv: each corner's render vertex): on every thread (task 0109),
   * or the serial build before it (the tests compare). */
  void build_render_vertices(RenderMesh &rm, const std::vector<Vec3> &cnormal, bool uv, std::vector<uint32_t> &corner_rv) const;
  void corners_by_vertex() const;                     // share_'s corner table, made when this topology hasn't it
  void edges_by_corners(std::vector<std::pair<uint32_t, uint32_t>> &out) const;  // edges()'s table, from them
  void render_vertices_serial(RenderMesh &rm, const std::vector<Vec3> &cnormal, bool uv, std::vector<uint32_t> &corner_rv) const;
  /* corner_normals' three smooth modes for the corners `at` one vertex (corner, face), into st.cnormal. */
  using CornerFaces = std::vector<std::pair<uint32_t, uint32_t>>;
  void smooth_fans_at(NormalState &st, uint32_t v, const CornerFaces &at, float cos_limit, std::vector<uint32_t> &parent,
                      std::vector<Vec3> &sum) const;
  void smooth_vertex_at(NormalState &st, const CornerFaces &at) const;
  void smooth_by_angle_at(NormalState &st, const VertexFaces &vf, uint32_t v, const CornerFaces &at) const;
  /* The render mesh follows new positions (a deform, or an edit that moved vertices only): positions, normals and
   * the triangulation of quads and n-gons rewritten in place. False when the split pattern no longer holds (a full
   * build then). */
  bool update_in_place(int ci, bool flat) const;
  /* Round 518: cache ci as the rest's render mesh posed by skin_pose (with tangents when asked); null when the pose
   * doesn't hold for this mesh now (the usual build or move then). */
  const RenderMesh *skinned_render_mesh(int ci, bool force_flat, bool tangents) const;
  void build_edge_sides() const;
  /* `moved`: the faces (ascending) with a vertex that moved (null: all of them); the others keep their triangles. */
  bool retriangulate(RenderMesh &rm, const std::vector<uint32_t> &crv, const std::vector<uint32_t> *moved) const;
};

using MeshPtr = std::shared_ptr<Mesh>;

/* What the meshes' caches cost, process-wide - every thread and every editor (task 0083: the Profiler, the stress
 * suite and tests read it): how
 * often a mesh was copied for an edit, its render mesh built from scratch or moved in place, its tangents and
 * its edge table built, and the milliseconds each took. Subtract two readings for what happened in between. */
struct MeshCounts {
  uint64_t copies = 0, full_builds = 0, in_place = 0, tangent_builds = 0, edge_builds = 0;
  uint64_t partial_normals = 0;  // task 0099: in-place moves whose normals were worked out only around what moved
  double ms_copies = 0, ms_full_builds = 0, ms_in_place = 0, ms_tangents = 0, ms_edges = 0;
  double ms_in_place_normals = 0, ms_in_place_tangents = 0;  // round 468: inside ms_in_place - the move's normals, and its tangents (a normal-mapped mesh's)
  uint64_t normal_faces = 0;  // round 508: faces whose normals the in-place moves worked out (a partial move: those around what moved; else every face)
  double ms_in_place_scan = 0, ms_in_place_retri = 0, ms_in_place_bounds = 0;  // round 508: inside ms_in_place - finding the moved faces, splitting them again, the bounds
  /* Round 468: in-place moves refused (the render mesh is then built whole, and its tangents with it) - and, of
   * them, the ones refused because a render vertex's corners no longer share a normal (the build would split it). */
  uint64_t in_place_refused = 0, in_place_split = 0;  // (in_place_split, since round 470: corners given a render vertex of their own in place)
  uint64_t settled = 0;  // (round 470: Mesh::settle calls that had something to put right)
  uint64_t skinned = 0;  // (round 518: render meshes posed by the skin kernel, ADR 0146)
  double ms_skinned = 0;
  MeshCounts operator-(const MeshCounts &o) const;
};
MeshCounts mesh_counts();

/* Copy-on-write: returns a uniquely owned mesh, cloning if shared. This is
 * Blender's implicit sharing (blender/source/blender/blenlib/BLI_implicit_sharing.hh)
 * and is what makes undo snapshots cheap. */
MeshPtr &mesh_make_mutable(MeshPtr &m);
/* A new copy of `m` (counted in MeshCounts::copies, as mesh_make_mutable's are). */
MeshPtr mesh_copy(const Mesh &m);
/* The same without the caches (MeshCopyBare): for an edit about to change the topology. */
MeshPtr mesh_copy_bare(const Mesh &m);

/* ------------------------------------------------------------- Primitives */
/* Tests: render meshes built the way before task 0109 (one thread), to compare the threaded build with. */
void mesh_serial_build_for_test(bool on);
void mesh_whole_tangents_for_test(bool on);  // (round 470: update_in_place writes every quick tangent, as before it)
/* Round 470: the share of a mesh's faces that may have moved for the normals to be worked out around them alone
 * (above it: the whole pass). Returns the share it replaces. */
float mesh_partial_share(float share);

/* Equivalent to blender/source/blender/bmesh/operators/bmo_primitive.cc and
 * Unity's GameObject > 3D Object menu. All are sized like Unity primitives. */
namespace primitives {
MeshPtr cube(float size = 1.0f);
MeshPtr plane(float size = 10.0f, int subdivisions = 10);
MeshPtr quad(float size = 1.0f);
MeshPtr uv_sphere(float radius = 0.5f, int segments = 24, int rings = 16);
MeshPtr ico_sphere(float radius = 0.5f, int subdivisions = 2);
/* Blender 5.3's Quad Sphere (round 535): 6 * segments^2 quads. segments clamps to [1, 500], a bad radius to 0.5;
 * method 0 = Even Area, 1 = Even Angle. */
MeshPtr quad_sphere(float radius = 0.5f, int segments = 4, int method = 0);
int quad_sphere_segments(int requested);  // the count quad_sphere builds: [1, 500]
MeshPtr cylinder(float radius = 0.5f, float height = 2.0f, int segments = 24);
/* Unity's Capsule (round 367): a cylinder capped by half spheres, `height` tall overall (2 m, 1 m across). */
MeshPtr capsule(float radius = 0.5f, float height = 2.0f, int segments = 24, int rings = 16);
MeshPtr cone(float radius = 0.5f, float height = 1.0f, int segments = 24);
MeshPtr torus(float major = 0.5f, float minor = 0.2f, int major_seg = 32, int minor_seg = 16);
MeshPtr grid(float size, int nx, int nz);
/* The Utah teapot (Newell's Bezier patches), base at the origin; res = quads per patch side. */
MeshPtr teapot(float height = 1.2f, int res = 8);
}  // namespace primitives

/* --------------------------------------------------------------- Operators */
/* The "Edit Mode" toolset. Each mirrors a Blender operator. */
namespace meshops {
/* An explicit edge selection for the edge tools. Normally an edge counts as
 * selected when both its vertices are, so two opposite sides of a quad would
 * select all four. In edge select mode Blender keeps edges themselves; while
 * a scope is alive, every tool that reads edges from vert_sel uses this set
 * (Mesh::edge_key values) instead. */
struct EdgeSelectionScope {
  explicit EdgeSelectionScope(const std::unordered_set<uint64_t> *edges);
  ~EdgeSelectionScope();
  EdgeSelectionScope(const EdgeSelectionScope &) = delete;
  EdgeSelectionScope &operator=(const EdgeSelectionScope &) = delete;
  const std::unordered_set<uint64_t> *previous;
};
bool edge_selected(uint32_t a, uint32_t b, const std::vector<uint8_t> &vert_sel);
/* Catmull-Clark subdivision (Blender: Subdivision Surface modifier,
 * blender/source/blender/blenkernel/intern/subdiv_mesh.cc via OpenSubdiv). */
Mesh subdivide_catmull_clark(const Mesh &in);
/* Midpoint subdivision without smoothing (Blender: Subdivide, simple). */
Mesh subdivide_simple(const Mesh &in);
/* Several levels at once, configured like Blender's Subdivision Surface
 * modifier. Blendity's parallel Catmull-Clark by default; OpenSubdiv (when
 * built with Blender's libraries) on request, for meshes without UV seams. */
Mesh subdivide(const Mesh &in, int levels, bool smooth);
void set_subdiv_opensubdiv(bool on);  // stress tests compare both
bool subdiv_opensubdiv_available();
/* Fan/ear triangulation (blender/source/blender/bmesh/operators/bmo_triangulate.cc). */
void triangulate(Mesh &m);
/* One face's triangles as local corner indices (3 per triangle). */
void triangulate_face_local(const Mesh &m, size_t f, std::vector<uint32_t> &local);
void flip_normals(Mesh &m);
/* Reset XForm. Refuse singular scales before detaching a shared mesh. */
bool apply_rotation_scale(MeshPtr &mesh, Quat rotation, Vec3 scale);
/* Uniform-grid spatial hashing. grid_cell takes a coordinate already divided by the cell size;
 * cells are 64-bit and clamped (NaN -> 0) and keys hash in unsigned arithmetic, so far points
 * over tiny cells can't overflow (undefined behaviour). Equal keys only share a bucket. */
inline int64_t grid_cell(double scaled) {
  if (!finite_bits(scaled)) return scaled > 0 ? (int64_t)4e18 : scaled < 0 ? (int64_t)-4e18 : 0;  // NaN: 0 (bit test: /fp:fast)
  const double c = std::floor(scaled);
  return (int64_t)std::max(-4e18, std::min(4e18, c));
}
inline uint64_t grid_key(int64_t x, int64_t y, int64_t z) {
  return ((uint64_t)x * 73856093u) ^ (((uint64_t)y * 19349663u) << 21) ^ (((uint64_t)z * 83492791u) << 42);
}
/* Merge vertices closer than `dist` using a spatial hash
 * (blender/source/blender/bmesh/operators/bmo_removedoubles.cc). Returns removed count. */
size_t merge_by_distance(Mesh &m, float dist);
/* Only the selected vertices (Blender: Merge > By Distance); `unselected`: they may also weld onto unselected ones. */
size_t merge_by_distance_selected(Mesh &m, float dist, const std::vector<uint8_t> &vert_sel, bool unselected = false);
/* Same result, O(n^2) reference implementation (used by stress tests). */
size_t merge_by_distance_naive(Mesh &m, float dist);
/* Region extrude of selected faces along their averaged normal
 * (blender/source/blender/bmesh/operators/bmo_extrude.cc). Selection is
 * updated to the new cap faces. */
void extrude_faces(Mesh &m, std::vector<uint8_t> &face_sel, float distance);
/* Individual inset of selected faces (Blender: Inset Faces, individual). */
void inset_faces(Mesh &m, std::vector<uint8_t> &face_sel, float amount);
/* Removes selected faces and any vertices left unused. */
void delete_faces(Mesh &m, const std::vector<uint8_t> &face_sel);
/* Removes vertices not referenced by faces; returns the old->new remap. */
std::vector<uint32_t> remove_loose_verts(Mesh &m);
/* How `to`'s vertices take vertex groups from `from` (vertex_groups.cpp): three old vertices and their weights per new
 * vertex. Kept by a modifier while its input and output topology stay (in_key, out_key). */
struct GroupTransferMap {
  uint64_t in_key = 0, out_key = 0;
  std::vector<uint32_t> src;  // 3 per vertex of `to`
  std::vector<Vec3> bary;
};
uint64_t topology_key(const Mesh &m);
void group_transfer_map(const Mesh &from, const Mesh &to, GroupTransferMap &map);
void apply_group_map(const GroupTransferMap &map, const Mesh &from, Mesh &to);
/* Vertex groups onto `to` from `from` (ADR 0024): by index when the topology is the same, otherwise by position: a
 * vertex where one of from's was takes its weights, any other the weights interpolated at the nearest point of from's
 * surface (a new mid-edge vertex gets the average of the edge's ends). */
void transfer_vertex_groups(const Mesh &from, Mesh &to);
/* Shape keys likewise (task 0135): carried across an edit that renumbered or added vertices, offsets interpolated. */
bool shape_keys_fit(const Mesh &m);
void transfer_shape_keys(const Mesh &from, Mesh &to);
/* Custom normals (task 0149) from `from` onto `to`, by position on from's surface (as shape keys are). */
void transfer_custom_normals(const Mesh &from, Mesh &to);
/* Colour attributes (ADR 0152, task 0525). Point layers go where vertex groups go: a Point layer of `to` the wrong size
 * (and, with restore_missing, one `to` lost altogether - a modifier that built a new mesh) is made again from from's
 * layer of that name through the groups' transfer map (by index when the topology is the same, interpolated by
 * position otherwise). Then layers that still don't fit go (prune_colors), their names added to to.dropped_colors. */
bool point_colors_need_carry(const Mesh &from, const Mesh &to, bool restore_missing);
void apply_color_map(const GroupTransferMap &map, const Mesh &from, Mesh &to, bool restore_missing);
void transfer_point_colors(const Mesh &from, Mesh &to, bool restore_missing);
/* An operator that built `to` anew from `from` (Voxel Remesh, Quad Remesh): Point layers come back by position; the
 * Corner layers sample the source surface per face. Invalid input layers are reported to the editor. */
void transfer_corner_colors(const Mesh &from, Mesh &to);
void carry_colors_rebuilt(const Mesh &from, Mesh &to);
/* Names of from's layers that aren't Point layers fitting it, as dropped_colors entries (Decimate, Remesh). */
void note_unkept_colors(const Mesh &from, Mesh &to);
/* Uniform Laplacian smoothing (blender/source/blender/modifiers/intern/MOD_smooth.cc). */
void smooth_laplacian(Mesh &m, float factor, int iterations, const std::vector<uint8_t> *vert_mask = nullptr);
/* Moves vertices along their normals by random amounts (for stress tests / noise). */
void randomize(Mesh &m, float amount, uint32_t seed);
std::vector<Vec3> vertex_normals(const Mesh &m);
/* Vertex adjacency in CSR form (offsets size n+1). */
void vertex_neighbors(const Mesh &m, std::vector<uint32_t> &offsets, std::vector<uint32_t> &neighbors);

/* --- edit-mode topology tools (blender/source/blender/bmesh/tools, editors/mesh) --- */
/* Vertices of the edge loop through edge (a, b): continues straight through
 * valence-4 vertices and along boundaries (Blender: Select Edge Loop, Alt+click). */
std::vector<uint32_t> edge_loop(const Mesh &m, uint32_t a, uint32_t b);
/* Loop Cut (Ctrl+R): splits the quad ring crossing edge (a, b) with `cuts`
 * parallel edge loops. factor slides a single cut along the edge from a.
 * Faces at the ends of the ring receive the new vertices (no T-junctions).
 * Returns the new vertices (Blender selects them). */
std::vector<uint32_t> loop_cut(Mesh &m, uint32_t a, uint32_t b, int cuts = 1, float factor = 0.5f);
/* Fill (F): one face from the selected vertices - a boundary loop/chain in
 * order, otherwise sorted around their best-fit plane. */
bool fill(Mesh &m, const std::vector<uint8_t> &vert_sel);
/* Merge > At Center (M): selected vertices weld into one at their centroid.
 * Renumbers vertices; returns how many were merged away. */
size_t merge_at_center(Mesh &m, const std::vector<uint8_t> &vert_sel);
/* Recalculate Outside (Shift+N): consistent winding, then outward. */
void recalc_normals_outside(Mesh &m);

/* --- edge and face tools (mesh_tools.cpp). Selections are updated to the result. --- */
/* Bevel the selected edges (both ends selected, two faces each). width is
 * measured along the neighbouring edges; segments > 1 rounds the profile.
 * Blender: Ctrl+B (bmesh_bevel.cc). */
bool bevel_edges(Mesh &m, std::vector<uint8_t> &vert_sel, std::vector<uint8_t> &face_sel, float width, int segments,
                 std::string *error = nullptr, bool clamp_overlap = true,  // Blender: Clamp Overlap
                 float profile = 0.5f);  // Blender's Profile: 0.5 round, 0.25 flat, toward 1 convex (square), toward 0 concave
/* Joins two selected face regions (removed) or two open edge loops with a
 * tube. Loops may differ in vertex count and face any direction: the second
 * loop is rotated onto the first's plane to match vertices, and segments > 1
 * curve the tube along the faces' normals (smooth scales the bend; path 0
 * auto, 1 outside as a handle, 2 inside as a tunnel). Regions
 * touching face to face are fused instead. Blender: Bridge Edge Loops. */
bool bridge(Mesh &m, std::vector<uint8_t> &vert_sel, std::vector<uint8_t> &face_sel, int segments, int twist, float smooth, int path = 0,
            std::string *error = nullptr);
/* Selected regions lying on another face (e.g. extruded onto it) merge into
 * it: the face gets a hole the shape of the region, or the region shrinks to
 * a ring around a smaller face, or both are welded when they match. */
bool fuse_contacts(Mesh &m, std::vector<uint8_t> &face_sel);
/* Cuts a hole through the object along the selected region's normal: the
 * outline is projected onto the face it exits through (at any angle), cut
 * out of it, and joined to the opening by a tube. Several exit faces use the
 * Boolean solver when available. */
bool push_through(Mesh &m, std::vector<uint8_t> &face_sel, int segments, std::string *error = nullptr);
size_t push_through_flat_exit_count();  // how many went through the several-coplanar-exit-faces path (tests)
/* SketchUp's Push/Pull on one face region, by `distance` along its normal
 * (negative pushes in):
 *  - sides whose neighbouring face lies in the moved wall's plane stretch
 *    that face instead of adding a wall, so a box top just moves and a
 *    face at the edge of a surface makes a clean notch or step;
 *  - pushed to the far side of the object: a hole, cut into the exit face
 *    at whatever angle it has (push_through);
 *  - pulled onto a face in front: every vertex lands on that face (tilted
 *    or not) and the two are joined (fuse_contacts).
 * merge_coplanar = false always adds walls (SketchUp's Ctrl: keep the face). */
enum class PushPullResult { Moved, Extruded, Hole, Joined };
struct PushPullLimits {
  float through = -1.0f;  // push distance that reaches the far side (-1: none)
  float contact = -1.0f;  // pull distance that reaches a face in front (-1: none)
  uint32_t contact_face = UINT32_MAX;
  float behind = -1.0f;   // nearest surface behind the region (pushes stop there unless they make a hole)
  float ahead = -1.0f;    // nearest surface in front (pulls stop there unless they join it)
  float behind_sweep = -1.0f;  // the same, from geometry inside the swept outline only
};
PushPullLimits push_pull_limits(const Mesh &m, const std::vector<uint8_t> &face_sel);
/* Push/Pull on several faces at once: each connected group of selected faces along its own normal,
 * or (individual) every selected face along its own. One group is plain push_pull. Groups that
 * can't move are skipped; false when none could. The selection ends on every moved face. */
bool push_pull_multi(Mesh &m, std::vector<uint8_t> &face_sel, float distance, bool merge_coplanar, bool individual,
                     PushPullResult *result = nullptr, std::string *error = nullptr);
bool push_pull(Mesh &m, std::vector<uint8_t> &face_sel, float distance, bool merge_coplanar = true,
               PushPullResult *result = nullptr, std::string *error = nullptr);
size_t subdivide_edges(Mesh &m, std::vector<uint8_t> &vert_sel, int cuts);  // Blender: Subdivide (edges only)
size_t dissolve_edges(Mesh &m, std::vector<uint8_t> &vert_sel);             // Blender: Dissolve Edges
size_t connect_vertices(Mesh &m, std::vector<uint8_t> &vert_sel);           // Blender: J (Connect Vertex Path)
size_t collapse_edges(Mesh &m, std::vector<uint8_t> &vert_sel);             // Blender: Collapse
/* More Blender operators (mesh_tools2.cpp). Selections follow the result. */
size_t poke_faces(Mesh &m, std::vector<uint8_t> &face_sel, float offset = 0.0f);       // Face > Poke Faces
size_t triangulate_faces(Mesh &m, std::vector<uint8_t> &face_sel);                     // Ctrl+T on a selection
size_t tris_to_quads(Mesh &m, std::vector<uint8_t> &face_sel, float max_angle_deg = 40.0f);  // Alt+J
size_t flip_faces(Mesh &m, const std::vector<uint8_t> &face_sel);                      // Normals > Flip (selected)
size_t duplicate_faces(Mesh &m, std::vector<uint8_t> &face_sel);                       // Shift+D: the copy is selected
size_t split_faces(Mesh &m, std::vector<uint8_t> &face_sel);                           // Y: detach from the rest
size_t dissolve_faces(Mesh &m, std::vector<uint8_t> &face_sel);                        // each region -> one n-gon
size_t dissolve_vertices(Mesh &m, std::vector<uint8_t> &vert_sel);                     // Dissolve Vertices
size_t extrude_individual(Mesh &m, std::vector<uint8_t> &face_sel, float distance);   // Extrude Individual Faces
void shrink_fatten(Mesh &m, const std::vector<uint8_t> &vert_sel, float distance);    // Alt+S
void to_sphere(Mesh &m, const std::vector<uint8_t> &vert_sel, float factor);          // Shift+Alt+S
void randomize(Mesh &m, const std::vector<uint8_t> &vert_sel, float amount, uint32_t seed = 1);
size_t edge_split(Mesh &m, std::vector<uint8_t> &vert_sel);                            // Edge Split (selected edges)
void select_linked(const Mesh &m, std::vector<uint8_t> &vert_sel);                     // Ctrl+L
void grow_selection(const Mesh &m, std::vector<uint8_t> &vert_sel, bool grow);         // Ctrl+Numpad +/-
void select_non_manifold(const Mesh &m, std::vector<uint8_t> &vert_sel);
size_t open_edge_count(const Mesh &m);  // edges with one face (round 331: a Volume material needs a closed mesh)
/* Blender's Select Similar > Coplanar: adds every face lying in the plane of a selected face (normals within
 * angle_deg, plane distance within dist, or a scale-relative tolerance when dist < 0). Returns the faces added. */
size_t select_coplanar(const Mesh &m, std::vector<uint8_t> &face_sel, float angle_deg = 1.0f, float dist = -1.0f);
std::vector<std::pair<uint32_t, uint32_t>> edge_ring_edges(const Mesh &m, uint32_t a, uint32_t b);  // Select Edge Ring
/* Blender's Set Origin reference points, in mesh space. Volume falls back to
 * Surface for open meshes (no enclosed volume), Surface to Median for meshes
 * without area. */
enum class OriginPoint { BoundsCenter, Median, SurfaceCenter, VolumeCenter, BoundsBottom };
Vec3 origin_point(const Mesh &m, OriginPoint mode);
void translate(Mesh &m, Vec3 offset);
/* Boolean (Blender: Boolean modifier, Manifold solver; needs Blender's
 * libraries). b is placed into a's object space by b_to_a. Both must be
 * closed manifolds; on failure a is unchanged and error explains why. */
/* Decimate (Blender: Decimate modifier, Collapse) via meshoptimizer: keeps
 * ratio of the triangles. Returns false (mesh unchanged) without it. */
bool decimate_available();
bool decimate(Mesh &m, float ratio);
enum class BooleanOp { Difference = 0, Union = 1, Intersect = 2 };
bool boolean_available();
bool boolean_op(Mesh &a, const Mesh &b, const Mat4 &b_to_a, BooleanOp op, std::string *error = nullptr);

/* Generative modifiers (blender/source/blender/modifiers/intern/MOD_mirror.cc,
 * MOD_array.cc, MOD_solidify_extrude.cc), in object space. */
void mirror(Mesh &m, bool x, bool y, bool z, float merge_dist);
void make_array(Mesh &m, int count, Vec3 relative_offset, Vec3 constant_offset, float merge_dist);
void solidify(Mesh &m, float thickness, float offset, bool even, bool rim);

/* Object and extrusion tools (mesh_tools3.cpp). */
/* Object > Join (Ctrl+J): src appended to dst, through xf (src's space into
 * dst's); slot_remap[i] is dst's material slot for src's slot i. */
/* join_keys (round 357): shape keys joined by name too - Join's and Fix Model's; the Z-fight check and Scatter merge
 * don't want every key times every vertex (review 357). */
struct ColorJoinNames {
  std::unordered_map<std::string, std::string> point, corner;
  std::unordered_set<std::string> reserved;
};
void append_mesh(Mesh &dst, const Mesh &src, const Mat4 &xf, const std::vector<int> &slot_remap = {}, bool join_keys = false, ColorJoinNames *names = nullptr);
/* Shape keys that move none of the mesh's vertices dropped (round 358: Separate by Shape Keys); returns how many. */
size_t drop_unmoving_keys(Mesh &m);
/* Separate > Selection: a new mesh of the selected faces (the caller deletes them from m). */
Mesh extract_faces(const Mesh &m, const std::vector<uint8_t> &face_sel);
/* Round 413: every part at once - part p the faces with face_part[f] == p, each with only its vertices, its groups and
 * keys remapped, the seams / sharp / wire edges it keeps: one pass over the mesh, however many parts. */
std::vector<Mesh> split_by_part(const Mesh &m, const std::vector<int> &face_part, size_t parts);
/* Separate > By Loose Parts: a part index per face; returns the number of parts. */
size_t loose_parts(const Mesh &m, std::vector<int> &face_part);
/* E on vertices / edges (Blender's extrude in vertex and edge select mode):
 * each selected edge grows a quad, each lone selected vertex a wire edge,
 * all still where they started (the editor then moves them). The selection
 * becomes the new vertices. Returns how many edges / vertices were extruded. */
size_t extrude_verts_edges(Mesh &m, std::vector<uint8_t> &vert_sel);
/* More of Blender's modifiers (modifiers.cpp), all in object space. */
bool bevel_modifier(Mesh &m, float width, int segments, float angle_limit_deg, std::string *error = nullptr, float profile = 0.5f);  // angle < 0: every edge
void triangulate_min(Mesh &m, int min_vertices);  // faces with at least this many corners (4 = quads too)
void wireframe(Mesh &m, float thickness, bool even, bool keep_original);
float fbm_noise(Vec3 p, int octaves, uint32_t seed);  // 0..1 value noise
/* direction: 0 normal, 1 X, 2 Y, 3 Z. */
void displace(Mesh &m, float strength, float midlevel, float scale, int direction, int octaves, uint32_t seed);
/* mode: 0 Twist, 1 Bend (degrees), 2 Taper, 3 Stretch (factor); axis 0 X, 1 Y, 2 Z; limits 0..1 of the extent. */
void simple_deform(Mesh &m, int mode, float amount, int axis, float lower, float upper);
/* shape: 0 Sphere, 1 Cylinder (around axis), 2 Cuboid; radius 0 = the average distance. */
void cast(Mesh &m, int shape, float factor, float radius, int axis);
/* Lathe: every edge (wire edges too) swept round the axis through the origin. */
void screw(Mesh &m, float angle_deg, int steps, float screw_offset, int axis, int iterations, bool merge, bool flip);
/* SketchUp-style n-gon editing (mesh_tools3.cpp). */
/* Inserts a vertex at lerp(a, b, t) into every face along edge a-b (UVs, seams
 * and sharp marks follow). t at either end returns that end. */
uint32_t split_edge(Mesh &m, uint32_t a, uint32_t b, float t);
/* The UV a new corner at p would need to lie in `face` without moving the texture (task 0436, ADR 0120): barycentric in
 * a triangle, bilinear-inverse in a convex planar quad, mean-value coordinates (Floater 2003) in any other n-gon (concave
 * ones too), all in the face's plane. A point off the face is moved onto its outline first. A face whose UV outline folds
 * or has no area (or whose own shape has none) answers the nearest corner's UV, so no UV is invented across a fold. Finite
 * for any finite stored UVs and any p (a NaN p answers a corner); (0,0) when the mesh has no UVs. */
Vec2 face_uv_at(const Mesh &m, size_t face, Vec3 p);
/* The affine map from space to UV fitted to a face's corners (least squares for n-gons): for corners that lie outside the
 * face (attach_face's arc, a stretched neighbour's moved corner), where face_uv_at would clamp. ok is false when the face
 * is degenerate, has no UV extent, or the map misses a corner by more than 5% of the face's UV size (curved or folded
 * charts). attach_face and the corners a stretched Push/Pull neighbour gains then fall back to face_uv_at (the outline
 * clamp); corners of a neighbour that merely slide keep their old UVs. */
struct UvAffine {
  Vec3 origin;
  Vec2 uv0;
  Vec3 gu, gv;  // the change of u / v per unit of distance, in the face's plane
  bool ok = false;
  Vec2 at(Vec3 p) const {
    const Vec3 d = p - origin;
    return Vec2(uv0.x + dot(d, gu), uv0.y + dot(d, gv));
  }
};
UvAffine face_uv_affine(const Mesh &m, size_t face);
/* The mesh's average texel density (UV length per unit of length: sqrt of UV area over surface area) over the faces that
 * have UV area; skip_face leaves one out (a face just added with zero UVs). 1 when no face has any. */
float uv_texel_density(const Mesh &m, size_t skip_face = SIZE_MAX);
/* Gives a face planar box-projected UVs: the two axes of the plane the face leans to most, scaled by density, anchored at
 * the origin so faces drawn side by side line up. Needs the mesh's UVs to exist (does nothing otherwise). */
void project_face_uvs(Mesh &m, size_t face, float density);
/* Splits face f along a new edge between two of its corners (not neighbours). */
bool split_face(Mesh &m, size_t f, uint32_t va, uint32_t vb);
/* The connected faces lying in face f's plane (SketchUp treats them as one face). */
void coplanar_region(const Mesh &m, size_t f, float angle_deg, std::vector<uint8_t> &face_sel);
/* Edges whose two faces are coplanar (and share a material). */
std::unordered_set<uint64_t> coplanar_edges(const Mesh &m, float angle_deg);
/* Blender: Limited Dissolve. Coplanar faces become one n-gon; corners on a
 * straight run vanish. Returns how many edges and vertices went. */
/* face_mask: only within those faces (edges between two of them; corners only they use). */
/* guard (task 0438; after a Draw and in Solve Mesh): uv_safe merges only across edges whose two faces have the same UVs at
 * both ends (no seam, no marked sharp edge) and drops a straight-run corner only where its UVs run straight too; protect
 * lists edges (Mesh::edge_key) that stay, and the corners on them. */
struct DissolveGuard {
  bool uv_safe = false;
  const std::unordered_set<uint64_t> *protect = nullptr;
};
size_t dissolve_limited(Mesh &m, float angle_deg = 1.0f, const std::vector<uint8_t> *face_mask = nullptr, const DissolveGuard *guard = nullptr);
/* A tolerance relative to the mesh (task 0438): rel x the mesh size (half the bounding diagonal of its finite vertices: what `length(bounds().extent())` and `mesh_scale` measure), never under 8 float
 * steps at the farthest coordinate (a mesh far from the origin cannot tell closer points apart), and never zero. The old
 * `rel * max(1, size)` was absolute below size 1: a mesh 1e-4 across had a tolerance bigger than itself. */
float relative_eps(const Mesh &m, float rel = 1e-4f);
/* Task 0438 (ADR 0120): the geometry an operator built tidied (mesh_tools.cpp). New vertices (those at a position `old` did
 * not have, or more of them there) within eps of another weld onto it (old ones preferred); repeated corners, spikes and
 * collapsed faces go; faces on the same corners facing opposite ways cancel. Vertices at positions in `old` are never
 * welded to each other, so unwelded geometry elsewhere stays. Returns the face remap (old -> new, UINT32_MAX removed). */
std::vector<uint32_t> tidy_new_geometry(Mesh &m, const std::vector<Vec3> &old, float eps);
/* T-junctions: a vertex of `verts` (empty = every vertex in use) lying strictly inside an edge of faces it doesn't belong to,
 * within eps, joins that edge - the vertex is inserted into every face on the edge, its UV interpolated per face, seams and
 * sharp marks following - so the surface is watertight there. A candidate search on a cell grid, not all pairs; NaN
 * positions are skipped. Returns the edges split. */
size_t fix_t_junctions(Mesh &m, const std::vector<uint32_t> &verts, float eps);
/* What Solve Mesh did and what it found left. */
struct SolveReport {
  size_t welded = 0, t_junctions = 0, duplicate_faces = 0, line_faces = 0, merged = 0;  // fixed
  size_t overlap_faces = 0, overlap_vertices = 0, overlap_edges = 0;                      // still there, whole mesh
};
/* Solve Mesh: the cleanup Draw runs on what it made, for a mesh that exists. `scope` marks the vertices it may change (empty
 * or all zero = the whole mesh); it is rewritten to mark the same places in the result. In order: weld within weld_dist
 * (scope vertices among themselves), fix_t_junctions, doubled faces (same corners: one stays; opposite ways: both go), faces
 * flattened onto a line, the UV-safe coplanar merge at angle_deg on the scope's faces (those with every corner in it). */
SolveReport solve_mesh(Mesh &m, std::vector<uint8_t> &scope, float weld_dist, float angle_deg);
/* The cleanup after a Draw commit (ADR 0120 decision 5), costing what the draw added, not the mesh: the new vertices weld onto
 * old ones and each other within eps (a wire's end follows its vertex), faces the shape flattened onto an old edge are
 * dropped (their corners threaded into the face across), and a vertex joins an edge it lies on (a new vertex any edge; an old
 * vertex only an edge the draw made, never one along an old edge), looking at the faces around the new vertices only. Nothing
 * is merged: every line the draw or the user made stays. `before` is the mesh as it was; the face selection follows.
 * Returns the vertices welded plus edges split. */
size_t cleanup_after_draw(Mesh &m, const Mesh &before, std::vector<uint8_t> &face_sel, float eps);
/* How much more area lies on top of other faces (z-fighting pairs, plane_dist apart at most) after a draw than before,
 * counting only pairs with a face the draw added or changed (after) or removed or changed (before): a cell grid finds the
 * faces beside them and only those are compared, so the cost follows the draw, not the mesh. The guard of Draw. */
double draw_overlap_gain(const Mesh &before, const Mesh &after, float plane_dist);
/* The vertices of m at a place `old` had none (bit for bit): what an operator added, whatever the renumbering. */
std::vector<uint8_t> vertices_not_in(const Mesh &m, const std::vector<Vec3> &old);
/* Blender: Select > Select Sharp Edges (faces meeting at more than angle_deg; edges
 * marked sharp when include_marked), as sorted edge keys. */
std::vector<uint64_t> sharp_edges_by_angle(const Mesh &m, float angle_deg, bool include_marked = true);
/* Select Sharp Edges + Mark Seam in one step (optionally only on masked faces). Returns new seams. */
size_t seams_from_sharp(Mesh &m, float angle_deg, const std::vector<uint8_t> *face_mask = nullptr);
/* Polyline / shape drawing (UModeler, SketchUp). Points in mesh space. */
long imprint_loop(Mesh &m, size_t face, const std::vector<Vec3> &loop, std::string *error = nullptr);  // returns the new inner face
bool split_face_path(Mesh &m, size_t f, uint32_t va, uint32_t vb, const std::vector<Vec3> &interior);
/* UModeler's Slice / Follow / Lathe (mesh_tools4.cpp). */
/* Cut every face crossing the plane through p with normal n (Blender: Bisect). clear: 0 keep both
 * sides, 1 remove the side n points to, 2 the other. Returns new vertices + cuts. */
size_t slice(Mesh &m, Vec3 p, Vec3 n, int clear = 0);
/* Sweep a face along the open chain of wire edges that starts nearest it (SketchUp's Follow Me);
 * the face becomes the start cap, the path's wire edges are used up. */
bool follow(Mesh &m, size_t face, std::string *error = nullptr);
/* UModeler's Follow with picked edges: the face swept along `path` (a chain of vertices, any edges
 * of the mesh) where it is, from its end nearest the face (SketchUp's Follow Me). The path is kept. */
bool follow_path(Mesh &m, size_t face, const std::vector<uint32_t> &path, std::string *error = nullptr);
/* The vertices of an open chain of wire edges (each vertex's neighbours in `nb`) from `start` to its other end. */
std::vector<uint32_t> walk_wire_path(const std::unordered_map<uint32_t, std::vector<uint32_t>> &nb, uint32_t start);
/* Hard-surface tools (mesh_tools5.cpp). */
size_t grid_faces(Mesh &m, std::vector<uint8_t> &face_sel, int cols, int rows);  // quads cut into a grid; returns quads cut
bool pipe(Mesh &m, const std::vector<uint32_t> &path, float radius, int sides, std::string *error = nullptr);
size_t array_faces(Mesh &m, std::vector<uint8_t> &face_sel, int count, Vec3 offset);  // returns copies made
void extrude_taper(Mesh &m, std::vector<uint8_t> &face_sel, float distance, float scale);
void recess(Mesh &m, std::vector<uint8_t> &face_sel, float border, float depth);
/* After moving vertices (`moved`): flat rings of faces between a moved shape and an outline
 * that stayed (a shape drawn on a face, turned) that now fold over are zipped again. Vertices
 * keep their indices; faces dropped (indices before) are marked in `dropped`, new ones come
 * last. Returns the rings rebuilt. */
size_t repair_rings(Mesh &m, const std::vector<uint8_t> &moved, std::vector<uint8_t> *dropped = nullptr);
/* Blender's Spin / UModeler's Lathe: the selected edges (and lone vertices) turned round an axis
 * through center in `steps` copies; 360 degrees closes. The last copy becomes the selection. */
size_t spin(Mesh &m, std::vector<uint8_t> &vert_sel, Vec3 center, Vec3 axis, float angle_deg, int steps);
bool point_in_face(const Mesh &m, size_t f, Vec3 p, float eps);  // in f's plane and inside its outline
/* A path between two corners of face f that runs outside it (in its plane) becomes a new face
 * against f's outline between them. -1 when those edges aren't open. */
long attach_face(Mesh &m, size_t f, uint32_t va, uint32_t vb, const std::vector<Vec3> &interior);
/* Plasticity-style tools (mesh_tools4.cpp). */
/* Shell: remove the chosen faces and give the rest an inward wall `thickness` thick. */
bool shell(Mesh &m, const std::vector<uint8_t> &open_faces, float thickness, std::string *error = nullptr);
/* Draft: tilt the selected side faces by angle_deg about the selection's lowest point along `pull`
 * (positive narrows toward the top, a mould's draft). Returns faces drafted. */
size_t draft(Mesh &m, const std::vector<uint8_t> &face_sel, float angle_deg, Vec3 pull);
/* Copies round an axis through the origin (360 degrees spreads them evenly). */
void radial_array(Mesh &m, int count, int axis, float angle_deg, float merge_dist);
/* Rounded corners for a drawn outline (Plasticity's curve fillet): each corner becomes an arc. */
std::vector<Vec3> fillet_polygon(const std::vector<Vec3> &pts, bool closed, float radius, int segments, Vec3 normal);
/* Inset the selected faces as one region (Blender: Inset Faces, Individual off): the outline moves
 * in by `thickness`; the inner faces stay selected. */
void inset_region(Mesh &m, std::vector<uint8_t> &face_sel, float thickness);
/* Blender's Clean Up > Delete Loose. vmask (optional): only within these vertices. */
struct LooseCounts {
  size_t verts = 0, edges = 0, faces = 0;
};
LooseCounts delete_loose(Mesh &m, bool verts = true, bool edges = true, bool faces = false, const std::vector<uint8_t> *vmask = nullptr);
/* Pairs of faces lying in one plane (within plane_dist; <= 0: 1e-4 of the mesh's size) and covering
 * some of the same area: z-fighting "overlapping faces". */
size_t overlapping_faces(const Mesh &m, float plane_dist = 0.0f, std::vector<std::pair<uint32_t, uint32_t>> *pairs = nullptr);
/* Smart Fill: close open edge loops (holes, wire loops) with faces; loops with no area are welded
 * shut (cracks, slits, corners meeting at a point) and lines are left. vert_sel: only loops inside it. */
struct SmartFillResult {
  size_t loops = 0, faces = 0, fans = 0, welded = 0, no_area = 0, open_chains = 0;
};
SmartFillResult smart_fill(Mesh &m, const std::vector<uint8_t> *vert_sel = nullptr, float weld_eps = 0.0f);
void merge_verts(Mesh &m, uint32_t keep, uint32_t drop);  // drop becomes keep everywhere
/* Edges between faces meeting at 1..angle_deg degrees (curved surfaces' facets). */
size_t shallow_edges(const Mesh &m, float angle_deg);
/* Blender: Shade Auto Smooth - smooth shading, hard where faces meet at more than angle_deg. */
void shade_auto_smooth(Mesh &m, float angle_deg = 30.0f);
/* Z-fighting: faces in one plane covering the same area, with how much of each is covered and
 * which can go (a duplicate: one; back to back: both, an inner wall; one hidden under the other: it).
 * group (optional, per face): faces with the same negative group are not compared to each other. */
struct ZFightPair {
  uint32_t a = 0, b = 0;
  float area = 0, covered_a = 0, covered_b = 0;
  bool same_direction = true, identical = false;
  bool remove_a = false, remove_b = false;
};
std::vector<ZFightPair> zfight_pairs(const Mesh &m, float plane_dist = 0.0f, const std::vector<int> *group = nullptr);
/* Overlapping elements: pairs of distinct vertices closer than eps (unwelded copies), and pairs of
 * distinct edges (face edges and wire edges) lying on one line and sharing more than eps of their
 * length (doubled edges, or one running along another). eps <= 0: 1e-5 of the mesh's size. */
std::vector<std::pair<uint32_t, uint32_t>> overlapping_vertices(const Mesh &m, float eps = 0.0f);
std::vector<std::pair<uint64_t, uint64_t>> overlapping_edges(const Mesh &m, float eps = 0.0f);
/* The same pairs, sorted, by the checks before task 0108 (a map of cells, one thread): kept for the tests that compare. */
std::vector<std::pair<uint32_t, uint32_t>> overlapping_vertices_reference(const Mesh &m, float eps = 0.0f);
std::vector<std::pair<uint64_t, uint64_t>> overlapping_edges_reference(const Mesh &m, float eps = 0.0f);
/* Task 0108: a full overlap check's cells and result, kept so a later check after positions alone moved (a drag) re-tests
 * only the pairs of what moved. Both lists of pairs sorted. */
struct OverlapIndex {
  bool valid = false;
  float eps = 0.0f, cs = 0.0f, bs = 0.0f;               // the vertex cell size, the reference's edge cell size, egrid's
  uint64_t topo = 0;                                    // the topology it was checked at
  std::vector<Vec3> positions;                          // as checked
  std::vector<std::pair<uint64_t, uint32_t>> vgrid;     // (cell, vertex), sorted
  std::vector<uint64_t> edges;                          // the edge keys, sorted, unique
  std::vector<std::pair<uint64_t, uint32_t>> egrid;     // (cell, edge index), sorted
  std::vector<std::pair<uint32_t, uint32_t>> verts;     // overlapping vertices (u < v)
  std::vector<std::pair<uint64_t, uint64_t>> edge_pairs;  // overlapping edges (the lower key first)
  size_t retested = 0;                                  // the last local check's moved vertices
};
float overlap_eps(const Mesh &m, float eps);  // eps <= 0: 1e-5 of the mesh's size
void overlap_check(const Mesh &m, float eps, OverlapIndex &out);
void overlap_check_parts(const Mesh &m, float eps, OverlapIndex &out, bool vertices, bool edges);
/* After positions alone moved since `idx` (the same topology and eps): the moved vertices' pairs and those of the edges
 * at them tested again, the rest kept. False (idx untouched) when it can't - another topology or eps, or more than
 * max_moved vertices moved: a full check then. */
bool overlap_check_local(const Mesh &m, float eps, OverlapIndex &idx, size_t max_moved);
/* The face's area-weighted centre (Plasticity's face centre snap), not the average of its corners. */
Vec3 face_area_center(const Mesh &m, size_t f);
/* A closed shape drawn across several coplanar faces: cut into all of them. inner_faces gets the
 * faces it encloses; returns one of them, or -1 when no face in the plane is touched. */
long imprint_loop_across(Mesh &m, const std::vector<Vec3> &loop, Vec3 normal, std::vector<size_t> *inner_faces = nullptr,
                         std::string *error = nullptr);
/* Task 0437 (ADR 0120): a drawn outline projected onto the surface and cut into it (Blender's Knife
 * Project), for curved meshes where no plane holds the shape (mesh_project.cpp). View: each point
 * goes to the first front-facing face along the view (from `eye` when perspective, else along
 * `dir`); Closest: to the nearest point of the surface. Crossed edges are split (UVs follow) and the
 * cut is chained through each face; new vertices lie on the old faces, which are not moved. A closed
 * outline puts the faces it encloses in `inner`. False, the mesh unchanged and `error` saying why,
 * when part of the outline misses the surface, the projected outline crosses itself, the cut
 * wraps past what the view sees or jumps a gap, or a closed cut doesn't separate the surface. */
enum class ProjectMode { View, Closest };
/* imprint_projected's refusal for a shape that never reaches an edge: the flat path handles it, so Draw stays quiet. */
constexpr const char *kProjectInsideOneFace = "the shape stays inside one face";
struct ProjectView {
  Vec3 dir{0, 0, -1};  // into the scene
  bool perspective = false;
  Vec3 eye{0.0f};
};
/* allowed (optional, per face): the faces the shape may land on and cut through (the smooth patch it
 * was started on); a point or a cut reaching another face refuses. */
bool imprint_projected(Mesh &m, const std::vector<Vec3> &outline, bool closed, ProjectMode mode, const ProjectView &view,
                       std::vector<size_t> *inner = nullptr, std::string *error = nullptr, const std::vector<uint8_t> *allowed = nullptr);
/* The faces reachable from `face` across edges where neighbouring faces turn by less than angle_deg
 * (a smooth patch: a teapot's body, a cylinder's side; a cube's face alone). */
std::vector<uint8_t> smooth_patch(const Mesh &m, size_t face, float angle_deg);
}  // namespace meshops

}  // namespace bl
