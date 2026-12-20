// SPDX-License-Identifier: GPL-2.0-or-later
#include "material.h"

#include "../core/core.h"
#include "../core/jobs.h"
#include "scene.h"
#include "../texture/procedural_texture.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <map>
#include <set>
#include <cmath>
#include <cctype>

namespace bl {

static std::string g_asset_root;
static std::atomic<size_t> g_texture_gen{1};

void set_asset_root(const std::string &dir) { g_asset_root = dir; }
const std::string &asset_root() { return g_asset_root; }

static thread_local bool t_stream = false;
static std::mutex g_stream_mutex;
static std::set<std::pair<std::string, bool>> g_stream_misses;
static std::map<std::pair<std::string, bool>, int64_t> g_stream_failed;  // (file -> its mtime when the stream tried it)
static std::atomic<uint64_t> g_resolves{0};
uint64_t material_resolve_count() { return g_resolves.load(); }

void refresh_material_textures() { g_texture_gen++; }
void invalidate_material_textures() { g_texture_gen++; }

void texture_stream_set_failed(const std::vector<std::pair<std::string, bool>> &files, const std::vector<int64_t> &mtimes) {
  std::lock_guard<std::mutex> lock(g_stream_mutex);
  for (size_t i = 0; i < files.size() && i < mtimes.size(); i++) g_stream_failed[files[i]] = mtimes[i];
}

/* A failure holds while the file is as it was when tried: fixed, replaced or newly created, it streams again. */
static bool stream_failed(const std::string &path, bool srgb) {
  std::lock_guard<std::mutex> lock(g_stream_mutex);
  const auto it = g_stream_failed.find({path, srgb});
  return it != g_stream_failed.end() && it->second == texture_file_mtime(path);
}

bool texture_stream_pending() {
  std::lock_guard<std::mutex> lock(g_stream_mutex);
  return !g_stream_misses.empty();
}

/* e2e 407: a missing texture said once a material and file - a model's had been said every frame. */
static void warn_texture_once(const std::string &material, const std::string &file, const std::string &why) {
  static std::mutex said_mutex;
  static std::set<std::string> said;
  std::lock_guard<std::mutex> lock(said_mutex);
  if (said.insert(material + "|" + file).second) Log::warn("Material '%s': %s", material.c_str(), why.c_str());
}

bool texture_stream_failed(const std::string &path, bool srgb) { return stream_failed(path, srgb); }

TextureStreamScope::TextureStreamScope(bool on) : prev(t_stream) { t_stream = on; }
TextureStreamScope::~TextureStreamScope() { t_stream = prev; }
bool texture_streaming() { return t_stream; }

static void note_stream_miss(const std::string &path, bool srgb) {
  std::lock_guard<std::mutex> lock(g_stream_mutex);
  g_stream_misses.insert({path, srgb});
}

size_t take_texture_stream_misses(std::vector<std::pair<std::string, bool>> &out) {
  std::lock_guard<std::mutex> lock(g_stream_mutex);
  out.assign(g_stream_misses.begin(), g_stream_misses.end());
  g_stream_misses.clear();
  return out.size();
}
size_t material_textures_generation() { return g_texture_gen.load(); }

std::string resolve_asset_path(const std::string &path) {
  if (path.empty() || starts_with(path, "generated:")) return path;
  bool absolute = path.size() > 1 && (path[0] == '/' || path[1] == ':');
  return absolute || g_asset_root.empty() ? path : fs::join(g_asset_root, path);
}

std::string make_asset_relative(const std::string &abs_path) {
  std::string root = fs::normalize(g_asset_root), p = fs::normalize(abs_path);
  if (!root.empty() && p.size() > root.size() + 1 && to_lower(p.substr(0, root.size())) == to_lower(root))
    return p.substr(root.size() + 1);
  return abs_path;
}

TexturePtr generated_grid_texture(const std::string &path) {
  if (path == "generated:UV Grid") return texture_uv_grid();
  if (path == "generated:Color Grid") return texture_color_grid();
  return nullptr;
}

TexturePtr resolve_texture_ref(const TextureRef &t) {
  if (t.empty()) return nullptr;
  if (TexturePtr grid = generated_grid_texture(t.path)) return grid;
  std::string asset;
  int output = 0;
  if (split_texture_ref(t.path, asset, output)) {
    ProceduralTexturePtr pt = texture_asset(asset);
    return pt ? procedural_texture_output(*pt, output) : nullptr;
  }
  return texture_load(resolve_asset_path(t.path), !t.non_color);
}

bool texture_ref_is_procedural(const TextureRef &t) {
  std::string asset;
  int output = 0;
  return split_texture_ref(t.path, asset, output);
}

std::string texture_ref_label(const TextureRef &t) {
  if (t.empty()) return "None (Texture)";
  if (starts_with(t.path, "generated:")) return t.path.substr(10);
  std::string asset;
  int output = 0;
  if (split_texture_ref(t.path, asset, output)) return fs::stem(asset) + " (" + texture_output_name(output) + ")";
  return fs::filename(t.path);
}

void Material::reflect(Reflector &r) {
  static const char *mappings[] = {"UV", "Box (Triplanar)", "Generated (Object Bounds)"};
  static const char *procs[] = {"None (use Base Map)", "Checker", "Noise", "UV Grid", "Color Grid"};
  static const char *wraps[] = {"Repeat", "Extend", "Clip", "Mirror"};
  static const char *filters[] = {"Closest", "Linear", "Trilinear (Mipmaps)"};
  static const char *surfaces[] = {"Opaque (Solid)", "Cutout (Alpha Clip)", "Transparent (Alpha Blend)", "Glass (Refraction)", "Volume (Fog)"};
  r.text("Name", name);
  r.enumeration("Surface Type", surface, surfaces, 5);
  r.help("Opaque: solid. Cutout: holes where Alpha (or the Base Map's alpha) is below the threshold.\n"
         "Transparent: see-through by Alpha. Glass: clear refracting material tinted by Base Color.\n"
         "Volume (Fog): the surface is invisible and the closed mesh's inside is fog (Blender's Principled Volume).\n"
         "Unity: Surface Type + Alpha Clipping. Blender: Blend Mode / Glass BSDF.");
  if (r.all_fields() || surface == (int)MaterialSurface::Cutout) r.field("Alpha Clip Threshold", alpha_clip, 0.01f, 0.0f, 1.0f);
  if (r.all_fields() || surface == (int)MaterialSurface::Glass) {
    r.field("IOR", ior, 0.01f, 1.0f, 4.0f);
    r.help("Index of refraction: 1.0 air, 1.33 water, 1.45 Blender's default, 1.5 window glass, 2.42 diamond.");
  }
  r.color_alpha("Base Color", base_color, "Alpha", alpha);
  r.help("Albedo and opacity. The alpha (the bar under the color) makes Cutout and Transparent surfaces\n"
         "see-through; it is multiplied by the Base Map's alpha. Blender: Principled BSDF > Base Color / Alpha.\n"
         "Unity: Base Map color.");
  r.texture("Base Map", base_map);
  r.enumeration("Procedural", procedural, procs, 5);
  r.help("Procedural base color (Cycles SVM checker / noise nodes) or Blender's generated test images.");
  if (r.all_fields() || procedural == (int)Procedural::Checker || procedural == (int)Procedural::Noise) {
    r.color("Color 2", procedural_color2);
    r.field("Pattern Scale", procedural_scale, 0.05f, 0.01f, 1000.0f);
  }
  r.field("Metallic", metallic, 0.01f, 0.0f, 1.0f);
  r.texture("Metallic Map", metallic_map);
  r.field("Roughness", roughness, 0.01f, 0.0f, 1.0f);
  r.help("Microfacet roughness (GGX). Unity's Smoothness = 1 - Roughness.");
  r.texture("Roughness Map", roughness_map);
  r.field("Specular", specular, 0.01f, 0.0f, 1.0f);
  r.help("Principled 'IOR Level'. 0.5 = 4% reflectance at normal incidence (IOR 1.5).");
  r.texture("Normal Map", normal_map);
  r.field("Normal Strength", normal_strength, 0.01f, 0.0f, 4.0f);
  if (r.all_fields() || exposure_occlusion > 0.0f) {
    r.field("Exposure Occlusion", exposure_occlusion, 0.01f, 0.0f, 1.0f);
    r.help("Filamented's Exposure Occlusion (round 429): reflections fade where the ambient light here (lightmap, probes or\n"
           "sky) is darker than this - a dark corner doesn't reflect the bright room. 0: off.");
  }
  r.color("Emission", emission);
  r.field("Emission Strength", emission_strength, 0.05f, 0.0f, 1000.0f);
  r.texture("Emission Map", emission_map);
  r.enumeration("Mapping", mapping, mappings, 3);
  r.help("UV = use the mesh's UV map. Box = triplanar projection (no UVs needed). Generated = object-space bounds.");
  r.field("Tiling", tiling);
  r.help("Unity Tiling / Blender Mapping node Scale.");
  r.field("Offset", offset);
  r.enumeration("Wrap", wrap, wraps, 4);
  r.enumeration("Filter", filter, filters, 3);
  r.field("Double Sided", double_sided);
  r.field("Unlit", unlit);
  r.field("Vertex Color", vertex_color);
  r.help("Multiplies the mesh's vertex colors (its render color layer, Vertex Paint's) into Base Color and Alpha (Blender: a Color Attribute node into Base Color).");
  r.field("Cast Shadows", cast_shadows);
  /* The axis and toon fields in drop-downs (task 0145), so a plain material's Inspector stays short. */
  if (r.group("Axis Material", axis_mode != 0)) {
    static const char *axis_modes[] = {"Off", "World", "Local"};
    r.enumeration("Axis Mode", axis_mode, axis_modes, 3);
    r.help("Axis material: surfaces facing up use the Top material, steep ones Side, downward ones Bottom, projected\n"
           "without UVs. World: up is the world's (grass stays on top however the object turns); Local: the object's.");
    if (r.all_fields() || axis_mode != 0) {
      r.material_ref("Axis Top", axis_top);
      r.material_ref("Axis Side", axis_side);
      r.material_ref("Axis Bottom", axis_bottom);
      r.help("Material assets (.mat); empty uses this material's own maps for that part.");
      r.field("Axis Angle", axis_angle, 0.5f, 0.0f, 90.0f);
      r.help("Degrees from straight up where Top turns into Side.");
      r.field("Axis Blend", axis_blend, 0.01f, 0.0f, 1.0f);
      r.help("How wide the transition is (0: a hard edge).");
      r.field("Axis Scale", axis_scale, 0.05f, 0.01f, 1000.0f);
      r.help("Metres one texture tile covers in the projection.");
      r.material_ref("Axis High", axis_high);
      r.help("A material for everything above High Start, whatever the slope (snow on peaks, rock up high). Empty: none.");
      if (r.all_fields() || !axis_high.empty()) {
        r.field("High Start", axis_high_start, 0.1f, -100000.0f, 100000.0f);
        r.help("The height in metres where Axis High begins (World mode: the world's; Local: the object's own).");
        r.field("High Blend", axis_high_blend, 0.05f, 0.0f, 10000.0f);
        r.help("Metres over which it fades in, each side of High Start.");
      }
      r.field("Axis Noise", axis_noise, 0.01f, 0.0f, 1.0f);
      r.help("Breaks up the borders (grass to dirt, and the high band's) with noise, so they wander like real ground.");
      if (r.all_fields() || axis_noise > 0.0f) {
        r.field("Noise Scale", axis_noise_scale, 0.05f, 0.01f, 10000.0f);
        r.help("Metres between the border's bumps.");
      }
    }
  }
  r.group_end();
  static const char *models[] = {"PBR (Principled)", "Toon (Cel)", "Hand-painted"};
  r.enumeration("Shading Model", shading_model, models, 3);
  if (r.all_fields() || shading_model == 2) {  // (task 0247, ADR 0083)
    if (r.group("Hand-painted", true)) {
      r.field("Rim", hp_rim, 0.01f, 0.0f, 2.0f);
      r.field("Rim Width", hp_rim_width, 0.01f, 0.05f, 1.0f);
      r.color("Rim Color", hp_rim_color);
      r.field("Painted Specular", hp_spec, 0.01f, 0.0f, 2.0f);
      r.help("The texture carries the light (the baked-light layer, the painted highlights): the surface shows its color as\n"
             "it is in every renderer, lights neither shade nor darken it, plus a rim at grazing angles and a highlight where\n"
             "the roughness channel is low. Blizzard's and Riot's hand-painted look; glTF writes it KHR_materials_unlit.");
    }
    r.group_end();
  }
  r.help("Toon: the anime / cel look (Goo Engine; Blender: Shader to RGB + Color Ramp) - light in flat tones with a\n"
         "hard edge, a shadow color, a hard highlight and a rim light, in every renderer. Add an Outline component\n"
         "for the black lines.");
  if (r.all_fields() || shading_model == 1) reflect_liltoon(r);  // (round 402)
  if (r.all_fields() || shading_model == 1) {
    if (r.group("Toon", true)) {
      static const char *styles[] = {"Classic", "Guilty Gear", "Soft Anime", "Painterly", "Manga"};
      r.enumeration("Toon Style", toon_style, styles, 5);
      r.help("A starting point (task 0148): picking one sets the fields below - Classic: two tones with a soft rim; Guilty\n"
             "Gear: a hard two-tone, the key light alone, a painted highlight (Arc System Works' look); Soft Anime: three\n"
             "tones with light wrap and a lit-side rim; Painterly: four soft tones; Manga: a hard grey two-tone. Every\n"
             "field stays editable afterwards; the maps are yours.");
      r.field("Toon Bands", toon_bands, 1, 8);
      r.help("How many lit tones above the shadow (1: two-tone cel shading).");
      r.field("Toon Softness", toon_softness, 0.005f, 0.0f, 0.5f);
      r.help("How soft each tone's edge is (0: a hard line).");
      r.field("Toon Threshold", toon_threshold, 0.01f, 0.0f, 0.95f);
      r.help("Where light turns into shadow (the light's angle, shadows included).");
      r.color("Toon Shadow Color", toon_shadow);
      r.help("The shadow side's color, times the base color (a cool tint reads as anime shading).");
      r.texture("Toon Ramp", toon_ramp_map);
      r.help("A shadow ramp instead of the bands, threshold, softness and shadow color: its color at U = how lit the point\n"
             "is (left dark, right lit; or a vertical ramp, bottom dark, top lit), times the base color. The Textures\n"
             "window's Toon Ramp generator makes 2, 3 and 4-tone ramps; MMD's toon images land here.");
      r.texture("Shade Map", shade_map);
      r.help("The shadow side's own picture (MToon's shade texture, the hand-painted shadow of anime art), tinted by the\n"
             "Toon Shadow Color: where the surface is in shadow this shows instead of the base color darkened.");
      r.texture("Shadow Bias Map", toon_shadow_bias_map);
      r.help("Painted shadow control (Guilty Gear's vertex colors): grey is neutral, white keeps a point lit however the\n"
             "light falls, black keeps it in shadow (under the chin, inside the hair).");
      r.field("Toon Light Wrap", toon_wrap, 0.01f, 0.0f, 1.0f);
      r.help("Lets the light reach round the form before the tones step (0: none; 0.3: a softer figure).");
      r.field("Toon Key Light Only", toon_key_light_only);
      r.help("Only the brightest sun bands the tones; other lights add smooth fill (several banding lights look like a\n"
             "disco ball). Anime has one key light.");
      r.field("Toon Specular Size", toon_specular_size, 0.01f, 0.0f, 1.0f);
      r.field("Toon Specular Smoothness", toon_specular_smooth, 0.005f, 0.0f, 0.5f);
      r.color("Toon Specular Color", toon_specular_color);
      r.texture("Toon Specular Map", toon_specular_map);
      r.help("Where the highlight spot may appear (black: never): paint it where a painter would (the nose, the shoulders).");
      r.field("Toon Hair Highlight", toon_hair_highlight);
      r.help("The spot as a band across the hair's direction (the classic sheen of anime hair); the strands run along V of\n"
             "the UVs, as hair cards are laid out.");
      r.color("Toon Rim Color", toon_rim);
      r.field("Toon Rim Width", toon_rim_width, 0.01f, 0.0f, 1.0f);
      r.help("A light edge around the silhouette (0: none).");
      r.field("Toon Rim Strength", toon_rim_strength, 0.01f, 0.0f, 10.0f);
      static const char *sides[] = {"Both Sides", "Lit Side", "Shadow Side"};
      r.enumeration("Toon Rim Side", toon_rim_side, sides, 3);
      r.help("Where the rim shows: all round, only where the key light falls (a backlight's edge), or only in the shadow\n"
             "(bounce light from behind).");
      r.texture("Toon Rim Map", toon_rim_map);
      r.help("Where the rim may show (black: never).");
      r.field("Toon Flat Ambient", toon_flat_ambient);
      r.help("The sky's light as one flat tone, so only the lights shade the form.");
      /* The 2D look (task 0149). */
      r.texture("Face Shadow Map", face_shadow_map);
      r.help("An anime face's shadow by the key light's angle instead of its bumps (the SDF sweep of HoYo's characters):\n"
             "where the map is lighter than the light's angle round the face (0 from the front, 1 from behind) the face\n"
             "is lit; the map is mirrored for a light on the other side. The Textures window's Face Shadow generator\n"
             "makes the plain sweep; paint the nose's and brow's shapes into it.");
      r.field("Face Shadow Softness", face_shadow_softness, 0.005f, 0.0f, 0.5f);
      static const char *fwd[] = {"+Z", "-Z", "+X", "-X"};
      r.enumeration("Face Forward", face_forward, fwd, 4);
      r.help("The way the face looks in the object's own axes (VRM and most glTF characters: +Z; MMD: -Z).");
      r.texture("Line Map", line_map);
      r.help("Inner contour lines (the folds of a sleeve, the eyelids) multiplied into the color: white is no line.");
      r.field("Lines Only In Shadow", line_only_shadow);
      r.help("The lines show only in the shadow tones (Guilty Gear's inner lines fade where the light falls).");
      r.texture("Hatch Map", hatch_map);
      r.help("A hatching pattern shown in the shadow tones (white: no stroke), tiled Hatch Scale times over the UVs; the\n"
             "Textures window's Stripes generator makes a plain one. Manga's shadow hatching, per material.");
      r.field("Hatch Scale", hatch_scale, 0.1f, 0.1f, 100.0f);
    }
    r.group_end();
  }
  reflect_principled_extras(r);
  reflect_volume(r);
}

/* Round 331: the Volume (fog) settings, shown with the Volume surface (appended: edits match by order). */
/* Round 402 (ADR 0100): lilToon's fields, by lilToon's names; saved and sent only when the block is on. */
void Material::reflect_liltoon(Reflector &r) {
  static const char *blends[] = {"Normal", "Add", "Screen", "Multiply"};
  if (!r.group("lilToon", lil.on)) return;
  r.field("lilToon", lil.on);
  r.help("lilToon's lighting model (VRChat's avatars): the two shadow tones with their borders and blurs, the border color, the rim,\n"
         "the backlight, a MatCap, the emission and the light limits, shaded by lilToon's own formulas - the CPU views, F12 and the\n"
         "path tracers exact, the GPU views through the Toon fields. A lilToon material from Unity turns it on; Live Link and Export\n"
         "Unity Package write a lilToon material back when the project has lilToon.");
  if (lil.on) {
    r.field("Lil Light Min Limit", lil.light_min, 0.01f, 0.0f, 1.0f);
    r.field("Lil Light Max Limit", lil.light_max, 0.01f, 0.0f, 10.0f);
    r.help("The light's color (the main light plus the ambient) clamped: lilToon's floor keeps an avatar readable in a dark world,\n"
           "its ceiling keeps it from blowing out in a bright one.");
    r.field("Lil Monochrome Lighting", lil.monochrome, 0.01f, 0.0f, 1.0f);
    r.field("Lil As Unlit", lil.as_unlit, 0.01f, 0.0f, 1.0f);
    r.field("Lil Shadow Env Strength", lil.shadow_env, 0.01f, 0.0f, 1.0f);
    r.field("Lil Use Shadow", lil.shadow);
    r.field("Lil Shadow Border", lil.border, 0.01f, 0.0f, 1.0f);
    r.field("Lil Shadow Blur", lil.blur, 0.01f, 0.0f, 1.0f);
    r.help("Where the 1st shadow starts, in N.L x 0.5 + 0.5 (0.5: the terminator), and how wide its edge is.");
    r.field("Lil Shadow Strength", lil.strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Shadow Receive", lil.receive, 0.01f, 0.0f, 1.0f);
    r.help("How much the cast shadows of the lights darken the 1st shadow (0: only the form's own shading).");
    r.field("Lil Shadow Main Strength", lil.main_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Shadow Border Range", lil.border_range, 0.01f, 0.0f, 1.0f);
    r.color("Lil Shadow Color", lil.shadow_color);
    r.texture("Lil Shadow Color Tex", lil.shadow_color_tex);
    r.texture("Lil Shadow Strength Mask", lil.strength_mask);
    r.texture("Lil Shadow Border Mask", lil.border_mask);
    r.help("lilToon's AO map: red moves the 1st shadow's border, green the 2nd's (black: always in shadow).");
    r.field("Lil Shadow Post AO", lil.post_ao);
    r.field("Lil Shadow 2nd Border", lil.border2, 0.01f, 0.0f, 1.0f);
    r.field("Lil Shadow 2nd Blur", lil.blur2, 0.01f, 0.0f, 1.0f);
    r.field("Lil Shadow 2nd Receive", lil.receive2, 0.01f, 0.0f, 1.0f);
    r.color_alpha("Lil Shadow 2nd Color", lil.shadow2_color, "Lil Shadow 2nd Weight", lil.shadow2_alpha);
    r.texture("Lil Shadow 2nd Color Tex", lil.shadow2_color_tex);
    r.color("Lil Shadow Border Color", lil.border_color);
    r.help("A line along the terminator over Border Range (lilToon's warm edge between light and shadow).");
    r.field("Lil Backface Force Shadow", lil.backface_force_shadow, 0.01f, 0.0f, 1.0f);
    r.field("Lil Use Rim", lil.rim);
    r.color_alpha("Lil Rim Color", lil.rim_color, "Lil Rim Alpha", lil.rim_alpha);
    r.texture("Lil Rim Color Tex", lil.rim_color_tex);
    r.field("Lil Rim Main Strength", lil.rim_main_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Fresnel Power", lil.rim_fresnel, 0.05f, 0.01f, 50.0f);
    r.field("Lil Rim Border", lil.rim_border, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Blur", lil.rim_blur, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Enable Lighting", lil.rim_enable_lighting, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Shadow Mask", lil.rim_shadow_mask, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Backface Mask", lil.rim_backface_mask, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Dir Strength", lil.rim_dir_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Dir Range", lil.rim_dir_range, 0.01f, -1.0f, 1.0f);
    r.field("Lil Rim Indir Range", lil.rim_indir_range, 0.01f, -1.0f, 1.0f);
    r.field("Lil Rim Indir Border", lil.rim_indir_border, 0.01f, 0.0f, 1.0f);
    r.field("Lil Rim Indir Blur", lil.rim_indir_blur, 0.01f, 0.0f, 1.0f);
    r.color_alpha("Lil Rim Indir Color", lil.rim_indir_color, "Lil Rim Indir Alpha", lil.rim_indir_alpha);
    r.enumeration("Lil Rim Blend Mode", lil.rim_blend_mode, blends, 4);
    r.field("Lil Use Backlight", lil.backlight);
    r.color_alpha("Lil Backlight Color", lil.backlight_color, "Lil Backlight Alpha", lil.backlight_alpha);
    r.texture("Lil Backlight Tex", lil.backlight_tex);
    r.field("Lil Backlight Main Strength", lil.backlight_main_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Backlight Receive Shadow", lil.backlight_receive_shadow, 0.01f, 0.0f, 1.0f);
    r.field("Lil Backlight Backface Mask", lil.backlight_backface_mask, 0.01f, 0.0f, 1.0f);
    r.field("Lil Backlight Border", lil.backlight_border, 0.01f, 0.0f, 1.0f);
    r.field("Lil Backlight Blur", lil.backlight_blur, 0.01f, 0.0f, 1.0f);
    r.field("Lil Backlight Directivity", lil.backlight_directivity, 0.1f, 0.0f, 100.0f);
    r.field("Lil Backlight View Strength", lil.backlight_view_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Use MatCap", lil.matcap);
    r.texture("Lil MatCap Tex", lil.matcap_tex);
    r.color_alpha("Lil MatCap Color", lil.matcap_color, "Lil MatCap Alpha", lil.matcap_alpha);
    r.field("Lil MatCap Blend", lil.matcap_blend, 0.01f, 0.0f, 1.0f);
    r.texture("Lil MatCap Mask", lil.matcap_mask);
    r.enumeration("Lil MatCap Blend Mode", lil.matcap_blend_mode, blends, 4);
    r.field("Lil MatCap Enable Lighting", lil.matcap_enable_lighting, 0.01f, 0.0f, 1.0f);
    r.field("Lil MatCap Shadow Mask", lil.matcap_shadow_mask, 0.01f, 0.0f, 1.0f);
    r.field("Lil MatCap Backface Mask", lil.matcap_backface_mask, 0.01f, 0.0f, 1.0f);
    r.field("Lil MatCap Main Strength", lil.matcap_main_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Use Emission", lil.emission);
    r.texture("Lil Emission Map", lil.emission_map);
    r.color_alpha("Lil Emission Color", lil.emission_color, "Lil Emission Alpha", lil.emission_alpha);
    r.field("Lil Emission Blend", lil.emission_blend, 0.01f, 0.0f, 1.0f);
    r.texture("Lil Emission Blend Mask", lil.emission_blend_mask);
    r.enumeration("Lil Emission Blend Mode", lil.emission_blend_mode, blends, 4);
    r.field("Lil Emission Main Strength", lil.emission_main_strength, 0.01f, 0.0f, 1.0f);
    r.field("Lil Main HSV", lil.hsv);
    r.help("lilToon's hue shift (x, -0.5..0.5), saturation (y) and value (z) on the base map, with the gamma below.");
    r.field("Lil Main Gamma", lil.gamma, 0.01f, 0.01f, 10.0f);
    r.field("Lil Use Reflection", lil.reflection);
    r.field("Lil Smoothness", lil.smoothness, 0.01f, 0.0f, 1.0f);
    r.field("Lil Metallic", lil.metallic, 0.01f, 0.0f, 1.0f);
    r.field("Lil Reflectance", lil.reflectance, 0.01f, 0.0f, 1.0f);
    r.field("Lil Apply Specular", lil.apply_specular);
    r.field("Lil Apply Reflection", lil.apply_reflection);
    r.field("Lil Specular Toon", lil.specular_toon);
    r.field("Lil Specular Border", lil.specular_border, 0.01f, 0.0f, 1.0f);
    r.field("Lil Specular Blur", lil.specular_blur, 0.01f, 0.0f, 1.0f);
  }
  r.group_end();
}

void Material::reflect_volume(Reflector &r) {
  if (!r.all_fields() && !volume()) return;
  if (r.group("Volume (Fog)", true)) {
    r.field("Fog Density", volume_density, 0.01f, 0.0f, 100.0f);
    r.help("How thick the fog is, per metre: 1 dims what is 1 m behind it to about a third.");
    r.color("Fog Color", volume_color);
    r.help("The light the fog scatters (Blender's Principled Volume Color): white mist, a blue haze, brown smoke.");
    r.field("Fog Anisotropy", volume_anisotropy, 0.01f, -0.95f, 0.95f);
    r.help("Above 0 the fog scatters light forward - bright toward the sun, light shafts; below 0 back toward the light.");
    r.color("Fog Emission", volume_emission);
    r.field("Fog Emission Strength", volume_emission_strength, 0.05f, 0.0f, 100.0f);
    r.help("The fog's own glow (fire, a magic cloud).");
    r.field("Fog Density Noise", volume_noise, 0.01f, 0.0f, 1.0f);
    r.help("Wisps: the density varied by a noise, from 0 to twice the Fog Density where it is 1.");
    r.field("Fog Noise Scale", volume_noise_scale, 0.01f, 0.01f, 100.0f);
    r.help("The wisps' size, in metres of the object's own space.");
  }
  r.group_end();
}

float Material::volume_density_at(Vec3 local) const {
  const float d = finite_bits(volume_density) ? std::max(0.0f, volume_density) : 0.0f;
  const float k = finite_bits(volume_noise) ? std::max(0.0f, std::min(1.0f, volume_noise)) : 0.0f;
  if (k <= 0.0f) return d;
  const float s = finite_bits(volume_noise_scale) && volume_noise_scale > 0.01f ? volume_noise_scale : 1.0f;
  const float n = fbm_noise(local / s, 4, 0.5f) * 0.5f + 0.5f;  // (about 0..1)
  return d * std::max(0.0f, std::min(2.0f, 1.0f + k * (2.0f * n - 1.0f) * 1.5f));
}

/* Round 330: the Principled BSDF's Subsurface, Sheen, Coat and Anisotropic, folded (appended: the Inspector matches a
 * field's edit by its order). */
void Material::reflect_principled_extras(Reflector &r) {
  if (!r.all_fields() && shading_model != 0) return;
  if (r.group("Principled: Subsurface, Sheen, Coat", false)) {
    r.field("Subsurface", subsurface, 0.01f, 0.0f, 1.0f);
    r.help("Light passing under the surface and out again (skin, wax, leaves, marble): the shadow side softened and tinted\n"
           "by Subsurface Color. Blender's Subsurface Weight.");
    r.color("Subsurface Color", subsurface_color);
    r.field("Subsurface Scale", subsurface_scale, 0.01f, 0.0f, 1.0f);
    r.help("How far round into the shadow the light reaches.");
    r.field("Sheen", sheen, 0.01f, 0.0f, 1.0f);
    r.help("A soft glow at grazing angles, as on velvet and other cloth (Blender's Sheen Weight).");
    r.color("Sheen Tint", sheen_tint);
    r.field("Sheen Roughness", sheen_roughness, 0.01f, 0.0f, 1.0f);
    r.field("Coat", coat, 0.01f, 0.0f, 1.0f);
    r.help("A clear lacquer layer over the material - car paint, varnished wood - with a highlight of its own.");
    r.field("Coat Roughness", coat_roughness, 0.01f, 0.0f, 1.0f);
    r.field("Coat IOR", coat_ior, 0.01f, 1.0f, 3.0f);
    r.color("Coat Tint", coat_tint);
    r.field("Anisotropic", anisotropic, 0.01f, 0.0f, 1.0f);
    r.help("The highlight stretched along the surface's tangent (brushed metal, a record's grooves, hair). Needs the mesh's\n"
           "tangents (UVs).");
    r.field("Anisotropic Rotation", anisotropic_rotation, 0.01f, 0.0f, 1.0f);
  }
  r.group_end();
}

void Material::freeze_textures() const {
  if (textures_frozen_) return;
  (void)textures();
  for (int k = 0; k < 4; k++) {
    if (!resolved_.axis[k]) continue;
    auto c = std::make_shared<Material>(*resolved_.axis[k]);
    c->textures_frozen_ = false;
    c->freeze_textures();
    resolved_.axis[k] = c;
    resolved_.axis_tx[k] = &c->resolved_;
  }
  textures_frozen_ = true;
}

const Material::Resolved &Material::textures() const {
  if (textures_frozen_) return resolved_;  // (round 412: a worker's copy - what it resolved on the main thread, for good)
  size_t gen = g_texture_gen.load();
  auto axis_current = [&] {  // an axis material's sub-materials unchanged since they were resolved
    for (int k = 0; k < 4; k++)
      if (resolved_.axis[k] && resolved_.axis[k]->version != axis_versions_[k]) return false;
    return true;
  };
  /* Round 459: a view's resolve that left files for the stream isn't one for a caller outside the scope - Generate
   * Lighting had frozen SideRail's materials without their maps (their base colours bounced: the tunnels 1.2-2.5x). */
  auto current = [&] { return resolved_version_ == version && resolved_cache_gen_ == gen && axis_current() && (t_stream || !resolved_stream_missed_); };
  if (current()) return resolved_;
  /* Resolving replaces the shared pointers, which frees textures another thread may be
   * sampling: the renderers call this on one thread before shading in parallel (sanitizer
   * finding, task 0004); the lock keeps two first callers from resolving at once. Re-entrant:
   * a texture load runs parallel_for, whose worker may pick up shading that resolves another
   * material on this same thread. */
  static std::recursive_mutex m;
  std::lock_guard<std::recursive_mutex> lock(m);
  if (current()) return resolved_;
  bool stream_missed = false;
  int slot = 0;  // which slot load() is resolving (the live snapshots follow the same order)
  g_resolves++;
  for (auto &l : resolved_.live) l = nullptr;
  auto load = [&](const TextureRef &t) -> TexturePtr {
    const int s = slot++;
    if (t.empty()) return nullptr;
    if (TexturePtr grid = generated_grid_texture(t.path)) return grid;
    std::string asset;
    int output = 0;
    if (split_texture_ref(t.path, asset, output)) {  // a procedural texture's output (ADR 0017)
      if (ProceduralTexturePtr pt = texture_asset(asset)) {
        if (pt->live_shading && s < 5) {
          resolved_.live[s] = procedural_texture_live(*pt);
          resolved_.live_output[s] = output;
        }
        return procedural_texture_output(*pt, output);
      }
      Log::warn("Material '%s': no texture asset %s", name.c_str(), asset.c_str());
      return nullptr;
    }
    std::string err;
    if (t_stream) {  // (round 447: what the cache holds now; the rest noted for the stream, not decoded here)
      const std::string path = resolve_asset_path(t.path);
      if (TexturePtr c = texture_cached(path, !t.non_color)) return c;
      if (stream_failed(path, !t.non_color)) {  // (the stream tried it: missing for good, resolved and cached as outside)
        warn_texture_once(name, t.path, "cannot load " + path);
        return nullptr;
      }
      note_stream_miss(path, !t.non_color);
      stream_missed = true;
      return nullptr;
    }
    TexturePtr p = texture_load(resolve_asset_path(t.path), !t.non_color, &err);
    if (!p) warn_texture_once(name, t.path, err);
    return p;
  };
  if (procedural == (int)Procedural::UVGrid || procedural == (int)Procedural::ColorGrid) slot++;  // (no base map read)
  resolved_.base = procedural == (int)Procedural::UVGrid ? texture_uv_grid()
                   : procedural == (int)Procedural::ColorGrid ? texture_color_grid()
                                                              : load(base_map);
  resolved_.metallic = load(metallic_map);
  resolved_.roughness = load(roughness_map);
  resolved_.normal = load(TextureRef{normal_map.path, true});
  resolved_.emission = load(emission_map);
  /* The toon maps (task 0148): the ramp and the shade map are colours, the rest data; a PBR material's stale paths
   * aren't loaded. */
  const TextureRef none;
  const bool toon = shading_model == 1;
  resolved_.toon_ramp = load(toon ? toon_ramp_map : none);
  resolved_.shade = load(toon ? shade_map : none);
  resolved_.toon_bias = load(toon ? TextureRef{toon_shadow_bias_map.path, true} : none);
  resolved_.toon_specular = load(toon ? TextureRef{toon_specular_map.path, true} : none);
  resolved_.toon_rim_mask = load(toon ? TextureRef{toon_rim_map.path, true} : none);
  resolved_.face_shadow = load(toon ? TextureRef{face_shadow_map.path, true} : none);  // (task 0149)
  resolved_.line = load(toon ? line_map : none);
  resolved_.hatch = load(toon ? TextureRef{hatch_map.path, true} : none);
  /* lilToon's maps (round 402): the colour textures as colours, the masks as data; only with the block on. */
  const bool lt = liltoon();
  resolved_.lil_shadow_tex = load(lt ? lil.shadow_color_tex : none);
  resolved_.lil_shadow2_tex = load(lt ? lil.shadow2_color_tex : none);
  resolved_.lil_strength_mask = load(lt ? TextureRef{lil.strength_mask.path, true} : none);
  resolved_.lil_border_mask = load(lt ? TextureRef{lil.border_mask.path, true} : none);
  resolved_.lil_rim_tex = load(lt ? lil.rim_color_tex : none);
  resolved_.lil_backlight_tex = load(lt ? lil.backlight_tex : none);
  resolved_.lil_matcap = load(lt ? lil.matcap_tex : none);
  resolved_.lil_matcap_mask = load(lt ? TextureRef{lil.matcap_mask.path, true} : none);
  resolved_.lil_emission = load(lt ? lil.emission_map : none);
  resolved_.lil_emission_mask = load(lt ? TextureRef{lil.emission_blend_mask.path, true} : none);
  /* An axis material's sub-materials, resolved here with their textures (ADR 0018). One level: a sub-material that is
   * itself an axis material is used plainly; this material itself means its own maps. */
  for (int k = 0; k < 4; k++) {
    resolved_.axis[k] = nullptr;
    resolved_.axis_tx[k] = nullptr;
    axis_versions_[k] = 0;
  }
  if (axis_mode != 0) {
    const std::string *paths[4] = {&axis_top, &axis_side, &axis_bottom, &axis_high};
    resolving_ = true;
    for (int k = 0; k < 4; k++) {
      if (paths[k]->empty()) continue;
      MaterialPtr sub = material_asset(*paths[k]);
      if (!sub) {
        Log::warn("Material '%s': no material asset %s", name.c_str(), paths[k]->c_str());
        continue;
      }
      /* Itself, or a material whose own resolve led here (A's part is B and B's is A): its own maps instead. */
      if (sub.get() == this || sub->resolving_) continue;
      resolved_.axis[k] = sub;
      resolved_.axis_tx[k] = &sub->textures();
      stream_missed = stream_missed || sub->resolved_stream_missed_;  // (review 459: a part left mid-stream is this one's too)
      axis_versions_[k] = sub->version;
    }
    resolving_ = false;
  }
  resolved_version_ = version;
  resolved_stream_missed_ = stream_missed;
  resolved_cache_gen_ = gen;  // (a file left for the stream: the landed batch bumps the generation, and this resolves again)
  return resolved_;
}

void Material::texture_files(std::vector<std::pair<std::string, bool>> &out) const {
  auto add = [&](const TextureRef &t, bool data) {
    std::string asset;
    int output = 0;
    if (t.empty() || starts_with(t.path, "generated:") || split_texture_ref(t.path, asset, output)) return;
    out.push_back({resolve_asset_path(t.path), !(data || t.non_color)});
  };
  if (procedural != (int)Procedural::UVGrid && procedural != (int)Procedural::ColorGrid) add(base_map, false);
  add(metallic_map, false), add(roughness_map, false), add(normal_map, true), add(emission_map, false);
  if (shading_model == 1) {
    add(toon_ramp_map, false), add(shade_map, false), add(toon_shadow_bias_map, true), add(toon_specular_map, true);
    add(toon_rim_map, true), add(face_shadow_map, true), add(line_map, false), add(hatch_map, true);
  }
  if (liltoon()) {
    add(lil.shadow_color_tex, false), add(lil.shadow2_color_tex, false), add(lil.strength_mask, true), add(lil.border_mask, true);
    add(lil.rim_color_tex, false), add(lil.backlight_tex, false), add(lil.matcap_tex, false), add(lil.matcap_mask, true);
    add(lil.emission_map, false), add(lil.emission_blend_mask, true);
  }
}

/* Round 422: the materials' image files decoded on every core into the texture cache, so their textures() calls that
 * follow find them there (a bake's or a render's snapshot froze 23 materials of 4096 maps in 6 s, one file at a time). */
void prefetch_material_textures(const std::vector<MaterialPtr> &materials) {
  std::vector<std::pair<std::string, bool>> files;
  for (const MaterialPtr &m : materials)
    if (m) m->texture_files(files);
  std::sort(files.begin(), files.end());
  files.erase(std::unique(files.begin(), files.end()), files.end());
  if (files.size() < 2) return;
  JobSystem::global().parallel_for((int64_t)files.size(), 1, [&](int64_t a, int64_t b) {
    for (int64_t i = a; i < b; i++) (void)texture_load(files[(size_t)i].first, files[(size_t)i].second);
  });
}

MaterialPtr make_material(const std::string &name, Vec3 color) {
  auto m = std::make_shared<Material>();
  m->name = name;
  m->base_color = color;
  return m;
}

const std::vector<std::string> &material_presets() {
  static const std::vector<std::string> names = {"Solid", "Transparent", "Cutout", "Glass", "Frosted Glass", "Metal", "Emissive", "Unlit", "Toon", "Fog", "Smoke", "Mist"};
  return names;
}

const std::vector<std::pair<std::string, std::vector<std::string>>> &material_preset_groups() {
  static const std::vector<std::pair<std::string, std::vector<std::string>>> g = {{"Basic", {"Solid", "Transparent", "Cutout", "Unlit"}},
                                                                                  {"Glass", {"Glass", "Frosted Glass"}},
                                                                                  {"Metal", {"Metal"}},
                                                                                  {"Stylized", {"Toon", "Emissive"}},
                                                                                  {"Volume", {"Fog", "Smoke", "Mist"}}};
  return g;
}

/* Round 331: the Volume presets - Fog (a grey haze), Smoke (dark, wispy), Mist (thin, forward-scattering). */
static bool volume_preset(Material &m, const std::string &preset) {
  if (preset != "Fog" && preset != "Smoke" && preset != "Mist") return false;
  m.surface = (int)MaterialSurface::Volume;
  m.volume_density = preset == "Fog" ? 0.6f : preset == "Smoke" ? 2.0f : 0.15f;
  m.volume_color = preset == "Smoke" ? Vec3(0.25f, 0.24f, 0.22f) : Vec3(0.9f, 0.92f, 0.95f);
  m.volume_anisotropy = preset == "Mist" ? 0.6f : 0.2f;
  m.volume_noise = preset == "Smoke" ? 0.8f : 0.0f;
  m.volume_noise_scale = 0.5f;
  return true;
}

MaterialPtr make_material_preset(const std::string &preset) {
  auto m = make_material(preset, Vec3(0.8f));
  if (volume_preset(*m, preset)) return m;
  if (preset == "Transparent") {
    m->surface = (int)MaterialSurface::Transparent;
    m->base_color = {0.2f, 0.5f, 0.9f};
    m->alpha = 0.4f;
    m->double_sided = true;
  }
  else if (preset == "Cutout") {
    m->surface = (int)MaterialSurface::Cutout;
    m->procedural = (int)Procedural::Checker;  // something to cut until a texture with alpha is assigned
    m->alpha = 1.0f;
    m->double_sided = true;
  }
  else if (preset == "Glass" || preset == "Frosted Glass") {
    m->surface = (int)MaterialSurface::Glass;
    m->base_color = {0.95f, 0.98f, 1.0f};
    m->roughness = preset == "Glass" ? 0.0f : 0.35f;
    m->ior = 1.5f;
  }
  else if (preset == "Metal") {
    m->base_color = {0.91f, 0.92f, 0.92f};  // aluminium-like
    m->metallic = 1.0f;
    m->roughness = 0.25f;
  }
  else if (preset == "Emissive") {
    m->base_color = {0.05f, 0.05f, 0.05f};
    m->emission = {1.0f, 0.75f, 0.45f};
    m->emission_strength = 5.0f;
  }
  else if (preset == "Unlit") {
    m->unlit = true;
    m->base_color = {1.0f, 0.5f, 0.1f};
  }
  else if (preset == "Toon") {  // ADR 0020: two-tone cel shading with a soft rim
    m->shading_model = 1;
    m->base_color = {0.95f, 0.75f, 0.65f};
    m->toon_specular_size = 0.15f;
    m->toon_rim_width = 0.25f;
    m->toon_rim_strength = 0.35f;
  }
  return m;
}

const std::vector<std::string> &toon_style_names() {
  static const std::vector<std::string> names = {"Classic", "Guilty Gear", "Soft Anime", "Painterly", "Manga"};
  return names;
}

int toon_style_index(const std::string &name) {
  auto key = [](const std::string &v) {
    std::string k;
    for (char c : v)
      if (std::isalnum((unsigned char)c)) k += (char)std::tolower((unsigned char)c);
    return k;
  };
  const std::vector<std::string> &names = toon_style_names();
  for (size_t i = 0; i < names.size(); i++)
    if (key(names[i]) == key(name)) return (int)i;
  return -1;
}

/* The styles (ADR 0048). Guilty Gear after Arc System Works' GDC 2015 talk: a hard two-tone, the key light alone,
 * no rim, the highlight where it is painted; Soft Anime the softer TV look; Painterly a few soft tones with the
 * sky's gradient; Manga a hard grey two-tone (its hatching comes with task 0149). */
void apply_toon_style(Material &m, int style) {
  if (style < 0 || style >= (int)toon_style_names().size()) return;
  m.shading_model = 1;
  m.toon_style = style;
  m.toon_specular_color = Vec3(1.0f);
  m.toon_hair_highlight = false;
  m.toon_rim_side = 0;
  switch (style) {
    case 0:  // Classic: the preset of ADR 0020
      m.toon_bands = 1, m.toon_softness = 0.02f, m.toon_threshold = 0.15f, m.toon_shadow = {0.55f, 0.5f, 0.68f};
      m.toon_specular_size = 0.15f, m.toon_specular_smooth = 0.05f, m.toon_rim_width = 0.25f, m.toon_rim_strength = 0.35f;
      m.toon_flat_ambient = true, m.toon_wrap = 0.0f, m.toon_key_light_only = false;
      break;
    case 1:  // Guilty Gear
      m.toon_bands = 1, m.toon_softness = 0.0f, m.toon_threshold = 0.5f, m.toon_shadow = {0.62f, 0.55f, 0.7f};
      m.toon_specular_size = 0.3f, m.toon_specular_smooth = 0.0f, m.toon_rim_width = 0.0f, m.toon_rim_strength = 0.0f;
      m.toon_flat_ambient = true, m.toon_wrap = 0.0f, m.toon_key_light_only = true;
      break;
    case 2:  // Soft Anime
      m.toon_bands = 3, m.toon_softness = 0.08f, m.toon_threshold = 0.3f, m.toon_shadow = {0.7f, 0.62f, 0.78f};
      m.toon_specular_size = 0.1f, m.toon_specular_smooth = 0.1f, m.toon_rim_width = 0.2f, m.toon_rim_strength = 0.3f, m.toon_rim_side = 1;
      m.toon_flat_ambient = true, m.toon_wrap = 0.3f, m.toon_key_light_only = true;
      break;
    case 3:  // Painterly
      m.toon_bands = 4, m.toon_softness = 0.15f, m.toon_threshold = 0.2f, m.toon_shadow = {0.6f, 0.55f, 0.65f};
      m.toon_specular_size = 0.0f, m.toon_specular_smooth = 0.2f, m.toon_rim_width = 0.0f, m.toon_rim_strength = 0.0f;
      m.toon_flat_ambient = false, m.toon_wrap = 0.15f, m.toon_key_light_only = false;
      break;
    default:  // Manga
      m.toon_bands = 1, m.toon_softness = 0.0f, m.toon_threshold = 0.45f, m.toon_shadow = {0.35f, 0.35f, 0.35f};
      m.toon_specular_size = 0.0f, m.toon_specular_smooth = 0.0f, m.toon_rim_width = 0.0f, m.toon_rim_strength = 0.0f;
      m.toon_flat_ambient = true, m.toon_wrap = 0.0f, m.toon_key_light_only = true;
      break;
  }
  m.touch();
}

const MaterialPtr &default_material() {
  static MaterialPtr m = make_material("Default-Material", Vec3(0.8f));
  return m;
}

/* ---------------------------------------------------------- procedural */
/* Gradient noise with a Jenkins-style integer hash, the same construction as
 * Cycles' Perlin noise (intern/cycles/util/hash.h, kernel/svm/noise.h). */

static inline uint32_t rot(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }
static uint32_t hash3(uint32_t a, uint32_t b, uint32_t c) {
  /* Bob Jenkins' "final" mix (lookup3), as used by Cycles' hash_uint3. */
  a += 0xdeadbeef + 12;
  b += 0xdeadbeef + 12;
  c += 0xdeadbeef + 12;
  c ^= b; c -= rot(b, 14);
  a ^= c; a -= rot(c, 11);
  b ^= a; b -= rot(a, 25);
  c ^= b; c -= rot(b, 16);
  a ^= c; a -= rot(c, 4);
  b ^= a; b -= rot(a, 14);
  c ^= b; c -= rot(b, 24);
  return c;
}

static inline float grad(uint32_t h, float x, float y, float z) {
  /* 12 edge directions of a cube (Perlin 2002). */
  h &= 15;
  float u = h < 8 ? x : y, v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
  return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
}

static inline float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

/* ADR 0188: the hash depends only on integer coordinates. Neighbouring points
 * still have distinct offsets, gradients and interpolated results. */
struct PerlinCell {
  uint32_t x, y, z, corner[8];
  bool valid;
};

static void update_cell(PerlinCell &c, uint32_t x, uint32_t y, uint32_t z) {
  if (c.valid && c.x == x && c.y == y && c.z == z) return;
  c = {x, y, z,
       {hash3(x, y, z), hash3(x + 1, y, z), hash3(x, y + 1, z), hash3(x + 1, y + 1, z),
        hash3(x, y, z + 1), hash3(x + 1, y, z + 1), hash3(x, y + 1, z + 1), hash3(x + 1, y + 1, z + 1)}, true};
}

/* Keep the gradient call boundary on MSVC. With /fp:fast, inlining the smaller
 * cached lookup changes interpolation rounding in close-up normals. */
#ifdef _MSC_VER
__declspec(noinline)
#endif
static float cell_grad(uint32_t h, float x, float y, float z) { return grad(h, x, y, z); }

template<bool coherent>
static float perlin_sample(Vec3 p, PerlinCell *cell) {
  float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
  int X = (int)fx, Y = (int)fy, Z = (int)fz;
  float x = p.x - fx, y = p.y - fy, z = p.z - fz;
  float u = fade(x), v = fade(y), w = fade(z);
  auto hash = [&](int i, int j, int k) { return hash3((uint32_t)X + i, (uint32_t)Y + j, (uint32_t)Z + k); };
  if constexpr (coherent) update_cell(*cell, X, Y, Z);
  auto g = [&](int i, int j, int k) {
    const uint32_t h = coherent ? cell->corner[i + 2 * j + 4 * k] : hash(i, j, k);
    return coherent ? cell_grad(h, x - i, y - j, z - k) : grad(h, x - i, y - j, z - k);
  };
  float r = lerpf(lerpf(lerpf(g(0, 0, 0), g(1, 0, 0), u), lerpf(g(0, 1, 0), g(1, 1, 0), u), v),
                  lerpf(lerpf(g(0, 0, 1), g(1, 0, 1), u), lerpf(g(0, 1, 1), g(1, 1, 1), u), v), w);
  return r * 0.982f;  // keep within [-1, 1] like Cycles' noise_scale3
}

float perlin_noise(Vec3 p) { return perlin_sample<false>(p, nullptr); }

template<bool coherent>
static float fbm_sample(Vec3 p, int octaves, float roughness, PerlinCell *cells) {
  float sum = 0, amp = 1, maxamp = 0;
  for (int i = 0; i < octaves; i++) {
    sum += perlin_sample<coherent>(p, coherent ? cells + i : nullptr) * amp;
    maxamp += amp;
    amp *= roughness;
    p = p * 2.0f;
  }
  return sum / std::max(maxamp, 1e-6f);
}

float fbm_noise(Vec3 p, int octaves, float roughness) {
  return fbm_sample<false>(p, octaves, roughness, nullptr);
}

float coherent_fbm_noise(Vec3 p, int octaves, float roughness) {
  static thread_local PerlinCell cells[8] = {};
  if (octaves > 8) return fbm_noise(p, octaves, roughness);
  return fbm_sample<true>(p, octaves, roughness, cells);
}

float checker(Vec3 p) {
  /* Blender's checker texture: offset avoids flicker exactly on integer planes. */
  p = p * 0.99999f + Vec3(0.000001f);
  int s = (int)std::floor(p.x) + (int)std::floor(p.y) + (int)std::floor(p.z);
  return (s & 1) ? 0.0f : 1.0f;
}

}  // namespace bl
