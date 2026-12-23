// SPDX-License-Identifier: GPL-2.0-or-later
/* Task 0096 (ADR 0036): the views' deferred 3D on the GPU, read back into the canvas.
 *
 * render_deferred asks gpu_view_may_draw before its shadow map (a view the GPU draws renders its own; the CPU only
 * fits the frame), then gpu_view_draw. It draws on the GPU when Viewport Device allows it and everything the view shows
 * is supported. Otherwise it returns false and the CPU draws, as before, with the reason kept for Preferences. The CPU
 * renderer stays the reference: the unit tests pin Auto to it (BLENDITY_VIEWPORT_DEVICE=cpu), and the GPU's own tests
 * compare the two. */
#include "editor.h"
#include "view_keeps.h"
#include "scene_splats.h"
#include "../core/view_perf.h"
#include "../core/profiling.h"

#include "../core/jobs.h"
#include "../render/colormanagement.h"
#include "../render/display.h"
#include "../render/probe_volume.h"
#include "../render/voxel_gi.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

namespace bl {

namespace {

/* The material a triangle's slot shows, as Renderer3D::setup_tri picks it. */
const Material *slot_material(const DrawItem &it, uint32_t slot) {
  if (!it.materials || it.materials->empty()) return default_material().get();
  const MaterialPtr &mp = (*it.materials)[std::min<size_t>(slot, it.materials->size() - 1)];
  return mp ? mp.get() : default_material().get();
}

/* The material slots a mesh's triangles use, ascending (one, 0, for a mesh without them). */
std::vector<uint32_t> mesh_slots(const RenderMesh &rm) {
  const uint16_t first = rm.tri_material.empty() ? 0 : rm.tri_material[0];
  if (std::all_of(rm.tri_material.begin(), rm.tri_material.end(), [&](uint16_t s) { return s == first; })) return {first};  // (most meshes)
  std::vector<uint8_t> seen;
  for (uint16_t s : rm.tri_material) {
    if (s >= seen.size()) seen.resize((size_t)s + 1, 0);
    seen[s] = 1;
  }
  std::vector<uint32_t> out;
  for (size_t s = 0; s < seen.size(); s++)
    if (seen[s]) out.push_back((uint32_t)s);
  if (out.empty()) out.push_back(0);
  return out;
}

/* Why a material can't be drawn on the GPU yet, or null. Textures, procedurals and Box / Generated mapping are drawn
 * there since task 0101 (ADR 0038); a cutout since task 0163, Transparent and Glass since task 0195; since round 414
 * (ADR 0108) a see-through toon material, a Volume and the Principled extras are drawn approximately and noted per view
 * (approximation_of) rather than sending the view to the CPU. */
const char *material_unsupported(const Material &m) {
  const Material::Resolved &tx = m.textures();
  /* (A live procedural texture draws on the card since task 0196, except seen close up: gpu_view_draw's live_close_up.)
   * Axis materials draw on the card since task 0195 - not toon ones (the toon maps aren't read through the parts), nor
   * parts with live procedurals. */
  if (m.axis_mode != 0 && m.shading_model == 1) return "a toon axis material";
  for (int k = 0; m.axis_mode != 0 && k < 4; k++)
    for (int j = 0; tx.axis[k] && j < 5; j++)
      if ((tx.axis_tx[k] ? *tx.axis_tx[k] : tx.axis[k]->textures()).live[j]) return "a live procedural texture";
  /* (Toon materials' painted maps and the hair highlight draw on the card since task 0196: its toon pass.) */
  return nullptr;
}

void set3(float *d, Vec3 v);  // (below)

/* Round 414 (ADR 0108): what the card draws differently from the CPU for this material, or null - noted per view in
 * gpu_view_status and the Profiler. F12 stays exact: it is the CPU's. */
const char *approximation_of(const Material &m) {
  if (m.volume()) return "a Volume drawn as a tinted shell";
  if (!m.opaque() && m.surface != (int)MaterialSurface::Cutout && m.shading_model == 1) return "a see-through toon material without its band edges and painted maps";
  if (m.shading_model == 0 && m.principled_extras()) return "Subsurface, Sheen and Coat approximated, Anisotropic ignored";
  return nullptr;
}

/* A note added once to a view's list ("; " between). */
void add_note(std::string &all, const std::string &note) {
  if (note.empty() || all.find(note) != std::string::npos) return;
  all += (all.empty() ? "" : "; ") + note;
}

/* Round 414: the Principled extras (shading.cpp's principled_extras, round 330) folded into the card's base, roughness
 * and specular - Subsurface tints the diffuse toward its colour (its wrap left out), Sheen lightens it by a share of
 * the tint (its grazing Fresnel averaged), Coat adds its Fresnel's share to the specular, sharpens the roughness toward
 * its own and dims and tints the base under it; Anisotropic is ignored (one roughness). */
void approximate_extras(gpu::RasterInstance &in, const Material &m, float metallic) {
  auto unit = [](float v) { return finite_bits(v) ? clampf(v, 0.0f, 1.0f) : 0.0f; };
  const float ss = unit(m.subsurface), sheen = unit(m.sheen), coat = unit(m.coat);
  Vec3 albedo(in.albedo_rough[0], in.albedo_rough[1], in.albedo_rough[2]);
  if (ss > 0.0f) albedo = albedo * lerp(Vec3(1.0f), vmax(Vec3(0.0f), m.subsurface_color), ss);
  if (sheen > 0.0f) albedo = albedo + vmax(Vec3(0.0f), m.sheen_tint) * (sheen * (1.0f - 0.5f * unit(m.sheen_roughness)) * (1.0f - metallic) * 0.25f);
  if (coat > 0.0f) {
    const float ior = finite_bits(m.coat_ior) ? std::max(1.0f, std::min(3.0f, m.coat_ior)) : 1.5f, r0 = (ior - 1.0f) / (ior + 1.0f), f0 = r0 * r0;
    albedo = albedo * lerp(Vec3(1.0f), vmax(Vec3(0.0f), m.coat_tint), coat) * (1.0f - coat * f0);
    in.metal_spec[1] += coat * f0 / 0.08f;  // (Principled: F0 = 0.08 x specular)
    in.albedo_rough[3] += (unit(m.coat_roughness) - in.albedo_rough[3]) * coat * 0.5f;
  }
  set3(in.albedo_rough, albedo);
}

/* Round 414: a Volume (fog) material as a tinted shell - the CPU's fog colour (draw_volume_pixel: its albedo lit by the
 * sky from every side and each sun's forward term, at g = 0, plus its emission), unlit and Transparent at the opacity of
 * the mesh's mean thickness through its bounds (1 - exp(-density x thickness)); the CPU dims what is behind by the view
 * ray's real length through the bounds, cut where something opaque is drawn. Its front faces, as the CPU's. */
void approximate_volume(gpu::RasterInstance &in, const Material &m, const RenderMesh &rm, const Mat4 &model, const LightingEnv &env) {
  Vec3 light = (env.sky + env.equator + env.ground) * (1.0f / 3.0f);
  for (const RenderLight &l : env.lights)
    if (l.type == RenderLight::Directional) light = light + l.color * (l.intensity * 0.25f);
  set3(in.albedo_rough, vmax(Vec3(0.0f), vmin(Vec3(1.0f), m.volume_color)) * light);
  set3(in.emission, m.volume_emission * (finite_bits(m.volume_emission_strength) ? std::max(0.0f, m.volume_emission_strength) : 0.0f));
  float thick = 1.0f;
  if (rm.bounds.valid()) {
    const Vec3 e = rm.bounds.max - rm.bounds.min;
    thick = (e.x * length(model.dir(Vec3(1, 0, 0))) + e.y * length(model.dir(Vec3(0, 1, 0))) + e.z * length(model.dir(Vec3(0, 0, 1)))) * (1.0f / 3.0f);
  }
  if (!finite_bits(thick)) thick = 0.0f;  // (a NaN placement: no fog, as the CPU's !(a > 0.002f))
  const float density = finite_bits(m.volume_density) ? std::max(0.0f, m.volume_density) : 0.0f;
  in.metal_spec[2] = -1.0f;
  in.metal_spec[3] = 1.0f - std::exp(-density * thick);
  in.textured = false;
  in.surface = 2;
  in.flags = (in.flags | gpu::RasterInstance::Unlit) & ~(uint32_t)(gpu::RasterInstance::Toon | gpu::RasterInstance::ToonMaps | gpu::RasterInstance::CastShadows);
}

/* Round 414: a material's texture for the card when it is larger than `cap` a side - its levels from the first within
 * the cap (the CPU keeps the whole image: seen closer than one texel a pixel the card's is softer). Null: within it. */
std::shared_ptr<Texture> texture_capped(const Texture &t, int cap) {
  if (t.levels.size() < 2 || std::max(t.width, t.height) <= cap) return nullptr;
  size_t k = 0;
  while (k + 1 < t.levels.size() && std::max(t.levels[k].w, t.levels[k].h) > cap) k++;
  auto c = std::make_shared<Texture>();
  c->srgb = t.srgb;
  c->is_float = t.is_float;
  c->width = t.levels[k].w;
  c->height = t.levels[k].h;
  c->levels.assign(t.levels.begin() + (ptrdiff_t)k, t.levels.end());
  return c;
}

/* Round 416 (ADR 0110): the camera's filters as the card runs them, finished for this view - the vignette's aspect,
 * the grading's exposure gain and flags, the chromatic spread, the grain's cell and clock, the bloom's knee and gain.
 * Neutral passes are left out, as the CPU's return untouched. Empty when the stack can't run whole on the card: a
 * grading with exposure writes the linear light back on the CPU for a later bloom or exposed grading to read, which the
 * card's grade doesn't - such a stack stays the CPU's. */
std::vector<PostPass> card_post_passes(const FilterStack &filters, const RenderTarget &rt, const LightingEnv &env, bool want_hdr, float pixel_scale, bool animate,
                                       float time) {
  std::vector<PostPass> post;
  auto fin = [](float v, float neutral) { return finite_bits(v) ? v : neutral; };
  auto sat = [](float v) { return std::max(0.0f, std::min(1.0f, v)); };
  const float gain = std::exp2(std::max(-30.0f, std::min(30.0f, fin(env.exposure, 0.0f))));
  bool exposed = false;
  for (PostPass p : filters.card) {
    switch (p.kind) {
      case PostPass::Vignette: {
        const float in = sat(fin(p.p[0], 0.0f));
        if (in <= 0.0f) continue;
        p.p[0] = in, p.p[1] = std::max(0.01f, sat(fin(p.p[1], 0.5f))), p.p[2] = sat(fin(p.p[2], 1.0f)), p.p[3] = (float)rt.width / (float)rt.height;
        for (int k = 4; k < 7; k++) p.p[k] = sat(fin(p.p[k], 0.0f));
        break;
      }
      case PostPass::ColorGrading: {
        const float ex = std::exp2(std::max(-16.0f, std::min(16.0f, fin(p.p[0], 0.0f))));
        const float contrast = std::max(-0.99f, std::min(1.0f, fin(p.p[1], 0.0f))), s = std::max(-1.0f, std::min(1.0f, fin(p.p[2], 0.0f))) + 1.0f;
        const float temp = std::max(-1.0f, std::min(1.0f, fin(p.p[4], 0.0f))), tint = std::max(-1.0f, std::min(1.0f, fin(p.p[5], 0.0f)));
        bool lgg = false;
        for (int k = 0; k < 3; k++) {
          p.p[8 + k] = std::max(-1.0f, std::min(1.0f, fin(p.p[8 + k], 0.0f)));
          p.p[12 + k] = std::max(0.05f, std::min(10.0f, fin(p.p[12 + k], 1.0f)));
          p.p[16 + k] = std::max(0.0f, std::min(10.0f, fin(p.p[16 + k], 1.0f)));
          lgg = lgg || p.p[8 + k] != 0.0f || p.p[12 + k] != 1.0f || p.p[16 + k] != 1.0f;
        }
        if (ex == 1.0f && contrast == 0.0f && s == 1.0f && temp == 0.0f && tint == 0.0f && !lgg) continue;
        p.p[0] = ex, p.p[1] = contrast, p.p[2] = s, p.p[3] = ex != 1.0f && want_hdr ? 1.0f : 0.0f;
        p.p[4] = 1.0f + 0.3f * temp, p.p[5] = 1.0f - 0.3f * tint, p.p[6] = 1.0f - 0.3f * temp, p.p[7] = lgg ? 1.0f : 0.0f;
        if (p.p[3] > 0.5f && exposed) return {};  // (a second exposed grading reads what the first wrote back on the CPU)
        if (p.p[3] > 0.5f) exposed = true;
        break;
      }
      case PostPass::ChromaticAberration: {
        const float k = sat(fin(p.p[0], 0.0f));
        if (k <= 0.0f) continue;
        p.p[0] = k * 0.02f * (float)std::max(rt.width, rt.height);
        break;
      }
      case PostPass::FilmGrain: {
        const float in = sat(fin(p.p[0], 0.0f));
        if (in <= 0.0f) continue;
        const float scale = finite_bits(pixel_scale) && pixel_scale > 0.0f ? pixel_scale : 1.0f;
        const float size = std::max(1.0f, std::min(16.0f, fin(p.p[1], 1.0f)));
        p.p[0] = in, p.p[1] = (float)std::max(1, std::min(64, (int)std::lround(size * scale))), p.p[2] = sat(fin(p.p[2], 0.8f));
        const uint32_t seed = animate && finite_bits(time) ? (uint32_t)(int64_t)std::floor(std::fmod((double)time, 86400.0) * 24.0) : 0u;  // (apply_film_grain's)
        std::memcpy(&p.p[3], &seed, sizeof(seed));  // (as its bits: a float can't carry every seed)
        break;
      }
      case PostPass::Bloom: {
        const float intensity = std::max(0.0f, std::min(100.0f, fin(p.p[0], 0.0f)));
        if (intensity <= 0.0f) continue;
        const float threshold = std::max(0.0f, std::min(1e6f, fin(p.p[1], 1.0f)));
        p.p[0] = intensity, p.p[1] = threshold, p.p[2] = threshold * sat(fin(p.p[2], 0.5f)), p.p[3] = sat(fin(p.p[3], 0.7f)), p.p[4] = std::min(65504.0f, std::max(0.0f, fin(p.p[4], 65000.0f)));  // (the planes are half floats)
        for (int k = 5; k < 8; k++) p.p[k] = std::max(0.0f, fin(p.p[k], 1.0f));
        p.p[8] = want_hdr ? gain : 1.0f;
        if (exposed) return {};  // (a bloom after an exposed grading reads the exposed light on the CPU)
        break;
      }
      default: continue;
    }
    post.push_back(p);
  }
  return post;
}

/* Why an object can't be drawn on the GPU yet, or null. */
const char *item_unsupported(const DrawItem &it, const LightingEnv &env) {
  if (!it.mesh) return nullptr;
  if (it.mesh->contacts && it.mesh->contacts->active(it.materials)) return "Blockout material transitions";
  if (it.flattened) return "a Camera Flatten (the card has no room for its true shape's shading)";  // (round 334)
  if (!view_perf::on(view_perf::Unsupported)) {
    for (uint32_t slot : mesh_slots(*it.mesh))
      if (const char *why = material_unsupported(*slot_material(it, slot))) return why;
    return nullptr;
  }
  /* Round 506 (keep 6): the same slots in the same order without a vector for each item - the most meshes have one slot, and
   * the slots of a few are a bit mask. */
  const std::vector<uint16_t> &tm = it.mesh->tri_material;
  const uint16_t first = tm.empty() ? 0 : tm[0];
  size_t i = 0;
  while (i < tm.size() && tm[i] == first) i++;
  if (i == tm.size()) return material_unsupported(*slot_material(it, first));
  uint64_t seen = 0;
  bool wide = false;
  for (uint16_t s : tm) {
    if (s >= 64) wide = true;
    else seen |= 1ull << s;
  }
  if (wide)
    for (uint32_t slot : mesh_slots(*it.mesh))
      if (const char *why = material_unsupported(*slot_material(it, slot))) return why;
  for (uint32_t slot = 0; !wide && slot < 64; slot++)
    if ((seen >> slot & 1) != 0)
      if (const char *why = material_unsupported(*slot_material(it, slot))) return why;
  return nullptr;
}

/* The mesh's indices for the card: as they are with one material; with several, its triangles grouped by slot (each
 * group one part, drawn with its own material), in their order within each. */
std::vector<uint32_t> card_indices(const RenderMesh &rm, std::vector<std::array<uint32_t, 3>> &parts) {
  parts.clear();
  const std::vector<uint32_t> slots = mesh_slots(rm);
  if (slots.size() < 2 || rm.tri_material.size() * 3 != rm.indices.size()) return rm.indices;
  std::vector<uint32_t> out;
  out.reserve(rm.indices.size());
  for (uint32_t s : slots) {
    const uint32_t first = (uint32_t)out.size();
    for (size_t t = 0; t < rm.tri_material.size(); t++)
      if (rm.tri_material[t] == s) out.insert(out.end(), rm.indices.begin() + (ptrdiff_t)t * 3, rm.indices.begin() + (ptrdiff_t)t * 3 + 3);
    parts.push_back({s, first, (uint32_t)out.size() - first});
  }
  return out;
}

/* Whether an object casts into the shadow map: as update_shadow_map decides it (any slot that casts, or none set). */
bool casts_shadows(const DrawItem &it) {
  if (!it.cast_shadows) return false;  // (round 415: the renderer's Shadows Off)
  if (!it.materials || it.materials->empty()) return true;
  for (const MaterialPtr &m : *it.materials)
    if (!m || m->cast_shadows) return true;
  return false;
}

/* A placement that mirrors (negative determinant) turns its faces inside out: the CPU flips its culling test for it. */
bool mirrored(const Mat4 &m) {
  const float det = m.at(0, 0) * (m.at(1, 1) * m.at(2, 2) - m.at(1, 2) * m.at(2, 1)) -
                    m.at(0, 1) * (m.at(1, 0) * m.at(2, 2) - m.at(1, 2) * m.at(2, 0)) +
                    m.at(0, 2) * (m.at(1, 0) * m.at(2, 1) - m.at(1, 1) * m.at(2, 0));
  return det < 0.0f;
}

gpu::RasterLight raster_light(const RenderLight &l) {
  gpu::RasterLight g;
  g.type = (int)l.type;
  g.position[0] = l.position.x, g.position[1] = l.position.y, g.position[2] = l.position.z;
  g.direction[0] = l.direction.x, g.direction[1] = l.direction.y, g.direction[2] = l.direction.z;
  g.color[0] = l.color.x, g.color[1] = l.color.y, g.color[2] = l.color.z;
  g.intensity = l.intensity;
  g.range = l.range;
  g.spot_cos_outer = l.cos_outer;
  g.spot_cos_inner = l.cos_inner;
  g.right[0] = l.right.x, g.right[1] = l.right.y, g.right[2] = l.right.z;  // (task 0163: an area light's panel)
  g.width = l.width;
  g.height = l.height;
  g.disk = l.disk;
  g.bake_mode = l.bake_mode;  // (task 0197)
  g.shadows = l.shadows;      // (round 543: whether it casts traced shadows)
  return g;
}

/* Task 0197: the probe volume packed for the card (gpu::Raster::set_probe_volume, read by kProbeFns): a header of
 * four vec4 (round 442: pv[3].x the SH's start), then the octree's nodes (two each), the bricks (two each), the probes (thirteen each: position and
 * flags, the baked cube's six axes, the live one's), the roots four to a vec4. */
std::vector<float> probe_pack(const ProbeVolumeData &d, const std::array<float, 3> &window) {
  const size_t nn = d.nodes.size(), nb = d.bricks.size(), np = d.position.size(), nr = d.roots.size();
  /* Round 442: a fourth header row (pv[3].x: where each probe's 7 rows of SH start, 0 with none). */
  const bool with_sh = d.sh.size() == np && np > 0;
  const size_t node_at = 4, brick_at = node_at + nn * 2, probe_at = brick_at + nb * 2, root_at = probe_at + np * 13;
  const size_t sh_at = root_at + (nr + 3) / 4;
  const bool with_sky = with_sh && d.sky_in_sh && d.has_baked_sky;  // (round 453: six vec4 after the SH, pv[3].z)
  const size_t bsky_at = sh_at + (with_sh ? np * 7 : 0);
  std::vector<float> o((bsky_at + (with_sky ? 6 : 0)) * 4, 0.0f);
  auto put = [&](size_t v, float a, float b, float c, float e) { o[v * 4] = a, o[v * 4 + 1] = b, o[v * 4 + 2] = c, o[v * 4 + 3] = e; };
  auto bits = [](int64_t i) {  // (an index as its int32's bits: exact past 2^24, read with floatBitsToInt)
    const int32_t v = (int32_t)i;
    float f;
    std::memcpy(&f, &v, 4);
    return f;
  };
  put(0, d.origin.x, d.origin.y, d.origin.z, d.top);
  put(1, bits(d.tn[0]), bits(d.tn[1]), bits(d.tn[2]), bits((int64_t)node_at));
  put(2, bits((int64_t)brick_at), bits((int64_t)probe_at), bits((int64_t)root_at), 0.0f);
  for (size_t i = 0; i < nn; i++) {
    const ProbeVolumeData::Node &n = d.nodes[i];
    put(node_at + i * 2, n.b.min.x, n.b.min.y, n.b.min.z, bits(n.child));
    put(node_at + i * 2 + 1, n.b.max.x, n.b.max.y, n.b.max.z, bits(n.brick));
  }
  for (size_t i = 0; i < nb; i++) {
    const ProbeBrick &b = d.bricks[i];
    put(brick_at + i * 2, b.min.x, b.min.y, b.min.z, b.spacing);
    put(brick_at + i * 2 + 1, bits(b.first), 0.0f, 0.0f, 0.0f);
  }
  for (size_t i = 0; i < np; i++) {
    const size_t v = probe_at + i * 13;
    const bool valid = i < d.valid.size() && d.valid[i], live_ok = i < d.live_ok.size() && d.live_ok[i];
    put(v, d.position[i].x, d.position[i].y, d.position[i].z, bits((valid ? 1 : 0) + (live_ok ? 2 : 0)));
    const ProbeCube &baked = i < d.baked.size() ? d.baked[i] : ProbeCube{};
    const ProbeCube &live = live_ok && i < d.live.size() ? d.live[i] : baked;
    for (int ax = 0; ax < 6; ax++) {
      put(v + 1 + ax, baked.bounce[(size_t)ax].x, baked.bounce[(size_t)ax].y, baked.bounce[(size_t)ax].z, baked.sky[(size_t)ax]);
      put(v + 7 + ax, live.bounce[(size_t)ax].x, live.bounce[(size_t)ax].y, live.bounce[(size_t)ax].z, live.sky[(size_t)ax]);
    }
  }
  for (size_t i = 0; i < nr; i++) o[root_at * 4 + i] = bits(d.roots[i]);
  put(3, bits(with_sh ? (int64_t)sh_at : 0), with_sh && d.sky_in_sh ? 1.0f : 0.0f, bits(with_sky ? (int64_t)bsky_at : 0), 0.0f);  // (round 453: pv[3].y, .z)
  for (size_t k = 0; with_sky && k < 6; k++) put(bsky_at + k, d.baked_sky[k].x, d.baked_sky[k].y, d.baked_sky[k].z, 0.0f);
  for (size_t i = 0; with_sh && i < np; i++)
    for (int k = 0; k < 9; k++) {
      const size_t f = (sh_at + i * 7) * 4 + (size_t)k * 3;  // (27 floats in 7 rows: coefficient k's rgb at 3k)
      const float h = window[(size_t)ProbeSH::band_of(k)];  // (round 455: the window folded in, so the shader is unchanged)
      o[f] = d.sh[i].c[(size_t)k].x * h, o[f + 1] = d.sh[i].c[(size_t)k].y * h, o[f + 2] = d.sh[i].c[(size_t)k].z * h;
    }
  return o;
}

void set3(float *d, Vec3 v) { d[0] = v.x, d[1] = v.y, d[2] = v.z; }

/* A material that varies over the surface (task 0101, ADR 0038): its own values and its maps, which the card
 * evaluates per pixel as evaluate_surface does. `tex` gives a texture's id on the card. */
void raster_textured(gpu::RasterInstance &in, const Material &m, const RenderMesh &rm, const std::function<int(const TexturePtr &)> &tex,
                     const Material::Resolved *resolved = nullptr) {
  const Material::Resolved &tx = resolved ? *resolved : m.textures();
  in.textured = true;
  set3(in.albedo_rough, m.base_color);
  in.albedo_rough[3] = m.roughness;
  in.metal_spec[0] = m.metallic;
  in.metal_spec[1] = m.specular;
  set3(in.emission, m.emission * m.emission_strength);
  set3(in.tiling, m.tiling);
  set3(in.offset, m.offset);
  set3(in.color2, m.procedural_color2);
  in.normal_strength = m.normal_strength;
  in.procedural_scale = m.procedural_scale;
  const bool proc = m.procedural == (int)Procedural::Checker || m.procedural == (int)Procedural::Noise;
  in.procedural = proc ? m.procedural : 0;
  const TexturePtr *maps[5] = {&tx.base, &tx.metallic, &tx.roughness, &tx.normal, &tx.emission};
  for (int k = 0; k < 5; k++) in.tex[k] = *maps[k] && !(k == 0 && proc) ? tex(*maps[k]) : -1;
  in.mapping = m.mapping;
  in.wrap = m.wrap;
  in.filter = m.filter;
  if (rm.bounds.valid()) {
    set3(in.bounds_min, rm.bounds.min);
    set3(in.bounds_max, rm.bounds.max);
  }
  in.has_uv = !rm.uvs.empty();
  in.has_tangent = !rm.tangents.empty();
}

/* Task 0195: an axis material (ADR 0018) for the card - its settings as the path tracer's GMaterial takes them, and its
 * parts as instances of their own (`parts`, each with the slot it fills; a part that is itself an axis material is used
 * plainly, as on the CPU). The caller places the parts and fills in their indices. */
void raster_axis(gpu::RasterInstance &in, const Material &m, const RenderMesh &rm, const std::function<int(const TexturePtr &)> &tex,
                 std::vector<std::pair<gpu::RasterInstance, int>> &parts) {
  in.flags |= gpu::RasterInstance::Axis;
  in.axis[0] = std::cos(clampf(m.axis_angle, 0.0f, 90.0f) * kDeg2Rad);
  in.axis[1] = clampf(m.axis_blend, 0.0f, 1.0f) * 0.5f;
  in.axis[2] = 1.0f / std::max(0.01f, m.axis_scale);
  in.axis[3] = (float)m.axis_mode;
  in.axis2[0] = finite_bits(m.axis_noise) ? clampf(m.axis_noise, 0.0f, 1.0f) : 0.0f;
  in.axis2[1] = 1.0f / (finite_bits(m.axis_noise_scale) ? std::max(0.01f, m.axis_noise_scale) : 4.0f);
  in.axis2[2] = finite_bits(m.axis_high_start) ? m.axis_high_start : 0.0f;
  in.axis2[3] = finite_bits(m.axis_high_blend) ? std::max(0.0f, m.axis_high_blend) : 1.0f;
  const Material::Resolved &tx = m.textures();
  for (int k = 0; k < 4; k++) {
    in.axis_parts[k] = -1.0f;
    if (!tx.axis[k]) continue;
    gpu::RasterInstance part = in;
    part.flags = gpu::RasterInstance::AxisPart;
    raster_textured(part, *tx.axis[k], rm, tex, tx.axis_tx[k]);
    part.vertex_color_mul = tx.axis[k]->vertex_color;  // (task 0537: each part multiplies by its own material, as the CPU's)
    part.metal_spec[3] = tx.axis[k]->alpha;
    parts.push_back({part, k});
  }
}

/* Task 0196: a toon material's painted maps and its hair highlight, for the card's toon pass (evaluate_surface's toon
 * maps; the settings as it cleans them). True: it has some (the instance's ToonMaps flag). */
bool raster_toon_maps(gpu::RasterInstance &in, const Material &m, const std::function<int(const TexturePtr &)> &tex) {
  const Material::Resolved &tx = m.textures();
  const TexturePtr *maps[7] = {&tx.shade, &tx.toon_bias, &tx.toon_specular, &tx.toon_rim_mask, &tx.face_shadow, &tx.line, &tx.hatch};
  bool any = m.toon_hair_highlight;
  for (int k = 0; k < 7; k++) {
    in.toon_maps[k] = *maps[k] ? tex(*maps[k]) : -1;
    any = any || *maps[k];
  }
  if (m.liltoon()) {  // (round 416: lilToon's maps through the toon pass's planes; the matcap read by the lighting pass)
    const TexturePtr *lm[10] = {&tx.lil_shadow_tex, &tx.lil_shadow2_tex, &tx.lil_strength_mask, &tx.lil_border_mask, &tx.lil_rim_tex,
                                &tx.lil_backlight_tex, &tx.lil_emission, &tx.lil_matcap_mask, &tx.lil_emission_mask, &tx.lil_matcap};
    for (int k = 0; k < 10; k++) {
      in.lil_maps[k] = *lm[k] ? tex(*lm[k]) : -1;
      any = any || (k != 9 && *lm[k]);
    }
  }
  if (!any) return false;
  in.face_forward = m.face_forward;
  in.hatch_scale = finite_bits(m.hatch_scale) && m.hatch_scale > 0.0f ? m.hatch_scale : 1.0f;
  in.face_softness = clampf(finite_bits(m.face_shadow_softness) ? m.face_shadow_softness : 0.0f, 0.0f, 0.5f);
  in.line_only_shadow = m.line_only_shadow;
  in.hair = m.toon_hair_highlight;
  return true;
}

/* Task 0196: the most a mesh's UVs are stretched - the largest world length one UV unit spans along any direction, over
 * its triangles (the largest singular value of each triangle's position-from-UV map), in its own space. Triangles with
 * no UV area are left out: the CPU sees no UV change across them, and reads the image there. */
float uv_stretch(const RenderMesh &rm) {
  if (rm.uvs.size() < rm.positions.size()) return 0.0f;
  float most = 0.0f;
  for (size_t t = 0; t + 2 < rm.indices.size(); t += 3) {
    const uint32_t a = rm.indices[t], b = rm.indices[t + 1], c = rm.indices[t + 2];
    const Vec3 e1 = rm.positions[b] - rm.positions[a], e2 = rm.positions[c] - rm.positions[a];
    const Vec2 d1 = rm.uvs[b] - rm.uvs[a], d2 = rm.uvs[c] - rm.uvs[a];
    const float det = d1.x * d2.y - d2.x * d1.y;
    if (d1.x == 0.0f && d1.y == 0.0f && d2.x == 0.0f && d2.y == 0.0f) continue;  // (one UV for the triangle: no change, the image)
    if (!(std::fabs(det) > 1e-12f)) {  // (UVs on a line: the largest world length an edge's UV length spans)
      const Vec3 e3 = rm.positions[c] - rm.positions[b];
      const Vec2 d3 = rm.uvs[c] - rm.uvs[b];
      for (const auto &[e, d] : {std::pair<Vec3, Vec2>{e1, d1}, {e2, d2}, {e3, d3}}) {
        const float dl = std::sqrt(d.x * d.x + d.y * d.y);
        if (dl > 0.0f) most = std::max(most, length(e) / dl);
      }
      continue;
    }
    /* J = [e1 e2] [d1 d2]^-1: its columns dP/du and dP/dv; the largest singular value from J^T J. */
    const Vec3 ju = (e1 * d2.y - e2 * d1.y) / det, jv = (e2 * d1.x - e1 * d2.x) / det;
    const float p = dot(ju, ju), q = dot(ju, jv), r = dot(jv, jv);
    const float s = 0.5f * (p + r) + std::sqrt(std::max(0.0f, 0.25f * (p - r) * (p - r) + q * q));
    if (finite_bits(s)) most = std::max(most, std::sqrt(s));
  }
  return most;
}

/* Task 0196: the largest stretch of the linear map with columns a, b, c (its largest singular value), by power
 * iteration on M^T M, rounded up a little: an upper bound in practice. */
float largest_stretch(Vec3 a, Vec3 b, Vec3 c) {
  Vec3 x(1.0f, 0.7f, 0.4f);
  float s = 0.0f;
  for (int i = 0; i < 24; i++) {
    const Vec3 mx = a * x.x + b * x.y + c * x.z;  // M x
    const Vec3 y(dot(a, mx), dot(b, mx), dot(c, mx));  // M^T M x
    const float len = length(y);
    if (!(len > 1e-20f) || !finite_bits(len)) break;
    s = len / std::max(length(x), 1e-20f);
    x = y / len;
  }
  return std::sqrt(std::max(s, 0.0f)) * 1.01f;
}

/* Task 0196: whether the CPU would evaluate one of this material's live procedural textures point by point anywhere
 * on the item (evaluate_surface's live_weight above 0: one of its texels larger than a pixel), judged at the item's
 * nearest point to the eye and, for UVs, their most stretched triangle; then the view draws on the CPU. `px1`: a
 * pixel's world size one metre away (or everywhere, orthographic: `ortho`). Conservative: where it says no, the CPU
 * reads the same image the card does. */
bool live_close_up(const DrawItem &it, const Material &m, float stretch, float near_d, float px1, bool ortho) {
  const Material::Resolved &tx = m.textures();
  if (m.wrap != (int)TexWrap::Repeat || m.filter == (int)TexFilter::Closest) return false;  // (the CPU's live_ok: the image always)
  const TexturePtr *images[5] = {&tx.base, &tx.metallic, &tx.roughness, &tx.normal, &tx.emission};
  const Vec3 sx = it.model.dir(Vec3(1, 0, 0)), sy = it.model.dir(Vec3(0, 1, 0)), sz = it.model.dir(Vec3(0, 0, 1));
  const float scale = std::max(largest_stretch(sx, sy, sz), 1e-6f);  // (sheared too)
  const float f = (ortho ? 1.0f : near_d) * px1;  // the smallest world footprint of a pixel on it
  const bool box = m.mapping == (int)MaterialMapping::Box, uv = m.mapping == (int)MaterialMapping::UV;
  for (int k = 0; k < 5; k++) {
    if (!tx.live[k]) continue;
    const TexturePtr &t = *images[k];
    if (!t) return true;  // (no image: always evaluated)
    const float texels = (float)std::max(t->width, t->height);
    float per_px;
    if (uv) {
      if (!(stretch > 0.0f)) continue;  // (no UV changes: the image)
      const float tile = std::min(std::fabs(m.tiling.x), std::fabs(m.tiling.y));
      per_px = f / (stretch * scale) * tile * texels / std::sqrt(2.0f);  // (the largest derivative component is at least this)
    }
    else {
      float size = 1.0f;
      if (!box && it.mesh->bounds.valid()) {
        const Vec3 ext = it.mesh->bounds.max - it.mesh->bounds.min;
        size = std::max(1e-6f, std::min({std::max(ext.x, 1e-6f), std::max(ext.y, 1e-6f), std::max(ext.z, 1e-6f)}));
      }
      const float tile = std::max({std::fabs(m.tiling.x), std::fabs(m.tiling.y), std::fabs(m.tiling.z)});
      per_px = f / scale * tile * texels / size;
    }
    if (!(per_px >= 1.0f)) return true;
  }
  return false;
}

/* Round 416 (ADR 0110): lilToon's settings for the card's LilSet (gpu_raster.cpp: 24 vec4), in the order the shader's
 * lil_* functions read them - the CPU's shading.cpp model, field for field. */
void raster_lil(gpu::RasterInstance &in, const Material &m) {
  /* (The back-face fields - backface_force_shadow, the rim's, backlight's and matcap's back-face masks - go up but
   * nothing reads them yet: the views' pixel loop turns a back side's normals to the eye and doesn't tell back faces
   * apart, on the CPU as on the card; the path tracer does.) */
  const LilToonSettings &l = m.lil;
  float *p = in.lil_p;
  auto put = [&](int v, float a, float b, float c, float d) { p[v * 4] = a, p[v * 4 + 1] = b, p[v * 4 + 2] = c, p[v * 4 + 3] = d; };
  auto f = [](float v, float fallback) { return finite_bits(v) ? v : fallback; };
  put(0, 1.0f, f(l.light_min, 0.05f), f(l.light_max, 1.0f), f(l.monochrome, 0.0f));
  put(1, f(l.as_unlit, 0.0f), f(l.shadow_env, 0.0f), l.shadow ? 1.0f : 0.0f, f(l.border, 0.5f));
  put(2, f(l.blur, 0.1f), f(l.strength, 1.0f), f(l.receive, 0.0f), f(l.main_strength, 0.0f));
  put(3, f(l.border_range, 0.08f), l.shadow_color.x, l.shadow_color.y, l.shadow_color.z);
  put(4, l.post_ao ? 1.0f : 0.0f, f(l.border2, 0.15f), f(l.blur2, 0.1f), f(l.receive2, 0.0f));
  put(5, f(l.shadow2_alpha, 0.0f), l.shadow2_color.x, l.shadow2_color.y, l.shadow2_color.z);
  put(6, l.border_color.x, l.border_color.y, l.border_color.z, f(l.backface_force_shadow, 0.0f));
  put(7, l.rim ? 1.0f : 0.0f, l.rim_color.x, l.rim_color.y, l.rim_color.z);
  put(8, f(l.rim_alpha, 1.0f), f(l.rim_main_strength, 1.0f), f(l.rim_fresnel, 3.5f), f(l.rim_border, 0.5f));
  put(9, f(l.rim_blur, 0.65f), f(l.rim_enable_lighting, 1.0f), f(l.rim_shadow_mask, 0.5f), f(l.rim_backface_mask, 1.0f));
  put(10, f(l.rim_dir_strength, 0.0f), f(l.rim_dir_range, 0.0f), f(l.rim_indir_range, 0.0f), f(l.rim_indir_border, 0.5f));
  put(11, f(l.rim_indir_blur, 0.1f), f(l.rim_indir_alpha, 1.0f), (float)l.rim_blend_mode, l.backlight ? 1.0f : 0.0f);
  put(12, l.rim_indir_color.x, l.rim_indir_color.y, l.rim_indir_color.z, f(l.backlight_alpha, 1.0f));
  put(13, l.backlight_color.x, l.backlight_color.y, l.backlight_color.z, f(l.backlight_main_strength, 0.0f));
  put(14, f(l.backlight_receive_shadow, 1.0f), f(l.backlight_backface_mask, 1.0f), f(l.backlight_border, 0.35f), f(l.backlight_blur, 0.05f));
  put(15, f(l.backlight_directivity, 5.0f), f(l.backlight_view_strength, 1.0f), l.matcap ? 1.0f : 0.0f, f(l.matcap_alpha, 1.0f));
  put(16, l.matcap_color.x, l.matcap_color.y, l.matcap_color.z, f(l.matcap_blend, 1.0f));
  put(17, f(l.matcap_enable_lighting, 1.0f), f(l.matcap_shadow_mask, 0.0f), f(l.matcap_backface_mask, 0.0f), f(l.matcap_main_strength, 0.0f));
  put(18, (float)l.matcap_blend_mode, l.emission ? 1.0f : 0.0f, f(l.emission_alpha, 1.0f), f(l.emission_blend, 1.0f));
  put(19, l.emission_color.x, l.emission_color.y, l.emission_color.z, f(l.emission_main_strength, 0.0f));
  put(20, (float)l.emission_blend_mode, l.reflection ? 1.0f : 0.0f, l.apply_specular ? 1.0f : 0.0f, l.apply_reflection ? 1.0f : 0.0f);
  put(21, l.specular_toon ? 1.0f : 0.0f, f(l.smoothness, 1.0f), f(l.metallic, 0.0f), f(l.reflectance, 0.04f));
  put(22, f(l.specular_border, 0.5f), f(l.specular_blur, 0.0f), 0.0f, f(l.gamma, 1.0f));
  put(23, f(l.hsv.x, 0.0f), f(l.hsv.y, 1.0f), f(l.hsv.z, 1.0f), l.hsvg_neutral() ? 0.0f : 1.0f);
  in.lil = true;
}

/* A toon material's settings (ADR 0020), as the lighting pass's shade_toon / toon_rim read them (task 0102). */
void raster_toon(gpu::RasterInstance &in, const Material &m) {
  /* (A NaN setting: clampf's result on the CPU, where GLSL's clamp of a NaN is undefined.) */
  auto clean = [](float v, float lo, float hi) { return clampf(v, lo, hi); };
  in.toon_bands = m.toon_bands;
  in.toon_softness = clean(m.toon_softness, 0.0f, 0.5f);
  in.toon_threshold = clean(m.toon_threshold, 0.0f, 0.95f);
  in.toon_specular_size = m.toon_specular_size;
  in.toon_specular_smooth = m.toon_specular_smooth;
  set3(in.toon_shadow, m.toon_shadow);
  set3(in.toon_rim, m.toon_rim);
  in.toon_rim_width = m.toon_rim_width;
  in.toon_rim_strength = m.toon_rim_strength;
  in.toon_flat_ambient = m.toon_flat_ambient;
  set3(in.toon_specular_color, m.toon_specular_color);
  in.toon_wrap = clean(m.toon_wrap, 0.0f, 1.0f);
  in.toon_rim_side = m.toon_rim_side;
  in.toon_key_light_only = m.toon_key_light_only;
  if (!m.liltoon()) return;
  raster_lil(in, m);  // (round 416: lilToon's own model on the card; the derived fields below stay for a card whose lilToon table is off)
  /* Round 402 (ADR 0100): a lilToon material in the GPU views through derived toon fields - the 1st shadow's border and
   * blur as the threshold and softness (lilToon's are in N.L x 0.5 + 0.5), its colour as the shadow colour, lilToon's rim
   * (its fresnel's border as a width), one flat ambient; the exact model is the CPU views' and F12's. */
  const LilToonSettings &l = m.lil;
  in.toon_bands = 1;
  in.toon_threshold = clean(l.border * 2.0f - 1.0f, 0.0f, 0.95f);
  in.toon_softness = clean(l.blur, 0.0f, 0.5f);
  set3(in.toon_shadow, l.shadow ? lerp(Vec3(1.0f), l.shadow_color, clean(l.strength, 0.0f, 1.0f)) : Vec3(1.0f));
  in.toon_specular_size = 0.0f;
  in.toon_rim_width = l.rim ? clean(1.0f - std::pow(clean(l.rim_border, 0.0f, 1.0f), 1.0f / std::max(0.01f, l.rim_fresnel)), 0.0f, 1.0f) : 0.0f;
  set3(in.toon_rim, l.rim_color);
  in.toon_rim_strength = clean(l.rim_alpha, 0.0f, 10.0f);
  in.toon_rim_side = 0;
  in.toon_flat_ambient = true;
  in.toon_wrap = 0.0f;
  in.toon_key_light_only = false;
}

/* Task 0195: an instance as Solid shading draws it (the CPU raster's Gouraud mode): the object's one colour and
 * highlight strength, unlit or not, lit per vertex; a cutout keeps its material, shaded per pixel as the see-through
 * pass does. */
void solid_instance(gpu::RasterInstance &in, const DrawItem &it) {
  in.metal_spec[1] = it.specular;
  in.flags &= ~(uint32_t)(gpu::RasterInstance::Toon | gpu::RasterInstance::ToonMaps);
  if (in.metal_spec[2] >= 0.0f || in.surface) return;
  set3(in.albedo_rough, it.albedo);
  in.textured = false;
  in.flags &= ~(uint32_t)gpu::RasterInstance::Unlit;
  if (it.unlit) in.flags |= gpu::RasterInstance::Unlit;
}

/* Task 0537: an item's material colours (DrawItem::material_colors) for the card, one RGBA a render vertex. */
uint32_t material_vertex_colors(const DrawItem &it, std::vector<float> &out) {
  const uint32_t first = (uint32_t)(out.size() / 4) + 1;
  const std::vector<Vec4> &c = *it.material_colors;
  const size_t n = it.mesh->positions.size();
  out.reserve(out.size() + n * 4);
  auto ch = [](float x) { return finite_bits(x) ? std::max(0.0f, std::min(x, 1.0f)) : 1.0f; };  // (GLSL's clamp of a NaN is undefined)
  for (size_t v = 0; v < n; v++) {
    const Vec4 x = v < c.size() ? c[v] : Vec4(1, 1, 1, 1);
    out.insert(out.end(), {ch(x.x), ch(x.y), ch(x.z), ch(x.w)});
  }
  return first;
}

/* IEEE half from a float in 0..1 (a vertex colour channel, already clamped): rounded to nearest. */
static uint16_t half_of(float f) {
  if (!(f > 0.0f)) return 0;
  if (f >= 1.0f) return 0x3C00;
  uint32_t b;
  std::memcpy(&b, &f, 4);
  const int e = (int)((b >> 23) & 0xFF) - 127 + 15;
  if (e < -10) return 0;  // (under the smallest subnormal half)
  if (e <= 0) return (uint16_t)(((b & 0x7FFFFF) | 0x800000) >> (14 - e));  // (subnormal: the mantissa with its leading one, shifted down)
  const uint32_t m = (b & 0x7FFFFF) + 0x1000;  // (round to nearest at bit 13)
  return (uint16_t)((e << 10) + (m >> 13));
}

/* Weight Paint's colours for the card: one a vertex, the object's colour past the end (as shade_vertex reads them). */
uint32_t solid_vertex_colors(const DrawItem &it, std::vector<float> &out) {
  const uint32_t first = (uint32_t)(out.size() / 4) + 1;
  const std::vector<Vec3> &c = *it.vertex_colors;
  for (size_t v = 0; v < it.mesh->positions.size(); v++) {
    const Vec3 x = v < c.size() ? c[v] : it.albedo;
    out.insert(out.end(), {x.x, x.y, x.z, 1.0f});
  }
  return first;
}

/* Task 0195: one see-through triangle as Renderer3D::draw_see_through keeps it - clipped against the near plane, its
 * pieces culled by their winding on screen unless two-sided - with the first kept piece's mean depth, its sort key.
 * False: none kept. (The card draws the whole triangle: its own clipper cuts it the same.) */
bool see_through_key(const Vec4 (&v)[3], bool cull, float facing, float &key) {
  Vec4 pv[4];
  int np = 0;
  for (int k = 0; k < 3; k++) {
    const int k2 = (k + 1) % 3;
    const bool in0 = v[k].z >= 0, in1 = v[k2].z >= 0;
    if (in0) pv[np++] = v[k];
    if (in0 != in1) pv[np++] = lerp(v[k], v[k2], v[k].z / (v[k].z - v[k2].z));
  }
  float sx[4], sy[4], sz[4];
  for (int k = 0; k < np; k++) {
    const float iw = 1.0f / pv[k].w;
    sx[k] = pv[k].x * iw, sy[k] = -pv[k].y * iw, sz[k] = pv[k].z * iw;  // (y down, as the CPU's screen; the scale cancels in the sign)
  }
  for (int k = 1; k + 1 < np; k++) {
    const float area = (sx[k] - sx[0]) * (sy[k + 1] - sy[0]) - (sx[k + 1] - sx[0]) * (sy[k] - sy[0]);
    if (area == 0.0f || (area * facing < 0.0f && cull)) continue;
    key = (sz[0] + sz[k] + sz[k + 1]) / 3.0f;
    return true;
  }
  return false;
}

/* An object (one material's part of it) as the GPU draws it: a plain material sampled once (the same everywhere but
 * for the normal), else evaluated per pixel; the flags as the CPU decides them. */
gpu::RasterInstance raster_instance(const DrawItem &it, int mesh, const Material &m, const std::function<int(const TexturePtr &)> &tex, const LightingEnv &env) {
  gpu::RasterInstance in = gpu::RasterInstance();  // (value-initialised: the padding zero, so verify mode can compare two arrays byte for byte)
  std::memcpy(in.model, it.model.m, 64);
  const SurfaceSample s = evaluate_material(m, m.textures(), SurfacePoint{});
  set3(in.albedo_rough, s.albedo);
  in.albedo_rough[3] = s.roughness;
  in.metal_spec[0] = s.metallic;
  in.metal_spec[1] = s.specular;
  in.metal_spec[2] = m.surface == (int)MaterialSurface::Cutout ? m.alpha_clip : -1.0f;  // (task 0163: the card punches the holes)
  in.metal_spec[3] = m.alpha;
  in.exposure_occlusion = m.exposure_occlusion;  // (round 429: every material, textured or not - review 429)
  /* (Task 0195: see-through - Transparent, else Glass, as draw_see_through takes any other value.) */
  if (!m.opaque() && m.surface != (int)MaterialSurface::Cutout) in.surface = m.surface == (int)MaterialSurface::Transparent || m.volume() ? 2 : 3, in.ior = m.ior;
  set3(in.emission, s.emission);
  if (!material_uniform(m, m.textures())) raster_textured(in, m, *it.mesh, tex);
  if (m.shading_model == 0 && m.principled_extras()) approximate_extras(in, m, s.metallic);  // (round 414, ADR 0108)
  bool toon_maps = false;
  if (m.shading_model == 1) {
    raster_toon(in, m);
    toon_maps = !in.surface && raster_toon_maps(in, m, tex);  // (round 414: a see-through toon surface's maps aren't in the toon planes - neither uploaded nor flagged)
    const TexturePtr &ramp = m.textures().toon_ramp;
    in.toon_ramp = ramp ? tex(ramp) : -1;  // (the ramp needs no UVs: the lighting pass reads it by how lit)
  }
  in.flags = 0;
  if (s.unlit) in.flags |= gpu::RasterInstance::Unlit;
  if (it.receive_shadows) in.flags |= gpu::RasterInstance::ReceiveShadows;
  if (casts_shadows(it)) in.flags |= gpu::RasterInstance::CastShadows;
  if (it.double_sided) in.flags |= gpu::RasterInstance::DoubleSided;  // (per object, as the CPU culls: its first material's)
  if (mirrored(it.model)) in.flags |= gpu::RasterInstance::Mirrored;
  if (it.always_cull) in.flags |= gpu::RasterInstance::AlwaysCull;
  if (m.shading_model == 1) in.flags |= gpu::RasterInstance::Toon;
  if (toon_maps) in.flags |= gpu::RasterInstance::ToonMaps;  // (task 0196)
  if (m.volume()) approximate_volume(in, m, *it.mesh, it.model, env);  // (round 414, ADR 0108)
  in.mesh = (uint32_t)mesh;
  in.id = it.id;
  return in;
}

gpu::RasterVertex raster_vertex(const RenderMesh &rm, size_t i) {
  const Vec3 p = rm.positions[i], n = i < rm.normals.size() ? rm.normals[i] : Vec3(0, 1, 0);
  gpu::RasterVertex v{{p.x, p.y, p.z}, {n.x, n.y, n.z}};
  if (i < rm.uvs.size()) v.uv[0] = rm.uvs[i].x, v.uv[1] = rm.uvs[i].y;
  if (i < rm.tangents.size()) v.t[0] = rm.tangents[i].x, v.t[1] = rm.tangents[i].y, v.t[2] = rm.tangents[i].z, v.t[3] = rm.tangents[i].w;
  return v;
}

std::vector<gpu::RasterVertex> raster_vertices(const RenderMesh &rm) {
  std::vector<gpu::RasterVertex> v(rm.positions.size());
  for (size_t i = 0; i < v.size(); i++) v[i] = raster_vertex(rm, i);
  return v;
}

/* Task 0195: the see-through triangles back to front (a stable sort: ties keep the items' and triangles' order, as
 * the CPU's), three corners each - the mesh's vertices, the instance, the face highlight. */
template <class SeeTri>
void see_through_to_frame(std::vector<SeeTri> &see, std::vector<gpu::SeeCorner> &out) {
  std::stable_sort(see.begin(), see.end(), [](const SeeTri &a, const SeeTri &b) { return a.key > b.key; });
  out.resize(see.size() * 3);
  auto fill = [&](int64_t a, int64_t b) {  // (round 415: the corners filled on every thread after the sort)
    for (int64_t i = a; i < b; i++) {
      const DrawItem &it = *see[(size_t)i].it;
      const RenderMesh &rm = *it.mesh;
      const uint32_t prim = see[(size_t)i].prim;
      const bool hl = it.face_highlight && prim < rm.tri_face.size() && rm.tri_face[prim] < it.face_highlight->size() && (*it.face_highlight)[rm.tri_face[prim]];
      /* (Task 0537: this triangle's material reads the vertex colours.) */
      bool vc_slot = false;
      if (it.material_colors && it.material_colors->size() == rm.positions.size() && it.materials && !it.materials->empty()) {
        const int slot = prim < rm.tri_material.size() ? rm.tri_material[prim] : 0;
        const MaterialPtr &mp = (*it.materials)[(size_t)std::min(slot, (int)it.materials->size() - 1)];
        vc_slot = mp && mp->vertex_color;
      }
      for (int q = 0; q < 3; q++) {
        const gpu::RasterVertex rv = raster_vertex(rm, rm.indices[(size_t)prim * 3 + q]);
        gpu::SeeCorner &c = out[(size_t)i * 3 + q];
        std::memcpy(c.p, rv.p, 12);
        std::memcpy(c.n, rv.n, 12);
        std::memcpy(c.uv, rv.uv, 8);
        std::memcpy(c.t, rv.t, 16);
        c.inst = see[(size_t)i].inst;
        c.highlight = hl ? 1.0f : 0.0f;
        /* Task 0537: the corner's vertex colour as four halves (white where its material doesn't read one). */
        Vec4 vc(1, 1, 1, 1);
        const uint32_t ri = rm.indices[(size_t)prim * 3 + q];
        if (vc_slot && ri < it.material_colors->size()) vc = (*it.material_colors)[ri];
        auto h = [](float x) { return half_of(std::max(0.0f, std::min(finite_bits(x) ? x : 1.0f, 1.0f))); };
        const uint32_t lo = (uint32_t)h(vc.x) | ((uint32_t)h(vc.y) << 16), hi = (uint32_t)h(vc.z) | ((uint32_t)h(vc.w) << 16);
        std::memcpy(&c.pad[0], &lo, 4);
        std::memcpy(&c.pad[1], &hi, 4);
      }
    }
  };
  if (see.size() > 4096) JobSystem::global().parallel_for((int64_t)see.size(), 2048, fill);
  else fill(0, (int64_t)see.size());
}

/* The frame's world, background and view transform, as render_deferred and light_finish take them. Without a world
 * (the editor's own lighting) the CPU lights with a Gradient of the LightingEnv's own sky, equator and ground at
 * strength 1 (Renderer3D::flush's fallback_env), so the GPU does too. */
void raster_world(gpu::RasterFrame &fr, const LightingEnv &env, const Camera *cam, bool scene_lights) {
  const Environment *e = env.environment;
  fr.env_mode = e && e->mode == Environment::Color ? 1 : 0;
  fr.env_strength = e ? e->strength : 1.0f;
  set3(fr.sky, e ? e->sky : env.sky);
  set3(fr.equator, e ? e->equator : env.equator);
  set3(fr.ground, e ? e->ground : env.ground);
  if (e) set3(fr.env_color, e->color);
  if (e) {  // (task 0248: the stylized sky and the fog)
    set3(fr.sky_disc, e->sun_dir), fr.sky_disc[3] = e->disc_cos;
    set3(fr.sky_disc_color, e->disc_color), fr.sky_disc_color[3] = e->disc_soft;
    set3(fr.sky_band, e->band_color), fr.sky_band[3] = e->band_width;
    fr.fog[0] = e->fog_start, fr.fog[1] = e->fog_end, fr.fog[2] = e->fog ? 1.0f : 0.0f, fr.fog[3] = (float)e->fog_mode;
    set3(fr.fog_color, e->fog_color), set3(fr.fog_far, e->fog_far);
    fr.fog_color[3] = e->fog_density;  // (round 401)
  }
  else fr.sky_disc[3] = 2.0f, fr.sky_band[3] = 0.0f, fr.fog[2] = 0.0f;
  fr.view_transform = gpu_view_transform_code(env.view_transform);  // (review 405: AcesFull is 4 there, 3 is a table)
  fr.exposure = env.exposure;
  if (cam && cam->clear_flags == 1) {
    fr.background = 0;
    fr.clear = to_display_pixel(cam->background, ViewTransform::Standard, 0.0f);
    return;
  }
  if (!scene_lights) {  // the editor's own sky (render_deferred's clear_sky)
    fr.background = 1;
    set3(fr.bg_sky, {0.33f, 0.47f, 0.68f});
    set3(fr.bg_horizon, {0.70f, 0.74f, 0.79f});
    set3(fr.bg_ground, {0.27f, 0.26f, 0.25f});
    return;
  }
  fr.background = 2;
}

/* Task 0102: a Sky or HDRI world - its map on the card (as a texture, ADR 0038), its rotation and irradiance. */
void raster_world_map(gpu::RasterFrame &fr, const LightingEnv &env, const std::function<int(const TexturePtr &)> &tex) {
  const Environment *e = env.environment;
  if (!e || (e->mode != Environment::Sky && e->mode != Environment::Hdri)) return;
  fr.env_mode = 2;
  fr.env_rotation = e->rotation;
  fr.env_map = e->map ? tex(e->map) : -1;  // (no map yet: the gradient, as Environment::radiance)
  fr.sh_valid = e->sh_valid;
  for (int k = 0; k < 9; k++) set3(fr.sh[k], e->sh[k]);
}

/* An OpenColorIO view: its table goes to the GPU (once per view), which applies it as the CPU does. False when the
 * view has no table (OpenColorIO isn't there). The table is read as packed floats: Vec3 is three floats, nothing else. */
bool raster_view_lut(gpu::Raster &g, gpu::RasterFrame &fr, ViewTransform vt, std::string &err) {
  if ((int)vt < (int)ViewTransform::OcioView) return true;
  const int view = (int)vt - (int)ViewTransform::OcioView;
  const std::vector<Vec3> *lut = nullptr;
  int size = 0;
  float lo = 0, hi = 1;
  if (!colormanagement::view_lut(view, lut, size, lo, hi) || lut->empty()) {
    err = "an OpenColorIO view without its table";
    return false;
  }
  static_assert(sizeof(Vec3) == 3 * sizeof(float), "the LUT is read as packed floats");
  fr.view_transform = 3;
  return g.set_view_lut((uint64_t)view, &(*lut)[0].x, size, lo, hi, &err);
}

/* What the meshes on the card may take before the least recently drawn leave: a quarter of the card, at most 1 GB. */
uint64_t gpu_mesh_budget(const gpu::DeviceInfo &d) { return std::min<uint64_t>(1ull << 30, (d.memory_mb ? d.memory_mb : 2048) << 18); }

/* Round 458: everything raster_instance, raster_axis, solid_instance and gpu_view_draw's gather read besides the card's
 * own ids (those are asked again by Editor::instance_keep_valid): each item's fields (placement, flags, colours, the
 * pointers to its mesh, materials, lightmaps and highlight), the mesh's serial and whether it has tangents / UVs, each
 * material's version (an axis material's parts too) and the textures' generation, the shade mode, and the lighting
 * the baked path would read (whether the probes or Light Volumes could light an object). 50,000 cubes are about a
 * megabyte of words: the words of an item are summed with a multiplier each (they pipeline) and one step chains the
 * items, so the order matters. Not adversarial: a hash for noticing change, verified by the render cache's verify mode. */
/* (Round 471: the key's parts on their own - the rows of InstanceRows hash an item at a time.) */
uint64_t materials_sum(const std::vector<MaterialPtr> *mv) {
  constexpr uint64_t kPrime = 0x100000001B3ull;
  if (!mv) return 0;
  uint64_t s = mv->size();
  for (const MaterialPtr &mp : *mv) {
    s = (s ^ (uint64_t)(uintptr_t)mp.get()) * kPrime;
    s = (s ^ (mp ? mp->version : 0)) * kPrime;
    if (!mp || mp->axis_mode == 0) continue;
    for (const MaterialPtr &part : mp->textures().axis) {  // (an axis material's parts as resolved)
      s = (s ^ (uint64_t)(uintptr_t)part.get()) * kPrime;
      s = (s ^ (part ? part->version : 0)) * kPrime;
    }
  }
  return s;
}

/* One item's words, summed with a multiplier each. Round 471: a lightmap page's serial with its address (a page is
 * published whole under a new serial; a kept row holds the old page's card id). */
uint64_t instance_item_sum(const DrawItem &it, uint64_t materials) {
  constexpr uint64_t kGolden = 0x9E3779B97F4A7C15ull;
  auto page = [](const Lightmap *lm) { return (uint64_t)(uintptr_t)lm ^ (lm ? lm->serial * kGolden : 0); };
  uint64_t w[25];
  std::memcpy(w, it.model.m, 64);
  const RenderMesh *rm = it.mesh;
  w[8] = (uint64_t)(uintptr_t)rm;
  w[9] = rm ? rm->serial ^ (uint64_t)(rm->tangents.empty() ? 0 : 1) << 60 ^ (uint64_t)(rm->uvs.empty() ? 0 : 1) << 61 : 0;
  w[10] = (uint64_t)it.id | (uint64_t)it.unlit << 32 | (uint64_t)it.double_sided << 33 | (uint64_t)it.receive_shadows << 34 |
          (uint64_t)it.cast_shadows << 35 | (uint64_t)it.use_probes << 36 | (uint64_t)it.always_cull << 37 | (uint64_t)it.realtime_lm << 38;
  float f[4] = {it.albedo.x, it.albedo.y, it.albedo.z, it.specular};
  std::memcpy(&w[11], f, 16);
  w[13] = (uint64_t)(uintptr_t)it.materials;
  w[14] = materials;
  w[15] = (uint64_t)(uintptr_t)it.face_highlight;
  w[16] = page(it.lightmap);
  w[17] = (uint64_t)(uintptr_t)it.lightmap_uv ^ (it.lightmap_uv ? (uint64_t)it.lightmap_uv->size() << 48 : 0);
  w[18] = page(it.lightmap_dir);
  w[19] = page(it.shadowmask);
  w[20] = page(it.rt_bounce);
  w[21] = page(it.rt_sky);
  w[22] = (uint64_t)(uintptr_t)it.rt_uv ^ (it.rt_uv ? (uint64_t)it.rt_uv->size() << 48 : 0);
  w[23] = (uint64_t)(uintptr_t)it.vertex_colors;
  w[24] = it.skin_stamp;  // (round 519: a card-skinned mesh's serial stays while it is posed - the pose is its palette)
  uint64_t s = 0;
  for (uint64_t k = 0; k < 25; k++) s += (w[k] ^ (0x5BD1E995ull * (k + 1))) * (kGolden * (2 * k + 1));
  return s;
}

/* What every item's instance reads besides its own words: the shade mode, whether probes or Light Volumes could light
 * an object, the textures' generation and the default material. */
uint64_t instances_global_key(const LightingEnv &env, const RasterOptions &opt) {
  constexpr uint64_t kPrime = 0x100000001B3ull;
  const bool probes = (env.probes && env.probes->data && !env.probes->data->empty()) || env.light_volumes;
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint64_t s : {(uint64_t)opt.shade | (uint64_t)probes << 8, (uint64_t)material_textures_generation(), (uint64_t)default_material()->version}) {
    h = (h ^ s) * kPrime;
    h ^= h >> 29;
  }
  return h;
}

constexpr uint64_t kInstanceRowRefreshPeriod = 64;

bool instance_row_refresh_due(uint64_t phase, uint64_t last, uint64_t elapsed) {
  // Offset zero is the first call after the last valid gather. Unsigned subtraction handles counter wrap.
  return ((phase - last - 1) & (kInstanceRowRefreshPeriod - 1)) < elapsed;
}

uint64_t instances_key(const std::vector<DrawItem> &items, const LightingEnv &env, const RasterOptions &opt) {
  constexpr uint64_t kPrime = 0x100000001B3ull;
  uint64_t h = 0xcbf29ce484222325ull;
  auto chain = [&](uint64_t s) {
    h = (h ^ s) * kPrime;
    h ^= h >> 29;
  };
  chain(instances_global_key(env, opt));
  chain((uint64_t)items.size());
  const std::vector<MaterialPtr> *last_materials = nullptr;
  uint64_t last_sum = 0;
  for (const DrawItem &it : items) {
    if (it.materials != last_materials || !last_materials) {  // (items of one renderer share a list: its content once)
      last_materials = it.materials;
      last_sum = materials_sum(it.materials);
    }
    chain(instance_item_sum(it, last_sum));
  }
  return h;
}

/* Round 471: a row's notes (several, joined as add_note joins them) into the view's. */
size_t add_notes(std::string &all, const std::string &notes) {  // (how many were new to `all`)
  size_t a = 0, added = 0;
  while (a < notes.size()) {
    size_t b = notes.find("; ", a);
    if (b == std::string::npos) b = notes.size();
    const size_t before = all.size();
    add_note(all, notes.substr(a, b - a));
    added += all.size() != before;
    a = b + 2;
  }
  return added;
}

}  // namespace

void Editor::set_viewport_device(int d) {
  d = std::max(0, std::min(2, d));
  if (d != viewport_device_) scene_cache_.key = game_cache_.key = 0;  // (task 0199: pictures drawn by the other device drawn again)
  viewport_device_ = d;
  card_retry();  // (task 0193)
  // A pending open still counts as this selection's attempt. Retry only after consuming its error.
  gpu_view_tried_ = gpu_view_opening_.valid();
  gpu_view_error_.clear();
  gpu_view_reason_.clear();
  for (std::string &r : gpu_slot_reason_) r.clear();
  for (std::string &a : gpu_slot_approx_) a.clear();
  for (bool &f : gpu_slot_filters_cpu_) f = false;
}

bool Editor::gpu_view_wanted() const {
  if (viewport_device_ == 1) return false;
  if (viewport_device_ == 2) return true;
  const char *e = std::getenv("BLENDITY_VIEWPORT_DEVICE");
  return !(e && to_lower(e) == "cpu");
}

/* The GPU view, on the first Vulkan GPU. The editor opens it on a worker (the device, its pipelines and shaders take
 * a while the first time) and draws on the CPU meanwhile; headless runs open it at once. Null when there is none yet,
 * none at all, or it failed. */
gpu::Raster *Editor::gpu_view() {
  if (gpu_view_) return gpu_view_.get();
  auto finish = [this](GpuViewOpen result) {
    gpu_view_ = std::move(result.raster);
    gpu_view_error_ = std::move(result.error);
    gpu_view_open_ms_ = result.ms;
    if (gpu_view_) Log::info("The views draw on the GPU (%s), opened in %.0f ms", gpu_view_->info().name.c_str(), gpu_view_open_ms_);
    else {
      if (!headless_ && gpu_view_error_ != "no Vulkan GPU")
        Log::warn("The views can't draw on the GPU (%s): drawing on the CPU", gpu_view_error_.c_str());
      notice_cpu_fallback();
    }
    return gpu_view_.get();
  };
  if (gpu_view_opening_.valid()) {
    if (gpu_view_opening_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
    return finish(gpu_view_opening_.get());
  }
  if (gpu_view_tried_) return nullptr;
  gpu_view_tried_ = true;
  auto open = [] {
    GpuViewOpen result;
    const auto &cards = gpu::devices();
    if (cards.empty()) {
      result.error = "no Vulkan GPU";
      return result;
    }
    ScopedTimer t;
    result.raster = gpu::Raster::create(cards.front().index, &result.error);
    result.ms = t.ms();
    if (!result.raster && result.error.empty()) result.error = "the GPU couldn't be opened";
    return result;
  };
  if (headless_ || !gpu::compiled_in()) return finish(open());
  gpu_view_opening_ = std::async(std::launch::async, open);
  return nullptr;
}

/* Task 0199: the first time Auto finds no card for the views (none, or it couldn't open), said once - every later
 * start keeps quiet, as the CPU is then simply how this machine draws (Preferences says why). */
bool Editor::notice_cpu_fallback() {
  if (viewport_device_ != 0 || cpu_fallback_noticed_ || (headless_ && !notice_in_tests_) || windowed_check_) return false;
  Log::warn("The views draw on the CPU: %s. That works everywhere, more slowly; Preferences > Viewport Device says why.", gpu_view_error_.c_str());
  cpu_fallback_noticed_ = true;
  save_prefs();
  return true;
}

/* Task 0199: a window's drawing and showing, for Preferences: its views on the card or the CPU, and whether the card
 * or the system shows the window (with why, when the card can't). */
std::string Editor::window_device_status(bool card_present, int card_win, const std::string &card_reason) const {
  const bool on_gpu = gpu_view_wanted() && gpu_view_;  // (the card stays open after choosing CPU: it isn't drawing them)
  std::string s = on_gpu ? "views on the GPU (" + gpu_view_->info().name + ")" : "views on the CPU";
  if (card_win >= 0 && (card_present || card_reason.empty())) return s + ", shown by the card";
  return s + ", shown by the system" + (card_reason.empty() ? std::string() : ": " + card_reason);
}

std::string Editor::gpu_view_status() const {
  if (!gpu_view_wanted()) return "CPU (Viewport Device)";
  if (!gpu_view_) return gpu_view_opening_.valid() ? "CPU while the GPU opens" : gpu_view_tried_ ? "CPU: " + gpu_view_error_ : "GPU (not opened yet)";
  std::string s = "GPU: " + gpu_view_->info().name;
  std::string why;
  for (const std::string &r : gpu_slot_reason_)
    if (!r.empty() && why.find(r) == std::string::npos) why += (why.empty() ? "" : "; ") + r;
  if (!why.empty()) s += " (a view on the CPU: " + why + ")";
  const std::string approx = gpu_view_approximations();
  if (!approx.empty()) s += " (approximated: " + approx + ")";
  for (bool f : gpu_slot_filters_cpu_)
    if (f) {  // (round 416: a stack the card doesn't run whole)
      s += " (the camera's filters on the CPU: a pass the card doesn't run, a retro stage, an internal size, depth of field or an exposed grading before a bloom)";
      break;
    }
  return s;
}

std::string Editor::gpu_view_approximations() const {
  std::string all;
  for (const std::string &a : gpu_slot_approx_)
    for (size_t at = 0; at < a.size();) {  // (each view's notes, once each)
      const size_t end = a.find("; ", at);
      add_note(all, a.substr(at, end == std::string::npos ? std::string::npos : end - at));
      at = end == std::string::npos ? a.size() : end + 2;
    }
  return all;
}

const char *Editor::gpu_view_unsupported(const RenderTarget &rt, const LightingEnv &env, const std::vector<DrawItem> &items,
                                         const FilterStack *filters) const {
  /* (Since task 0197 a camera filter's passes run over the card's picture, read back; its rasterizer stage - snapped
   * vertices, affine UVs, texture rules, a screen door - changes how the triangles are drawn, which the card doesn't.) */
  if (filters && (filters->vertex_snap > 0.0f || filters->affine_uv || filters->tex.active() || filters->screen_door))
    return "a camera filter's rasterizer stage (snapped vertices, affine UVs, texture rules or a screen door)";
  if (rt.want_hdr && !(gpu_view_ && gpu_view_->can_draw_hdr())) return "a picture kept in linear light";
  /* (Lightmaps, realtime lightmaps and probes draw on the card since task 0197; realtime GI's per-pixel gather - the
   * receivers the CPU traces from its own picture - for objects without realtime lightmaps doesn't.) */
  if (env.gi)
    for (const DrawItem &it : items)
      if (it.mesh && !(it.rt_bounce && it.rt_sky && it.rt_uv)) return "realtime GI's per-pixel light (Receive GI: Lightmaps draws on the card)";
  const bool highlight = gpu_view_ && gpu_view_->can_highlight_faces();
  /* Round 506 (keep 6): the answer for the items is kept while they are the kept list under the same generation, the same
   * materials' textures and the same highlight ability - the render asks twice a frame (may_draw, draw), and nothing in it moves
   * with the camera. Verify mode walks again and compares. */
  view_keeps::PerEditor &kp = keeps_;
  const uint64_t gen = view_perf::on(view_perf::Unsupported) ? view_keeps::gen_of(kp, &items) : 0;
  const uint64_t tex_gen = gen != 0 ? (uint64_t)material_textures_generation() : 0;
  view_keeps::UnsupportedKeep &uk = kp.unsupported[kp.cur_slot];
  const bool held = gen != 0 && uk.valid && (view_perf::stale(view_perf::Unsupported) || (uk.gen == gen && uk.tex_gen == tex_gen && uk.highlight == highlight));
  if (held && !cache_verify_) {
    view_perf::hit(view_perf::Unsupported);
    return uk.why;
  }
  view_perf::miss(view_perf::Unsupported);
  view_perf::counters.unsupported_walks++;
  view_perf::Timed walk_time(view_perf::counters.unsupported_ms);
  const char *answer = nullptr;
  for (const DrawItem &it : items) {
    if (it.face_highlight && !highlight) {
      answer = "Edit Mode's face highlight (the card has no geometry shaders)";
      break;
    }
    if ((answer = item_unsupported(it, env))) break;
  }
  if (held && answer != uk.why) Editor::note_render_cache_mismatch();  // (verify mode: the kept answer was stale)
  if (gen != 0) uk = {gen, tex_gen, highlight, true, answer};
  return answer;
}

/* Before the shadow map: whether the GPU will draw this view as far as is known then (GI and probes are decided
 * after; gpu_view_draw checks again). The reason is kept per view for Preferences. */
bool Editor::gpu_view_may_draw(const RenderTarget &rt, const LightingEnv &env, const std::vector<DrawItem> &items, const FilterStack *filters) {
  if (gpu_view_off_ || !gpu_view_wanted() || rt.width <= 0 || rt.height <= 0 || !rt.color || !gpu_view()) return false;
  const int slot = gpu_slot(rt);
  const char *why = gpu_view_unsupported(rt, env, items, filters);
  gpu_slot_reason_[slot] = why ? why : "";
  if (why) gpu_slot_approx_[slot].clear();
  if (!why) return true;
  gpu_view_reason_ = why;
  prof_.gpu_fallbacks++;
  return false;
}

/* A mesh on the card: kept while its serial stays; a new one of the same size (an Edit Mode drag moves it in place,
 * splitting quads again) updates it, another size replaces it. */
int Editor::gpu_mesh(const RenderMesh &rm, std::string &err, uint64_t owner) {
  GpuMesh &e = gpu_meshes_[&rm];
  e.used = gpu_calls_;
  mesh_deferred_now_ = false;
  /* Round 337: a mesh first drawn without a normal map went up with zero tangents; its tangents are added to the same
   * render mesh (the serial kept) when a normal map comes, so they are part of the key - the card's zero tangents
   * normalized to NaN and drew the object black (a texture's Physical Size moved a cube from the CPU to the card). */
  const bool tangents = !rm.tangents.empty();
  if (e.id >= 0 && rm.serial != 0 && e.serial == rm.serial && e.tangents == tangents) return e.id;
  BL_ZONE("gpu mesh");
  ProfileScope upload_scope{prof_.ms_mesh_uploads, {}};  // (round 468: what a kept mesh doesn't cost - the partial update, or the whole send)
  if (e.tangents == tangents && gpu_mesh_moved(e, rm, err)) return e.id;
  err.clear();  // (a refused partial update falls back to the whole mesh)
  /* Round 458: while the views stream, a frame sends at most mesh_budget_ bytes of meshes new to the card (as gpu_texture's
   * budget); the rest wait, their items left out of this frame, and the view asks for another. A mesh the card has
   * already is only ever updated (never held back: it would draw stale), and the selected or edited object's is never
   * deferred. Judged by the mesh's own size first: only a frame's first mesh may take it past the budget, so a single
   * huge mesh still goes up (alone) and can't wait forever. */
  const size_t estimate = rm.positions.size() * sizeof(gpu::RasterVertex) + rm.indices.size() * 4;
  const bool over = e.id < 0 && texture_streaming() && mesh_bytes_frame_ > 0 && (mesh_bytes_frame_ + estimate > mesh_budget_ || mesh_ms_frame_ > mesh_budget_ms_);
  /* Round 469: nor an object the card has drawn before. A posed mesh that is built whole is a render mesh new to the
   * card on every frame; over the frame's budget it was left out of that frame, and of the next, for as long as the
   * pose moved (the owner's avatar in Play in the owner's world: one mesh never drawn, the queue never empty). The
   * budget spreads the first sight of a scene; what is already shown is replaced at once, as an update is. */
  if (over && owner != 0 && !is_selected(owner) && !(edit_mode_ && owner == edit_obj_) && !mesh_owner_shown_.count(owner)) {
    if (e.queued_at != hash_frame_) mesh_queue_++, prof_.mesh_deferred++;
    e.queued_at = hash_frame_;
    if (mesh_drain_t0_ < 0) mesh_drain_t0_ = clock_now();
    mesh_waiting_ = true;
    mesh_deferred_now_ = true;
    return -1;
  }
  ScopedTimer add_timer;  // (the vertices and indices built count too)
  const std::vector<gpu::RasterVertex> v = raster_vertices(rm);
  const std::vector<uint32_t> indices = card_indices(rm, e.parts);
  const uint64_t sent = (uint64_t)v.size() * sizeof(gpu::RasterVertex) + (uint64_t)rm.indices.size() * 4;
  prof_.gpu_upload_bytes += sent;
  mesh_bytes_frame_ += (size_t)sent;
  mesh_bytes_frame_max_ = std::max(mesh_bytes_frame_max_, mesh_bytes_frame_);
  if (e.id >= 0 && e.vertices == rm.positions.size() && e.indices == rm.indices.size() && gpu_view_->update_mesh(e.id, v, &indices, &err)) {
    prof_.gpu_mesh_updates++;
    e.serial = rm.serial;
    e.tangents = tangents;
    return e.id;
  }
  if (e.id >= 0) {
    gpu_view_->remove_mesh(e.id);
    gpu_mesh_bytes_ -= e.bytes;
  }
  e.id = gpu_view_->add_mesh(v, indices, &err);
  if (e.id >= 0 && owner != 0) mesh_owner_shown_.insert(owner);
  mesh_ms_frame_ += add_timer.ms();  // (round 458: first uses cost time, not only bytes - the budget counts both)
  e.serial = rm.serial;
  e.tangents = tangents;
  e.vertices = (uint32_t)rm.positions.size();
  e.indices = (uint32_t)rm.indices.size();
  e.bytes = e.id >= 0 ? (uint64_t)v.size() * sizeof(gpu::RasterVertex) + (uint64_t)rm.indices.size() * 4 : 0;
  gpu_mesh_bytes_ += e.bytes;
  prof_.gpu_mesh_uploads++;
  return e.id;
}

/* Round 519 (ADR 0146, task 0502): a skinned mesh on the card. It goes up once - the stand-in's rest vertices, its weights,
 * its indices (add_skin) - and after that only its palette, when the pose changed since the card's copy: a second view of the
 * frame, or a still frame, sends nothing. Its card id is what the instances carry, as any mesh's. -1 and `err` when the card
 * can't hold it (the caller poses it on the CPU). */
int Editor::gpu_skin_mesh(const DrawItem &it, std::string &err) {
  SkinStand *stand = it.skin && it.mesh && gpu_view_ ? skin_stand_of(it) : nullptr;
  if (!stand) {
    err = "a skinned mesh without its pose";
    return -1;
  }
  SkinStand &st = *stand;
  const RenderMesh &rm = *it.mesh;
  GpuMesh &e = gpu_meshes_[&rm];
  e.used = gpu_calls_;
  mesh_deferred_now_ = false;
  const bool tangents = !rm.tangents.empty();
  bool fresh = false;
  /* Round 521: the stand-in's rest moved (shape keys) with its triangles held: the card's skin takes the vertices that changed
   * in ranges, and the pass runs again from them; a card that says no gets the skin whole once, and the CPU poses a rest that moves. */
  if (e.id >= 0 && rm.serial != 0 && e.serial != rm.serial && e.tangents == tangents && e.vertices == rm.positions.size() && (!st.moved.empty() || st.tris_changed)) {
    std::vector<gpu::RasterVertex> sent_v;
    uint32_t count = 0;
    for (const auto &rg : st.moved) count += rg.second;
    sent_v.reserve(count);
    for (const auto &rg : st.moved)
      for (uint32_t i = rg.first; i < rg.first + rg.second && i < rm.positions.size(); i++) sent_v.push_back(raster_vertex(rm, i));
    std::string rerr;
    /* A quad whose diagonal flipped: the card's indices change where they differ from what it holds (same count, same material groups). */
    std::vector<uint32_t> idx;
    std::vector<std::pair<uint32_t, uint32_t>> idx_ranges;
    bool tris_ok = true;
    if (st.tris_changed) {
      std::vector<std::array<uint32_t, 3>> parts;
      idx = card_indices(rm, parts);
      tris_ok = idx.size() == st.card_idx.size() && idx.size() == (size_t)e.indices;
      for (size_t i = 0; tris_ok && i < idx.size(); i++) {
        if (idx[i] == st.card_idx[i]) continue;
        const uint32_t tri = (uint32_t)(i / 3) * 3;  // (whole triangles)
        if (!idx_ranges.empty() && tri < idx_ranges.back().first + idx_ranges.back().second) continue;
        if (!idx_ranges.empty() && tri == idx_ranges.back().first + idx_ranges.back().second) idx_ranges.back().second += 3;
        else idx_ranges.push_back({tri, 3u});
        i = (size_t)tri + 2;
      }
    }
    bool sent_ok = false;
    if (tris_ok && sent_v.size() == count) {
      sent_ok = gpu_view_->update_skin_rest(e.id, sent_v, st.moved, &rerr) && (!st.tris_changed || gpu_view_->update_skin_triangles(e.id, idx, idx_ranges, &rerr));
      if (!sent_ok) st.ranges_refused = gpu_view_.get();  // (the card said no: a rest that moves is posed on the CPU there)
    }
    if (sent_ok) {
      if (st.tris_changed) st.card_idx = idx, prof_.skin_rest_tris += idx_ranges.size();
      st.tris_changed = false;
      const uint64_t bytes = (uint64_t)sent_v.size() * sizeof(gpu::RasterVertex);
      prof_.gpu_upload_bytes += bytes;
      mesh_bytes_frame_ += (size_t)bytes;
      mesh_bytes_frame_max_ = std::max(mesh_bytes_frame_max_, mesh_bytes_frame_);
      prof_.skin_rest_updates++;
      prof_.skin_rest_ranges += st.moved.size();
      prof_.skin_rest_vertices += sent_v.size();
      e.serial = rm.serial;
      st.moved.clear();
    }
  }
  if (!(e.id >= 0 && rm.serial != 0 && e.serial == rm.serial && e.tangents == tangents)) {
    st.moved.clear();  // (the whole skin goes up: nothing is left to send in ranges)
    if (st.refused_card == gpu_view_.get() && st.refused_serial == rm.serial) {
      err = "the card couldn't hold this skin";
      return -1;
    }
    BL_ZONE("gpu skin");
    ProfileScope upload_scope{prof_.ms_mesh_uploads, {}};
    const std::vector<gpu::RasterVertex> v = raster_vertices(rm);
    const std::vector<uint32_t> indices = card_indices(rm, e.parts);
    if (e.id >= 0) {
      gpu_view_->remove_mesh(e.id);
      gpu_mesh_bytes_ -= std::min(gpu_mesh_bytes_, e.bytes);
      e.id = -1;
    }
    st.card_idx = indices;  // (what the card holds, to write the triangles that change under a shape key in ranges)
    st.tris_changed = false;
    e.id = gpu_view_->add_skin(v, indices, st.weights, &err);
    if (e.id < 0) {
      st.refused_card = gpu_view_.get(), st.refused_serial = rm.serial;
      return -1;
    }
    const uint64_t sent = (uint64_t)v.size() * sizeof(gpu::RasterVertex) * 2 + (uint64_t)indices.size() * 4 + (uint64_t)st.weights.bone.size() * 6 + st.weights.count.size();
    prof_.gpu_upload_bytes += sent;
    mesh_bytes_frame_ += (size_t)sent;
    mesh_bytes_frame_max_ = std::max(mesh_bytes_frame_max_, mesh_bytes_frame_);
    e.serial = rm.serial;
    e.tangents = tangents;
    e.vertices = (uint32_t)rm.positions.size();
    e.indices = (uint32_t)rm.indices.size();
    e.bytes = sent;
    gpu_mesh_bytes_ += e.bytes;
    prof_.skin_uploads++;
    fresh = true;
  }
  if (fresh || st.sent_mesh != e.id || st.sent != st.palette) {
    if (!gpu_view_->set_skin_palette(e.id, st.palette, &err)) return -1;
    st.sent = st.palette, st.sent_mesh = e.id;
    prof_.skin_palettes++;
  }
  prof_.skin_items++;
  return e.id;
}

/* Round 458: whether a slot's kept instance array stands for this frame - the key (what the items and materials are) is
 * the same, and the card still answers with the ids it holds: every mesh and material texture is asked for again, as a
 * gather does (which also marks them drawn, so the card doesn't let them go), and a texture that landed since, a mesh
 * that was uploaded under another id or left the card shows as a changed id. */
bool Editor::instance_keep_valid(InstanceKeep &k, uint64_t key) {
  if (!k.valid || k.key != key || k.card != gpu_view_.get()) return false;
  /* (A mesh is looked up, never uploaded here - the upload budget is the gather's: one the card let go or holds under
   * another serial, id or tangents makes the array stale, and the gather sends it under the budget.) */
  for (const auto &[rm, id] : k.meshes) {
    const auto found = gpu_meshes_.find(rm);
    if (found == gpu_meshes_.end()) return false;
    GpuMesh &e = found->second;
    if (e.id != id || rm->serial == 0 || e.serial != rm->serial || e.tangents != !rm->tangents.empty()) return false;
    e.used = gpu_calls_;
  }
  std::string tex_err, approx;
  for (const auto &[weak, id] : k.textures) {
    const TexturePtr t = weak.lock();
    if (!t || gpu_texture(t, tex_err, &approx) != id) return false;
  }
  return tex_err.empty();
}

/* This view on the CPU after all (what it shows can't go to the card), the card kept: the reason for Preferences. */
bool Editor::gpu_view_refuse(int slot, const std::string &why) {
  gpu_slot_reason_[slot] = gpu_view_reason_ = why;
  gpu_slot_approx_[slot].clear();
  gpu_slot_filters_cpu_[slot] = false;
  prof_.gpu_fallbacks++;
  return false;
}

/* Task 0102: a Sky world's map is made anew whenever its sun changes. The one before leaves the card at once rather
 * than after 256 calls unused (rotating the sun would otherwise hold dozens of float maps there). */
void Editor::gpu_forget_old_world(const LightingEnv &env) {
  const Environment *e = env.environment;
  const Texture *now = e && (e->mode == Environment::Sky || e->mode == Environment::Hdri) ? e->map.get() : nullptr;
  if (now == gpu_world_tex_) return;
  auto old = gpu_world_tex_ ? gpu_textures_.find(gpu_world_tex_) : gpu_textures_.end();
  if (old != gpu_textures_.end()) {
    if (old->second.id >= 0) card_ids_gen_++, gpu_view_->remove_texture(old->second.id);
    gpu_textures_.erase(old);
  }
  gpu_world_tex_ = now;
}

/* Task 0101: a texture on the card, sent once while it is drawn (its mip chain as the CPU built it). -1 and `err`
 * when the card can't hold it. */
int Editor::gpu_texture(const TexturePtr &t, std::string &err, std::string *approx) {
  if (!t) return -1;
  auto found = gpu_textures_.find(t.get());
  if (found != gpu_textures_.end()) {
    found->second.used = gpu_calls_;
    if (found->second.id < 0 && err.empty()) err = found->second.refused;
    if (approx) add_note(*approx, found->second.approx);
    return found->second.id;
  }
  /* Round 447: while the views stream, a frame sends at most kStreamUploadBudget bytes; the rest go up next frame (shown
   * meanwhile without their map), so a big import's hundreds of textures don't land in one frame. */
  if (approx && texture_streaming() && upload_bytes_frame_ >= kStreamUploadBudget) {  // (material maps only: a lightmap or the sky isn't deferred)
    upload_waiting_ = true;
    return -1;
  }
  std::string why, note;
  int id = -1;
  if (approx) {
    /* Round 414 (ADR 0108): a material's texture over kCardMaxTexture a side goes up from its first level within it
     * (its finer levels are seen only closer than one texel a pixel); one the card's buffers can't hold goes up at
     * 64 x 64 rather than sending the view to the CPU. Either is noted for the view. */
    /* (The texture being painted is never capped: a stroke writes its first level only - the mips a capped copy would
     * come from are stale until the surface is rebuilt - and its rows go up as they are painted.) */
    std::shared_ptr<Texture> small = t == paint_view_tex_ ? nullptr : texture_capped(*t, kCardMaxTexture);
    id = gpu_view_->add_texture(small ? *small : *t, &why);
    if (id >= 0 && small) note = strprintf("textures over %d a side shown at %d", kCardMaxTexture, kCardMaxTexture);
    if (id < 0 && why.find("storage buffers") != std::string::npos) {
      std::string why2;
      if (t != paint_view_tex_ && (small = texture_capped(*t, 64))) id = gpu_view_->add_texture(*small, &why2);
      if (id >= 0) note = "a texture the card's buffers couldn't hold shown at 64 x 64";
    }
  }
  else id = gpu_view_->add_texture(*t, &why);
  /* Refused (too large): remembered, so it isn't copied and tried again every frame; forgotten with the others. */
  gpu_textures_[t.get()] = {id, t, gpu_calls_, id < 0 ? (why.empty() ? "a texture the card can't hold" : why) : std::string(), id < 0 ? std::string() : note};
  if (id < 0) {
    if (err.empty()) err = gpu_textures_[t.get()].refused;
    return -1;
  }
  if (approx) add_note(*approx, note);
  prof_.gpu_texture_uploads++;
  if (approx) upload_bytes_frame_ += t->memory_bytes();
  return id;
}

/* Task 0245: a texture painted in place - its rows [y0, y1) go up when the card holds it (nothing otherwise: it is
 * uploaded whole when first drawn). */
void Editor::gpu_texture_rows_changed(const TexturePtr &t, int y0, int y1) {
  if (!t || !gpu_view_) return;
  auto found = gpu_textures_.find(t.get());
  if (found == gpu_textures_.end() || found->second.id < 0) return;
  std::string err;
  if (!found->second.approx.empty()) {  // (round 414: the card holds a smaller copy - its rows aren't these; the copy goes up again whole)
    card_ids_gen_++, gpu_view_->remove_texture(found->second.id);
    gpu_textures_.erase(found);
    return;
  }
  if (!gpu_view_->update_texture_rows(found->second.id, *t, y0, y1, &err)) {
    card_ids_gen_++, gpu_view_->remove_texture(found->second.id);  // (its slot freed; the whole texture goes up again at the next frame)
    gpu_textures_.erase(found);
    if (!err.empty()) Log::warn("GPU view: %s", err.c_str());
  }
}

/* Task 0099: the card's copy is the render mesh this one moved from in place: only what the move changed goes up. */
bool Editor::gpu_mesh_moved(GpuMesh &e, const RenderMesh &rm, std::string &err) {
  if (e.id < 0 || rm.moved_from == 0 || e.serial != rm.moved_from || e.vertices != rm.positions.size() || e.indices != rm.indices.size()) return false;
  /* Round 470: ranges that cover most of a mesh, or come in hundreds of pieces, go as the whole mesh in one copy, as
   * before the round (each range is a copy of its own, and its vertices are gathered one by one here). A rule of
   * thumb, not measured apart: the rows that move most of a mesh showed no gain from ranges. */
  size_t moved = 0;
  for (const auto &r : rm.moved_vertices) moved += r.second;
  if (moved * 2 > rm.positions.size() || rm.moved_vertices.size() > 256) return false;
  std::vector<gpu::RasterVertex> v;  // (just the moved ranges' vertices, one range after another)
  v.reserve(moved);
  for (const auto &r : rm.moved_vertices)
    for (uint32_t i = r.first; i < r.first + r.second && i < rm.positions.size(); i++) v.push_back(raster_vertex(rm, i));
  /* Round 470: a mesh with several materials too. Its parts share one vertex array, so the vertex ranges hold as they
   * are; its triangles are grouped by material on the card, so when quads or n-gons were split again the indices go
   * up whole, grouped again (a twentieth of the vertices' bytes) - a mesh of triangles sends none. */
  std::vector<uint32_t> grouped;
  std::vector<std::pair<uint32_t, uint32_t>> whole;
  if (!e.parts.empty() && !rm.moved_indices.empty()) {
    std::vector<std::array<uint32_t, 3>> parts;
    grouped = card_indices(rm, parts);
    if (parts != e.parts) return false;  // (a face changed its slot under the same sizes: not a move)
    whole.push_back({0, (uint32_t)grouped.size()});
  }
  const std::vector<uint32_t> &indices = whole.empty() ? rm.indices : grouped;
  const std::vector<std::pair<uint32_t, uint32_t>> &index_ranges = whole.empty() ? rm.moved_indices : whole;
  if (!gpu_view_->update_mesh_ranges(e.id, v, rm.moved_vertices, indices, index_ranges, &err)) return false;
  uint64_t bytes = 0;
  for (const auto &r : rm.moved_vertices) bytes += (uint64_t)r.second * sizeof(gpu::RasterVertex);
  for (const auto &r : index_ranges) bytes += (uint64_t)r.second * 4;
  prof_.gpu_upload_bytes += bytes;
  prof_.gpu_partial_bytes += bytes;
  prof_.gpu_mesh_partial++;
  prof_.gpu_mesh_updates++;
  e.serial = rm.serial;
  return true;
}

/* Meshes not drawn for a while leave the card, and the least recently drawn when they take more than the budget (a
 * mesh made anew every frame - a time-driven modifier in Play - would otherwise pile up). Never one drawn in this
 * call. */
void Editor::gpu_sweep_meshes(uint64_t budget) {
  if (gpu_mesh_bytes_ > budget) gpu_view_->drain_mesh_retirements();
  std::vector<std::pair<uint64_t, const RenderMesh *>> by_age;
  for (const auto &kv : gpu_meshes_)
    if (kv.second.used != gpu_calls_) by_age.push_back({kv.second.used, kv.first});
  std::sort(by_age.begin(), by_age.end());
  for (const auto &a : by_age) {
    if (gpu_calls_ - a.first <= 256 && gpu_mesh_bytes_ <= budget) break;
    GpuMesh &e = gpu_meshes_[a.second];
    if (e.id >= 0) {
      if (gpu_mesh_bytes_ > budget) gpu_view_->remove_mesh(e.id);
      else gpu_view_->retire_unused_mesh(e.id);
    }
    card_ids_gen_++;  // (round 471: a mesh let go for age or the budget takes its corner blocks along - a kept row may hold their base)
    gpu_mesh_bytes_ -= e.bytes;
    gpu_meshes_.erase(a.second);
    gpu_forget_corners(a.second);  // (round 415: its corner blocks with it)
  }
}

void Editor::gpu_forget_meshes(bool meshes_swept) {
  for (auto it = gpu_textures_.begin(); it != gpu_textures_.end();) {  // (textures not drawn for a while: let go)
    if (gpu_calls_ - it->second.used <= 256) {
      ++it;
      continue;
    }
    if (it->second.id >= 0) card_ids_gen_++, gpu_view_->remove_texture(it->second.id);
    it = gpu_textures_.erase(it);
  }
  const uint64_t budget = gpu_mesh_budget(gpu_view_->info());
  if (gpu_calls_ % 64 && gpu_mesh_bytes_ <= budget) return;
  if (!meshes_swept) gpu_sweep_meshes(budget);
  for (auto it = gpu_corners_.begin(); it != gpu_corners_.end();) {  // (round 415: corner blocks not drawn for a while - a lightmap UV set replaced - let go)
    std::vector<GpuCorners> &blocks = it->second;
    for (size_t k = 0; k < blocks.size();) {
      if (gpu_calls_ - blocks[k].used <= 256) {
        k++;
        continue;
      }
      if (blocks[k].base >= 0) card_ids_gen_++, gpu_view_->remove_corners(blocks[k].base, blocks[k].floats), gpu_corner_floats_ -= blocks[k].floats;
      blocks.erase(blocks.begin() + (ptrdiff_t)k);
    }
    it = blocks.empty() ? gpu_corners_.erase(it) : std::next(it);
  }
}

/* The view's slot of targets: the one it had, else the least recently used. */
int Editor::gpu_slot(const RenderTarget &rt) {
  auto mine = [&](int i) { return gpu_slot_rt_[i] == &rt && gpu_slot_win_[i] == active_window_; };  // (task 0232: per window)
  int best = 0;
  for (int i = 0; i < gpu::Raster::kSlots; i++) {
    if (mine(i)) best = i;
    else if (!mine(best) && gpu_slot_used_[i] < gpu_slot_used_[best]) best = i;
  }
  if (best == scene_planes_slot_ && !mine(best)) scene_planes_slot_ = -1;  // (task 0204: another view takes the slot)
  if (!mine(best))  // (task 0232: another window's Scene view had planes waiting in it)
    for (auto &w : windows_)
      if (w->view && w->view->scene_planes_slot == best) w->view->scene_planes_slot = -1;
  gpu_slot_rt_[best] = &rt;
  gpu_slot_win_[best] = active_window_;
  gpu_slot_used_[best] = gpu_calls_ + 1;
  return best;
}

/* Task 0197: a lightmap page on the card - a float texture kept by the page's serial (a page is published whole: a
 * new serial when it changes); a page let go is dropped with the textures nothing uses. -1: refused (why in `err`). */
int Editor::gpu_lightmap(const Lightmap &lm, std::string &err) {
  auto found = gpu_lightmaps_.find(&lm);
  if (found != gpu_lightmaps_.end() && found->second.first != lm.serial) {  // (replaced: the old copy let go)
    gpu_forget_texture(found->second.second.get());
    gpu_lightmaps_.erase(found);
    found = gpu_lightmaps_.end();
  }
  if (gpu_lightmaps_.size() > 256) prune_gpu_lightmaps();
  if (found == gpu_lightmaps_.end()) {
    ScopedTimer page_timer;  // (round 458: a page converted and sent is a first use for the frame's upload budget)
    auto t = std::make_shared<Texture>();
    t->srgb = false, t->is_float = true, t->width = lm.width, t->height = lm.height;
    Texture::Level l;
    l.w = lm.width, l.h = lm.height;
    l.pxf.resize(lm.texels.size());
    const bool has_alpha = lm.alpha.size() == lm.texels.size();  // (round 454: a shadowmask page's fourth light)
    for (size_t i = 0; i < lm.texels.size(); i++) l.pxf[i] = Vec4(lm.texels[i], has_alpha ? lm.alpha[i] : 1.0f);
    t->levels.push_back(std::move(l));
    gpu_lightmaps_[&lm] = {lm.serial, t};
    found = gpu_lightmaps_.find(&lm);
    const int id = gpu_texture(found->second.second, err);
    mesh_ms_frame_ += page_timer.ms();
    view_perf::counters.lightmap_page_ms += page_timer.ms(), view_perf::counters.lightmap_pages_sent++;
    return id;
  }
  return gpu_texture(found->second.second, err);
}

/* Round 415 (ADR 0109): the block of `it`'s baked corners on the card - the mesh's local positions and its lightmap and
 * realtime UVs, three corners a triangle in the card's triangle order (card_indices' grouping) - found by the mesh and
 * the UV vectors, built and sent when the mesh's serial or the UVs' addresses or sizes differ from the block's. Its
 * base in triangles; -1 with `err` set when the card has no room. */
int Editor::gpu_corners(const DrawItem &it, const GpuMesh &e, bool lm, bool rt, std::string &err) {
  const RenderMesh &rm = *it.mesh;
  const void *lm_uv = lm ? (const void *)it.lightmap_uv : nullptr, *rt_uv = rt ? (const void *)it.rt_uv : nullptr;
  const size_t lm_n = lm ? it.lightmap_uv->size() : 0, rt_n = rt ? it.rt_uv->size() : 0;
  std::vector<GpuCorners> &blocks = gpu_corners_[&rm];
  GpuCorners *mine = nullptr;
  for (GpuCorners &b : blocks)
    if (b.lm_uv == lm_uv && b.rt_uv == rt_uv) mine = &b;
  /* The pages' serials: a bake or a realtime publish replaces the UV vectors, and a new vector can take a freed one's
   * address with the same size - so when the page serial differs the UVs are hashed, and the block stays only when
   * they are the block's. */
  const uint64_t page = (lm ? it.lightmap->serial : 0) * 0x9E3779B97F4A7C15ull ^ (rt ? it.rt_bounce->serial : 0) * 0xC2B2AE3D27D4EB4Full;
  auto uv_hash = [&] {
    uint64_t h = kFnvBasis;
    if (lm && lm_n) h = fnv1a(it.lightmap_uv->data(), lm_n * sizeof(Vec2), h);
    if (rt && rt_n) h = fnv1a(it.rt_uv->data(), rt_n * sizeof(Vec2), h);
    return h;
  };
  if (mine && mine->serial == rm.serial && rm.serial != 0 && mine->lm_n == lm_n && mine->rt_n == rt_n) {
    if (mine->page_serial != page && uv_hash() == mine->uv_hash) mine->page_serial = page;  // (the same UVs under a new page)
    if (mine->page_serial == page) {
      mine->used = gpu_calls_;
      if (!mine->failed) return mine->base;
      if (err.empty()) err = "the baked corners the card couldn't hold";
      return -1;
    }
  }
  struct BuiltTime {  // (round 458: a block built and sent is a first use: its time counts against the frame's upload budget)
    double &sum;
    ScopedTimer t;
    ~BuiltTime() { sum += t.ms(); }
  } built_time{mesh_ms_frame_, {}};
  std::vector<float> corners;
  corners.reserve(rm.tri_count() * 24);
  auto put = [&](size_t t) {
    for (int k = 0; k < 3; k++) {
      const Vec3 p = rm.positions[rm.indices[t * 3 + (size_t)k]];
      const Vec2 a = lm ? (*it.lightmap_uv)[t * 3 + (size_t)k] : Vec2(0.0f, 0.0f), b = rt ? (*it.rt_uv)[t * 3 + (size_t)k] : Vec2(0.0f, 0.0f);
      corners.insert(corners.end(), {p.x, p.y, p.z, a.x, a.y, b.x, b.y, 0.0f});
    }
  };
  const bool grouped = !e.parts.empty() && rm.tri_material.size() == rm.tri_count();
  for (size_t t = 0; !grouped && t < rm.tri_count(); t++) put(t);
  for (size_t p = 0; grouped && p < e.parts.size(); p++)
    for (size_t t = 0; t < rm.tri_count(); t++)
      if (rm.tri_material[t] == e.parts[p][0]) put(t);
  if (mine && mine->base >= 0) {
    card_ids_gen_++, gpu_view_->remove_corners(mine->base, mine->floats);  // (round 471: a copied row may hold the base)
    gpu_corner_floats_ -= mine->floats;
    mine->base = -1;
  }
  const bool fresh = !mine;
  if (fresh) {
    blocks.push_back({});
    mine = &blocks.back();
  }
  std::string why;
  const uint64_t hash = uv_hash();
  const int base = corners.empty() ? -1 : gpu_view_->add_corners(corners.data(), corners.size(), &why);
  if (base < 0 && !corners.empty()) {  // (remembered under its key: not rebuilt and tried every frame)
    if (err.empty()) err = why.empty() ? "the baked corners the card couldn't hold" : why;
    *mine = {-1, 0, rm.serial, gpu_calls_, lm_uv, rt_uv, lm_n, rt_n, page, hash, true};
    return -1;
  }
  *mine = {base, corners.size(), rm.serial, gpu_calls_, lm_uv, rt_uv, lm_n, rt_n, page, hash, false};
  gpu_corner_floats_ += corners.size();
  prof_.gpu_corner_uploads++;
  prof_.gpu_upload_bytes += corners.size() * sizeof(float);
  return base;
}

/* Round 415: a mesh's corner blocks let go (the mesh left the card, or the card is dropped). */
void Editor::gpu_forget_corners(const RenderMesh *rm) {
  auto found = gpu_corners_.find(rm);
  if (found == gpu_corners_.end()) return;
  for (const GpuCorners &b : found->second)
    if (b.base >= 0 && gpu_view_) gpu_view_->remove_corners(b.base, b.floats), gpu_corner_floats_ -= b.floats;
  gpu_corners_.erase(found);
}

/* Task 0197: a texture's copy on the card let go now (a lightmap page replaced). */
void Editor::gpu_forget_texture(const Texture *t) {
  auto e = gpu_textures_.find(t);
  if (e == gpu_textures_.end()) return;
  if (e->second.id >= 0 && gpu_view_) card_ids_gen_++, gpu_view_->remove_texture(e->second.id);
  gpu_textures_.erase(e);
}

/* Task 0197: the pages whose card copy was already let go (not drawn for a while: gpu_forget_meshes) forgotten here too. */
void Editor::prune_gpu_lightmaps() {
  for (auto it = gpu_lightmaps_.begin(); it != gpu_lightmaps_.end();)
    it = gpu_textures_.count(it->second.second.get()) ? std::next(it) : gpu_lightmaps_.erase(it);
}

/* Task 0197: the probe volume to the card when it changed (another bake, more probes, a live update). */
void Editor::gpu_probe_volume(const ProbeVolumeData *d, const LightVolumeFrame *lv) {
  uint64_t key = d ? ((((uint64_t)(uintptr_t)d * 31 ^ d->scene_key) * 1099511628211ull ^ d->probe_count()) * 1099511628211ull ^ probe_live_gen_) *
                         1099511628211ull ^ lighting_gen_
                   : 0;
  if (d)  // (round 455: the window is folded into the packed SH)
    for (float h : probe_window_) {
      uint32_t hb;
      std::memcpy(&hb, &h, 4);
      key = (key * 1099511628211ull) ^ hb;
    }
  key = (key * 1099511628211ull) ^ (lv ? lv->signature() ^ lv_bake_gen_ : 0);  // (round 443: the Light Volumes ride in the same buffer)
  if (key == gpu_probe_key_) return;
  gpu_probe_key_ = key;
  std::vector<float> packed = d ? probe_pack(*d, probe_window_) : std::vector<float>(16, 0.0f);  // (no probe volume: a header the card reads as empty - round 442: four rows)
  const std::vector<float> volumes = lv ? light_volume_pack(*lv, kCardMaxProbes) : std::vector<float>();
  if (!volumes.empty()) {
    const int32_t at = (int32_t)(packed.size() / 4);
    std::memcpy(&packed[2 * 4 + 3], &at, 4);  // (the third header vec4's w: where the volumes start)
    packed.insert(packed.end(), volumes.begin(), volumes.end());
  }
  gpu_view_->set_probe_volume(std::move(packed));
}

/* Task 0196: why an item's live procedural textures need the CPU in this view (seen close up), or null. */
const char *Editor::live_close_up_of(const DrawItem &it, GpuMesh &e, const Mat4 &vp, const Mat4 &p, Vec3 eye, int height) {
  if (!it.materials) return nullptr;
  bool live = false;
  for (const MaterialPtr &m : *it.materials)
    for (int k = 0; m && k < 5; k++) live = live || m->textures().live[k];
  if (!live) return nullptr;
  if (e.stretch_serial != it.mesh->serial || e.uv_stretch < 0.0f) {
    e.uv_stretch = uv_stretch(*it.mesh);
    e.stretch_serial = it.mesh->serial;
  }
  const AABB box = draw_bounds(it).transformed(it.model);
  const Vec3 c(clampf(eye.x, box.min.x, box.max.x), clampf(eye.y, box.min.y, box.max.y), clampf(eye.z, box.min.z, box.max.z));
  const bool ortho = std::fabs(p.at(3, 3) - 1.0f) < 1e-6f;
  /* A pixel's world size one metre away at the frame's centre, shrunk to the object's farthest place from it on screen
   * (by 1 + tan^2 x + tan^2 y there: off the axis a pixel covers less; its box's corners, within the frame). */
  const float tx = 1.0f / std::fabs(p.at(0, 0)), ty = 1.0f / std::fabs(p.at(1, 1));
  float ox = 0.0f, oy = 0.0f;
  for (int k = 0; k < 8 && !ortho; k++) {
    const Vec3 q((k & 1) ? box.max.x : box.min.x, (k & 2) ? box.max.y : box.min.y, (k & 4) ? box.max.z : box.min.z);
    const Vec4 cl = vp * Vec4(q, 1.0f);
    if (!(cl.w > 1e-6f)) {  // (behind the eye: anywhere in the frame)
      ox = tx, oy = ty;
      break;
    }
    ox = std::max(ox, std::min(tx, std::fabs(cl.x / cl.w) * tx));
    oy = std::max(oy, std::min(ty, std::fabs(cl.y / cl.w) * ty));
  }
  const float px1 = 2.0f / (std::fabs(p.at(1, 1)) * (float)std::max(height, 1)) / (1.0f + ox * ox + oy * oy);
  for (const MaterialPtr &m : *it.materials)
    if (m && live_close_up(it, *m, e.uv_stretch, length(c - eye), px1, ortho)) return "a live procedural texture seen close up";
  return nullptr;
}

bool Editor::gpu_view_draw(RenderTarget &rt, const Mat4 &v, const Mat4 &p, Vec3 eye, const LightingEnv &env, const std::vector<DrawItem> &items,
                           const Camera *cam, bool scene_lights, const FilterStack *filters, const RasterOptions &opt) {
  BL_ZONE("gpu_view_draw");
  gpu::Raster *g = gpu_view_.get();
  if (!g) return false;
  const int slot = gpu_slot(rt);
  if (const char *why = gpu_view_unsupported(rt, env, items, filters)) {  // (GI and probes, decided after the first check)
    gpu_slot_reason_[slot] = gpu_view_reason_ = why;
    gpu_slot_approx_[slot].clear();
    prof_.gpu_fallbacks++;
    return false;
  }
  /* Round 532, 557: Gaussian splats go to the card as its own static set and each frame's order (scene_splats_to_card); a card
   * without the pass, more clouds than it numbers, or a picture kept in linear light (the splats' pixels would need the
   * "none" mark in it) draw such a view on the CPU. */
  /* (Wireframe draws no splats, as on the CPU: render_solid gathers none there.) */
  const bool splats = shading_ != Shading::Wireframe && scene_has_splats(*scene_);
  if (splats && !g->can_draw_splats()) return gpu_view_refuse(slot, "Gaussian splats (the card's splat pass couldn't be made)");
  if (splats && scene_splat_draws(*scene_).size() > kCardMaxSplatClouds) return gpu_view_refuse(slot, "Gaussian splats in more than 255 clouds");
  if (splats && rt.want_hdr) return gpu_view_refuse(slot, "Gaussian splats over a picture kept in linear light (drawn on the CPU)");
  ProfileScope ps{prof_.ms_gpu};
  gpu_calls_++;
  std::string err;
  std::vector<gpu::RasterInstance> inst;
  std::vector<uint32_t> hl_bits;  // task 0166: Edit Mode's face highlight, a bit a triangle of the edited mesh
  const bool gouraud = opt.shade == ShadeMode::Gouraud;  // task 0195: Solid shading
  std::vector<float> vcols;
  struct SeeTri {  // task 0195: a see-through triangle, its sort key, its instance
    float key;
    uint32_t inst, prim;
    const DrawItem *it;
  };
  std::vector<SeeTri> see;
  std::vector<std::pair<gpu::RasterInstance, int>> axis_parts;  // task 0195: axis materials' parts, and their owners
  std::vector<size_t> axis_owner;
  const Mat4 vp = p * v;
  double ms_corners = 0, ms_see = 0;  // (round 415: the parts of the gathering below, for the Profiler)
  /* Task 0195 / round 415: a see-through item's job - its triangles (those of its see-through slots, listed once per
   * mesh and slot mask), its culling, its fog side - listed here; the triangles are transformed and keyed for every job
   * on every thread after the items (see_through_run), the jobs' results appended in item order. */
  struct SeeJob {
    const DrawItem *it;
    const GpuMesh *e;
    uint32_t first_inst;
    uint64_t mask;
    bool masked, cull, fog_back;
    float facing;
    Mat4 mvp;
  };
  std::vector<SeeJob> see_jobs;
  /* Round 471 (ADR 0125): this frame's rows - an item's instances and see-through triangles, copied from the last
   * frame's (InstanceRows) or made again. */
  InstanceRows &rows = instance_rows_[slot];
  const uint64_t rows_elapsed = gpu_calls_ - rows.last_gather_call;
  std::vector<InstanceRows::Row> new_rows;
  std::vector<const DrawItem *> row_items;
  std::deque<DrawItem> skin_cpu_items;  // (round 519: skinned items posed on the CPU - the rows and see-through jobs point at them, so they stay put)
  std::vector<int32_t> row_see;  // a row's see-through triangles: -1 none, -2 the kept list, else its job
  std::vector<InstanceRows::SeeRel> new_see;
  std::vector<std::pair<std::weak_ptr<const Texture>, int>> new_deps;
  auto corner_source_of = [](const DrawItem &it) -> InstanceRows::SeeSource {
    if (!it.mesh->serial || it.face_highlight || it.vertex_colors || it.material_colors || default_material()->vertex_color) return {};
    const auto uses_vertex_colors = [](const MaterialPtr &m) { return m && (m->vertex_color || m->axis_mode != 0); };
    if (it.materials && std::any_of(it.materials->begin(), it.materials->end(), uses_vertex_colors))
      return {};
    return {reinterpret_cast<uintptr_t>(it.mesh), it.mesh->serial};
  };
  auto fresh_see_matches_pack = [&] {
    if (rows.see_sources.empty() || rows.see_frame.size() != new_see.size() * 3 || new_see.empty() ||
        new_rows.size() != rows.rows.size() || new_see.size() != rows.see.size()) return false;
    size_t source_index = 0;
    for (size_t k = 0; k < new_rows.size(); k++) {
      const InstanceRows::Row &prev = rows.rows[k], &next = new_rows[k];
      if (prev.first != next.first || prev.count != next.count || prev.see_first != next.see_first || prev.see_count != next.see_count) return false;
      if (!next.see_count) continue;
      if (row_see[k] < 0 || source_index == rows.see_sources.size()) return false;
      const InstanceRows::SeeSource source = corner_source_of(*row_items[k]);
      const InstanceRows::SeeSource &old = rows.see_sources[source_index++];
      if (!source.serial || source.mesh != old.mesh || source.serial != old.serial) return false;
    }
    /* The unsorted tuples encode gather order, including equal-depth ties. The row ranges give the same absolute
     * instance indices, even when a card-ID change forced a whole gather. */
    static_assert(sizeof(InstanceRows::SeeRel) == sizeof(float) + 2 * sizeof(uint32_t));
    return source_index == rows.see_sources.size() && std::memcmp(new_see.data(), rows.see.data(), new_see.size() * sizeof(InstanceRows::SeeRel)) == 0;
  };
  size_t cur_row = 0;
  auto see_job_key = [](const SeeJob &j) {  // (what a job's keys and culling come from, besides the row's own key)
    uint32_t w[16];
    std::memcpy(w, j.mvp.m, 64);
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t x : w) h = (h ^ x) * 0x100000001B3ull;
    return (h ^ ((uint64_t)j.cull | (uint64_t)j.fog_back << 1 | (uint64_t)(j.facing < 0.0f) << 2 | 8)) * 0x100000001B3ull;
  };
  auto see_job_of = [&](const DrawItem &it, uint32_t first_inst, GpuMesh &e) {
    ScopedTimer st;
    const RenderMesh &rm = *it.mesh;
    if (!e.see_listed || e.see_serial != rm.serial || rm.serial == 0) {  // (the mesh's slot count, walked once per mesh)
      size_t slots = 1;
      for (uint16_t s : rm.tri_material) slots = std::max<size_t>(slots, (size_t)s + 1);
      e.see_slots = (uint32_t)slots, e.see_mask_valid = false, e.see_listed = true, e.see_serial = rm.serial;
    }
    const size_t slots = e.see_slots;
    bool masked = slots <= 64;
    uint64_t mask = 0;
    bool any_fog = false;  // (a fog's side - its front faces, or its back faces with the eye inside its bounds - decided once per item)
    for (size_t s = 0; s < slots && s < 64; s++) {
      const Material &m = *slot_material(it, (uint32_t)s);
      if (!m.opaque() && m.surface != (int)MaterialSurface::Cutout) mask |= 1ull << s;
      any_fog = any_fog || m.volume();
    }
    if (masked && (!e.see_mask_valid || e.see_mask != mask)) {
      if (e.see_mask_valid && e.see_frame == gpu_calls_) masked = false;  // (another item of this mesh listed its own slots this frame: this one walks every triangle)
      else {
        e.see_prims.clear();
        for (uint32_t prim = 0; prim < (uint32_t)rm.tri_count(); prim++) {
          const uint32_t slot = rm.tri_material.size() == rm.tri_count() ? rm.tri_material[prim] : 0;
          if (mask & (1ull << slot)) e.see_prims.push_back(prim);
        }
        e.see_mask = mask, e.see_mask_valid = true;
      }
    }
    if (masked) e.see_frame = gpu_calls_;
    bool fog_back = false;
    if (any_fog) {
      const Vec3 le = it.model.inverse().point(eye);
      const AABB &bb = rm.bounds;
      fog_back = bb.valid() && le.x > bb.min.x && le.y > bb.min.y && le.z > bb.min.z && le.x < bb.max.x && le.y < bb.max.y && le.z < bb.max.z;
    }
    ms_see += st.ms();
    return SeeJob{&it, &e, first_inst, mask, masked, !((it.double_sided || !opt.backface_culling) && !it.always_cull), fog_back,
                  mirrored(it.model) ? -1.0f : 1.0f, vp * it.model};
  };
  auto gather_see_through = [&](const DrawItem &it, uint32_t first_inst, GpuMesh &e) {
    row_see[cur_row] = (int32_t)see_jobs.size();
    see_jobs.push_back(see_job_of(it, first_inst, e));
  };
  auto see_through_run = [&] {
    ScopedTimer st;
    std::vector<std::vector<SeeTri>> per_job(see_jobs.size());
    auto run = [&](int64_t ja, int64_t jb) {
      for (int64_t j = ja; j < jb; j++) {
        const SeeJob &job = see_jobs[(size_t)j];
        const DrawItem &it = *job.it;
        const RenderMesh &rm = *it.mesh;
        const GpuMesh &e = *job.e;
        std::vector<SeeTri> &out = per_job[(size_t)j];
        const size_t n = job.masked ? e.see_prims.size() : rm.tri_count();
        for (size_t pi = 0; pi < n; pi++) {
          const uint32_t prim = job.masked ? e.see_prims[pi] : (uint32_t)pi;
          const uint32_t slot = rm.tri_material.size() == rm.tri_count() ? rm.tri_material[prim] : 0;
          const Material &m = *slot_material(it, slot);
          if (m.opaque() || m.surface == (int)MaterialSurface::Cutout) continue;
          const bool back = m.volume() && job.fog_back;
          const uint32_t *tri = &rm.indices[(size_t)prim * 3];
          const Vec4 c[3] = {job.mvp * Vec4(rm.positions[tri[0]], 1.0f), job.mvp * Vec4(rm.positions[tri[1]], 1.0f), job.mvp * Vec4(rm.positions[tri[2]], 1.0f)};
          float key;
          if (!see_through_key(c, job.cull || m.volume(), back ? -job.facing : job.facing, key)) continue;
          uint32_t inst_at = job.first_inst;
          for (size_t k = 0; k < e.parts.size(); k++)
            if (e.parts[k][0] == slot) inst_at = job.first_inst + (uint32_t)k;
          out.push_back({key, inst_at, prim, &it});
        }
      }
    };
    if (see_jobs.size() > 1) JobSystem::global().parallel_for((int64_t)see_jobs.size(), 1, run);
    else if (!see_jobs.empty()) run(0, 1);
    /* (The rows in item order, as the jobs were: a kept list's triangles at this frame's instances.) */
    for (size_t k = 0; k < new_rows.size(); k++) {
      InstanceRows::Row &r = new_rows[k];
      r.see_first = (uint32_t)new_see.size();
      if (row_see[k] == -2) {
        const InstanceRows::Row &old = rows.rows[k];
        for (uint32_t q = 0; q < old.see_count; q++) {
          const InstanceRows::SeeRel t = rows.see[(size_t)old.see_first + q];
          new_see.push_back(t);
          see.push_back({t.key, r.first + t.inst, t.prim, row_items[k]});
        }
      }
      else if (row_see[k] >= 0)
        for (const SeeTri &t : per_job[(size_t)row_see[k]]) {
          new_see.push_back({t.key, t.inst - r.first, t.prim});
          see.push_back(t);
        }
      r.see_count = (uint32_t)new_see.size() - r.see_first;
    }
    ms_see += st.ms();
  };
  auto highlight_base = [&](const DrawItem &it, const GpuMesh &e) {
    /* One bit per triangle in the card's order: the mesh's own with one material, grouped by slot (card_indices)
     * with several. */
    const RenderMesh &rm = *it.mesh;
    const std::vector<uint8_t> &fh = *it.face_highlight;
    const uint32_t base = (uint32_t)hl_bits.size() * 32;
    hl_bits.resize(hl_bits.size() + (rm.tri_count() + 31) / 32, 0);
    uint32_t pos = base;
    auto set_bit = [&](size_t t) {
      const uint32_t f = rm.tri_face[t];
      if (f < fh.size() && fh[f]) hl_bits[pos / 32] |= 1u << (pos & 31);
      pos++;
    };
    if (e.parts.empty() || rm.tri_material.size() != rm.tri_count()) {
      for (size_t t = 0; t < rm.tri_count() && t < rm.tri_face.size(); t++) set_bit(t);
      return base;
    }
    for (const auto &part : e.parts)
      for (size_t t = 0; t < rm.tri_count() && t < rm.tri_face.size(); t++)
        if (rm.tri_material[t] == part[0]) set_bit(t);
    return base;
  };
  bool ok = true;
  std::string tex_err;  // (a texture the card can't hold: this view on the CPU, the card kept)
  std::string approx;   // round 414 (ADR 0108): what the card draws differently from the CPU in this view
  uint64_t approximated = 0;  // (the objects and capped textures it noted; counted in the Profiler when the view is drawn)
  auto tex = [&](const TexturePtr &t) { return gpu_texture(t, tex_err); };
  /* Round 458: what this gather may leave kept for the next frame (see InstanceKeep), and the card ids it was made from. */
  bool keepable = true;
  std::vector<std::pair<TexturePtr, int>> tex_deps;
  std::unordered_set<const Texture *> tex_dep_seen;
  std::string row_caps;  // (round 471: the capped textures the item being gathered noted - counted once a frame, where its row lands)
  auto mtex = [&](const TexturePtr &t) {  // (a material's: capped, noted)
    const int id = gpu_texture(t, tex_err, &row_caps);
    if (id < 0) keepable = false;  // (deferred by the upload budget or refused: not final)
    else if (t) {
      if (tex_dep_seen.insert(t.get()).second) tex_deps.push_back({t, id});
      new_deps.emplace_back(std::weak_ptr<const Texture>(t), id);  // (round 471: the row's own)
    }
    return id;
  };
  auto note_material = [&](const Material &m) {
    const char *a = approximation_of(m);
    if (a) add_note(approx, a), approximated++;
    if (m.volume()) keepable = false;  // (approximate_volume reads the frame's lighting)
    const Material::Resolved &tx = m.textures();
    for (int k = 0; k < 5; k++)
      if (tx.live[k]) keepable = false;  // (a live procedural texture's close-up check is the eye's)
  };
  auto axis_of = [&](size_t i, const DrawItem &it, const Material &m) {
    if (m.axis_mode == 0 || !inst[i].textured) return;
    raster_axis(inst[i], m, *it.mesh, mtex, axis_parts);
    axis_owner.resize(axis_parts.size(), i);
  };
  std::string corner_err;  // round 415: the baked corners' block the card couldn't hold (this view on the CPU, the card kept)
  const VoxelGIFrame *gi = env.gi && env.gi->grid && env.gi->grid->valid() ? env.gi : nullptr;  // (as Renderer3D::flush takes it)
  const bool bounce_onto_lm = gi ? gi->bounce_not_baked : env.rt_bounce_not_baked;
  auto baked_of = [&](const DrawItem &it, const GpuMesh &e, size_t first_inst) {
    ScopedTimer bt;
    const RenderMesh &rm = *it.mesh;
    const bool lm = it.lightmap && it.lightmap_uv && it.lightmap_uv->size() >= rm.tri_count() * 3;
    const bool rt = it.rt_bounce && it.rt_sky && it.rt_uv && it.rt_uv->size() >= rm.tri_count() * 3;
    const bool probes = !lm && !rt && it.use_probes && ((env.probes && env.probes->data && !env.probes->data->empty()) || env.light_volumes);  // (round 443: or a Light Volume's)
    if (!lm && !rt && !probes) return;
    const int32_t lm_tex = lm ? gpu_lightmap(*it.lightmap, tex_err) : -1;
    const int32_t lm_dir = lm && it.lightmap_dir ? gpu_lightmap(*it.lightmap_dir, tex_err) : -1;  // (round 426)
    const int32_t lm_mask = lm && it.shadowmask ? gpu_lightmap(*it.shadowmask, tex_err) : -1;   // (round 444)
    const int32_t rb = rt ? gpu_lightmap(*it.rt_bounce, tex_err) : -1, rs = rt ? gpu_lightmap(*it.rt_sky, tex_err) : -1;
    /* (Round 415: the corners' block on the card, built once per mesh and UV set - SideRail's had been rebuilt every
     * frame, 24 ms of its 32 ms GPU path.) */
    const int32_t base = lm || rt ? (int32_t)gpu_corners(it, e, lm, rt, corner_err) : -1;
    for (size_t k = first_inst; k < inst.size(); k++) {
      gpu::RasterInstance &in = inst[k];
      in.baked = true;
      in.lightmap = lm_tex, in.rt_bounce = rb, in.rt_sky = rs;
      /* (Round 426: the direction page only where a mapped normal can differ - a normal map or an axis material's
       * parts; not lilToon, whose ambient takes the plain light on the CPU as here. Elsewhere the factor is 1 and the
       * baked pass would evaluate the material for nothing.) */
      in.lightmap_dir = !in.lil && (in.tex[3] >= 0 || in.axis_parts[0] >= 0.0f) ? lm_dir : -1;
      in.shadowmask = lm_mask;
      in.corner_base = base < 0 ? -1 : base + (int32_t)(in.first_index / 3);
      in.baked_flags = (probes ? 1u : 0u) | (lm && rt && bounce_onto_lm ? 2u : 0u);
    }
    ms_corners += bt.ms();
  };
  ScopedTimer gather_timer;
  const char *close_up_why = nullptr;
  /* One item's instances - and its see-through job, its baked ids - at the end of `inst`. */
  auto gather_item = [&](const DrawItem &it, int mesh, GpuMesh &e) {
    if (it.skin_note) add_note(approx, it.skin_note);  // (round 519: a skinned mesh left on the CPU, with why)
    if (it.mesh->serial == 0 || it.face_highlight || it.vertex_colors || it.material_colors) keepable = false;  // (per-frame: Edit Mode's highlight, Weight Paint's or a Vertex Color material's colours, a mesh made anew every frame)
    if (it.materials && keepable)  // (live_close_up_of looks at every material of the item, used or not: its answer is the eye's)
      for (const MaterialPtr &mp : *it.materials)
        for (int k = 0; mp && k < 5; k++)
          if (mp->textures().live[k]) keepable = false;
    const uint32_t hl = it.face_highlight && !it.mesh->tri_face.empty() ? highlight_base(it, e) + 1 : 0;
    const bool mul = !gouraud && it.material_colors && it.material_colors->size() == it.mesh->positions.size();  // (task 0537)
    const uint32_t vc = gouraud && it.vertex_colors ? solid_vertex_colors(it, vcols) : mul ? material_vertex_colors(it, vcols) : 0;
    auto colour_slot = [&](const Material &m, gpu::RasterInstance &in) {  // (a slot whose material reads them multiplies; the others none)
      if (!mul) return;
      /* The colours reach the slot's vertices when its material or one of its Axis parts reads them; the slot itself
       * multiplies only by its own material (an Axis part by its own: raster_axis). */
      bool src = m.vertex_color;
      if (m.axis_mode != 0)
        for (int k = 0; k < 4; k++) src = src || (m.textures().axis[k] && m.textures().axis[k]->vertex_color);
      in.vertex_colors = src ? vc : 0;
      in.vertex_color_src = src;
      in.vertex_color_mul = m.vertex_color;
    };
    const uint32_t first_inst = (uint32_t)inst.size();
    if (e.parts.empty()) {
      inst.push_back(raster_instance(it, mesh, *slot_material(it, mesh_slots(*it.mesh)[0]), mtex, env));
      note_material(*slot_material(it, mesh_slots(*it.mesh)[0]));
      inst.back().highlight = hl;
      inst.back().vertex_colors = vc;
      colour_slot(*slot_material(it, mesh_slots(*it.mesh)[0]), inst.back());
      if (gouraud) solid_instance(inst.back(), it);
      axis_of(inst.size() - 1, it, *slot_material(it, mesh_slots(*it.mesh)[0]));  // (after Solid's: no parts for its one colour)
      if (!gouraud) baked_of(it, e, first_inst);  // (task 0197; Solid lights by its own formula)
      if (inst.back().surface) gather_see_through(it, first_inst, e);
      return;
    }
    for (const auto &part : e.parts) {  // (several materials: one instance per material's triangles)
      gpu::RasterInstance in = raster_instance(it, mesh, *slot_material(it, part[0]), mtex, env);
      note_material(*slot_material(it, part[0]));
      in.first_index = part[1];
      in.index_count = part[2];
      in.highlight = hl ? hl + part[1] / 3 : 0;  // (gl_PrimitiveID counts from the draw's first triangle)
      in.vertex_colors = vc;
      colour_slot(*slot_material(it, part[0]), in);
      if (gouraud) solid_instance(in, it);
      inst.push_back(in);
      axis_of(inst.size() - 1, it, *slot_material(it, part[0]));
    }
    for (size_t k = first_inst; k < inst.size(); k++)
      if (inst[k].surface) {
        gather_see_through(it, first_inst, e);
        break;
      }
    if (!gouraud) baked_of(it, e, first_inst);  // (task 0197; Solid lights by its own formula)
  };
  bool rows_whole = true;    // every drawn item has a row: no mesh left waiting or refused
  bool layout_same = false;  // every row is where the kept one was
  bool packed_see_same = false;
  uint64_t rows_copied = 0, rows_made = 0, see_copied = 0;
  /* Round 471: the gather, an item at a time. `by_rows`: an item whose key is its kept row's takes the row's instances
   * (and its see-through triangles while its job's key holds) instead of making them. The mesh is asked for either way:
   * that sends what moved and marks it drawn. */
  auto gather = [&](bool by_rows) {
    const std::vector<MaterialPtr> *last_materials = nullptr;
    uint64_t last_sum = 0;
    for (const DrawItem &listed : items) {
      if (!listed.mesh || listed.mesh->indices.empty()) continue;
      /* Round 519 (ADR 0146): a skinned mesh the card poses goes up as a skin and is sent its palette; one the card can't
       * hold (or draw from its posed buffer) is posed on the CPU, its vertices going up as any mesh's, and says so. */
      const DrawItem *chosen = &listed;
      int mesh;
      if (listed.skin) {
        std::string skin_err;
        mesh = skin_item_card_ok(listed) ? gpu_skin_mesh(listed, skin_err) : -1;
        if (mesh < 0) {
          skin_cpu_items.push_back(skin_item_cpu(listed));
          chosen = &skin_cpu_items.back();
          skin_cpu_items.back().skin_note = skin_err.empty() ? "a skinned mesh with see-through, baked or painted surfaces, posed on the CPU" : "a skinned mesh the card couldn't hold, posed on the CPU";
          skin_reason_ = skin_err.empty() ? std::string(skin_cpu_items.back().skin_note) : skin_err;
          prof_.skin_cpu++;
          mesh = gpu_mesh(*chosen->mesh, err, chosen->id);
        }
      }
      else mesh = gpu_mesh(*listed.mesh, err, listed.id);
      const DrawItem &it = *chosen;
      if (mesh < 0 && mesh_deferred_now_) {  // (round 458: left for a later frame's budget: not drawn now, not a refusal)
        keepable = false, rows_whole = false;
        continue;
      }
      ok = ok && mesh >= 0;
      if (mesh < 0) {
        rows_whole = false;
        continue;
      }
      GpuMesh &e = gpu_meshes_[it.mesh];
      if (const char *why = live_close_up_of(it, e, vp, p, eye, rt.height)) {
        close_up_why = why;
        return;
      }
      if (it.materials != last_materials || !last_materials) last_materials = it.materials, last_sum = materials_sum(it.materials);
      InstanceRows::Row r;
      r.key = instance_item_sum(it, last_sum) ^ ((uint64_t)(uint32_t)mesh + 1) * 0x9E3779B97F4A7C15ull;
      r.first = (uint32_t)inst.size();
      r.dep_first = (uint32_t)new_deps.size();
      cur_row = new_rows.size();
      row_items.push_back(&it);
      row_see.push_back(-1);
      const InstanceRows::Row *old = by_rows && cur_row < rows.rows.size() ? &rows.rows[cur_row] : nullptr;
      // Refresh see-through rows together so their periodic rebuilds only need one sort of the packed corners.
      if (old && old->keep && old->key == r.key &&
          (cache_verify_ || !instance_row_refresh_due(old->has_see ? 0 : cur_row, rows.last_gather_call, rows_elapsed))) {
        inst.insert(inst.end(), rows.inst.begin() + old->first, rows.inst.begin() + old->first + old->count);
        r.count = old->count, r.keep = true, r.has_see = old->has_see, r.approx = old->approx, r.caps = old->caps, r.approximated = old->approximated;
        add_notes(approx, r.approx);
        approximated += r.approximated + add_notes(approx, r.caps);
        new_deps.insert(new_deps.end(), rows.deps.begin() + old->dep_first, rows.deps.begin() + old->dep_first + old->dep_count);
        r.dep_count = old->dep_count;
        rows_copied++;
        if (r.has_see) {
          const SeeJob job = see_job_of(it, r.first, e);
          r.see_key = see_job_key(job);
          if (old->see_key == r.see_key) row_see[cur_row] = -2, see_copied++;
          else row_see[cur_row] = (int32_t)see_jobs.size(), see_jobs.push_back(job);
        }
        new_rows.push_back(std::move(r));
        continue;
      }
      /* Made again: what the item noted and whether it may be kept are the row's own. */
      const bool frame_keepable = keepable;
      const size_t axis0 = axis_parts.size();
      const uint64_t approximated0 = approximated;
      std::string frame_approx;
      frame_approx.swap(approx);
      row_caps.clear();
      keepable = true;
      gather_item(it, mesh, e);
      r.count = (uint32_t)inst.size() - r.first;
      r.dep_count = (uint32_t)new_deps.size() - r.dep_first;
      r.keep = keepable && axis_parts.size() == axis0 && tex_err.empty() && corner_err.empty();
      r.has_see = row_see[cur_row] >= 0;
      if (r.has_see) r.see_key = see_job_key(see_jobs[(size_t)row_see[cur_row]]);
      r.approx = approx, r.caps = row_caps, r.approximated = approximated - approximated0;
      approx.swap(frame_approx);
      add_notes(approx, r.approx);
      approximated += add_notes(approx, r.caps);
      keepable = frame_keepable && keepable;
      rows_made++;
      new_rows.push_back(std::move(r));
    }
    layout_same = by_rows && new_rows.size() == rows.rows.size();
    for (size_t k = 0; layout_same && k < new_rows.size(); k++) layout_same = new_rows[k].first == rows.rows[k].first && new_rows[k].count == rows.rows[k].count;
    see_through_run();  // (round 415: the see-through triangles of every item, on every thread)
    for (size_t k = 0; k < axis_parts.size(); k++) {  // (the parts after every drawn instance: no index moves)
      inst[axis_owner[k]].axis_parts[axis_parts[k].second] = (float)inst.size();
      inst.push_back(axis_parts[k].first);
    }
  };
  /* Round 458: the instance array of the last frame, when what it was made from is what this frame has. In verify mode
   * (the render cache's) the array is gathered anyway and compared: a difference is a stale picture. */
  InstanceKeep &keep = instance_keep_[slot];
  /* (The key is hashed only where it can be compared - a slot holding an array - or stored after a gather that could be kept:
   * a scene of baked or see-through frames pays nothing for it.) */
  uint64_t inst_key = 0;
  bool have_key = false;
  /* Round 506 (keep 3): the key's hash over every item is not made again when the items are the kept list under the generation
   * the slot's array was stored for (the list holds the items' words; the materials' versions are inside the scene hash that
   * kept it) and the key's global words are the same - they are read every frame. Verify mode hashes anyway and compares. */
  view_keeps::PerEditor &frame_keeps = keeps_;
  view_keeps::InstanceKeyKeep &ik = frame_keeps.instance_key[slot];
  const uint64_t items_gen = view_perf::on(view_perf::InstanceKey) ? view_keeps::gen_of(frame_keeps, &items) : 0;
  const uint64_t global_key = items_gen != 0 ? instances_global_key(env, opt) : 0;
  auto hash_items = [&] {
    view_perf::counters.item_hashes++;
    view_perf::Timed hash_time(view_perf::counters.instance_key_ms);
    return instances_key(items, env, opt);
  };
  if (keep.valid) {
    const bool held = items_gen != 0 && ik.valid && ik.key == keep.key && (view_perf::stale(view_perf::InstanceKey) || (ik.gen == items_gen && ik.global == global_key));
    if (held && !cache_verify_) view_perf::hit(view_perf::InstanceKey), inst_key = keep.key;
    else {
      view_perf::miss(view_perf::InstanceKey);
      inst_key = hash_items();
      if (held && inst_key != keep.key) note_render_cache_mismatch();  // (verify mode: the kept key was stale)
    }
    have_key = true;
  }
  const bool kept_ok = have_key && instance_keep_valid(keep, inst_key);
  const std::vector<gpu::RasterInstance> *insts = &inst;
  bool toon_maps = false, baked = false;
  bool by_rows = false;
  if (kept_ok && !cache_verify_) {
    /* (The key is confirmed for this list's generation: a list regathered with the same contents - a light edited, Solid and back -
     * has a new generation, and the record must follow it or every later frame hashes the items again.) */
    if (items_gen != 0) ik = {items_gen, global_key, inst_key, true};
    insts = &keep.inst;
    approx = keep.approx, approximated = keep.approximated, toon_maps = keep.toon_maps;
    instances_kept_++, prof_.instances_kept++;
    prof_.ms_gpu_instances += gather_timer.ms();  // (the key and the ids asked again: all of this frame's instance work)
  }
  else {
    /* Round 471: keep rows only while the card and shared inputs match, and no card ID has been released.
     * Round 662 (ADR 0160): after a full cycle without publishing rows, rebuild every row to refresh its resources. */
    const uint64_t rows_global = instances_global_key(env, opt) ^ (bounce_onto_lm ? 0x8000000000000000ull : 0);
    by_rows = rows.valid && rows.card == g && rows.global == rows_global && rows.ids_gen == card_ids_gen_ && rows_elapsed < kInstanceRowRefreshPeriod &&
              !instance_rows_off_for_test_;
    inst.reserve(items.size());
    gather(by_rows);
    if (close_up_why) return gpu_view_refuse(slot, close_up_why);
    if (by_rows && cache_verify_) {  // (verify mode: the same frame gathered whole, and the two compared)
      const std::vector<gpu::RasterInstance> rows_inst = std::move(inst);
      const std::vector<SeeTri> rows_see = std::move(see);
      inst.clear(), see.clear(), see_jobs.clear(), hl_bits.clear(), vcols.clear(), axis_parts.clear(), axis_owner.clear();
      new_rows.clear(), row_items.clear(), row_see.clear(), new_see.clear(), new_deps.clear(), tex_deps.clear(), tex_dep_seen.clear();
      approx.clear(), approximated = 0, keepable = true, rows_whole = true, rows_copied = rows_made = see_copied = 0, by_rows = false;
      gather(false);
      if (close_up_why) return gpu_view_refuse(slot, close_up_why);
      bool same = rows_inst.size() == inst.size() && rows_see.size() == see.size() &&
                  (inst.empty() || std::memcmp(inst.data(), rows_inst.data(), inst.size() * sizeof(gpu::RasterInstance)) == 0);
      for (size_t k = 0; same && k < see.size(); k++) same = see[k].key == rows_see[k].key && see[k].inst == rows_see[k].inst && see[k].prim == rows_see[k].prim;
      if (!same) note_render_cache_mismatch();  // (a kept row was stale)
    }
    instances_built_++, prof_.instances_built++;
    instance_rows_kept_ += rows_copied, prof_.instance_rows_kept += rows_copied;
    instance_rows_built_ += rows_made, prof_.instance_rows_built += rows_made;
    see_lists_kept_ += see_copied, prof_.see_lists_kept += see_copied;
    bool surface = false;
    for (const gpu::RasterInstance &in : inst) {
      toon_maps = toon_maps || (in.flags & gpu::RasterInstance::ToonMaps) != 0;
      baked = baked || in.baked;
      surface = surface || in.surface != 0;
    }
    /* (Byte for byte: raster_instance value-initialises each instance, so the padding is zero and a copy carries it along -
     * the instances are plain data. A compiler that left padding alone would show here as a false stale count.) */
    if (kept_ok && (inst.size() != keep.inst.size() || std::memcmp(inst.data(), keep.inst.data(), inst.size() * sizeof(gpu::RasterInstance)) != 0))
      note_render_cache_mismatch();  // (verify mode: the kept array was stale)
    keep.valid = false;
    if (ok && keepable && !baked && !surface && see_jobs.empty() && tex_err.empty() && corner_err.empty() && hl_bits.empty() && vcols.empty()) {
      if (!have_key) inst_key = hash_items();
      keep.card = g, keep.key = inst_key, keep.valid = true;
      ik = {items_gen, global_key, inst_key, items_gen != 0};
      keep.approx = approx, keep.approximated = approximated, keep.toon_maps = toon_maps;
      keep.textures.clear();
      for (const auto &[t, id] : tex_deps) keep.textures.emplace_back(std::weak_ptr<const Texture>(t), id);  // (weakly: a kept array doesn't hold a dropped texture alive)
      if (rows_copied) {  // (round 471: a copied row's textures were not asked for this frame - the rows' own lists, each texture once)
        keep.textures.clear();
        std::unordered_set<const Texture *> listed;
        for (const auto &dep : new_deps) {
          const TexturePtr t = dep.first.lock();
          if (!t || listed.insert(t.get()).second) keep.textures.push_back(dep);
        }
      }
      keep.meshes.clear();
      std::unordered_set<const RenderMesh *> seen;
      for (const DrawItem &it : items)
        if (it.mesh && !it.mesh->indices.empty() && seen.insert(it.mesh).second) keep.meshes.push_back({it.mesh, gpu_meshes_[it.mesh].id});
      keep.inst = std::move(inst);  // (this frame goes on with the kept one; a refusal later in it leaves the keep whole)
      insts = &keep.inst;
      if (card_instances_ == insts) card_instances_ = nullptr;  // (new contents at the old address: the card's copy is the old ones)
    }
    /* Round 471: this frame's rows for the next. The array itself is the rows' (the frame goes on with it) unless the
     * whole keep took it; when every row was a copy in its old place the last frame's array stands and the card, if it
     * still holds it, is not sent it again. */
    const bool recordable = ok && rows_whole && tex_err.empty() && corner_err.empty();
    if (recordable && rows.valid && rows.card == g && rows.see_frame_ok && !cache_verify_ && !instance_rows_off_for_test_ && !see_jobs.empty()) {
      ScopedTimer proof_timer;
      packed_see_same = fresh_see_matches_pack();
      ms_see += proof_timer.ms();
    }
    /* Invalidate the previous pack here, before replacing its rows, unless the new rows can use it. */
    if ((!by_rows || !see_jobs.empty() || !layout_same) && !packed_see_same) rows.see_frame_ok = false;
    const bool unchanged = by_rows && recordable && rows_made == 0 && layout_same && insts == &inst && rows.inst.size() == inst.size();
    rows.valid = false;
    if (recordable) {
      if (insts == &keep.inst) rows.inst = keep.inst;
      else if (!unchanged) rows.inst = std::move(inst);
      if ((insts == &keep.inst || !unchanged) && card_instances_ == &rows.inst) card_instances_ = nullptr;  // (new contents at the old address)
      if (insts == &inst) insts = &rows.inst;
      rows.rows = std::move(new_rows), rows.see = std::move(new_see), rows.deps = std::move(new_deps);
      rows.card = g, rows.global = rows_global, rows.ids_gen = card_ids_gen_, rows.valid = true;
      rows.last_gather_call = gpu_calls_;
    }
    prof_.ms_gpu_instances += std::max(0.0, gather_timer.ms() - ms_corners - ms_see);
  }
  prof_.ms_gpu_corners += ms_corners;
  if (ok && !tex_err.empty()) return gpu_view_refuse(slot, tex_err);
  if (ok && !corner_err.empty()) return gpu_view_refuse(slot, corner_err);
  if (!see.empty() && !g->can_draw_see_through()) return gpu_view_refuse(slot, "see-through surfaces (the card has no dual-source blending)");
  if (!see.empty() && opt.screen_door) return gpu_view_refuse(slot, "see-through surfaces drawn as a screen door");
  const bool want_hdr = rt.want_hdr && opt.shade == ShadeMode::Deferred;  // (task 0197: a camera's bloom reads it)
  /* Round 416 (ADR 0110): the camera's filters on the card, when the stack is one the card runs whole (render_camera
   * decided; filters_card_ok_) - their settings finished for this view: the vignette's aspect, the grading's exposure
   * gain and flags, the chromatic spread, the grain's cell and clock, the bloom's knee and gain. Neutral passes are
   * left out, as the CPU's return untouched. */
  /* Round 416 (ADR 0110): the camera's filters on the card when the stack is one the card runs whole (render_camera
   * decided: filters_card_ok_; card_post_passes finishes the settings for this view and says no to a stack it can't). */
  std::vector<PostPass> post;
  if (filters && filters_card_ok_ && opt.shade == ShadeMode::Deferred && g->can_draw_post() && !filters->card.empty())
    post = card_post_passes(*filters, rt, env, want_hdr, filters_pixel_scale_, filters_animate_, filters_time_);
  const bool post_on_card = !post.empty();
  const bool filters_on_cpu = filters && !filters->passes.empty() && !post_on_card && !filters_off_card_for_test_;  // (its own note in the status: not an approximation)
  /* (Round 414: the see-through pixels are marked "none" in the card's linear-light plane, as the CPU marks its own.) */
  if (want_hdr && !see.empty() && !g->can_draw_see_through_hdr()) return gpu_view_refuse(slot, "see-through surfaces over a picture kept in linear light (the card's pass couldn't be made)");
  if (baked && env.probes && env.probes->data && env.probes->data->probe_count() > kCardMaxProbes)
    return gpu_view_refuse(slot, "a probe volume of more than 262,144 probes");
  if (baked && env.light_volumes && env.light_volumes->voxels() > kCardMaxProbes)
    return gpu_view_refuse(slot, "Light Volumes of more than 262,144 voxels");  // (round 443)
  if (baked && !g->can_draw_baked()) return gpu_view_refuse(slot, "lightmaps or probes (the card has no geometry shaders)");
  if (toon_maps && !g->can_draw_toon_maps()) return gpu_view_refuse(slot, "toon maps (the card's toon pass couldn't be made)");
  gpu::RasterFrame fr;
  {
    ScopedTimer sort_timer;
    /* Reuse the last sorted corners if all row lists held, or freshly gathered lists and their corner sources match. */
    const bool see_same = rows.valid && rows.see_frame_ok && !see.empty() && rows.see_frame.size() == see.size() * 3 &&
                          ((by_rows && see_jobs.empty() && layout_same) || packed_see_same);
    rows.see_frame_ok = false;
    if (see_same) {
      fr.see_through.swap(rows.see_frame);
      fr.see_generation = rows.see_frame_generation;
      see_frames_kept_++;
    }
    else if (!see.empty()) {
      see_through_to_frame(see, fr.see_through);
      fr.see_generation = gpu_calls_;  // unique to this draw on the editor-owned raster
      rows.see_sources.clear();
      if (rows.valid && !cache_verify_ && !instance_rows_off_for_test_)
        for (size_t k = 0; k < rows.rows.size(); k++) {
          if (!rows.rows[k].see_count) continue;
          const InstanceRows::SeeSource source = corner_source_of(*row_items[k]);
          if (!source.serial) {
            rows.see_sources.clear();
            break;
          }
          rows.see_sources.push_back(source);
        }
    }
    ms_see += sort_timer.ms();
  }
  prof_.ms_gpu_see += ms_see;
  if (env.probes) {
    fr.probe_normal_bias = env.probes->normal_bias, fr.probe_view_bias = env.probes->view_bias;
    fr.probe_leak = env.probes->leak_reduction, fr.probe_live = env.probes->use_live;
  }
  if ((env.probes && env.probes->data) || env.light_volumes) gpu_probe_volume(env.probes ? env.probes->data : nullptr, env.light_volumes);  // (review 443: not only when this view is baked - the buffer is shared by every view's slot)
  fr.gi_specular_occlusion = env.gi ? env.gi->params.specular_occlusion : env.rt_specular_occlusion;
  fr.unity_brdf = env.unity_brdf;  // (round 405)
  fr.want_hdr = want_hdr;
  fr.highlight_bits = std::move(hl_bits);
  fr.slot = slot;
  fr.width = rt.width;
  fr.height = rt.height;
  if (splats) {  // (rounds 532, 557: this slot's own pass, so each view keeps its sorted orders; the card holds the splats and projects them)
    if (const char *why = scene_splats_to_card(*scene_, slot, rt.width, rt.height, v, p, env.view_transform, env.exposure, *g, fr))
      return gpu_view_refuse(slot, why);
  } else if (g->splat_set_key_held() && !scene_has_splats(*scene_)) g->release_splats();  // (the scene has none left: its card memory goes)
  std::memcpy(fr.view_proj, vp.m, 64);
  set3(fr.eye, eye);
  fr.shadow_size = env.shadow && env.shadow_light >= 0 ? env.shadow->size : 0;
  if (fr.shadow_size) {
    std::memcpy(fr.sun_view_proj, env.shadow->view_proj.m, 64);
    fr.shadow_light = env.shadow_light;
    fr.shadow_bias = env.shadow->bias;
    fr.shadow_fast = env.shadow->fast;
  }
  fr.cull_backfaces = opt.backface_culling;
  fr.shadowmask_distance = env.shadowmask_mode == 1 ? std::max(env.shadow_distance, 1e-3f) : 0.0f;  // (round 454)
  for (const RenderLight &l : env.lights) fr.lights.push_back(raster_light(l));
  fr.rt_shadows = rt_shadows_ && rt_shadows_available();  // (round 543)
  raster_world(fr, env, cam, scene_lights);
  if (render_clear_override_on_) fr.background = 0, fr.clear = render_clear_override_;  // (a transparent render's black / white pass: task 0195)
  fr.vertex_colors = std::move(vcols);  // (Solid's Weight Paint colours, or Vertex Color materials' - task 0537)
  if (gouraud) {  // (shade()'s ambient: the LightingEnv's own colours, whatever the world)
    fr.gouraud = true;
    set3(fr.sky, env.sky);
    set3(fr.equator, env.equator);
    set3(fr.ground, env.ground);
  }
  raster_world_map(fr, env, tex);
  for (const RenderProbe &p : env.reflection_probes) {  // (round 401: the reflection probes' maps on the card)
    gpu::RasterProbe g;
    set3(g.position, p.position), set3(g.box_min, p.box_min), set3(g.box_max, p.box_max);
    g.intensity = p.intensity, g.blend = p.blend, g.importance = p.importance, g.projection = p.projection ? 1 : 0;
    g.texture = p.map ? tex(p.map) : -1;
    g.levels = p.map ? (int)p.map->levels.size() - 1 : 0;
    if (g.texture >= 0) fr.probes.push_back(g);
  }
  gpu_forget_old_world(env);
  if (ok && !tex_err.empty()) return gpu_view_refuse(slot, tex_err);  // (the world's map too large for the card)
  ok = ok && raster_view_lut(*g, fr, env.view_transform, err);
  std::string cage_err;  // (a cage the card refuses is drawn by the CPU, as before)
  const bool cage = scene_full_call_ && edit_mode_ && ok && gpu_cage(*g, fr, cage_err);
  if (!cage_err.empty() && !cage_err_logged_) {
    Log::warn("The GPU view can't take the Edit Mode cage (%s): the CPU draws it", cage_err.c_str());
    cage_err_logged_ = true;
  }
  /* Task 0192: the Scene view's overlays with its picture, when the card draws at the view's full size. */
  const bool overlays = scene_full_call_ && scene_overlays_recorded_ && g->can_draw_overlays() && !overlays_off_gpu_for_test_;
  if (overlays) overlays_to_frame(fr);
  /* (Round 458: a kept array the card already holds - this slot's, set by its last frame and not replaced by another
   * view's since - isn't copied into it again.) */
  if (insts != card_instances_ || insts == &inst) {
    g->set_instances(*insts);
    card_instances_ = insts == &inst ? nullptr : insts;
  }
  /* The picture, and the planes later work reads: depth for picking and overlays, and for a camera's depth of field
   * when it has one; ids for picking (not in a view nobody picks in: task 0092). The colour comes straight into the
   * canvas when its rows are contiguous there, else through a buffer of the view's own size. */
  const bool contiguous = rt.stride == rt.width;
  if (!contiguous) gpu_color_.resize((size_t)rt.width * rt.height);
  const bool dof = cam && cam->dof && !cam->orthographic;
  int card_x = 0, card_y = 0;
  /* (Task 0193: the picture stays on the card - unless the CPU works on it afterwards: a camera's depth of field.) */
  const bool filtered = filters && !filters->passes.empty() && !post_on_card;  // (task 0197: the CPU's passes work on the picture afterwards; round 416: not when the card ran them)
  fr.post = std::move(post);
  const bool to_card = card_present_ && !dof && !filtered && card_view_at(rt, card_x, card_y);
  uint32_t *color = to_card ? nullptr : contiguous ? rt.color : gpu_color_.data();
  /* Task 0204: the Scene view's depth and ids stay on the card when the card draws its picture and overlays: a click, a
   * box select, the knife or a material drop asks for them (ensure_scene_planes), not every frame. Not in verify mode
   * (it compares the planes every frame), nor when the CPU draws the overlays (they test its depth). */
  if (scene_full_call_) scene_planes_slot_ = -1;
  const bool defer_planes = scene_full_call_ && &rt == &scene_rt_ && to_card && overlays && (!edit_mode_ || cage) && !dof && !filtered &&
                            !cache_verify_ && !gpu_split_readback_for_test_;
  const bool want_depth = !rt.depth.empty() && !defer_planes && (planes_wanted_ || dof || filtered),
             want_ids = !rt.ids.empty() && !defer_planes && (planes_wanted_ || filtered);
  float *depth = want_depth ? rt.depth.data() : nullptr;
  uint32_t *ids = want_ids ? rt.ids.data() : nullptr;
  /* Task 0160 (ADR 0051): the frame and its copies out in one submission, one wait (the split path kept for the test
   * that checks the picture is the same). Task 0204: with nothing to copy back the frame is left running on the card
   * while the editor goes on (the present, or the next use of the card, waits for it). */
  const bool nothing_back = !color && !depth && !ids && !(want_hdr && !post_on_card);  // (round 416: the card's filters read the linear light there; nothing comes back for them)
  if (ok && gpu_frame_snapshot_on_ && &rt == &scene_rt_)  // (task 0537: tests read the packings; before see_through is moved)
    gpu_frame_snapshot_ = {*insts, fr.vertex_colors, fr.see_through};
  bool meshes_swept = false;
  // Traced shadows keep the post-draw order because retiring a mesh invalidates their top-level structure.
  if (ok && defer_planes && nothing_back && !fr.rt_shadows && gpu_calls_ % 64 == 0) {
    const uint64_t budget = gpu_mesh_budget(g->info());
    if (gpu_mesh_bytes_ <= budget) {
      /* The gather has marked current meshes. Retire old IDs before submission so removal need only settle prior work.
       * The published row generation still describes this gather, so later gathers revalidate after the sweep. */
      gpu_sweep_meshes(budget);
      meshes_swept = true;
    }
  }
  if (ok) {
    ScopedTimer render_timer;
    if (gpu_split_readback_for_test_) ok = g->render(fr, &err) && g->read_back(slot, color, depth, ids, &err);
    else if (nothing_back) ok = g->render_async(fr, &err);
    else ok = g->render_read(fr, color, depth, ids, &err);
    prof_.ms_gpu_render += render_timer.ms();
  }
  if (splats) scene_splats_release_keep(slot);  // (the frame is written: the static set's host copy is no longer needed)
  if (ok && rows.valid && !fr.see_through.empty()) {
    rows.see_frame = std::move(fr.see_through);
    rows.see_frame_generation = fr.see_generation;
    rows.see_frame_ok = true;
  }
  if (ok && defer_planes) scene_planes_slot_ = slot, scene_planes_w_ = rt.width, scene_planes_h_ = rt.height;
  if (ok) {  // (task 0204: the card's times of the frames left running that finished meanwhile)
    const gpu::RasterTimes at = g->take_async_times();
    prof_.ms_gpu_shadow += at.shadow, prof_.ms_gpu_gbuffer += at.gbuffer, prof_.ms_gpu_lighting += at.lighting;
  }
  if (ok) {
    const gpu::RasterTimes t = g->times();  // (task 0159: the card's own time in each pass, for the Profiler)
    prof_.ms_gpu_shadow += t.shadow, prof_.ms_gpu_gbuffer += t.gbuffer, prof_.ms_gpu_lighting += t.lighting;
    prof_.ms_gpu_readback += std::max(0.0, t.submit_wall - t.total);  // (the submission's wall time beyond the passes: the copies out and the fence wait; without timestamps the whole submission)
  }
  gpu_forget_meshes(meshes_swept);
  if (!ok) {
    /* Any error: this frame on the CPU, and the GPU set aside until Viewport Device is chosen again. */
    Log::warn("The GPU view failed (%s): drawing on the CPU", err.c_str());
    gpu_view_error_ = err;
    gpu_slot_reason_[slot] = gpu_view_reason_ = "a GPU error";
    gpu_slot_approx_[slot].clear();
    gpu_view_drop();
    prof_.gpu_fallbacks++;
    return false;
  }
  gpu_slot_gen_[slot]++;
  if (to_card) {  // (transparent where its picture shows: what is drawn over it here keeps its coverage, Color::over)
    for (int y = 0; y < rt.height; y++) std::fill(rt.color + (size_t)y * rt.stride, rt.color + (size_t)y * rt.stride + rt.width, 0u);
    card_views_.push_back({slot, card_x, card_y});
  }
  for (int y = 0; !to_card && !contiguous && y < rt.height; y++)
    std::memcpy(rt.color + (size_t)y * rt.stride, &gpu_color_[(size_t)y * rt.width], (size_t)rt.width * 4);
  if (!read_linear_light(rt, slot, want_hdr && !post_on_card, env)) return false;  // (task 0197: after the colour - it encodes it again; round 416: not when the card's filters used it)
  rt.filters_on_card = post_on_card;
  if (post_on_card) prof_.filters_on_card++;
  gpu_slot_reason_[slot].clear();
  gpu_slot_approx_[slot] = approx;  // (round 414)
  gpu_slot_filters_cpu_[slot] = filters_on_cpu;  // (round 416)
  prof_.gpu_approximated += approximated;
  gpu_view_reason_.clear();
  prof_.gpu_views++;
  if (scene_gpu_call_) scene_on_gpu_ = true;
  cage_on_gpu_ = cage_on_gpu_ || cage;
  prof_.gpu_cage_frames += cage ? 1 : 0;
  overlays_on_gpu_ = overlays_on_gpu_ || overlays;
  prof_.gpu_overlay_frames += overlays ? 1 : 0;
  return true;
}

/* Task 0204: the Scene view's depth and ids, left on the card by its last frame, copied into scene_rt_ before the CPU
 * reads them (picking, box select, the knife, a material drop). Once a frame at most: they stay until the next frame. */
void Editor::ensure_scene_planes() {
  if (scene_planes_slot_ < 0) return;
  const int slot = scene_planes_slot_;
  scene_planes_slot_ = -1;
  RenderTarget &rt = scene_rt_;
  /* (Still the Scene view's slot, at the size it drew: else the target's own planes are newer than the card's.) */
  if (gpu_slot_rt_[slot] != &rt || gpu_slot_win_[slot] != active_window_ || scene_planes_w_ != rt.width || scene_planes_h_ != rt.height) return;
  std::string err;
  if (gpu_view_ && rt.depth.size() == (size_t)rt.width * rt.height &&
      gpu_view_->read_back(slot, nullptr, rt.depth.data(), rt.ids.size() == rt.depth.size() ? rt.ids.data() : nullptr, &err))
    return;
  /* (No card, or it failed: nothing is picked rather than a stale pick.) */
  std::fill(rt.depth.begin(), rt.depth.end(), 1.0f);
  std::fill(rt.ids.begin(), rt.ids.end(), 0u);
  if (!err.empty()) Log::warn("The Scene view's depth couldn't come back from the GPU: %s", err.c_str());
}

/* Task 0197: the picture in linear light into the target, as Renderer3D's begin() and deferred pass fill it ("none",
 * x -1, where the card's pass kept none), or the target's let go when not wanted (as Renderer3D clears it). */
bool Editor::read_linear_light(RenderTarget &rt, int slot, bool want, const LightingEnv &env) {
  if (!want) {
    rt.hdr.clear();
    return true;
  }
  const size_t px = (size_t)rt.width * rt.height;
  gpu_hdr_scratch_.resize(px * 4);
  std::string err;
  if (!gpu_view_->read_hdr(slot, gpu_hdr_scratch_.data(), &err)) {  // (any error: as gpu_view_draw's own - the card set aside)
    Log::warn("The GPU view couldn't read its linear light back (%s): drawing on the CPU", err.c_str());
    gpu_view_error_ = err;
    gpu_slot_reason_[slot] = gpu_view_reason_ = "a GPU error";
    gpu_slot_approx_[slot].clear();
    gpu_view_drop();
    prof_.gpu_fallbacks++;
    return false;
  }
  rt.hdr.resize(px);
  rt.hdr_view_transform = env.view_transform;
  rt.hdr_exposure = env.exposure;
  /* Where nothing was lit: "none", or 0 in a transparent render's black and white passes (render_view fills 0 there:
   * no light for bloom in either). Where lit: the colour as the CPU encodes its own linear light, bit for bit, so the
   * passes that check a pixel still holds its linear light (colour grading's exposure, bloom) find it does. */
  const Vec3 none = render_clear_override_on_ ? Vec3(0.0f) : Vec3(-1.0f, 0.0f, 0.0f);
  const float *f = gpu_hdr_scratch_.data();
  JobSystem::global().parallel_for(rt.height, 16, [&](int64_t y0, int64_t y1) {
    for (int64_t y = y0; y < y1; y++) {
      Vec3 *h = rt.hdr.data() + (size_t)y * rt.width;
      uint32_t *c = rt.color + (size_t)y * rt.stride;
      const float *row = f + (size_t)y * rt.width * 4;
      int run = -1;  // (the first of the current run of lit pixels)
      for (int x = 0; x <= rt.width; x++) {
        const bool lit = x < rt.width && row[x * 4] >= 0.0f;
        if (lit) h[x] = Vec3(row[x * 4], row[x * 4 + 1], row[x * 4 + 2]);
        else if (x < rt.width) h[x] = none;
        if (lit && run < 0) run = x;
        if (lit || run < 0) continue;
        display::encode_span(&h[run].x, c + run, (size_t)(x - run), env.view_transform, env.exposure);
        run = -1;
      }
    }
  });
  return true;
}

/* Task 0193: whether the card presents the window drawing now (it is open, wanted, and its swapchain attached - made
 * here the first time), and its views for this frame forgotten. */
void Editor::begin_card_frame() {
  card_views_.clear();
  card_present_ = false;
  if (card_present_for_test_) {
    card_present_ = gpu_view_wanted() && card_present_pref_ && gpu_view() != nullptr;
    return;
  }
  /* (Verify mode compares each cached picture with a fresh one: a hole the card fills would always compare equal.) */
  const bool want = gpu_view_wanted() && card_present_pref_ && !headless_ && window_ && !card_off_ && !cache_verify_;
  if (!want) return card_detach();
  gpu::Raster *g = gpu_view();
  if (g && (card_win_ >= 0 || card_attach(*g))) card_present_ = true;
}

/* The card's swapchain on this window (false, and the system shows it from now on, when the card can't). */
bool Editor::card_attach(gpu::Raster &g) {
  std::string err;
  card_win_ = g.attach_window(platform::native_display(window_), platform::native_handle(window_), &err);
  present_all_ = true;
  if (card_win_ >= 0) {
    Log::info("The card presents this window (%s)", g.info().name.c_str());
    return true;
  }
  card_off_ = true;
  card_reason_ = err.empty() ? "the card can't present this window" : err;
  Log::info("This window is shown by the system: %s", card_reason_.c_str());
  return false;
}

/* This window no longer presented by the card (the setting, the device): its swapchain let go, so the system's present
 * reaches the window, all of it the next time. */
void Editor::card_detach() {
  if (card_win_ < 0) return;
  if (gpu_view_) gpu_view_->detach_window(card_win_);
  card_win_ = -1;
  present_all_ = true;
  scene_cache_.key = game_cache_.key = 0;  // (pictures that were the card's)
}

/* The card may present the windows again (Viewport Device or `viewport present card` chosen again). */
void Editor::card_retry() {
  card_off_ = false, card_reason_.clear();
  for (auto &w : windows_) w->card_off = false, w->card_reason.clear();
}

/* Where a view drawing into `rt` sits in the window, when rt is a full-size part of the window's canvas (a scaled or
 * separate target is read back as before). */
bool Editor::card_view_at(const RenderTarget &rt, int &x, int &y) const {
  if (!rt.color || fb_.pixels.empty() || rt.stride != fb_.width) return false;
  const uint32_t *base = fb_.pixels.data();
  if (rt.color < base || rt.color >= base + fb_.pixels.size()) return false;
  const size_t off = (size_t)(rt.color - base);
  x = (int)(off % (size_t)fb_.width), y = (int)(off / (size_t)fb_.width);
  return x + rt.width <= fb_.width && y + rt.height <= fb_.height;
}

/* Presenting through the card failed: the system shows this window from now on, every view drawn again for it. */
void Editor::card_present_failed(const std::string &why) {
  Log::warn("The card can't present this window (%s): the system shows it", why.c_str());
  card_off_ = true;
  card_reason_ = why;
  if (gpu_view_ && card_win_ >= 0) gpu_view_->detach_window(card_win_);
  card_win_ = -1;
  scene_cache_.key = game_cache_.key = 0;  // (their pictures were the card's)
  present_all_ = true;
  ui_.redraw = true;
}

/* The card set aside or made again: no window is attached to it any more (each attaches again when it draws). */
void Editor::card_forget_windows() {
  card_win_ = -1, card_present_ = false;
  card_views_.clear(), card_views_shown_.clear();
  for (auto &w : windows_) w->card_win = -1, w->card_present = false, w->card_views.clear(), w->card_views_shown.clear();
  scene_cache_.key = game_cache_.key = 0;
  present_all_ = true;
}

/* The window as shown: the card's frame when it shows views, else the canvas (screenshots). */
std::vector<uint32_t> Editor::window_pixels() {
  if (card_views_shown_.empty() || !gpu_view_) return fb_.pixels;
  std::vector<uint32_t> out(fb_.pixels.size());
  std::string err;
  if (gpu_view_->compose_read(fb_.pixels.data(), fb_.width, fb_.height, card_views_shown_, out.data(), &err)) return out;
  Log::warn("The window's picture couldn't be read from the card (%s)", err.c_str());
  return fb_.pixels;
}

bool Editor::card_frame_for_test(std::vector<uint32_t> &out) {
  if (!gpu_view_) return false;
  out.resize(fb_.pixels.size());
  std::string err;
  return gpu_view_->compose_read(fb_.pixels.data(), fb_.width, fb_.height, card_views_, out.data(), &err);
}

/* The card set aside (an error): what was kept there is forgotten with it, so a card opened again - perhaps at the
 * same address - gets everything again. */
void Editor::gpu_view_drop() {
  scene_planes_slot_ = -1;  // (task 0204: the card's planes go with it)
  card_forget_windows();  // (task 0193)
  gpu_meshes_.clear();
  mesh_owner_shown_.clear();
  gpu_textures_.clear();
  for (InstanceKeep &k : instance_keep_) k.valid = false;  // (round 458: their card ids went with it)
  for (InstanceRows &r : instance_rows_) r.valid = false, r.see_frame_ok = false;  // (round 471)
  card_ids_gen_++;
  card_instances_ = nullptr;
  gpu_corners_.clear();  // (round 415: the blocks went with the card)
  gpu_corner_floats_ = 0;
  for (std::string &a : gpu_slot_approx_) a.clear();
  for (bool &f : gpu_slot_filters_cpu_) f = false;  // (round 414: nothing is approximated on a card that isn't drawing)
  gpu_world_tex_ = nullptr;
  gpu_mesh_bytes_ = 0;
  gpu_cage_v_.clear();
  gpu_cage_e_.clear();
  gpu_cage_owner_ = nullptr;
  gpu_cage_edges_key_ = 0;
  gpu_lightmaps_.clear();  // (task 0197: a card opened again gets the pages and the probe volume again)
  gpu_probe_key_ = 0;
  scene_on_gpu_ = false;
  gpu_view_.reset();
}

/* The elements of `now` that differ from `before`, as (first, count) runs, runs closer than 64 joined. False when the
 * sizes differ (everything goes). */
template <class T>
static bool changed_runs(const std::vector<T> &now, const std::vector<T> &before, std::vector<std::pair<uint32_t, uint32_t>> &out) {
  out.clear();
  if (now.size() != before.size()) return false;
  for (uint32_t i = 0; i < (uint32_t)now.size(); i++) {
    if (std::memcmp(&now[i], &before[i], sizeof(T)) == 0) continue;
    if (!out.empty() && i <= out.back().first + out.back().second + 64) out.back().second = i + 1 - out.back().first;
    else out.push_back({i, 1});
  }
  return true;
}

/* What the cage's edge colours depend on (cage_edge_color), hashed as scene_view_key hashes the selection. */
uint64_t Editor::cage_edges_key(const Mesh &m) const {
  uint64_t h = kFnvBasis;
  auto mix = [&](const void *p, size_t n) { h = mix_bytes(h, p, n); };
  const uint64_t head[6] = {m.uid.v, m.topology_serial(), (uint64_t)elem_, (uint64_t)ngon_mode_, ngon_mode_ ? m.version : 0, ngon_mode_ ? m.deform_version : 0};
  mix(head, sizeof(head));
  mix(vert_sel_.data(), vert_sel_.size());
  uint64_t es = edge_sel_.size();  // order-free: the set's iteration order isn't stable
  for (uint64_t k : edge_sel_) es += (k * 0x9E3779B97F4A7C15ull) ^ (k >> 31);
  mix(&es, 8);
  return h;
}

/* Task 0100: the Edit Mode cage for the card - the edges and vertex dots render_overlays would draw, their colours by
 * its rules - sent as only what changed since the last frame (a drag moves a few vertices; a click recolours a few). */
bool Editor::gpu_cage(gpu::Raster &g, gpu::RasterFrame &fr, std::string &err) {
  GameObject *obj = edit_object();
  if (!obj || !edit_mesh_ptr() || !*edit_mesh_ptr() || !g.can_draw_cage()) return false;
  const Mesh &m = **edit_mesh_ptr();
  const Mat4 &w = obj->world_matrix();
  vert_sel_.resize(m.vert_count(), 0);
  if (ngon_mode_) ngon_cache(m);
  const bool dots = elem_ == EditElement::Vertex, face_dots = elem_ == EditElement::Face;
  if (gpu_cage_owner_ != &g) {  // (a card opened again holds nothing yet)
    gpu_cage_v_.clear();
    gpu_cage_e_.clear();
    gpu_cage_verts_key_ = 0;
    gpu_cage_owner_ = &g;
  }
  /* Task 0205: the vertices again only when what they are worked out from changed (a frame that only redraws - an orbit,
   * the views drawn again - sends nothing and builds nothing: on 500k faces that was 3 ms a frame). */
  uint64_t vkey = kFnvBasis;
  {
    const uint64_t head[6] = {m.uid.v, m.version, m.deform_version, (uint64_t)elem_, (uint64_t)m.vert_count(), (uint64_t)ngon_mode_};
    vkey = mix_bytes(vkey, head, sizeof(head));
    vkey = mix_bytes(vkey, w.m, sizeof(w.m));
    if (dots) vkey = mix_bytes(vkey, vert_sel_.data(), vert_sel_.size());
    if (face_dots) vkey = mix_bytes(vkey, face_sel_.data(), face_sel_.size());
  }
  const bool verts_same = vkey == gpu_cage_verts_key_ && gpu_cage_v_.size() >= m.vert_count();
  std::vector<gpu::CageVertex> v;
  if (!verts_same) {
    /* Task 0205: Face mode's dots go after the mesh's vertices, kept on the card with them (they were worked out and
     * sent again every frame: on 500k faces, 10 ms of it). */
    std::vector<Vec3> fpos;
    std::vector<uint32_t> fcol;
    if (face_dots) edit_face_dots(m, w, fpos, fcol);
    prof_.gpu_cage_vert_builds++;
    v.resize(m.vert_count() + fpos.size());
    JobSystem::global().parallel_for((int64_t)m.vert_count(), 4096, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++) {
        const Vec3 p = w.point(m.positions[(size_t)i]);
        v[(size_t)i] = {{p.x, p.y, p.z}, dots ? cage_dot_color((size_t)i) : 0u};
      }
    });
    for (size_t i = 0; i < fpos.size(); i++) v[m.vert_count() + i] = {{fpos[i].x, fpos[i].y, fpos[i].z}, fcol[i]};
  }
  /* The edges' colours follow the selection, the topology (its seams), the mode, and in N-gon mode the shape (which
   * edges lie inside a flat region): worked out again only when one of them changed. */
  const uint64_t key = cage_edges_key(m);
  const bool edges_same = key == gpu_cage_edges_key_ && gpu_cage_e_.size() == m.edge_cache().size();
  std::vector<gpu::CageEdge> e;
  if (!edges_same) {
    const auto &edges = m.edge_cache();
    e.resize(edges.size());
    JobSystem::global().parallel_for((int64_t)e.size(), 4096, [&](int64_t a, int64_t b) {
      for (int64_t i = a; i < b; i++) {
        const auto &ed = edges[(size_t)i];
        e[(size_t)i] = {ed.first, ed.second, cage_edge_color(m, ed.first, ed.second), 0};
      }
    });
  }
  std::vector<std::pair<uint32_t, uint32_t>> vr, er;
  const bool vpart = verts_same || changed_runs(v, gpu_cage_v_, vr), epart = edges_same || changed_runs(e, gpu_cage_e_, er);
  uint64_t bytes = 0;
  for (const auto &r : vr) bytes += (uint64_t)r.second * sizeof(gpu::CageVertex);
  for (const auto &r : er) bytes += (uint64_t)r.second * sizeof(gpu::CageEdge);
  bytes += vpart ? 0 : v.size() * sizeof(gpu::CageVertex);
  bytes += epart ? 0 : e.size() * sizeof(gpu::CageEdge);
  if ((!verts_same && !g.set_cage_vertices(v, vpart ? &vr : nullptr, &err)) || (!edges_same && !g.set_cage_edges(e, epart ? &er : nullptr, &err))) {
    gpu_cage_owner_ = nullptr;  // (what the card holds is unknown: everything again next time)
    gpu_cage_edges_key_ = gpu_cage_verts_key_ = 0;
    return false;
  }
  prof_.gpu_cage_bytes += bytes;
  if (!verts_same) gpu_cage_v_ = std::move(v);
  gpu_cage_verts_key_ = vkey;
  if (!edges_same) gpu_cage_e_ = std::move(e);
  gpu_cage_edges_key_ = key;
  if (face_dots) prof_.gpu_face_dot_frames++;  // task 0192: Face mode's dots over the cage (task 0205: the cage's vertices after the mesh's)
  fr.cage = true;
  fr.cage_bias = kCageBias;
  fr.cage_point_radius = dots ? cage_dot_radius() : face_dots ? ui_.px(ngon_mode_ ? 2.5f : 2.0f) : 0.0f;  // (edit_face_dots' radii, at this frame's scale)
  fr.cage_point_first = face_dots ? (uint32_t)m.vert_count() : 0u;
  return true;
}

/* Round 543 (task 0523): the views can trace their shadows - the card is open and its device has ray queries. */
bool Editor::rt_shadows_available() const { return gpu_view_ && gpu_view_->can_trace_shadows(); }
/* Round 543: for the windowed check's rows - how many structures the traced shadows built so far, and the host's time to
 * record the last frame's builds (the card's time to run them is inside the frame's own). */
void Editor::print_rt_shadow_stats() const {
  if (!rt_shadows_ || !gpu_view_) return;
  const gpu::RtShadowStats s = gpu_view_->rt_shadow_stats();
  std::printf("    traced shadows: %s; %llu top-level and %llu bottom-level builds so far, the last frame's recorded in %.3f ms\n",
              gpu_view_->can_trace_shadows() ? "on" : "not available (the shadow map)", (unsigned long long)s.tlas_builds,
              (unsigned long long)s.blas_builds, s.last_build_ms);
}
void Editor::set_rt_shadows(bool on) {
  rt_shadows_ = on;
  save_prefs();
  scene_cache_.key = game_cache_.key = 0;  // (the views' kept pictures had the other shadows)
}

}  // namespace bl
