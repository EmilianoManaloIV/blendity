// SPDX-License-Identifier: GPL-2.0-or-later
// Unity's object model on top of Blender-style data:
//   Unity GameObject  <->  Blender Object      (blender/source/blender/makesdna/DNA_object_types.h)
//   Unity Transform   <->  Object loc/rot/scale + parent (blender/source/blender/blenkernel/intern/object.cc)
//   Unity Component   <->  Object data / modifiers / constraints / physics
//   Unity Scene       <->  Blender Scene + its collections (blender/source/blender/blenkernel/intern/scene.cc)
// Theory: Game Engine Architecture Vol. II ch. 16 "Introduction to Gameplay
// Systems" (16.2 game objects) and ch. 17.2 "Runtime Object Model Architectures";
// FoCG ch. 12.2 "Scene Graphs".
#pragma once

#include <atomic>
#include "../core/math.h"
#include "../core/ramp.h"
#include "material.h"
#include "vg124/model.h"
#include "vg124/profiles.h"
#include "sketch.h"
#include "mesh.h"

#include <cfloat>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace bl {

class GameObject;
namespace meshops {
class SubdivChain;  // (ADR 0075: Dynamic Subdivision)
}
class Scene;
struct PhysicsWorld;  // physics.h

struct FilterEffect;
struct Curve;
struct Transform;
struct Lattice;
struct LightProbeGroupComponent;
struct CurvePath;
struct PointCloud;  // pointcloud.h (round 530, ADR 0147)
using PointCloudPtr = std::shared_ptr<PointCloud>;
using FilterEffectList = std::vector<std::unique_ptr<FilterEffect>>;
struct TextureLayer;  // texture/procedural_texture.h
using TextureLayerList = std::vector<std::unique_ptr<TextureLayer>>;

/* Round 329: a colour ramp's stops and a curve's points as text (RampStop, ramp_eval, curve_eval: core/ramp.h); ';' or
 * ',' between items (',' lets a Try-it's ';'-separated commands carry one). */
std::string ramp_to_text(const std::vector<RampStop> &stops);
bool ramp_from_text(const std::string &s, std::vector<RampStop> &stops);
std::string curve_to_text(const std::vector<Vec2> &pts);
bool curve_from_text(const std::string &s, std::vector<Vec2> &pts);

/* ------------------------------------------------------------ Reflection */
/* One description of a component's fields drives the Inspector, the scene
 * file format, undo and change detection - the same trick as Unity's
 * SerializedProperty and Blender's RNA (blender/source/blender/makesrna). */

struct Reflector {
  virtual ~Reflector() = default;
  virtual void field(const char *name, float &v, float speed = 0.05f, float min = -FLT_MAX, float max = FLT_MAX) = 0;
  virtual void field(const char *name, int &v, int min = INT32_MIN, int max = INT32_MAX) = 0;
  /* A sample count: the Inspector adds halve / double buttons and power-of-two presets. */
  virtual void samples(const char *name, int &v, int min, int max) { field(name, v, min, max); }
  virtual void field(const char *name, bool &v) = 0;
  virtual void field(const char *name, Vec3 &v) = 0;
  virtual void color(const char *name, Vec3 &v) = 0;
  /* A colour with an alpha (Unity's Color): the Inspector shows one field with an
   * alpha bar; files, undo and hashing see the colour and a float named alpha_name. */
  virtual void color_alpha(const char *name, Vec3 &rgb, const char *alpha_name, float &alpha) {
    color(name, rgb);
    field(alpha_name, alpha, 0.01f, 0.0f, 1.0f);
  }
  virtual void enumeration(const char *name, int &v, const char *const *options, int count) = 0;
  virtual void text(const char *name, std::string &v) = 0;
  /* A GameObject by name (Unity's object field), of a kind when `type` names a component ("Armature"; nullptr: any
   * object). Stored and typed as text; the Inspector shows "None (Armature)" and takes an object dragged onto it from
   * the Hierarchy, refusing one without that component (task 0064). */
  virtual void object(const char *name, std::string &v, const char *type = nullptr) {
    (void)type;
    text(name, v);
  }
  /* An asset by its project path ("Assets/Animations/Walk.anim"): `ext` its extension, `kind` what the field holds
   * ("Animation Clip"). Text to files, undo and hashing; the Inspector takes the file dragged from the Project
   * window (task 0064). */
  virtual void asset(const char *name, std::string &path, const char *ext, const char *kind) {
    (void)ext, (void)kind;
    text(name, path);
  }
  virtual void mesh(const char *name, MeshPtr &m) = 0;
  /* A point cloud's arrays (round 530, ADR 0147): files write them as a binary datablock, the render hash mixes the
   * cloud's version; everyone else (the Inspector, `set`, clips) skips them. */
  virtual void point_cloud(const char *, PointCloudPtr &) {}
  /* Round 329: a colour ramp's stops and a curve's points - text to files, undo, hashing and edits ("pos r g b; ..."
   * and "x y; ..."); the Inspector draws Blender's ColorRamp and RGB Curves widgets. */
  virtual void ramp(const char *name, std::vector<RampStop> &stops) {
    std::string s = ramp_to_text(stops);
    const std::string before = s;
    text(name, s);
    if (s != before) ramp_from_text(s, stops);
  }
  virtual void curve(const char *name, std::vector<Vec2> &pts) {
    std::string s = curve_to_text(pts);
    const std::string before = s;
    text(name, s);
    if (s != before) curve_from_text(s, pts);
  }
  /* Help text for the previous field (shown as an Inspector tooltip). */
  virtual void help(const char *) {}
  /* The fields drawn from here on, until greyed(false), are shown greyed and can't be edited (the Inspector's; a field that is
   * kept and saved but has no effect now, its help saying why). Everyone else reads and writes them as any. */
  virtual void greyed(bool) {}
  /* A collapsible group of fields (task 0145): the Inspector draws a foldout row and skips the fields while it is
   * closed; every other reader (files, undo, hashing, `set`, clips) sees them and gets true. Each group() is paired
   * with a group_end(), whatever it returned. */
  virtual bool group(const char *name, bool open_by_default = true) {
    (void)name, (void)open_by_default;
    return true;
  }
  virtual void group_end() {}
  /* Texture slot: path + colour space. Defaults to a plain text field. */
  virtual void texture(const char *name, TextureRef &t) { text(name, t.path); }
  /* Material slots (Unity MeshRenderer.materials / Blender material slots). */
  virtual void material_list(const char *, std::vector<MaterialPtr> &) {}
  /* Named weights (a renderer's shape keys, task 0135): files and hashing see the whole list, by exact name; the
   * Inspector and clips see a slider per key of the mesh instead. */
  virtual void weight_list(const char *, std::vector<std::pair<std::string, float>> &) {}
  /* Another material by its .mat asset path (an axis material's Top / Side / Bottom, ADR 0018). Files, undo and
   * hashing see the path as text; the Inspector draws a material picker. */
  virtual void material_ref(const char *name, std::string &asset_path) { text(name, asset_path); }
  /* A camera's filter effects (ADR 0008). By default: the effects' type names as one text field,
   * then each effect's fields with an index prefix ("E0 Width"), which files, undo, hashing and
   * `set CameraFilters.E0Width` all understand. A reader that changes the names rebuilds the
   * list. The Inspector draws the stack instead. */
  virtual void filter_effects(const char *name, FilterEffectList &effects);
  /* A procedural texture's layers (ADR 0017): the same scheme with an "L0 " prefix. Defined in
   * texture/procedural_texture.cpp; the Textures window draws the stack instead. */
  /* `item_prefix`: the letter the items' fields are named by ("L0 Opacity"; a layer's mask effects "M0 ...", a
   * group's children "C0 ...", task 0244 - the three lists under one layer must not share names). */
  virtual void layer_list(const char *name, TextureLayerList &layers, const char *item_prefix = "L");
  /* Serialization, undo and hashing must see every field, including ones the
   * Inspector hides for the current mode (e.g. path tracer samples while the
   * raster engine is active). */
  virtual bool all_fields() const { return false; }
  /* True for the change-detection hash (render caches): fields that only change what is drawn over a picture
   * (a camera's composition guides) leave it alone, so toggling them doesn't re-render. */
  virtual bool hashing() const { return false; }
  /* True for files and hashes, which read and write lists whole (weight_list) rather than one field per entry. */
  virtual bool serializing() const { return false; }
  /* True for the Inspector's own reflector (round 406): fields a component draws itself (the MeshRenderer's BlendShapes
   * foldout) are left out there, and reflected everywhere else (files, clips, `set`, Add Property). */
  virtual bool inspector() const { return false; }
};

struct PlayContext {
  Scene *scene = nullptr;
  float time = 0.0f;
  float dt = 0.0f;
  std::function<bool(int key)> key_down;
};

/* ------------------------------------------------------------- Component */
struct Component {
  bool enabled = true;
  /* Modifier stack toggles (Blender's modifier header): `enabled` shows a modifier
   * in the viewport; these add Edit Mode (the result drawn while editing) and renders. */
  bool show_in_editmode = true;
  bool show_in_render = true;
  bool ui_expanded = true;  // Inspector panel open (not saved)
  GameObject *owner = nullptr;
  virtual ~Component() = default;
  virtual const char *type_name() const = 0;
  virtual std::unique_ptr<Component> clone() const = 0;
  virtual void reflect(Reflector &r) = 0;
  virtual void start(PlayContext &) {}
  virtual void update(PlayContext &) {}
  /* Modifier components transform the mesh non-destructively (Blender's modifier stack). */
  virtual bool is_modifier() const { return false; }
  virtual void modify(Mesh &) const {}
  /* A modifier whose modify() only moves positions (ADR 0022): at the end of a stack it runs on a kept
   * copy of the mesh, and the render mesh follows in place instead of being rebuilt. */
  virtual bool is_deform_only() const { return false; }
  /* A deformer limited to a vertex group (ADR 0024): the group's name (empty: the whole mesh) and whether inverted.
   * The stack scales each vertex's move by its weight. */
  virtual const std::string *limit_group(bool &invert) const {
    invert = false;
    return nullptr;
  }
  /* run_modifier's cache for a generative modifier: how its output vertices take the input's vertex groups, kept
   * while the topology in and out stays (a drag re-runs the stack every frame; ADR 0024). */
  mutable std::shared_ptr<meshops::GroupTransferMap> group_map;
  /* Objects shaped by points the Scene view edits (a Curve's, a Lattice's, task 0043): positions in the object's
   * space. The view draws them, selects them by clicking and moves them with the gizmo. */
  virtual int control_point_count() const { return 0; }
  virtual Vec3 control_point(int) const { return Vec3(0.0f); }
  virtual void set_control_point(int, Vec3) {}
  /* Modifiers that read other objects (Boolean) mix those objects' state in
   * here so the cached evaluated mesh updates when they move or change. */
  virtual uint64_t modifier_dependency_hash() const { return 0; }
  /* Only one instance per GameObject (Transform-like components). */
  virtual bool unique() const { return true; }
  /* What the views read of a component, so the render hash (ADR 0009 / 0015) and the camera lookup
   * find it with a virtual call instead of a dynamic_cast per component type. */
  enum class RenderRole : uint8_t { None, MeshFilter, MeshRenderer, Light, Camera, CameraFilter, ProbeVolume, Modifier, Outline, Curve, Lattice, Bone, Effector, CameraFlatten, ViewShapes, ProbeGroup, PointCloud, Planar };
  // PointCloud (round 530): a Point Cloud object's, which the views draw and the path tracers trace
  // Effector (task 0158): a Wind, a Rotator or an Oscillator - the Scene view gives it an icon
  virtual RenderRole render_role() const { return is_modifier() ? RenderRole::Modifier : RenderRole::None; }
};

/* Round 469 (ADR 0124): something a component keeps to answer faster - never part of it. A copy of the component
 * (clone: an undo snapshot, a duplicate, a job's scene) starts with none, so what is kept never points into another
 * scene's objects and is never shared between two threads' scenes. */
template<class T> struct KeptCache {
  mutable std::shared_ptr<T> p;
  KeptCache() = default;
  KeptCache(const KeptCache &) {}
  KeptCache &operator=(const KeptCache &) {
    p.reset();
    return *this;
  }
};

template<class T, class Base = Component> struct ComponentBase : Base {
  const char *type_name() const override { return T::kName; }
  std::unique_ptr<Component> clone() const override {
    auto c = std::make_unique<T>(static_cast<const T &>(*this));
    c->owner = nullptr;
    return c;
  }
};

struct ComponentInfo {
  std::string name;
  std::string category;  // "Add Component" sub-menu
  std::string help;      // shown in Inspector & Learn tab
  std::string blender;   // closest Blender concept
  std::function<std::unique_ptr<Component>()> create;
};

std::vector<ComponentInfo> &component_registry();
void register_component(ComponentInfo info);
const ComponentInfo *find_component_info(const std::string &name);
std::unique_ptr<Component> create_component(const std::string &name);
void register_builtin_components();

/* ------------------------------------------------------ Built-in components */

struct MeshFilter : ComponentBase<MeshFilter> {
  static constexpr const char *kName = "MeshFilter";
  MeshPtr mesh;
  RenderRole render_role() const override { return RenderRole::MeshFilter; }
  void reflect(Reflector &r) override { r.mesh("Mesh", mesh); }
};

struct MeshRenderer : ComponentBase<MeshRenderer> {
  static constexpr const char *kName = "MeshRenderer";
  RenderRole render_role() const override { return RenderRole::MeshRenderer; }
  /* One material per slot; face material_index selects the slot. */
  std::vector<MaterialPtr> materials;
  /* Mesh maps (task 0243, ADR 0079): the project-relative base of the baked images (<base>_ao.png and the rest) and
   * the key of the mesh they were baked from (mesh_maps_key_text: its positions, topology and UVs hashed; `meshmaps
   * status` says "stale" when the mesh's key differs). Files, undo and hashing see them; the Inspector does not. */
  std::string mesh_maps, mesh_maps_key;
  bool cast_shadows = true;
  bool receive_shadows = true;
  bool show_wireframe = false;
  /* Blender: Object > Viewport Display > Display As (0 Solid, 1 Wire, 2 Bounds) and
   * Visibility > Renders. Boolean cutters are shown as wire and kept out of renders. */
  int display_as = 0;
  bool show_in_renders = true;
  /* Baked lighting (Unity: Static > Contribute GI, Scale In Lightmap; the model importer's Generate
   * Lightmap UVs). A contributing object is in the bake and gets a lightmap. */
  bool contribute_gi = false;
  float scale_in_lightmap = 1.0f;
  bool generate_lightmap_uvs = true;
  int receive_gi = 0;  // a Contribute GI object's indirect light: 0 Lightmaps, 1 Light Probes (others always probes)
  /* The mesh's shape keys' weights (task 0135), by name (Unity: the Skinned Mesh Renderer's BlendShapes; Blender: the
   * keys' values): 0 none of it, 1 all; animatable as MeshRenderer.BlendShape/<name>. */
  std::vector<std::pair<std::string, float>> shape_weights;
  float shape_weight(const std::string &name) const;
  void set_shape_weight(const std::string &name, float w);
  /* Round 339 (ADR 0094): a camera view's View Angle Shapes weights, added to shape_weights by evaluated_mesh's kinds 3
   * and 4 (the camera views' own slots); set by the views before they collect, never saved. */
  mutable std::vector<std::pair<std::string, float>> view_weights;
  float view_weight(const std::string &name) const;
  /* Round 406 (Blender's active shape key, Unity's "edit this blend shape"): while set, the mesh's positions hold the
   * basis plus this key, Edit Mode and Sculpt work on them, and the key's delta is folded back when it is cleared
   * (Editor::set_edit_shape). Not in files (a save folds first; undo clones the scene). apply_shape_keys shows it at its weight. */
  std::string edit_shape;
  void reflect(Reflector &r) override;
  const MaterialPtr &material(int slot) const {
    if (materials.empty()) return default_material();
    const MaterialPtr &m = materials[(size_t)std::max(0, std::min(slot, (int)materials.size() - 1))];
    return m ? m : default_material();
  }
  /* Creates slot 0 if needed and returns it (for scripts / defaults). */
  Material &main_material();
};

struct Light : ComponentBase<Light> {
  static constexpr const char *kName = "Light";
  RenderRole render_role() const override { return RenderRole::Light; }
  int type = 0;  // 0 directional, 1 point, 2 spot, 3 area
  Vec3 color{1.0f, 0.957f, 0.839f};  // Unity's default warm sun
  float intensity = 1.0f;
  float range = 10.0f;
  /* Spot: Unity's Spot Angle (the full cone) and Inner Spot Angle (full brightness). */
  float spot_angle = 30.0f, inner_spot_angle = 21.8f;
  /* Area: a rectangle or disc facing the light's forward (+Z), lit on that side only. */
  int area_shape = 0;  // 0 rectangle, 1 disc
  float area_width = 1.0f, area_height = 1.0f;
  /* Colour temperature (Unity HDRP / Blender's Blackbody node): the colour is
   * multiplied by a black body's colour at this many kelvin. */
  bool use_temperature = false;
  float temperature = 6500.0f;
  /* Unity's Light Mode: 0 Realtime (not in baked lighting), 1 Mixed (realtime direct light and shadows,
   * baked indirect), 2 Baked (direct and indirect in the lightmaps). */
  int mode = 0;
  /* Round 397: a VRC Light Volumes light (red.sim.lightvolumes' Point Light Volume - point, spot or area) in Unity, beside
   * Unity's own: VRChat worlds light by it on every platform, 128 at once. */
  bool light_volume = false;
  /* Round 401 (Unity's Light): Shadow Type 0 None, 1 Hard, 2 Soft and Strength; Indirect Multiplier (the bake's bounced
   * light from it); a Cookie (its mask texture, kept and sent - not drawn yet) and Cookie Size (a directional's); the
   * Culling Mask kept as Unity's bits. */
  int shadows = 2;
  float shadow_strength = 1.0f;
  /* Round 424 (Unity's Baked Shadow Radius / Angle): the size the bake gives a point or spot light (a ball, metres) and
   * a directional one (a disc in the sky, its full angle in degrees), so its baked shadows soften away from what
   * casts them. 0: sharp. */
  float shadow_radius = 0.0f, shadow_angle = 0.0f;
  float bounce_intensity = 1.0f;
  TextureRef cookie;
  float cookie_size = 10.0f;
  int culling_mask = -1;
  void reflect(Reflector &r) override;
  Vec3 final_color() const;  // colour x temperature tint
};

/* A black body's colour at `kelvin` (1000 - 40000 K) in linear RGB, brightest
 * channel 1: candle 1900 K, tungsten 2700 K, noon sun 5500 K, overcast 6500 K. */
Vec3 kelvin_to_rgb(float kelvin);

struct Camera : ComponentBase<Camera> {
  static constexpr const char *kName = "Camera";
  RenderRole render_role() const override { return RenderRole::Camera; }
  float fov = 60.0f;
  float near_clip = 0.3f;
  float far_clip = 1000.0f;
  bool orthographic = false;
  float ortho_size = 5.0f;
  /* Panoramic projection (round 538, task 0518; Blender: Camera > Lens > Panorama Type). 0 off, 1 Equirectangular,
   * 2 Fisheye Equidistant, 3 Fisheye Equisolid, 4 Central Cylindrical, 5 Mirror Ball. While on, the camera is
   * panoramic and `orthographic` is ignored. Angles in degrees, as Blender shows them. */
  int panoramic_type = 0;
  float latitude_min = -90.0f, latitude_max = 90.0f;     // Equirectangular
  float longitude_min = -180.0f, longitude_max = 180.0f;  // Equirectangular and Central Cylindrical
  float fisheye_fov = 180.0f;                             // Fisheye Equidistant and Equisolid
  float fisheye_lens = 10.5f;                             // Fisheye Equisolid, mm (with the sensor width below)
  float cylinder_min = -1.0f, cylinder_max = 1.0f;        // Central Cylindrical: the height range
  int clear_flags = 0;  // 0 skybox, 1 solid color
  Vec3 background{0.19f, 0.30f, 0.47f};
  bool hdr = true;      // Unity's HDR rendering (round 401: kept for Unity; Blendity always lights in linear HDR)
  int fov_axis = 0;     // Unity's FOV Axis, kept for Unity: 0 Vertical, 1 Horizontal (its Inspector's view; the field of view stays the vertical angle - round 401)
  int unity_clear_flags = 0;  // Unity's own value (1 Skybox, 2 Solid Color, 3 Depth, 4 Nothing; 0 unknown): written back as it was when the flags weren't changed (review 401)
  float background_alpha = 0.0f;  // Unity's background alpha, kept (review 401)
  /* Unity's Physical Camera / Blender's lens and sensor: the field of view
   * comes from the focal length and the sensor size. */
  bool physical = false;
  float focal_length = 50.0f;   // mm
  int sensor_preset = 1;        // kSensorPresets (0 custom)
  float sensor_width = 36.0f;   // mm
  float sensor_height = 24.0f;  // mm
  int sensor_fit = 0;           // Auto (width spans the larger side), Horizontal, Vertical
  float shift_x = 0.0f, shift_y = 0.0f;  // lens shift, fraction of the image width / height
  int aspect_mode = 0;          // kAspectModes: 0 the render resolution's
  float custom_aspect = 1.85f;
  /* Depth of field (Cycles: thin lens; Blender's Aperture panel). */
  bool dof = false;
  float f_stop = 2.8f;
  float focus_distance = 10.0f; // m
  bool focus_track = false;     // keep focus_point in focus as the camera moves (Blender: Focus Object)
  bool in_sequence = true;      // rendered by Render Camera Sequence
  int sequence_order = 0;       // its place in the sequence (ties: Hierarchy order)
  Vec3 focus_point{0, 0, 0};    // world space, set by Pick Focus Point
  int blades = 0;               // 0 round, 3+ polygonal bokeh
  float blade_rotation = 0.0f;  // degrees
  /* Composition guides (task 0033; Blender: Camera > Viewport Display > Composition Guides and Safe Areas):
   * lines over what the camera sees in the views, never in renders. show_guides switches them all; the rest
   * pick which. Margins are fractions of half the frame per side (Blender's safe areas). */
  bool show_guides = false;
  void reflect_guides(Reflector &r);
  void reflect_projection(Reflector &r);  // (round 538: Projection, Panorama Type and its fields)
  bool guide_thirds = true, guide_center = false, guide_center_diagonal = false, guide_golden = false;
  bool guide_golden_tri_a = false, guide_golden_tri_b = false, guide_harmony_a = false, guide_harmony_b = false;
  bool guide_title_safe = false, guide_action_safe = false;
  float title_safe_x = 0.1f, title_safe_y = 0.05f, action_safe_x = 0.035f, action_safe_y = 0.035f;
  Vec3 guide_color{1.0f, 1.0f, 1.0f};
  float guide_opacity = 0.5f;
  /* Exposure from ISO, shutter speed and f-stop (Unity's Physical Camera). */
  bool physical_exposure = false;
  float iso = 100.0f;
  float shutter = 60.0f;        // 1 / seconds
  void reflect(Reflector &r) override;
  /* The image's width / height: the render resolution's unless the camera sets one. */
  float image_aspect(float render_aspect) const;
  float vertical_fov_deg(float aspect) const;
  float focal_length_mm(float aspect) const;   // also for a field-of-view camera (36 mm sensor)
  Mat4 projection(float aspect) const;         // perspective or orthographic, with lens shift
  float aperture_radius(float aspect) const;   // world units (metres); 0 = pinhole
  float exposure_stops() const;                // added to the render exposure
};

/* Camera filters (ADR 0007, 0008): a component on a camera's GameObject that changes how it
 * renders, adding raster settings, a resolution and image passes to a FilterStack
 * (src/render/camera_filter.h). The one in use is CameraFilters, a stack of effects. */
struct FilterStack;
struct CameraFilter : Component {
  virtual void contribute(FilterStack &stack) const = 0;
  RenderRole render_role() const override { return RenderRole::CameraFilter; }
};

/* One effect in a camera's filter stack (Unity: a post-processing effect in a profile). */
struct FilterEffect {
  bool enabled = true;
  bool ui_expanded = true;  // Inspector foldout (not saved)
  virtual ~FilterEffect() = default;
  virtual const char *type_name() const = 0;
  virtual std::unique_ptr<FilterEffect> clone() const = 0;
  virtual void reflect(Reflector &r) = 0;
  virtual void contribute(FilterStack &stack) const = 0;
};
template<class T> struct FilterEffectBase : FilterEffect {
  const char *type_name() const override { return T::kName; }
  std::unique_ptr<FilterEffect> clone() const override { return std::make_unique<T>(static_cast<const T &>(*this)); }
};
struct FilterEffectInfo {
  std::string name, category, help;
  std::function<std::unique_ptr<FilterEffect>()> create;
};
/* Every effect type, in menu order (grouped by category). */
const std::vector<FilterEffectInfo> &filter_effect_infos();
const FilterEffectInfo *find_filter_effect_info(const std::string &name);
std::unique_ptr<FilterEffect> create_filter_effect(const std::string &name);

/* The camera's filter stack: effects applied top to bottom (Unity's post-processing stack). */
struct CameraFilters : ComponentBase<CameraFilters, CameraFilter> {
  static constexpr const char *kName = "Camera Filters";
  FilterEffectList effects;
  CameraFilters() = default;
  CameraFilters(const CameraFilters &o);  // effects are deep-copied (undo snapshots, Duplicate)
  CameraFilters &operator=(const CameraFilters &o);
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
  FilterEffect *add(const std::string &type);  // appended; null for an unknown type
  template<class T> T *find() const {
    for (const auto &e : effects)
      if (auto *t = dynamic_cast<T *>(e.get())) return t;
    return nullptr;
  }
};

/* 3D graphics as old consoles drew them. The Console preset fills in the fields; any of them
 * can then be changed. (Task 0004 made it a component, "Retro Console Filter"; scenes saved with
 * that load into a Camera Filters stack.) */
struct RetroConsoleFilter : FilterEffectBase<RetroConsoleFilter> {
  static constexpr const char *kName = "Retro Console";
  enum Console { PS1 = 0, N64 = 1, Saturn = 2, DOS = 3 };
  enum TextureFilterChoice { AsMaterial = 0, Nearest = 1, Linear = 2, Trilinear = 3, ThreePoint = 4 };
  int console = PS1;
  int width = 320, height = 240;
  int fit = 0;                  // FilterStack::Fit: Fill (square pixels) / Letterbox (the console's frame)
  bool vertex_snap = true;
  float snap_grid = 1.0f;       // internal pixels
  bool affine_textures = true;
  int texture_filter = Nearest;
  int max_texture_size = 256;   // 0 = no cap
  bool mipmaps = false;
  int color_depth = 1;          // RetroImageParams::Depth: 24-bit, 15-bit, 256 colours
  int dither = 1;               // RetroImageParams::Dither
  bool screen_door = false;     // transparent surfaces as a checkerboard (Saturn)
  bool fog = false;
  float fog_start = 10.0f, fog_end = 60.0f;
  Vec3 fog_color{0.45f, 0.45f, 0.5f};
  int applied_console = PS1;    // the preset last filled in (not saved)
  void apply_preset(int c);
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};

/* ---- Color, Lens and Stylize effects (task 0006): each one image pass. ---- */
struct ColorGradingEffect : FilterEffectBase<ColorGradingEffect> {
  static constexpr const char *kName = "Color Grading";
  float exposure = 0.0f, contrast = 0.0f, saturation = 0.0f, temperature = 0.0f, tint = 0.0f;
  Vec3 lift{0, 0, 0}, gamma{1, 1, 1}, gain{1, 1, 1};
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct PosterizeEffect : FilterEffectBase<PosterizeEffect> {
  static constexpr const char *kName = "Posterize";
  int levels = 6;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct GrayscaleEffect : FilterEffectBase<GrayscaleEffect> {
  static constexpr const char *kName = "Grayscale / Sepia";
  int mode = 0;  // 0 grayscale, 1 sepia
  float amount = 1.0f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct InvertEffect : FilterEffectBase<InvertEffect> {
  static constexpr const char *kName = "Invert";
  float amount = 1.0f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct VignetteEffect : FilterEffectBase<VignetteEffect> {
  static constexpr const char *kName = "Vignette";
  float intensity = 0.4f, smoothness = 0.5f, roundness = 1.0f;
  Vec3 color{0, 0, 0};
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct ChromaticAberrationEffect : FilterEffectBase<ChromaticAberrationEffect> {
  static constexpr const char *kName = "Chromatic Aberration";
  float intensity = 0.3f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct FilmGrainEffect : FilterEffectBase<FilmGrainEffect> {
  static constexpr const char *kName = "Film Grain";
  float intensity = 0.25f, size = 1.0f, response = 0.8f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct LensDistortionEffect : FilterEffectBase<LensDistortionEffect> {
  static constexpr const char *kName = "Lens Distortion";
  float intensity = 0.3f, scale = 1.0f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct PixelateEffect : FilterEffectBase<PixelateEffect> {
  static constexpr const char *kName = "Pixelate";
  int cell_size = 8;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct EdgeOutlineEffect : FilterEffectBase<EdgeOutlineEffect> {
  static constexpr const char *kName = "Edge Outline";
  Vec3 color{0, 0, 0};
  int thickness = 1;
  float depth_sensitivity = 0.05f;
  bool object_edges = true;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct CrtEffect : FilterEffectBase<CrtEffect> {
  static constexpr const char *kName = "CRT";
  float scanlines = 0.5f, curvature = 0.2f, mask = 0.3f, flicker = 0.0f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct SharpenEffect : FilterEffectBase<SharpenEffect> {
  static constexpr const char *kName = "Sharpen";
  float amount = 0.5f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};

/* Anime and manga effects (task 0039). Sizes in pixels at 1080p. */
struct HalftoneEffect : FilterEffectBase<HalftoneEffect> {
  static constexpr const char *kName = "Halftone";
  float cell = 8.0f, angle = 45.0f, contrast = 1.0f;
  int mode = 0;  // 0 Mono, 1 Colour
  Vec3 ink{0, 0, 0}, paper{1, 1, 1};
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct HatchingEffect : FilterEffectBase<HatchingEffect> {
  static constexpr const char *kName = "Hatching";
  float spacing = 6.0f, thickness = 1.0f, angle = 45.0f, strength = 1.0f;
  int layers = 3;
  bool keep_color = false;
  Vec3 ink{0, 0, 0}, paper{1, 1, 1};
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct LineArtEffect : FilterEffectBase<LineArtEffect> {
  static constexpr const char *kName = "Line Art";
  Vec3 color{0, 0, 0};
  float thickness = 1.5f, crease_angle = 40.0f, taper = 0.0f;
  bool silhouettes = true, object_edges = true, creases = true;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct PaperEffect : FilterEffectBase<PaperEffect> {
  static constexpr const char *kName = "Paper";
  float strength = 0.35f, scale = 1.0f;
  Vec3 tint{1.0f, 0.97f, 0.9f};
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct ColorRampEffect : FilterEffectBase<ColorRampEffect> {
  static constexpr const char *kName = "Color Ramp";
  int stops = 3, interpolation = 0;
  Vec3 color0{0.05f, 0.04f, 0.08f}, color1{0.45f, 0.4f, 0.55f}, color2{1.0f, 0.95f, 0.88f}, color3{1, 1, 1};
  float position0 = 0.0f, position1 = 0.33f, position2 = 0.66f, position3 = 1.0f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
/* The Anime and Manga looks as single effects (task 0154): one row in the stack with one set of fields, running
 * the passes the Looks menu once appended as three or four effects (Line Art + Color Grading + Bloom; Grayscale +
 * Halftone + Line Art + Paper). Those parts stay effects of their own, so older scenes' stacks still load. */
struct AnimeEffect : FilterEffectBase<AnimeEffect> {
  static constexpr const char *kName = "Anime";
  bool lines = true;
  Vec3 line_color{0, 0, 0};
  float line_thickness = 1.2f, crease_angle = 50.0f, saturation = 0.15f, contrast = 0.08f, bloom = 0.25f, bloom_threshold = 1.2f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
struct MangaEffect : FilterEffectBase<MangaEffect> {
  static constexpr const char *kName = "Manga";
  bool grayscale = true, dots = true, lines = true;
  int tones = 0;  // 0: smooth greys; 2-8: flat tones before the dots
  float dot_cell = 6.0f, dot_contrast = 1.2f, line_thickness = 1.5f, paper = 0.35f;
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};
/* Ready-made looks (task 0039): "Anime" and "Manga", appended to a camera's filters - since task 0154 one effect
 * each. False for an unknown name. */
const std::vector<std::string> &filter_looks();
bool apply_filter_look(CameraFilters &cf, const std::string &name);

/* Bloom & glow (task 0007): light above a threshold spills into the pixels around it. */
struct BloomEffect : FilterEffectBase<BloomEffect> {
  static constexpr const char *kName = "Bloom";
  float intensity = 0.6f, threshold = 1.0f, soft_knee = 0.5f, scatter = 0.7f, clamp = 65000.0f;
  Vec3 tint{1, 1, 1};
  void reflect(Reflector &r) override;
  void contribute(FilterStack &stack) const override;
};

/* Toon outlines (ADR 0020): the inverted hull. A shell pushed out along the smoothed vertex normals with its faces
 * flipped, drawn in one unlit colour as its own draw item with its back faces culled, so only a rim around the
 * object shows: in the views, F12 and the path tracers (camera rays only), and exports. Blender: a Solidify with
 * Flip Normals and an outline material. */
struct Outline : ComponentBase<Outline> {
  static constexpr const char *kName = "Outline";
  float thickness = 0.02f;  // metres (World Space) or the object's own units
  bool world_space = true;
  Vec3 color{0.02f, 0.02f, 0.03f};
  /* Task 0149: a vertex group scaling the line's width per vertex (Guilty Gear's painted line width; empty: 1
   * everywhere), a fade with the distance (the line thinner far away: thickness / (1 + fade x metres)), and the
   * line's width on screen kept between min and max pixels (0: no limit) - by the object's distance, in the views. */
  std::string thickness_group;
  float distance_fade = 0.0f;
  static constexpr int kNoStep = -1000000;
  mutable int last_step_[2] = {kNoStep, kNoStep};  // (task 0164: the last 2 % step each view chose - the Scene view's, the Game view's and Camera Preview's - for the hysteresis)
  float min_pixels = 1.0f, max_pixels = 0.0f;  // (task 0164: a new outline keeps a pixel; a loaded one without the field gets 0, as it was)
  void reflect(Reflector &r) override;
  RenderRole render_role() const override { return RenderRole::Outline; }
  /* The shell of this (evaluated) mesh for an object of this world scale, cached; null when nothing to draw. slot:
   * which use (the evaluated mesh's kind 0..2, 3 exports): each keeps its own, so a path tracer still holding one
   * view's shell isn't left with a freed mesh when another view builds its own. thickness_scale: the view's scale
   * for the distance (outline_distance_scale). */
  static constexpr int kShellSlots = 9;  // (4 and 5: the Scene and Game views' distance-scaled shells, apart from the path tracers' plain ones; 6-8: a view-shaped mesh's, one a camera-view role - round 339)
  const Mesh *shell(const Mesh &src, float world_scale, int slot = 0, float thickness_scale = 1.0f) const;
  /* Round 412: the shell held (a render job keeps it while it draws; a rebuild replaces the slot's, never this one). */
  std::shared_ptr<const Mesh> shell_held(const Mesh *shell) const {
    for (const ShellCache &c : shells_)
      if (c.mesh && c.mesh.get() == shell) return c.mesh;
    return nullptr;
  }
  /* The scale of the thickness for an object `distance` metres from the eye, with `px_per_m` pixels per metre at
   * one metre (half the view's height times the projection's focal term; an orthographic view passes distance 1):
   * the fade, then the pixel limits, in 2 % steps. `world_scale`: the object's, for a thickness in its own units.
   * 1 with no eye (exports, bakes). */
  float outline_distance_scale(float distance, float px_per_m, float world_scale = 1.0f, int view = 0) const;  // view: 0 the Scene view, 1 the Game view / Camera Preview (task 0164: its own hysteresis)
  /* Its one material: unlit, the colour, casts no shadow, an outline hull. */
  const std::vector<MaterialPtr> &materials() const;

 private:
  struct ShellCache {
    MeshPtr mesh;
    uint64_t serial = 0;
    float offset = -1.0f;
    std::string group;  // the thickness group it was built with (task 0149)
    /* A posed skin's source (round 521): the shell of its rest (rest_shell, built for this rest at these versions, offset and
     * group) and the copy of it posed by this pose, which `mesh` is - keyed by the pose and the versions it was stamped for. */
    std::weak_ptr<const SkinPose> pose;
    uint64_t pose_version = 0, pose_deform = 0;
    MeshPtr rest_shell;
    std::shared_ptr<std::mutex> rest_lock;  // (SkinPose::rest_lock of the poses made from rest_shell)
    std::weak_ptr<const Mesh> rest_owner;
    uint64_t rest_version = 0, rest_deform = 0, rest_topo = 0;
  };
  const Mesh *posed_shell(const Mesh &src, ShellCache &c, float offset) const;
  mutable ShellCache shells_[kShellSlots];
  mutable std::vector<MaterialPtr> mats_;
  mutable Vec3 mats_color_{-1.0f, -1.0f, -1.0f};
};

/* Round 334 (task 0314, ADR 0093): the "2D in 3D" look - the object's depth squashed along the camera's view about a
 * pivot, in the Game view and renders only (the Scene view keeps the true shape for modelling), its shading the true
 * shape's. On a parent it reaches the meshes below it; a child's own Camera Flatten wins for its subtree. */
struct CameraFlatten : ComponentBase<CameraFlatten> {
  static constexpr const char *kName = "CameraFlatten";
  float amount = 0.6f;   // 0: as modelled, 1: flat (2 % of the depth kept); below 0 (round 343): exaggerated, -1 twice the depth
  int mode = 0;          // (round 343) Amount, or Focal Length: drawn as if through a lens of `focal` mm
  float focal = 85.0f;   // mm: the object's own lens in Focal Length mode (85 before a 24 mm camera: flatter; 14: swelling)
  int pivot = 0;         // Bounds Center (of this object and the meshes below), Object Origin, Bone
  std::string bone;      // (Pivot Bone) a bone below this object, by name
  int direction = 0;     // Toward the Camera (the line from the eye to the pivot), View Axis
  bool children = true;  // the meshes below this object flatten with it
  RenderRole render_role() const override { return RenderRole::CameraFlatten; }  // (the views' hash; found without a cast)
  void reflect(Reflector &r) override;
};

/* Round 339 (task 0318, ADR 0094): shape keys set by the camera's angle - Guilty Gear Xrd's per-angle corrections (a
 * mouth slid to the side in profile, a chin shortened from below). Each row brings its key in when the camera looks at
 * the reference from within its range of (yaw, pitch), fading over its falloff; in the camera views only (the Game
 * view, Camera Preview, F12), added to the renderer's own weights. On a parent it reaches the meshes below it; a
 * child's own wins. */
struct ViewAngleRow {
  std::string key;              // the shape key
  float yaw = 90.0f;            // degrees: 0 the reference's front (+Z), 90 its right (+X), 180 behind
  float pitch = 0.0f;           // degrees: 90 above, -90 below
  float range = 20.0f;          // degrees around it at full weight
  float falloff = 25.0f;        // degrees over which it fades out
  float weight = 1.0f;          // the key's weight at full
  bool mirror = false;          // also at -yaw (the key with _L / _R swapped when the mesh has it)
};
struct ViewAngleShapes : ComponentBase<ViewAngleShapes> {
  static constexpr const char *kName = "ViewAngleShapes";
  std::string reference;  // the object the angles are measured from ("" this one): the head bone on a character
  bool children = true;   // the meshes below take its weights
  std::vector<ViewAngleRow> rows;
  RenderRole render_role() const override { return RenderRole::ViewShapes; }
  void reflect(Reflector &r) override;
};
/* The camera's yaw and pitch in degrees as the reference `ref` (its world matrix) sees it: the direction to the eye, or
 * against the view's forward for an orthographic camera. */
bool view_angle_of(const Mat4 &ref, Vec3 eye, Vec3 forward, bool ortho, float &yaw, float &pitch);  // (false: no direction - the eye at the reference, a NaN)
/* The rows' weights at (yaw, pitch), added per key (`has_key` says which keys the mesh has: a mirrored row's swapped
 * name is used only when it does). */
void view_angle_weights(const ViewAngleShapes &v, float yaw, float pitch, const std::function<bool(const std::string &)> &has_key,
                        std::vector<std::pair<std::string, float>> &out);
/* Round 342 (review): true while this thread evaluates a camera view's mesh (evaluated_mesh's kinds 3-8, not a plain kind
 * nested in one - a Boolean's cutter): only then does a camera-aligned lattice face the camera, so the plain caches,
 * the lighting's keys and anything reading another object's mesh never see the camera. */
bool evaluating_camera_view();

struct Rotator : ComponentBase<Rotator> {
  static constexpr const char *kName = "Rotator";
  Vec3 degrees_per_second{0, 45, 0};
  RenderRole render_role() const override { return RenderRole::Effector; }
  void reflect(Reflector &r) override;
  void update(PlayContext &ctx) override;
};

struct Oscillator : ComponentBase<Oscillator> {
  static constexpr const char *kName = "Oscillator";
  Vec3 axis{0, 1, 0};
  float amplitude = 0.5f;
  float frequency = 0.5f;
  Vec3 origin;
  RenderRole render_role() const override { return RenderRole::Effector; }
  void reflect(Reflector &r) override;
  void start(PlayContext &ctx) override;
  void update(PlayContext &ctx) override;
};

struct PlayerController : ComponentBase<PlayerController> {
  static constexpr const char *kName = "PlayerController";
  float move_speed = 4.0f;
  float turn_speed = 120.0f;
  void reflect(Reflector &r) override;
  void update(PlayContext &ctx) override;
};

// Automatic local primitives (ADR 0196). Only the specialized Inspector edits this versioned record.
struct CompoundColliderComponent : ComponentBase<CompoundColliderComponent> {
  static constexpr const char *kName = "CompoundCollider";
  static constexpr size_t kMaxDataBytes = 4 * 1024 * 1024;
  // Keep the original Parts string, including unknown versions. Decode cc2 with the current owner ID.
  std::string data;
  bool solids_enabled = true, triggers_enabled = true, managed_trigger = false;
  int stair_choice = 0, collision_timing = 0;
  void reflect(Reflector &r) override {
    if (r.inspector()) return;
    r.text("Parts", data);
    r.field("Solids Enabled", solids_enabled);
    r.field("Triggers Enabled", triggers_enabled);
    r.field("Managed Trigger", managed_trigger);
    r.field("Stair Choice", stair_choice);
    r.field("Collision Timing", collision_timing);
  }
};

/* Unity's Box / Sphere / Capsule / Mesh Collider in one (round 362, task 0339): the object's physics shape, apart from
 * its mesh - Jolt's in Play, a green wire in the Scene view, a collider mesh in exports (scene/colliders.h).
 * A Rigidbody can move without a collider. A visible mesh alone creates no contacts. */
struct ColliderComponent : ComponentBase<ColliderComponent> {
  static constexpr const char *kName = "Collider";
  int shape = 0;  // ColliderShape: Box, Sphere, Capsule, Convex, Mesh
  int prior_shape = -1;  // Primitive temporarily replaced by Mesh, or -2 for a Mesh over a saved compound.
  int fitted_shape = -1;  // Last explicit Fit to Mesh, absent on legacy records.
  Vec3 fitted_center, fitted_dimensions;
  int collision_timing = 0;
  Vec3 center;
  Vec3 size{1, 1, 1};     // (Box)
  float radius = 0.5f;    // (Sphere, Capsule)
  float height = 2.0f;    // (Capsule, along Y)
  bool fit = true;        // the Inspector's Fit to Mesh: sized to the mesh's bounds on its next frame (on when added: it fits at once)
  void reflect(Reflector &r) override;
};

/* A VRC Light Volume (round 397, task 0374; red.sim.lightvolumes 3, MIT): VRChat's baked-lighting box - a unit cube about
 * its object, sized, turned and placed by the object's transform as the package's LightVolumeInstance is - its lighting
 * stored as SH L1 in three 3D textures on a voxel grid (at most 32 volumes at once in a world). Its fields are the
 * package's; Unity bakes it, or Blendity (Bake in Blendity, round 398). */
struct LightVolumeComponent : ComponentBase<LightVolumeComponent> {
  static constexpr const char *kName = "LightVolume";
  static constexpr int kMaxVolumes = 32, kMaxLights = 128;  // (LightVolumeManager's MaxLightVolumeCount and MaxPointLightCount)
  bool dynamic = false, additive = false;
  Vec3 color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f, smooth_blending = 0.25f;  // (smooth blending: metres at the edges, 0..1)
  float exposure = 0.0f, shadows = 0.0f, highlights = 0.0f;
  bool bake = true;                // (Unity's Bake: the package's bake takes it)
  bool bake_in_blendity = false;   // (round 398: Blendity bakes its data; Unity's Bake off so the package leaves it)
  bool adaptive_resolution = true;
  float voxels_per_unit = 3.0f;
  int resolution[3] = {16, 16, 16};  // (used when Adaptive Resolution is off)
  void reflect(Reflector &r) override;
};
/* The grid a volume bakes at: from its world size and Voxels Per Unit when adaptive (each axis rounded half to even, at
 * least 1 - the package's RecalculateAdaptiveResolution), else its own. */
void light_volume_resolution(const GameObject &g, const LightVolumeComponent &v, int out[3]);

// ADR 0197: local XZ reflector. The captured image belongs only to the current deferred view.
struct PlanarReflection : ComponentBase<PlanarReflection> {
  static constexpr const char *kName = "PlanarReflection";
  RenderRole render_role() const override { return RenderRole::Planar; }
  int quality = 1;
  float strength = 1.0f;
  void reflect(Reflector &r) override;
};

/* Unity's Reflection Probe (round 401, ADR 0099): a cubemap of the room baked at the object's position, which the
 * metal and glass inside its box reflect - box-projected when asked, blended between probes by importance and Blend
 * Distance as Unity does. Mode Baked: Generate Lighting bakes it (the path tracer), or Unity's own bake comes with
 * Unity's lightmaps; Custom: its own cubemap; Realtime: kept for Unity (drawn from the bake when there is one). The
 * box is in world axes, its size scaled by the object's scale, its offset from the object's position. */
struct ReflectionProbeComponent : ComponentBase<ReflectionProbeComponent> {
  static constexpr const char *kName = "ReflectionProbe";
  int mode = 0;  // 0 Baked, 1 Realtime, 2 Custom
  Vec3 box_size{10.0f, 10.0f, 10.0f}, box_offset{0.0f, 0.0f, 0.0f};
  bool box_projection = false;
  float intensity = 1.0f, blend_distance = 1.0f;
  int importance = 1, resolution = 128;
  bool hdr = true;
  float near_clip = 0.3f, far_clip = 1000.0f;
  int culling_mask = -1;
  TextureRef custom_cubemap;
  void reflect(Reflector &r) override;
  /* The box in world space: the object's position plus the offset, the size times the object's scale. */
  void world_box(const GameObject &g, Vec3 &bmin, Vec3 &bmax) const;
};

/* Round 402 (ADR 0100): VRChat's avatar components as Blendity's - Unity's fields by Unity's names, imported from their
 * documents (the references resolved to object names and asset paths), saved with the scene, written back into their own
 * documents by `unity_id` (the document's fileID as text; "" when made here), sent over Live Link as their own messages.
 * The Engine Component of each stays beside it (the fields not modelled, the curves). */
struct AvatarDescriptorComponent : ComponentBase<AvatarDescriptorComponent> {
  static constexpr const char *kName = "VRCAvatarDescriptor";
  std::string unity_id;
  Vec3 view_position{0.0f, 1.6f, 0.2f};
  int lip_sync = 0;  // 0 Default, 1 Jaw Flap Bone, 2 Jaw Flap Blend Shape, 3 Viseme Blend Shapes, 4 Viseme Parameter Only
  std::string jaw_bone;
  Quat jaw_closed, jaw_open;
  std::string viseme_mesh, mouth_open_shape, jaw_flap_shape;
  std::string visemes[15];
  bool eye_look = false;
  float eye_confidence = 0.5f, eye_excitement = 0.5f;
  std::string left_eye, right_eye;
  Quat look_left[5], look_right[5];  // straight, up, down, left, right
  bool look_linked[5] = {true, true, true, true, true};
  int eyelid_type = 0;  // 0 None, 1 Bones, 2 Blend Shapes
  std::string eyelid_bones[4];  // upper left, upper right, lower left, lower right
  std::string eyelids_mesh;
  int eyelid_shapes[3] = {-1, -1, -1};  // blink, looking up, looking down
  bool customize_layers = false;
  struct Layer {
    bool enabled = false;
    int type = 0;
    std::string controller, mask;
    bool is_default = true;
  };
  Layer base_layers[5], special_layers[3];
  bool custom_expressions = false;
  std::string expressions_menu, expression_parameters;
  Vec3 portrait_offset;
  Quat portrait_rotation;
  std::string unity_version;
  /* (The import's references, resolved once every object is made; not saved.) */
  int64_t jaw_fid = 0, viseme_mesh_fid = 0, left_eye_fid = 0, right_eye_fid = 0, eyelids_mesh_fid = 0, eyelid_bone_fids[4] = {0, 0, 0, 0};
  void reflect(Reflector &r) override;
};

struct PhysBoneComponent : ComponentBase<PhysBoneComponent> {
  static constexpr const char *kName = "VRCPhysBone";
  std::string unity_id;
  int version = 1, integration_type = 0;  // Simplified, Advanced
  std::string root_transform, ignore_transforms;  // (names; several joined by ';')
  Vec3 endpoint_position;
  int multi_child_type = 0;  // Ignore, First, Average
  float pull = 0.2f, spring = 0.2f, stiffness = 0.2f, gravity = 0.0f, gravity_falloff = 0.0f, immobile = 0.0f;
  int immobile_type = 0;  // All Motion, World (Experimental)
  int allow_collision = 1;  // False, True, Other
  float radius = 0.0f;
  std::string colliders;  // (names joined by ';')
  int limit_type = 0;  // None, Angle, Hinge, Polar
  float max_angle_x = 45.0f, max_angle_z = 45.0f;
  Vec3 limit_rotation;
  int allow_grabbing = 1, allow_posing = 1;
  float grab_movement = 0.5f, max_stretch = 0.0f, max_squish = 0.0f, stretch_motion = 0.0f;
  bool snap_to_hand = false, is_animated = false, reset_when_disabled = false;
  std::string parameter;
  bool show_gizmos = true;
  float bone_opacity = 0.5f, limit_opacity = 0.5f;
  int64_t root_fid = 0;
  std::vector<int64_t> ignore_fids, collider_fids;
  bool unique() const override { return false; }
  void reflect(Reflector &r) override;
};

struct PhysBoneColliderComponent : ComponentBase<PhysBoneColliderComponent> {
  static constexpr const char *kName = "VRCPhysBoneCollider";
  std::string unity_id, root_transform;
  int shape_type = 0;  // Sphere, Capsule, Plane
  bool inside_bounds = false, bones_as_spheres = false;
  float radius = 0.1f, height = 0.0f;
  Vec3 position;
  Quat rotation;
  int64_t root_fid = 0;
  bool unique() const override { return false; }
  void reflect(Reflector &r) override;
};

struct ContactComponent : ComponentBase<ContactComponent> {
  static constexpr const char *kName = "VRCContact";
  std::string unity_id, root_transform;
  bool receiver = false;  // (a Contact Receiver; else a Contact Sender)
  int shape_type = 0;  // Sphere, Capsule
  float radius = 0.1f, height = 0.0f;
  Vec3 position;
  Quat rotation;
  std::string tags;  // (joined by ';')
  bool allow_self = true, allow_others = true, local_only = false;
  int receiver_type = 0;  // Constant, On Enter, Proximity
  std::string parameter;
  float value = 1.0f, min_velocity = 0.0f;
  int64_t root_fid = 0;
  bool unique() const override { return false; }
  void reflect(Reflector &r) override;
};

struct VRCConstraintComponent : ComponentBase<VRCConstraintComponent> {
  static constexpr const char *kName = "VRCConstraint";
  std::string unity_id;
  int kind = 0;  // Parent, Position, Rotation, Scale, LookAt, Aim
  bool is_active = true, solve_in_local_space = false, freeze_to_world = false, rebake_offsets_when_unfrozen = false, locked = true;
  float global_weight = 1.0f;
  std::string target_transform;
  struct Source {
    std::string transform;
    float weight = 1.0f;
    Vec3 position_offset, rotation_offset;  // (a Parent constraint's, per source; degrees)
    int64_t fid = 0;
  };
  std::vector<Source> sources;  // (at most 16, as the SDK's)
  Vec3 position_offset, rotation_offset, scale_offset{1.0f, 1.0f, 1.0f};  // (the single-offset kinds)
  Vec3 position_at_rest, rotation_at_rest, scale_at_rest{1.0f, 1.0f, 1.0f};
  bool affects[3] = {true, true, true};  // (X, Y, Z of the kind's own part; a Parent constraint's position part)
  bool affects_rotation[3] = {true, true, true};  // (a Parent constraint's rotation part)
  int64_t target_fid = 0;
  static std::atomic<int> live;  // (as IKConstraint's: none, and the pose step walks nothing)
  VRCConstraintComponent() { live.fetch_add(1, std::memory_order_relaxed); }
  VRCConstraintComponent(const VRCConstraintComponent &o)
      : ComponentBase<VRCConstraintComponent>(o), unity_id(o.unity_id), kind(o.kind), is_active(o.is_active), solve_in_local_space(o.solve_in_local_space),
        freeze_to_world(o.freeze_to_world), rebake_offsets_when_unfrozen(o.rebake_offsets_when_unfrozen), locked(o.locked), global_weight(o.global_weight),
        target_transform(o.target_transform), sources(o.sources), position_offset(o.position_offset), rotation_offset(o.rotation_offset), scale_offset(o.scale_offset),
        position_at_rest(o.position_at_rest), rotation_at_rest(o.rotation_at_rest), scale_at_rest(o.scale_at_rest), target_fid(o.target_fid) {
    for (int k = 0; k < 3; k++) affects[k] = o.affects[k], affects_rotation[k] = o.affects_rotation[k];
    live.fetch_add(1, std::memory_order_relaxed);
  }
  VRCConstraintComponent &operator=(const VRCConstraintComponent &) = default;
  ~VRCConstraintComponent() override { live.fetch_sub(1, std::memory_order_relaxed); }
  bool unique() const override { return false; }
  void reflect(Reflector &r) override;
};

/* Round 403: VRChat's world components as Blendity's - the Scene Descriptor and the Pipeline Manager, Unity's fields. */
struct SceneDescriptorComponent : ComponentBase<SceneDescriptorComponent> {
  static constexpr const char *kName = "VRCSceneDescriptor";
  std::string unity_id;
  std::string spawns;  // (object names joined by ';')
  int spawn_order = 0;        // First, Sequential, Random, Demo
  int spawn_orientation = 0;  // Default, Align Player With Spawn Point, Align Room With Spawn Point
  std::string reference_camera;
  float respawn_height = -100.0f;
  int respawn_behaviour = 0;  // Respawn, Destroy (the SDK's order)
  bool forbid_user_portals = false, auto_spatialize = false;
  int interact_thru_layers = 0, capacity = 0;
  Vec3 gravity{0.0f, -9.81f, 0.0f};
  float draw_distance = 0.0f;
  std::string unity_version;
  std::vector<int64_t> spawn_fids;
  int64_t camera_fid = 0;
  void reflect(Reflector &r) override;
};

struct PipelineManagerComponent : ComponentBase<PipelineManagerComponent> {
  static constexpr const char *kName = "PipelineManager";
  std::string unity_id, blueprint_id;
  int content_type = 0;  // Avatar, World
  void reflect(Reflector &r) override;
};

struct AnimatorComponent : ComponentBase<AnimatorComponent> {
  static constexpr const char *kName = "Animator";
  std::string unity_id, controller, avatar;
  bool apply_root_motion = false;
  int update_mode = 0, culling_mode = 0;
  void reflect(Reflector &r) override;
};

/* A component of another engine that Blendity keeps but doesn't run (round 370, task 0347): a Unity script (C#,
 * UdonSharp), VRChat's components and anything else Unity puts on an object - its type, its script's GUID and its
 * data as the engine wrote it, saved with the scene and written back unchanged (task 0349). The engine is where code
 * is written; Blendity carries it. */
struct EngineComponent : ComponentBase<EngineComponent> {
  static constexpr const char *kName = "EngineComponent";
  std::string engine = "Unity";  // (Unity; Godot, Unreal and Blender later)
  std::string type;              // (the script's class, or Unity's component type: "Spin", "VRC_AvatarDescriptor", "AudioSource")
  std::string script;            // (the script's GUID, when it is one)
  std::string data;              // (the engine's own text of it: Unity's YAML document)
  bool native = false;           // (round 403: a Blendity component holds this document's fields - the text here is read-only)
  bool unique() const override { return false; }  // (an object holds many: an avatar its descriptor and its PhysBones)
  void reflect(Reflector &r) override;
  /* Round 403 (ADR 0101): the document's own fields in the Inspector - typed by their shape (number, text, a vector, a
   * colour, a reference, a nested block, a list), under Unity's names - an edit rewriting that line of `data`. */
  void reflect_fields(Reflector &r);
  /* The document's fileID from its header line (0 when there is none). */
  int64_t unity_file_id() const;
  /* (The parsed document, kept while `data` is unchanged: the Inspector reads it every frame.) */
  std::shared_ptr<const void> parsed_;
  size_t parsed_hash_ = 0;
};

/* Where an imported object came from in Unity (round 372, task 0349): its prefab or scene file (project-relative)
 * and its GameObject's and Transform's fileIDs there - what Export Unity Package writes its edits back into. An
 * object of a nested prefab is marked: its edits stay Blendity's (they'd change every copy of the prefab). */
struct UnityOrigin : ComponentBase<UnityOrigin> {
  static constexpr const char *kName = "UnityOrigin";
  std::string file, game_object, transform;  // (fileIDs as text: 64-bit and negative)
  bool nested = false;
  void reflect(Reflector &r) override;
};

/* Where an imported object came from in Godot (round 373, task 0350): its .tscn (project-relative) and its node's
 * path from the scene's root ("." the root) - what Export Godot Scene writes its transform and visibility back into;
 * its transform as Godot's text when it came in (unchanged: its line left alone), and whether it or its parent is a
 * light or camera (turned 180 degrees about Y against Godot's -Z). */
struct GodotOrigin : ComponentBase<GodotOrigin> {
  static constexpr const char *kName = "GodotOrigin";
  std::string file, path, transform;
  bool turned = false, parent_turned = false;
  void reflect(Reflector &r) override;
};

/* Unity's LOD Group (round 363, task 0340): the mesh at a few triangle ratios, the Game view showing the level its
 * height on screen calls for, exports writing <name>_LOD<n> (scene/lod.h). */
struct LODGroupComponent : ComponentBase<LODGroupComponent> {
  static constexpr const char *kName = "LODGroup";  // (Unity's "LOD Group"; one word for the console)
  static constexpr int kMax = 4;
  int levels = 3;
  float ratio[kMax] = {1.0f, 0.5f, 0.25f, 0.1f};    // each level's share of the triangles (level 0: the mesh)
  float screen[kMax] = {0.5f, 0.25f, 0.1f, 0.03f};  // shown while the object stands at least this much of the view's height
  bool cull = false;                                // below the last level's: not drawn (Unity's Culled)
  void reflect(Reflector &r) override;
  /* (Runtime: the decimated levels of a base mesh, made on first use and again when that mesh or the ratios change;
   * a few bases kept - scene/lod.cpp.) */
  struct Levels {
    uint64_t uid = 0, version = 0, deform = 0, ratios = 0;
    std::vector<std::shared_ptr<Mesh>> meshes;
  };
  mutable std::vector<Levels> cache;
};

struct Rigidbody : ComponentBase<Rigidbody> {
  static constexpr const char *kName = "Rigidbody";
  float mass = 1.0f;
  bool use_gravity = true;
  bool is_kinematic = false;
  float bounciness = 0.5f;
  float drag = 0.05f;
  Vec3 velocity;
  void reflect(Reflector &r) override;
};

struct SubdivisionSurface : ComponentBase<SubdivisionSurface> {
  static constexpr const char *kName = "SubdivisionSurface";
  int levels = 1;
  bool smooth = true;  // Catmull-Clark vs simple
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

struct SmoothModifier : ComponentBase<SmoothModifier> {
  static constexpr const char *kName = "SmoothModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  float factor = 0.5f;
  int iterations = 4;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* The 2D look's normals (task 0149, ADR 0048): both write the evaluated mesh's custom normals and move nothing.
 * Smooth Normals: each vertex's normal averaged with its neighbours' N times (an anime face loses its bumps' shading
 * while keeping its shape); Normal Transfer: the normals of a proxy's surface (a sphere or capsule round the head,
 * Blender's Data Transfer trick) at the nearest point. */
struct SmoothNormalsModifier : ComponentBase<SmoothNormalsModifier> {
  static constexpr const char *kName = "SmoothNormalsModifier";
  std::string vertex_group;
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  float factor = 1.0f;
  int iterations = 6;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};
struct NormalTransferModifier : ComponentBase<NormalTransferModifier> {
  static constexpr const char *kName = "NormalTransferModifier";
  std::string object;  // the proxy, by name
  std::string vertex_group;
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  float blend = 1.0f;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;
  uint64_t modifier_dependency_hash() const override;
  bool unique() const override { return false; }
};

/* Skin jiggle without bones (task 0153): a vertex group's vertices moved together by a damped spring on the group's
 * centre, driven by the centre's acceleration (the tissue trails a landing, a step), as a jiggle bone would move them;
 * for meshes whose rig has no such bones. It runs on the simulated clock (Play, spring::step), so it rests in the
 * editor. */
struct JiggleModifier : ComponentBase<JiggleModifier> {
  static constexpr const char *kName = "JiggleModifier";
  std::string vertex_group;
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  float stiffness = 0.5f;  // 0..1: how fast it returns
  float damping = 0.3f;    // 0..1: how fast the bounce dies
  float lag = 0.5f;        // 0..1: how much of the body's acceleration it trails
  float limit = 0.05f;     // metres: how far it may move
  /* Runtime (not saved): the group's centre and speed a step ago, the offset and its speed, the clock it was stepped
   * at, and how much is known (1 the centre, 2 its speed too: no kick on the first steps). */
  mutable Vec3 centre_prev, vel_prev, offset, offset_vel;
  mutable double clock_prev = -1.0;
  mutable int primed = 0;
  void step_spring(Vec3 centre, double clock) const;  // spring_bones.cpp
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;                 // spring_bones.cpp
  uint64_t modifier_dependency_hash() const override;  // spring_bones.cpp
  bool unique() const override { return false; }
};

struct MirrorModifier : ComponentBase<MirrorModifier> {
  static constexpr const char *kName = "MirrorModifier";
  bool x = true, y = false, z = false;
  bool merge = true;
  float merge_distance = 0.001f;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

struct ArrayModifier : ComponentBase<ArrayModifier> {
  static constexpr const char *kName = "ArrayModifier";
  int count = 3;
  Vec3 relative_offset{1, 0, 0};  // in multiples of the mesh size
  Vec3 constant_offset{0, 0, 0};  // in object units
  int mode = 0;            // 0 Offset, 1 Radial
  int radial_axis = 1;     // X, Y, Z
  float radial_angle = 360.0f;
  bool merge = false;
  float merge_distance = 0.001f;
  /* Blender's Fit Type (task 0042): 0 Fixed Count, 1 Fit Length (copies that fit fit_length), 2 Fit Curve (the
   * named Curve object's length). Offset mode only. */
  int fit_type = 0;
  float fit_length = 4.0f;
  std::string curve;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  uint64_t modifier_dependency_hash() const override;  // curve.cpp
  bool unique() const override { return false; }
};

struct SolidifyModifier : ComponentBase<SolidifyModifier> {
  static constexpr const char *kName = "SolidifyModifier";
  float thickness = 0.05f;
  float offset = -1.0f;
  bool even_thickness = false;
  bool fill_rim = true;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Boolean modifier (Manifold solver). Needs Blender's libraries. */
struct BooleanModifier : ComponentBase<BooleanModifier> {
  static constexpr const char *kName = "BooleanModifier";
  std::string object;  // the cutter, by GameObject name (Blender: Object field)
  int operation = 0;   // 0 Difference, 1 Union, 2 Intersect
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  uint64_t modifier_dependency_hash() const override;
  bool unique() const override { return false; }
  mutable std::string last_error;  // shown once in the Console, not every frame
};

/* Blender: Decimate modifier (Collapse), through meshoptimizer. */
struct DecimateModifier : ComponentBase<DecimateModifier> {
  static constexpr const char *kName = "DecimateModifier";
  float ratio = 0.5f;  // fraction of triangles to keep
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};


/* Blender: Bevel modifier. */
struct BevelModifier : ComponentBase<BevelModifier> {
  static constexpr const char *kName = "BevelModifier";
  float width = 0.05f;
  int segments = 1;
  float profile = 0.5f;  // 0.5 round, 0.25 flat, toward 1 convex, toward 0 concave
  int limit_method = 1;  // 0 None (every edge), 1 Angle
  float angle = 30.0f;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Triangulate modifier. */
struct TriangulateModifier : ComponentBase<TriangulateModifier> {
  static constexpr const char *kName = "TriangulateModifier";
  int min_vertices = 4;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Weld modifier (merge by distance). */
struct WeldModifier : ComponentBase<WeldModifier> {
  static constexpr const char *kName = "WeldModifier";
  float distance = 0.001f;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Wireframe modifier. */
struct WireframeModifier : ComponentBase<WireframeModifier> {
  static constexpr const char *kName = "WireframeModifier";
  float thickness = 0.02f;
  bool even_thickness = true;
  bool replace_original = true;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Displace modifier with a procedural noise texture. */
struct DisplaceModifier : ComponentBase<DisplaceModifier> {
  static constexpr const char *kName = "DisplaceModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  float strength = 0.2f;
  float midlevel = 0.5f;
  float noise_scale = 0.5f;
  int octaves = 3;
  int seed = 1;
  int direction = 0;  // Normal, X, Y, Z
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Simple Deform modifier (Twist, Bend, Taper, Stretch). */
struct SimpleDeformModifier : ComponentBase<SimpleDeformModifier> {
  static constexpr const char *kName = "SimpleDeformModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  int mode = 0;          // Twist, Bend, Taper, Stretch
  float angle = 45.0f;   // Twist / Bend (degrees)
  float factor = 0.5f;   // Taper / Stretch
  int axis = 1;          // X, Y, Z (Y is up here; Blender's default is its up, Z)
  float lower = 0.0f, upper = 1.0f;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Blender: Cast modifier. */
struct CastModifier : ComponentBase<CastModifier> {
  static constexpr const char *kName = "CastModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  int shape = 0;  // Sphere, Cylinder, Cuboid
  float factor = 0.5f;
  float radius = 0.0f;
  int axis = 1;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* A Curve object's control points (task 0042). Handles are Blender's Auto handles. */
struct CurvePoint {
  Vec3 position;
  float tilt = 0.0f;    // degrees round the curve
  float radius = 1.0f;  // scales what a Curve modifier bends along it
};

/* Blender: a Curve object (Bezier with Auto handles; Poly); Catmull-Rom also passes through every point.
 * Sampled by sample_curve (curve.h). Drawn in the Scene view; its points move with the gizmo. */
struct Curve : ComponentBase<Curve> {
  static constexpr const char *kName = "Curve";
  int type = 0;  // Bezier, Catmull-Rom, Poly
  bool closed = false;
  int resolution = 12;  // samples per segment
  std::vector<CurvePoint> points;
  static constexpr int kMaxPoints = 4096;
  /* What the path is made from (type, closed, resolution, every point), hashed straight from the fields. */
  uint64_t content_key() const;
  /* The path in the curve's own space, kept until content_key() changes: the Scene view draws it every frame. */
  const CurvePath &local_path() const;
  void reflect(Reflector &r) override;
  RenderRole render_role() const override { return RenderRole::Curve; }  // found without a dynamic_cast (the Scene view draws it)
  int control_point_count() const override { return (int)points.size(); }
  Vec3 control_point(int i) const override { return points[(size_t)i].position; }
  void set_control_point(int i, Vec3 p) override {
    if (i >= 0 && i < (int)points.size()) points[(size_t)i].position = p;
  }

 private:
  mutable std::shared_ptr<const CurvePath> path_;  // shared by copies until one changes (the key is checked)
  mutable uint64_t path_key_ = 0;
};

/* Blender: Curve modifier (MOD_curve.cc). Bends the mesh along a Curve object: the coordinate along the deform
 * axis becomes a distance along the curve, the other two an offset in its frame. Deform-only (ADR 0022). */
struct CurveModifier : ComponentBase<CurveModifier> {
  static constexpr const char *kName = "CurveModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  std::string object;    // the Curve object, by name (as the Boolean's cutter)
  int deform_axis = 0;   // X, Y, Z, -X, -Y, -Z
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;              // curve.cpp
  uint64_t modifier_dependency_hash() const override;  // curve.cpp
  bool unique() const override { return false; }
};

/* Blender: a Lattice object (task 0043): a box of points round a mesh, which a Lattice modifier moves the mesh with.
 * The points rest on a unit cube (-0.5..0.5) in the object's space, so the object's scale sizes the box. */
struct Lattice : ComponentBase<Lattice> {
  static constexpr const char *kName = "Lattice";
  static constexpr int kMaxRes = 32;
  int points_u = 2, points_v = 2, points_w = 2;
  int interpolation = 1;      // Linear, B-Spline (Blender's default)
  std::vector<Vec3> offsets = std::vector<Vec3>(8, Vec3(0.0f));  // each point from its rest place; u fastest, then v, then w
  /* Round 342 (task 0320, ADR 0094): the box turned to face the camera in the camera views - X the screen's right, Y its
   * up, Z toward the eye - so its points shape the silhouette as the camera sees it; elsewhere (the Scene view, exports)
   * it moves nothing. The views set where the camera is (view_on and the eye) for their collect. */
  bool align_to_camera = false;
  mutable bool view_on = false;
  mutable bool view_ortho = false;
  mutable Vec3 view_eye{0.0f}, view_forward{0.0f, 0.0f, 1.0f}, view_up{0.0f, 1.0f, 0.0f};
  /* Whether a point is off its rest (an aligned box at rest moves nothing: no camera in its result's key). */
  bool moved() const;
  /* The box's frame in the world: its object's, or (Align to Camera) turned to face the camera; false when an aligned
   * box has no camera (it moves nothing then). */
  bool frame(const GameObject &object, Mat4 &out) const;
  int size() const;
  Vec3 rest_point(int i) const;
  /* How far a point of the box at q (lattice space) moves: the offsets round it blended (lattice.cpp). Outside the
   * box, the nearest border cell's blend. */
  Vec3 displacement(Vec3 q) const;
  /* New resolution, keeping the shape: the new points take the displacement the old lattice gave their rest places. */
  void resample(int u, int v, int w);
  uint64_t content_key() const;
  void reflect(Reflector &r) override;
  RenderRole render_role() const override { return RenderRole::Lattice; }
  int control_point_count() const override;
  Vec3 control_point(int i) const override;
  void set_control_point(int i, Vec3 p) override;
};

/* Blender: Lattice modifier. Moves the mesh with a Lattice object's points (deform-only, ADR 0022). */
struct LatticeModifier : ComponentBase<LatticeModifier> {
  static constexpr const char *kName = "LatticeModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  std::string object;  // the Lattice object, by name
  float strength = 1.0f;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;                 // lattice.cpp
  uint64_t modifier_dependency_hash() const override;  // lattice.cpp
  bool unique() const override { return false; }
};

/* Runs one modifier of a stack with the vertex-group rules of ADR 0024 (scene.cpp). */
void run_modifier(const Component &c, Mesh &m);
/* A deformer's Vertex Group / Invert Group fields (ADR 0024). */
void reflect_group_limit(Reflector &r, std::string &group, bool &invert);

/* Mean value coordinates of x over a closed triangle mesh (Ju, Schaefer, Warren 2005), one weight per vertex into w
 * (mesh_deform.cpp). They sum to 1 and reproduce affine maps. */
void mean_value_coordinates(const Vec3 &x, const std::vector<Vec3> &p, const std::vector<uint32_t> &t, float *w);

/* Blender: Mesh Deform modifier (task 0044, ADR 0023). Bound to a closed cage mesh, the mesh follows the cage's
 * vertices by mean value coordinates. Bind keeps the cage's rest shape; the weights are a cache. Deform-only. */
struct MeshDeformWeights;
struct MeshDeformModifier : ComponentBase<MeshDeformModifier> {
  static constexpr const char *kName = "MeshDeformModifier";
  std::string vertex_group;  // Blender's Vertex Group (empty: the whole mesh)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  std::string object;               // the cage, by name
  std::vector<Vec3> bind_verts;     // the cage at Bind, in this object's space (empty: not bound)
  std::vector<uint32_t> bind_tris;  // its triangles
  bool bound() const { return !bind_verts.empty(); }
  /* Reads the cage as it is now. False (and why) for an open, non-manifold, flat or missing cage. */
  bool bind(std::string *error);
  void unbind();
  uint64_t bind_key() const;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;                 // mesh_deform.cpp
  uint64_t modifier_dependency_hash() const override;  // mesh_deform.cpp
  bool unique() const override { return false; }
  mutable std::string last_error;  // shown in the Inspector, logged once

 private:
  mutable std::shared_ptr<MeshDeformWeights> weights_;
  mutable std::string bind_text_;
  mutable uint64_t bind_text_key_ = 0;
};

/* Skeletons (task 0047, ADR 0025): a bone is a GameObject with a Bone component under a root with an Armature; posing
 * is moving and turning the bone objects. Blender's bones point along their +Y. */
struct Bone : ComponentBase<Bone> {
  static constexpr const char *kName = "Bone";
  float length = 1.0f;
  bool deform = true;  // moves the vertex group named after it
  /* The rest pose: this bone's place relative to its parent (what skins measure poses from). */
  Vec3 rest_position;
  Quat rest_rotation;     // exact (Euler angles lose up to a degree near 90 degrees of X)
  Vec3 rest_euler_hint;   // what the Inspector shows for it
  Vec3 rest_scale{1, 1, 1};
  bool spring_ignored = false;  // "not a spring chain": Find Spring Chains doesn't offer the chain it starts (task 0120)
  Mat4 rest_matrix() const;
  void set_rest(const Transform &t);  // the bone's current local transform becomes its rest (skin.cpp)
  void reflect(Reflector &r) override;
  RenderRole render_role() const override { return RenderRole::Bone; }  // the Scene view draws and picks bones
};

/* On a skeleton's root (Blender's Armature object data settings). */
struct Armature : ComponentBase<Armature> {
  static constexpr const char *kName = "Armature";
  int deform = 0;  // Linear, Dual Quaternion
  bool show_bones = true;
  bool rest_position = false;  // skins show the mesh unposed
  bool in_front = true;        // bones drawn over the meshes
  float body_mass = 75.0f;     // kg: the whole body, shared among the bones by the volume each moves (task 0115)
  /* Puppet Posing's handles set by hand (round 324): "Left Hand=Bone.003; Head=head" - a handle the rig's analysis
   * finds wrongly is put on the bone named; the others stay found. */
  std::string puppet_bones;
  /* Round 347: one entry of puppet_bones by its name ("" none), and set ("" takes it out; the others kept). */
  std::string puppet_bone(const std::string &key) const;
  void set_puppet_bone(const std::string &key, const std::string &bone);
  float control_size = 1.0f;  // (round 346) Puppet Posing's controls, times a twelfth of the rig's height
  KeptCache<struct ArmaturePose> pose;  // (round 469: the bones' matrices, shared by the skins bound to it - skin.cpp)
  static inline bool show_body_mass = true;  // (the Inspector shows it while the physics tools are switched on: task 0124)
  void reflect(Reflector &r) override;
};

/* Blender: Armature modifier. Moves each vertex by the bones its vertex groups name (ADR 0025). Deform-only. */
struct SkinModifier : ComponentBase<SkinModifier> {
  static constexpr const char *kName = "SkinModifier";
  std::string object;  // the armature's root, by name
  int max_influences = 4;
  std::string vertex_group;  // Blender: Armature modifier > Vertex Group (only these vertices follow the bones)
  bool invert_group = false;
  const std::string *limit_group(bool &invert) const override {
    invert = invert_group;
    return &vertex_group;
  }
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  bool is_deform_only() const override { return true; }
  void modify(Mesh &m) const override;                 // skin.cpp
  uint64_t modifier_dependency_hash() const override;  // skin.cpp
  bool unique() const override { return false; }
  /* Round 469 (ADR 0124): the key it last gave, with what it held for (skin.cpp), and each vertex's bones. */
  KeptCache<struct SkinKeep> keep;
  KeptCache<struct SkinBinding> binding;
};

/* A bone of an armature: its object, its world matrix now, its rest matrix relative to the root's parent. */
struct ArmatureBone {
  const GameObject *object;
  const Bone *bone;
  Mat4 world, rest;
};
void armature_bones(const GameObject &root, std::vector<ArmatureBone> &out);
Mat4 armature_base(const GameObject &root);  // the root's parent's world matrix (rest matrices are relative to it)
struct ExportSkin;  // export.h
/* Round 378: the armature's skeleton and the mesh's weights as its Skin modifier deforms (skin.cpp; the export adds a
 * clip). In two halves for Live Link (review 378): the skeleton, read from the scene, and the weights, from a copy of
 * the mesh on a worker. */
struct SkinJoints {
  std::shared_ptr<ExportSkin> skin;            // (its joints; no weights yet)
  std::unordered_map<std::string, int> deform;  // a deforming bone's name -> its joint
  int still = 0;                                // the joint a vertex no bone moves follows (the mesh's own, under the rig)
  int max_influences = 4;
  std::string limit;  // (the Skin's vertex group: only its vertices follow; `invert`: only the others)
  bool invert = false;
};
SkinJoints skin_joints(GameObject &arm, const GameObject &owner, const SkinModifier &skin);
void skin_weights(const SkinJoints &j, const Mesh &m, ExportSkin &out);
std::shared_ptr<ExportSkin> skin_for_export(GameObject &arm, const Mesh &m, const GameObject &owner, const SkinModifier &skin);
/* Automatic weights: groups named after the bones, from each vertex's distance to them (skin.cpp). */
bool skin_bind_automatic(const SkinModifier &s, Mesh &m, std::string *error = nullptr);
struct BoneSegment;  // skin_weights.h
/* Each deforming bone of the modifier's armature at rest, head to tail, in the mesh's space (task 0057). */
bool skin_bone_segments(const SkinModifier &s, std::vector<BoneSegment> &out, std::string *error = nullptr);
Quat slerp(Quat a, Quat b, float t);  // skin.cpp
/* How long one unit of a bone's length is in the world: its world scale along its +Y (a Blender FBX armature is scaled
 * x100 or x0.01, and a bone's `length` is in its own units). 1 when the matrix is degenerate (task 0144). */
float bone_world_unit(const GameObject &bone);  // skin.cpp

/* Blender: Inverse Kinematics bone constraint (task 0048). On a chain's end bone: the chain turns so the end's tip
 * reaches the target object; two bones are solved exactly in the pole's plane, longer chains by CCD (ik.cpp). */
struct IKConstraint : ComponentBase<IKConstraint> {
  static constexpr const char *kName = "IKConstraint";
  std::string target;  // by name
  std::string pole;    // optional: the bend points towards it
  int chain_length = 2;
  int iterations = 20;
  float weight = 1.0f;
  /* Task 0156: the end bone (the foot below a shin, the hand below a forearm) takes the target's rotation times the
   * offset captured when the IK was made - Blender's IK "Rotation", Maya's orient constraint on the handle. */
  bool rotate_end = false;
  Quat end_offset;
  bool end_set = false;  // the offset captured (Add IK, ik orient, or the first solve after Rotate End is ticked)
  uint64_t last_key = 0;               // the inputs of the last solve (unchanged: nothing to do)
  uint64_t target_id = 0, pole_id = 0;  // where the names were last found
  static std::atomic<int> live;        // constraints in existence: none, and the per-frame solve walks nothing
  IKConstraint() { live.fetch_add(1, std::memory_order_relaxed); }
  IKConstraint(const IKConstraint &o) : ComponentBase<IKConstraint>(o), target(o.target), pole(o.pole), chain_length(o.chain_length),
                                         iterations(o.iterations), weight(o.weight), rotate_end(o.rotate_end), end_offset(o.end_offset), end_set(o.end_set) {
    live.fetch_add(1, std::memory_order_relaxed);
  }
  IKConstraint &operator=(const IKConstraint &) = default;
  ~IKConstraint() override { live.fetch_sub(1, std::memory_order_relaxed); }
  void reflect(Reflector &r) override;
};
Quat rotation_between(Vec3 a, Vec3 b);  // the shortest-arc rotation taking direction a to b (ik.cpp)
std::vector<GameObject *> ik_chain(GameObject &end, int length);  // a constraint's bones, root first (ik.cpp)

/* A rig control (task 0067, ADR 0031): the shape an animator grabs instead of a bone - Blender's custom bone shapes,
 * Maya's NURBS controller curves - drawn as wire over the scene, coloured by side (left blue, right red, middle
 * yellow). An IK target or pole, a general control, or an FK control that turns the bone it names (`drives`) as it
 * is turned itself. */
struct RigControl : ComponentBase<RigControl> {
  static constexpr const char *kName = "Rig Control";
  enum Shape : int { Circle, Square, Box, Diamond, Sphere, Arrows, Cross, Root };
  enum Side : int { SideAuto, Centre, Left, Right };
  enum Role : int { Control, IKTarget, IKPole, FK };
  int shape = Circle, side = SideAuto, role = Control;
  float size = 0.25f;
  std::string drives;  // FK: the bone it turns, by name
  uint64_t drives_id = 0;  // where the name was last found
  bool in_front = true;
  static std::atomic<int> live;  // controls in existence (none: the constraint pass skips them)
  RigControl() { live.fetch_add(1, std::memory_order_relaxed); }
  RigControl(const RigControl &o)
      : ComponentBase<RigControl>(o), shape(o.shape), side(o.side), role(o.role), size(o.size), drives(o.drives), in_front(o.in_front) {
    live.fetch_add(1, std::memory_order_relaxed);
  }
  RigControl &operator=(const RigControl &) = default;
  ~RigControl() override { live.fetch_sub(1, std::memory_order_relaxed); }
  void reflect(Reflector &r) override;
};
/* Left or Right from Side, or (Auto) from the name: Left / .L / _L / L_ ..., Right likewise; else Centre. */
int rig_control_side(const GameObject &g, const RigControl &c);
/* Solves every IK constraint whose inputs changed (after Scene::update in Play, before drawing in the editor). True
 * when bones turned. The solved rotations are a pose, not an edit: they make no undo step of their own. */
bool solve_constraints(Scene &scene);
bool ik_drives(const Scene &scene, const GameObject &bone);  // an enabled IK chain turns this bone (the gizmo refuses it)
/* The bone below an IK chain's end (the foot, the hand: the child bone whose head sits at the end's tip - a twist
 * bone beside it starts elsewhere), or null (task 0156). */
GameObject *ik_end_bone(GameObject &end);
/* Round 348: an IK at Weight 0 is off - FK: the bones keep their own pose (turned by hand or keyed), the solve leaves
 * them; under 1 it blends from the rest pose. */
bool ik_off(const IKConstraint &ik);
/* Round 348: the IK's target to the chain's tip (turned with the end bone when Rotate End is on) and its pole off the
 * middle joint along the bend, so solving gives the pose the bones have now (FK to IK without a jump). False without
 * a target. */
bool ik_match_to_pose(Scene &scene, GameObject &owner);
/* The bones an enabled IK constraint turns: its chain, and the end bone when Rotate End is on (task 0156). */
std::vector<GameObject *> ik_turned_bones(GameObject &owner, const IKConstraint &ik);
/* True when `bone` is the end bone a Rotate End IK turns (the gizmo says to turn the handle, not move it). */
bool ik_end_driven(const Scene &scene, const GameObject &bone);
/* Rotate End on, with the offset that keeps the end bone as it is now against the target's rotation (task 0156). */
bool ik_orient_end(Scene &scene, GameObject &bone);
/* Rig presets: a skeleton with an Armature, IK on its limbs with target and pole objects. Its root is returned. */
GameObject *create_rig(Scene &scene, bool quadruped, Vec3 at, float height = 0.0f);  // (height: the figure's, round 356; 0 the preset's 1.78 m / 0.76 m)
/* Adds two-bone IK to the arms and legs of a skeleton under `root` found by bone names (Mixamo, Unity, Rigify). */
int add_humanoid_ik(Scene &scene, GameObject *root);
/* Which limb a bone is by its name (Mixamo "mixamorig:LeftUpLeg", Unity "LeftUpperLeg", Rigify "thigh.L"): side 0 left,
 * 1 right; limb 0 upper leg, 1 lower leg, 2 upper arm, 3 lower arm (ik.cpp; the walking rig reads it too, task 0124). */
bool limb_of(const std::string &name, int &side, int &limb);
std::vector<std::string> name_words(const std::string &name);  // (task 0279: lower-case words, camel case split)
int name_side(const std::vector<std::string> &words);          // 0 left, 1 right, -1 none
/* IK on a bone and its parent with a new target at its tip and a pole off its bend (the Rigging window's Add IK). */
IKConstraint *add_ik_to_bone(Scene &scene, GameObject *bone);
/* The object the IK constraint on `bone` aims at, looked for in its own character first (two copies share names). */
GameObject *ik_target_of(const Scene &scene, const GameObject &bone);
GameObject *ik_pole_of(const Scene &scene, const GameObject &bone);  // (its pole, found the same way - round 348)

/* Blender: Screw modifier (lathe). */
struct ScrewModifier : ComponentBase<ScrewModifier> {
  static constexpr const char *kName = "ScrewModifier";
  float angle = 360.0f;
  int steps = 24;
  float screw = 0.0f;   // rise per turn
  int iterations = 1;
  int axis = 1;
  bool merge = true;
  bool flip = false;
  void reflect(Reflector &r) override;
  bool is_modifier() const override { return true; }
  void modify(Mesh &m) const override;
  bool unique() const override { return false; }
};

/* Parametric shapes (procedural.cpp): Unity ProBuilder's Shape component /
 * Blender's Add Mesh with Adjust Last Operation. The editor rebuilds the
 * MeshFilter's mesh when a setting changes, and drops this component (the
 * mesh becomes an ordinary one) as soon as the mesh itself is edited. */
enum class ShapeKind { Box, Plane, Cylinder, Cone, Sphere, Icosphere, Torus, Capsule, Pipe, Arch, Stairs, Wedge, Prism };
constexpr int kShapeCount = 13;
extern const char *const kShapeNames[kShapeCount];

struct ProceduralShape : ComponentBase<ProceduralShape> {
  static constexpr const char *kName = "ProceduralShape";
  int shape = 0;            // ShapeKind
  Vec3 size{1, 1, 1};       // Box, Plane, Stairs, Wedge
  int subdivisions = 1;     // Box / Plane faces per side, Icosphere level
  float radius = 0.5f;      // round shapes; Torus: major radius
  float radius2 = 0.25f;    // Cone: top radius; Torus: minor radius
  float thickness = 0.1f;   // Pipe, Arch
  float height = 1.0f;      // Cylinder, Cone, Capsule, Pipe, Prism; Arch: depth
  float angle = 180.0f;     // Arch
  int segments = 24, rings = 12, sides = 6, steps = 8;
  bool fill_under = true;   // Stairs
  bool smooth = true;
  /* What the editor last built (not saved): the settings' hash and the mesh it made. */
  uint64_t built_hash = 0;
  const Mesh *built_mesh = nullptr;
  uint64_t built_version = 0;
  void reflect(Reflector &r) override;
  MeshPtr build() const;      // settings made safe first (finite, in range)
  MeshPtr build_raw() const;  // as they are
};
/* ------------------------------------------------------------ GameObject */

struct Transform {
  Vec3 position;
  Quat rotation;
  Vec3 scale{1, 1, 1};
  Vec3 euler_hint;  // keeps Inspector euler angles stable (Unity does the same)
};

/* A matrix as position, rotation and scale (a mirrored matrix keeps a negative X scale); shear is dropped. */
Transform transform_from_matrix(const Mat4 &m);

class GameObject {
 public:
  uint64_t id = 0;
  uint64_t blockout_peer = 0;  // Reciprocal scene ID. Ordinary duplicates start unpaired.
  std::string name = "GameObject";
  bool active = true;
  GameObject *parent = nullptr;
  std::vector<GameObject *> children;
  std::vector<std::unique_ptr<Component>> components;

  const Transform &local() const { return local_; }
  void set_local_position(Vec3 p) { local_.position = p; mark_dirty(); }
  void set_local_rotation(Quat q) { local_.rotation = normalize(q); local_.euler_hint = local_.rotation.to_euler(); mark_dirty(); }
  void set_local_euler(Vec3 e) { local_.euler_hint = e; local_.rotation = Quat::euler(e); mark_dirty(); }
  void set_local_scale(Vec3 s) { local_.scale = s; mark_dirty(); }
  void set_local(const Transform &t) { local_ = t; mark_dirty(); }

  Mat4 local_matrix() const { return Mat4::trs(local_.position, local_.rotation, local_.scale); }
  /* Cached world matrix with dirty propagation (GEA Vol. I 5.3 / Vol. II 17.6). */
  const Mat4 &world_matrix() const;
  /* Recomputes up the parent chain every call; reference for the stress tests. */
  Mat4 world_matrix_uncached() const;
  Vec3 world_position() const { return world_matrix().translation(); }
  Quat world_rotation() const;
  void set_world_position(Vec3 p);
  void set_world_rotation(Quat q);
  void set_world_matrix(const Mat4 &world);
  void mark_dirty();
  void mark_dirty_tree();  // (mark_dirty without the change counter's bump: its recursion)
  bool active_in_hierarchy() const;

  template<class T> T *get() const {
    for (auto &c : components)
      if (auto *p = dynamic_cast<T *>(c.get())) return p;
    return nullptr;
  }
  /* The first component with this render role (no dynamic_cast: a virtual call per component). */
  Component *find_role(Component::RenderRole role) const {
    for (auto &c : components)
      if (c->render_role() == role) return c.get();
    return nullptr;
  }
  MeshFilter *mesh_filter() const { return static_cast<MeshFilter *>(find_role(Component::RenderRole::MeshFilter)); }
  MeshRenderer *mesh_renderer() const { return static_cast<MeshRenderer *>(find_role(Component::RenderRole::MeshRenderer)); }
  Light *light() const { return static_cast<Light *>(find_role(Component::RenderRole::Light)); }
  Camera *camera() const { return static_cast<Camera *>(find_role(Component::RenderRole::Camera)); }
  Curve *curve() const;  // scene.cpp (Curve is declared further down)
  Lattice *lattice() const;
  Component *point_source() const;  // the component whose control points the Scene view edits (a curve, a lattice, a light probe group)
  LightProbeGroupComponent *probe_group() const;  // (round 455)
  Component *add_component(std::unique_ptr<Component> c);
  template<class T> T *add() { return static_cast<T *>(add_component(std::make_unique<T>())); }
  void remove_component(Component *c);

  /* Mesh after the modifier stack; cached by source version + params hash.
   * kind: 0 the viewport (enabled modifiers), 1 renders (Show in Renders),
   * 2 Edit Mode (enabled and Show in Edit Mode); 3 + 2 x role + (0 or 1) are 0 and 1 seen through a camera, the
   * MeshRenderer's view_weights added to its shape keys - a pair for each camera-view role (round 339, ADR 0094). */
  const Mesh *evaluated_mesh(int kind = 0) const;
  /* Round 412 (ADR 0106): the same mesh held - a render job keeps it while it draws; an edit meanwhile writes through a
   * copy (mesh_make_mutable, the head's use_count check above), so what the job reads never changes under it. The base
   * mesh when nothing is drawn over it. */
  std::shared_ptr<const Mesh> evaluated_mesh_shared(int kind = 0) const {
    const Mesh *m = evaluated_mesh(kind);
    if (!m) return nullptr;
    const int k = std::max(0, std::min(kind, 8));
    if (eval_mesh_[k] && eval_mesh_[k].get() == m) return eval_mesh_[k];
    const MeshFilter *mf = mesh_filter();
    return mf && mf->mesh.get() == m ? std::shared_ptr<const Mesh>(mf->mesh) : nullptr;
  }
  /* What evaluated_mesh(kind) is computed from (the base mesh and version, the modifiers that apply and
   * their settings), without evaluating anything: for caches that only need to know it changed. */
  uint64_t evaluated_key(int kind = 0) const;
  /* All three keys in one pass over the components (the same values as three evaluated_key calls). */
  void evaluated_keys(uint64_t out[3]) const;
  const meshops::SubdivChain *eval_chain_for_test(int kind = 0) const { return eval_chain_[std::max(0, std::min(kind, 2))].get(); }  // (task 0239)
  /* Round 413 (ADR 0107): a slow stack - a Decimate or a deep Subdivision on a big mesh, nothing that reads another
   * object - evaluated on a worker. The hook (the editor's) is asked when such a stack's key changed; true means a job
   * is on it and evaluated_mesh returns what it had (the last result, else the base mesh) until adopt_evaluation takes
   * the worker's caches from a standalone copy of this object. eval_generation moves then: the views draw again. */
  using SlowEvalHook = std::function<bool(const GameObject &, int kind, uint64_t key)>;
  static SlowEvalHook slow_eval_hook;
  /* While one of these is alive on this thread, evaluated_mesh evaluates on the spot whatever the hook would say: a
   * caller that needs the exact mesh now (Apply Modifiers, an export, a bake). */
  struct EvaluateNowScope {
    EvaluateNowScope();
    ~EvaluateNowScope();
  };
  bool evaluation_pending(int kind) const { return eval_pending_[std::max(0, std::min(kind, 8))] != 0; }
  uint64_t eval_pending_key(int kind) const { return eval_pending_[std::max(0, std::min(kind, 8))]; }  // (the key the last call asked a worker for)
  void adopt_evaluation(GameObject &from, int kind);
  /* Round 470 (ADR 0124, decision 6): the evaluated meshes whose render caches followed a pose in place (quick
   * tangents, corners split one by one) are built again at the next draw - vertices shared anew, MikkTSpace. Up to
   * `most` of them; returns how many, `left` whether more wait. Only the caches change. */
  int settle_evaluated(int most, bool *left = nullptr) const;
  uint64_t eval_generation() const { return eval_generation_; }
  AABB world_bounds() const;

  size_t index_in_scene = 0;
  Scene *scene = nullptr;  // owning scene (kept up to date by Scene)
  /* Bumped every time the world matrix is marked stale (own transform, a parent's, reparenting): a
   * counter rather than the dirty flag, which world_matrix() consumes (ADR 0015). */
  uint64_t transform_version = 1;
  /* Round 469 (ADR 0124): bumped when this object's local transform or one anywhere below it is written
   * (mark_dirty walks up): "did anything under this character move?" is one comparison. */
  uint64_t below_version = 1;
  /* Round 520 (ADR 0146 1(c)): set by the editor on the object Sculpt or Weight Paint works on: its evaluated mesh gets no skin_pose
   * (built whole, as before round 518), for those modes read and write the posed vertices on the CPU. */
  bool skin_pose_off = false;
  /* The render hash this object last produced and the inputs it came from (ADR 0015): when they all
   * compare equal the hash is reused instead of re-hashing the world matrix and the materials. */
  struct RenderHashMemo {
    uint64_t transform_version = 0, id = 0, parent_id = 0, flags = 0, materials_key = 0, hash = 0;
    bool valid = false;
  };
  mutable RenderHashMemo render_memo;

 private:
  Transform local_;
  mutable Mat4 world_;
  mutable bool world_dirty_ = true;
  /* (Round 339: kinds 3-8 are 0 and 1 through a camera - View Angle Shapes' weights - a pair a camera-view role (the Game
   * view, F12, the traced Camera Preview), so no view evicts or rewrites a mesh another is drawing or tracing.) */
  mutable std::shared_ptr<Mesh> eval_mesh_[9];
  mutable uint64_t eval_key_[9] = {};
  mutable uint64_t eval_pending_[9] = {};  // (round 413: the key a worker evaluates for this kind, 0 none)
  mutable uint64_t eval_shape_key_[9] = {};  // (the key without the base's deform_version the last result was made for: a deform alone follows on the main thread)
  mutable uint64_t eval_generation_ = 0;
  /* The stack before its deforming tail (ADR 0022): the result of the modifiers up to the last one that
   * isn't deform-only, its key, and the head key eval_mesh_ was deformed from (0: a full evaluation). */
  mutable std::shared_ptr<Mesh> eval_head_[9];
  mutable uint64_t eval_head_key_[9] = {};
  mutable uint64_t eval_from_[9] = {};
  /* Dynamic Subdivision (ADR 0075, task 0239): the chain behind eval_head_ when the head is one Subdivision Surface,
   * and that head's key without the base's deform_version (the chain follows positions; anything else rebuilds). */
  mutable std::shared_ptr<meshops::SubdivChain> eval_chain_[9];
  mutable uint64_t eval_head_topo_[9] = {};
  mutable uint64_t eval_from_topo_[9] = {};  // (the head topology key eval_mesh_ was deformed from: a chain-followed head deforms its tail again in place)
  friend class Scene;
};

/* The armature a bone belongs to (the nearest Armature up from it, itself included). */
inline const Armature *bone_armature(const GameObject &g) {
  for (const GameObject *p = &g; p; p = p->parent)
    if (const Armature *a = p->get<Armature>()) return a;
  return nullptr;
}
inline bool is_bone(const GameObject *g) { return g && g->get<Bone>(); }
/* The bones among an object's children (task 0177: the gait and the spring bones had their own). */
inline std::vector<GameObject *> bone_children(const GameObject &g) {
  std::vector<GameObject *> out;
  for (GameObject *c : g.children)
    if (is_bone(c)) out.push_back(c);
  return out;
}

/* ----------------------------------------------------------------- Scene */

struct EnvironmentSettings;

/* Round 401: the Unity scene file this scene was opened from (project-relative, "" when none): Export Unity Package
 * writes the scene's world, camera and light settings back into it. */
/* Round 421 (ADR 0113): a Unity scene's lightmap settings as read (unity_bake_settings, unity_scene.h). */
struct UnityBakeSettings {
  bool read = false;
  float texels = 40.0f;
  int max_size = 1024, padding = 2, direct = 32, indirect = 512, environment = 256, bounces = 2;
  int filtering = 1;          // m_PVRFilteringMode: 0 None, 1 Auto, 2 Advanced
  int denoiser_indirect = 0;  // m_PVRDenoiserTypeIndirect: 0 None, 1 OptiX, 2 OpenImageDenoise, 3 Radeon Pro
  int directional = 1;        // m_LightmapsBakeMode: 0 Non-Directional, 1 Directional
  int mixed = 0;              // m_MixedBakeMode: 0 Baked Indirect, 1 Subtractive, 2 Shadowmask
  bool ao = false;
  int backend = 1;            // m_BakeBackend: 0 Enlighten, 1 Progressive CPU, 2 Progressive GPU
  bool baked_gi = true;       // m_EnableBakedLightmaps (Baked Global Illumination)
  int64_t settings_doc = 0;   // round 454: the fileID of the embedded LightingSettings document the settings came from (0: none)
  std::string source;         // "the LightingSettings asset" / "the scene's embedded LightingSettings" / "the scene's own settings"
};
struct UnitySceneLink {
  std::string file;
  int ambient_mode = -1;           // Unity's m_AmbientMode as read (0 Skybox, 1 Trilight, 3 Flat, 4 Custom; -1 none): written back only where Blendity's world still means it (review 401)
  float ambient_intensity = 1.0f;  // Unity's m_AmbientIntensity as read (the world's strength folds the skybox's exposure in)
  int world_mode = -1;             // the world mode the import made of the ambient (-1 none): an untouched world writes no ambient back (re-check 401)
  uint64_t world_key = 0;          // the world's ambient colours and strength as imported, hashed: changed since means the user edited them
  bool lights_gamma = true;        // the built-in pipeline's lights: colour x intensity taken in gamma, as Unity's lightsUseLinearIntensity off (review 401)
  std::string world_key_text;      // (the key as the scene file carries it)
  static uint64_t ambient_key(const EnvironmentSettings &e);
  bool gamma_lights() const { return lights_gamma && !file.empty(); }  // (the one rule: a scene opened from Unity with Lights Gamma on)
  void reflect(Reflector &r);
};

/* Blender: World properties. Unity: Lighting window > Environment. */
struct EnvironmentSettings {
  int mode = 0;  // 0 Gradient (Unity default), 1 Sky (Hosek-Wilkie), 2 HDRI, 3 Color
  Vec3 sky{0.45f, 0.52f, 0.62f};
  Vec3 equator{0.32f, 0.34f, 0.36f};
  Vec3 ground{0.16f, 0.15f, 0.14f};
  Vec3 color{0.05f, 0.05f, 0.05f};
  TextureRef hdri;
  float strength = 1.0f;
  float reflection_intensity = 1.0f;  // Unity's Environment Reflections > Intensity Multiplier (round 401: kept and sent)
  float rotation = 0.0f;
  float turbidity = 3.0f;
  float ground_albedo = 0.3f;
  /* Round 542 (task 0522, Blender 5.3): the Sky world's sun lights the scene as a directional light when no Directional
   * Light drives it - off is the look before 5.3 (the sky's ambient alone). Sun Intensity scales it, as Blender's. */
  bool sun_lights_scene = true;
  float sun_intensity = 1.0f;
  // Angles of the original default sky direction (0.35, 0.75, -0.55).
  static constexpr float default_sun_elevation = 49.00195f, default_sun_rotation = 147.52881f;
  float sun_elevation = default_sun_elevation, sun_rotation = default_sun_rotation;
  /* The stylized sky (task 0248, ADR 0084) on the Gradient world: a painted sun disc (its size in degrees, 0 off; toward the
   * first directional light) and a horizon band (its half-width as a share of the sky, 0 off). */
  float sun_disc = 0.0f, sun_disc_softness = 0.3f;
  Vec3 sun_disc_color{1.0f, 0.95f, 0.8f};
  float horizon_band = 0.0f;
  Vec3 horizon_band_color{0.95f, 0.75f, 0.6f};
  /* Distance fog in every renderer: the surface colour mixed toward the ramp (near colour to far colour) by the view
   * distance from `fog_start` to `fog_end`. */
  bool fog = false;
  int fog_mode = 0;           // 0 Linear, 1 Exponential, 2 Exponential Squared (Unity's three, round 401)
  float fog_density = 0.02f;  // the exponential modes' (Unity's Density)
  float fog_start = 10.0f, fog_end = 60.0f;
  Vec3 fog_color{0.6f, 0.65f, 0.75f}, fog_color_far{0.75f, 0.8f, 0.9f};
  void reflect(Reflector &r, bool include_sun_angles = true);
};

/* Unity: Lighting window > Scene (Mixed Lighting, Lightmapping Settings). Baked lighting, task 0012. */
/* Task 0020: Manual unless BLENDITY_LIGHTING_UPDATES=automatic. */
int default_lighting_update_mode();

struct LightingSettings {
  bool baked_gi = true;           // Baked Global Illumination
  int lighting_mode = 0;          // 0 Baked Indirect, 1 Shadowmask, 2 Subtractive (round 444, ADR 0117)
  /* Round 454 (ADR 0118): Unity's Shadowmask Mode and Shadow Distance (QualitySettings there, project-wide; here with the
   * scene's lighting). View settings - the bake is the same for both modes. 0 Shadowmask, 1 Distance Shadowmask: the
   * key Mixed light's realtime shadow within shadow_distance metres of the camera, its mask beyond. */
  int shadowmask_mode = 0;
  float shadow_distance = 150.0f;
  float texels_per_unit = 40.0f;  // Lightmap Resolution
  int max_size = 1024;            // Max Lightmap Size
  int padding = 2;                // Lightmap Padding (texels)
  int direct_samples = 32;
  int indirect_samples = 512;  // (round 423: Unity's default Indirect Samples, was 256)
  int directional_mode = 1;    // round 426: Unity's Directional Mode - 0 Non-Directional, 1 Directional (a direction page per lightmap)
  int bake_device = 0;         // round 430: Unity's Lightmapper - 0 the Render device's (as before), 1 the CPU, 2 the GPU when there is one
  float backface_tolerance = 0.9f;  // round 430: Unity's Backface Tolerance (0: every texel kept)
  int bounces = 2;
  bool denoise = true;
  float indirect_intensity = 1.0f;
  bool auto_generate = false;     // re-bake after changes settle
  /* Realtime GI (task 0013): voxel-based global illumination (Thiedemann et al. 2011) in the
   * rasterized views. */
  bool realtime_gi = false;
  int gi_resolution = 1;          // voxel columns per side: 0 64, 1 128, 2 256
  float gi_radius = 2.0f;         // how far bounced light and sky occlusion reach (metres)
  int gi_rays = 8;                // per receiver
  float gi_intensity = 1.0f;      // on the bounce
  bool gi_sky_occlusion = true;
  bool gi_bounce = true;
  int gi_downsample = 1;          // 0 Half, 1 Quarter resolution
  int gi_rsm_resolution = 256;
  float gi_specular_occlusion = 1.0f;
  float realtime_resolution = 2.0f;  // realtime lightmaps' texels per metre (task 0016); 0 = off (per pixel only)
  /* Task 0020: 0 Manual (lighting is recomputed only on Update Lighting / Generate Lighting), 1 Automatic
   * (Realtime GI follows every change, Auto Generate re-bakes). BLENDITY_LIGHTING_UPDATES=automatic makes
   * Automatic the default (the unit tests written before it). */
  int update_mode = default_lighting_update_mode();
  bool preview = false;  // a rough progressive bake into preview lightmaps while editing (not saved)
  int gi_device = 0;  // task 0018: 0 Auto (the GPU when there is one), 1 CPU, 2 GPU (falls back to the CPU without one)
  /* Probe volumes (task 0014), as Unity 6's Adaptive Probe Volumes. */
  float probe_min_spacing = 1.0f;   // metres between probes near geometry
  float probe_max_spacing = 27.0f;  // ...and in open space
  float probe_normal_bias = 0.25f;  // metres
  float probe_view_bias = 0.1f;
  bool probe_leak_reduction = true; // APV's normal-based leak reduction
  bool show_probes = false;         // draw them in the Scene view
  /* Round 455 (ADR 0119): Remove Ringing - the window the views evaluate the baked probes' SH under, so a bright lamp leaves
   * no dark ring and no light spot behind (0 Off, 1 Hanning, 2 Lanczos; Unity's default is Off). A view setting: no re-bake. */
  int probe_dering = 0;
  float probe_dering_width = 4.0f;  // the window's width in bands, 3 to 16
  bool light_volumes_in_views = true;  // (round 443, task 0419: the views light dynamic objects from baked VRC Light Volumes, as VRChat does)
  void reflect(Reflector &r);
};

/* Unity's Adaptive Probe Volume: where light probes are placed. Global: around everything that
 * contributes to GI. Otherwise a box of Size centred on the object. */
struct ProbeVolume : ComponentBase<ProbeVolume> {
  static constexpr const char *kName = "Probe Volume";
  RenderRole render_role() const override { return RenderRole::ProbeVolume; }
  bool global = true;
  Vec3 size{20.0f, 10.0f, 20.0f};
  void reflect(Reflector &r) override;
};

/* Round 455 (ADR 0119): Unity's Light Probe Group as an object. Probes at positions in the object's space (Unity's
 * m_SourcePositions); a new group has Unity's default eight, the corners of a 1 m cube. Generate Lighting bakes the scene's
 * enabled groups' probes instead of the automatic grid. The Scene view edits the probes as control points. */
struct LightProbeGroupComponent : ComponentBase<LightProbeGroupComponent> {
  static constexpr const char *kName = "LightProbeGroup";
  std::vector<Vec3> positions;
  LightProbeGroupComponent();
  /* Files, undo and hashes carry the probes as one text field ("x y z; x y z; ..."): the Inspector shows a count. */
  void reflect(Reflector &r) override;
  RenderRole render_role() const override { return RenderRole::ProbeGroup; }
  int control_point_count() const override { return (int)positions.size(); }
  Vec3 control_point(int i) const override { return positions[(size_t)i]; }
  void set_control_point(int i, Vec3 p) override;
  /* The probes' hash, for the render hash and the bake's key: straight from the positions. */
  uint64_t content_key() const;
};
std::string probe_positions_to_text(const std::vector<Vec3> &positions);
void probe_positions_from_text(const std::string &text, std::vector<Vec3> &positions);

/* Blender: Render + Output properties. Unity: Quality / Recorder settings. */
struct RenderSettings {
  int engine = 0;  // 0 Rasterized (EEVEE-like), 1 Path Traced (Cycles-like)
  int width = 1280, height = 720;
  int percent = 100;
  int samples = 128;          // path tracer final samples
  int viewport_samples = 64;  // unused since task 0019 (no Rendered Scene view); kept so files round-trip
  /* Film > Transparent (task 0035): renders leave the world out of the background (alpha 0 there, the lighting
   * unchanged); PNG and EXR keep the alpha. */
  bool transparent = false;
  int preview_samples = 16;   // Preview button / live preview
  int preview_percent = 25;   // preview resolution, % of the output size
  bool live_preview = false;  // re-render the preview whenever the scene changes
  int max_bounces = 4;
  float clamp_indirect = 10.0f;
  bool denoise = true;
  int denoiser = 0;           // 0 OpenImageDenoise (when built with it), 1 A-Trous
  int denoise_device = 0;     // task 0094: OpenImageDenoise's device: 0 Auto (a GPU when there is one), 1 CPU, 2 GPU
  bool use_embree = true;     // Embree ray tracing (when built with it)
  bool path_guiding = false;  // OpenPGL path guiding (when built with it)
  int device = 0;             // 0 CPU, 1 GPU Compute, 2 GPU + CPU by speed (Cycles: Render Properties > Device)
  bool gpu_with_cpu = false;  // GPU Compute: the CPU renders samples too (combined)
  bool hardware_rt = true;    // GPU Compute: ray tracing hardware (RT cores) when a GPU has it
  int gpu_backend = 0;        // task 0170: 0 Auto (GPU Compute for now: OptiX measured slower), 1 Vulkan (GPU Compute), 2 OptiX
  int raster_aa = 2;          // supersampling factor for the rasterized engine
  bool shadows = true;
  int shadow_resolution = 2048;
  int view_transform = 1;     // index into view_transform_names(): 0 Standard, 1 Filmic, 2 ACES, 3+ OpenColorIO views
  float exposure = 0.0f;
  int file_format = 0;        // 0 PNG, 1 JPEG, 2 Radiance HDR, 3 OpenEXR
  int jpeg_quality = 92;
  void reflect(Reflector &r);
  void reflect_raster(Reflector &r);  // the subset the rasterized views depend on
};

/* A construction line (Plasticity's lines, SketchUp's guides): an infinite line
 * through p along d that drawing snaps to. Not rendered or exported. */
struct GuideLine {
  Vec3 p;
  Vec3 d{1, 0, 0};
};

namespace vg124 { struct Runtime; }

class Scene {
 public:
  Scene();
  /* Different for every Scene made in this process (a reopened file is a new one even when its objects
   * land at the same addresses): render caches key on it. */
  uint64_t serial = 0;
  /* Moving a scene re-points its objects at the new owner (GameObject::scene). */
  Scene(Scene &&other) noexcept { move_from(other); }
  Scene &operator=(Scene &&other) noexcept {
    if (this != &other) move_from(other);
    return *this;
  }
  Scene(const Scene &) = delete;
  Scene &operator=(const Scene &) = delete;

  std::string name = "SampleScene";
  std::string path;
  /* Save compressed with Zstandard (Blender: File > Save > Compress, which
   * also uses zstd). Loading detects compressed files automatically. */
  bool compress = false;
  EnvironmentSettings environment;
  RenderSettings render;
  LightingSettings lighting;
  std::vector<GuideLine> guides;  // construction lines for drawing (editor only)
  Sketch sketch;  // pen strokes over the Scene view and the perspective guide (task 0223, ADR 0063)
  /* The camera the Game view, F12 and the Scene view's filters use (Blender's scene camera, Unity's
   * MainCamera tag): an object id, 0 = none chosen (then "Main Camera" by name, else the first camera). */
  uint64_t active_camera = 0;
  UnitySceneLink unity;  // (round 401)
  UnityBakeSettings unity_bake;  // (round 421: the Unity scene's lightmap settings as read - kept for the comparison and later rounds; not saved)
  /* The scene's sequence (task 0070, ADR 0030 amended): a .seq whose bars each name a clip and the object it plays
   * on; played in Play by `director` (a Sequencer of the scene's, made at Play's start). */
  std::string sequence;
  std::shared_ptr<Component> director;
  std::vector<GameObject *> roots;
  /* Play mode: the Jolt world while playing (null otherwise or without Jolt). */
  std::shared_ptr<PhysicsWorld> physics;

  vg124::Model volume_groups;
  vg124::ProfileCatalog volume_profiles;
  std::vector<std::string> volume_extensions;
  std::vector<std::string> reference_records;  // Scoped checkpoints, including detached references.
  std::shared_ptr<vg124::Runtime> volume_runtime;  // Session only, excluded from snapshots.
  bool jolt_session = false;  // Runtime only. update() without start() uses the lightweight solver.

  GameObject *create(const std::string &name, GameObject *parent = nullptr);
  void destroy(GameObject *go);
  /* Round 433: many objects (and their children) in one pass - each parent's list and the scene's filtered once
   * instead of once per object (50,000 roots deleted one by one had been quadratic: 365 ms). The survivors keep
   * their order; an object named twice, or with its parent, is destroyed once. */
  void destroy(const std::vector<GameObject *> &list);
  GameObject *find(uint64_t id) const;
  GameObject *find_by_name(const std::string &name) const;
  /* Reparents keeping the world transform (Unity's default, Blender's "Keep Transform"). */
  void set_parent(GameObject *child, GameObject *new_parent, int index = -1, bool keep_world = true);
  bool is_ancestor(const GameObject *ancestor, const GameObject *node) const;
  GameObject *duplicate(GameObject *go);
  /* Task 0207: several duplicated at once (Duplicate on a selection) - each named and placed as duplicate() does it. */
  std::vector<GameObject *> duplicate_many(const std::vector<GameObject *> &gos);
  std::unique_ptr<Scene> clone() const;
  void clear();

  size_t object_count() const { return objects_.size(); }
  const std::vector<std::unique_ptr<GameObject>> &objects() const { return objects_; }
  void for_each(const std::function<void(GameObject &)> &fn) const;
  /* Pre-order traversal following hierarchy order. */
  void for_each_ordered(const std::function<void(GameObject &, int depth)> &fn) const;
  size_t memory_bytes() const;
  uint64_t next_id() const { return next_id_; }
  void reserve_owner_floor(uint64_t floor) { if (floor > next_id_) next_id_ = floor; }

  /* Play mode. */
  void start(PlayContext &ctx);
  void update(PlayContext &ctx);

 private:
  void move_from(Scene &other);
  GameObject *adopt(std::unique_ptr<GameObject> go, uint64_t id);
  std::vector<std::unique_ptr<GameObject>> objects_;
  std::unordered_map<uint64_t, GameObject *> by_id_;
  uint64_t next_id_ = 1;
  friend bool load_scene_text(const std::string &, Scene &, std::string &);
};

/* The armature a skinned mesh's Skin names: one of that name holding an Armature among its own placement first - its
 * ancestors and their children - then the scene's first (review 399: an import's root or another placement of the same
 * model can share the name; the first in the scene had taken their skins). Null when there is none. */
GameObject *skin_armature_of(const GameObject &mesh, const std::string &name);

bool light_stack_owner(const GameObject &g);
void physics_step(Scene &scene, float dt);

/* Default content (Unity "SampleScene" + Blender's default cube). */
void build_default_scene(Scene &scene);  // the test scene: cube, sphere, cylinder, sun, camera
/* What a new project and File > New Scene start with: the Utah teapot, a camera
 * and a point light (Blender's start-up cube, camera and light). */
void build_starter_scene(Scene &scene);
/* Adds a primitive like GameObject > 3D Object > Cube. */
GameObject *create_primitive(Scene &scene, const std::string &kind, GameObject *parent = nullptr);

/* ------------------------------------------------------------------- IO */
std::string save_scene_text(const Scene &scene, bool with_live_link_ids = false);
/* Round 417 (ADR 0111): a mesh with kBinaryMeshFrom or more vertices and corners together is written as one binary chunk
 * inside the text (its arrays as they are in memory, little-endian), the rest of the file text as before; smaller
 * meshes stay text. The test switch keeps every mesh text (the two forms are compared). */
constexpr size_t kBinaryMeshFrom = 4096;
bool mesh_saved_binary(const Mesh &m);
void set_scene_text_meshes_for_test(bool text);
/* The spans [begin, end) of the binary chunks in a scene's text: a text edit of the file (retarget_scene_files) leaves
 * them alone. */
std::vector<std::pair<size_t, size_t>> scene_binary_spans(const std::string &text);
/* Shortest exact text form of a float (std::to_chars where available). */
void append_float(std::string &s, float v);
bool load_scene_text(const std::string &text, Scene &scene, std::string &error);
/* A paper (round 324): its own sketch in a file of its own, its aspect and its colour. */
std::string save_paper_text(const Sketch &sk, float aspect, uint32_t color);
bool load_paper_text(const std::string &text, Sketch &sk, float &aspect, uint32_t &color);
bool save_scene(const Scene &scene, const std::string &path);
std::string scene_file_bytes(const Scene &scene);
bool load_scene(const std::string &path, Scene &scene, std::string &error);
/* Zstandard scene compression is compiled in (Blender's zstd library). */
bool scene_compression_available();

/* Wavefront OBJ (blender/source/blender/io/wavefront_obj). Converts between
 * OBJ's right-handed space and our left-handed one by mirroring X, the same
 * conversion Unity applies on import. */
std::vector<MeshPtr> import_obj(const std::string &text, std::string &error);
std::string export_obj(const std::vector<std::pair<const Mesh *, Mat4>> &meshes);


/* Material assets (.mat; Unity's Material asset, Blender's material datablock
 * kept in a library): a text file of the Material's fields. Paths are
 * project-relative (Assets/Materials/Red.mat). One shared instance per file. */
std::string save_material_text(Material &m, bool with_live_link_id = false);
bool load_material_text(const std::string &text, Material &m);
MaterialPtr material_asset(const std::string &path);  // cached; null when the file is missing
/* Round 418: the materials of these paths that aren't loaded yet, read and parsed on every core, then put in the cache
 * (Blendity's own .mat text; a foreign one - Unity's - is left to material_asset, which loads it on the calling thread). */
void preload_material_assets(const std::vector<std::string> &paths);
/* Round 371: a material file in another engine's format (a Unity .mat) read through this; the material is `foreign`,
 * and save_dirty_material_assets leaves its file alone. `is_foreign` (round 485): whether a file's text is that
 * format's at all, with nothing else done - asked before a scene's copy that stands in for a missing .mat would be
 * written over a file that has appeared at its path (a Unity package imported again): it is not. */
using ForeignMaterialLoader = std::function<bool(const std::string &text, const std::string &path, Material &m)>;
void set_foreign_material_loader(ForeignMaterialLoader loader, std::function<bool(const std::string &text)> is_foreign = {});
MaterialPtr create_material_asset(const Material &src, const std::string &path, bool promote_inline = false);  // writes it, returns the shared instance
// Resolve a historical scene copy through moves and deletions since its creation.
std::string material_history_path(const Material &m);
// Explicit Refresh updates clean native materials in place and reports their previous version for Undo copies.
void refresh_native_material_assets(const std::function<void(const Material &, uint64_t)> &updated);
size_t save_dirty_material_assets();  // writes the assets changed since they were saved
/* The material assets loaded so far (path, shared instance). */
const std::vector<std::pair<std::string, MaterialPtr>> &loaded_material_assets();
/* A .mat (or a folder of them) moved or renamed on disk: the shared instances follow
 * (asset_path, library key). Paths are project-relative ("Assets/..."). Returns how many. */
size_t retarget_material_assets(const std::string &from, const std::string &to);
/* A .mat (or folder) deleted: materials that used it become scene materials (they keep their values). */
size_t forget_material_assets(const std::string &path);
/* Round 485 (task 0461): every foreign material the library holds under `under` ("" - all of them) read from its file
 * again, into the same shared instance: whoever wears it follows without a reopen. For where a package's import ends -
 * a Unity .mat read while its package was still unpacking found no path for its textures and kept no maps for the
 * session - and for `unity rematerials`. `only`: of those, the ones at these paths alone (the materials a gloss job
 * measured maps for: a value typed on any other Unity material stays). A scene's copy standing in for a .mat that was
 * missing when the scene opened (relink_material_assets) is read from the file too once it is there and foreign.
 * Returns how many came out different (their versions go up; `changed` gets them); a file that is gone, or that the
 * loader no longer takes, leaves its material as it is. Main thread, as material_asset. */
size_t reload_foreign_materials(const std::string &under = std::string(), std::vector<MaterialPtr> *changed = nullptr, const std::set<std::string> *only = nullptr,
                                std::vector<MaterialPtr> *reread = nullptr);
/* Round 485: `under` (a file or a folder) is on disk again - a package imported after its folder was deleted in this
 * session: the marks that said "deleted" for it, for anything inside it and for a folder it lies in are taken off, so
 * material_asset loads its files again. Returns how many marks went. */
size_t revive_asset_paths(const std::string &under);
/* Rewrites references to a moved asset (or folder) in every .scene file under dir. Returns files changed. */
size_t retarget_scene_files(const std::string &dir, const std::string &from, const std::string &to);
/* After undo / redo / load: every slot naming an asset uses the library's
 * instance (taking the restored values), so assets stay shared. */
/* take_scene_values: true after undo / redo (the restored values win), false after
 * loading a scene (the .mat file wins, as in Unity). */
void relink_material_assets(Scene &scene, bool take_scene_values);
// Fence ambiguous identities after resolved assets or their tokens change.
void reconcile_live_link_material_ids(Scene &scene);
void detach_material_assets(Scene &scene);  // an undo / redo state set aside keeps its own copies (task 0081)
void clear_material_assets();  // a different project
/* Procedural texture assets (ADR 0017): Assets/Textures/<name>.ptex, kept in a library by path like the
 * materials; a material's map "X.ptex#albedo" resolves through texture_asset(). */
struct ProceduralTexture;
using ProceduralTexturePtr = std::shared_ptr<ProceduralTexture>;
std::string save_texture_text(ProceduralTexture &t);
bool load_texture_text(const std::string &text, ProceduralTexture &t);
uint64_t texture_assets_generation();  // transient identity changes, including replacement under the same path
ProceduralTexturePtr texture_asset(const std::string &path);  // loads on first use; nullptr if missing
// Resolve the browser's paths in order, including null entries for missing assets.
std::vector<ProceduralTexturePtr> texture_assets_for_browser(const std::vector<std::string> &paths);
ProceduralTexturePtr create_texture_asset(const ProceduralTexture &src, const std::string &path);  // writes the file
size_t save_dirty_texture_assets();
const std::vector<std::pair<std::string, ProceduralTexturePtr>> &loaded_texture_assets();
size_t retarget_texture_assets(const std::string &from, const std::string &to);
size_t forget_texture_assets(const std::string &path);
void clear_texture_assets();
/* Change detection for modifier caches & undo grouping. */
uint64_t hash_component(Component &c);
/* Hash of every field a reflect function visits (settings change detection). A template rather than a
 * std::function: the views hash the settings blocks every frame. */
uint64_t hash_reflect_fn(void (*fn)(void *, Reflector &), void *ctx);
/* What a reflect function shows as one JSON object on one line, {"Field Name": value, ...} (task 0172: Live Link's
 * lights, cameras and toon materials): numbers, booleans, colours and vectors as [x,y,z], enumerations as their index,
 * text and texture paths as strings; every field, as files see them. */
std::string reflect_to_json(const std::function<void(Reflector &)> &fn);
template<class F> uint64_t hash_reflect(F &&fn) {
  using Fn = std::remove_reference_t<F>;
  return hash_reflect_fn([](void *ctx, Reflector &r) { (*static_cast<Fn *>(ctx))(r); }, (void *)&fn);
}

}  // namespace bl
