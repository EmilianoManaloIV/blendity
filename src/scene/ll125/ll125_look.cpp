// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_look.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>

namespace bl::ll125 {
namespace {

// LookFeature order. B requests verified existing baked data, N a native probe,
// - deliberately leaves the feature unmapped. No row grants runtime support.
constexpr std::string_view routes[] = {
    "-------------", // unknown
    "NNNNNNNNNNNNN", // Blendity reference
    "B--N-NN------", // Unity Built-in
    "BN-N-NNNNNNNN", // Unity URP
    "BNNNNNNNNNNNN", // Unity HDRP
    "N-NNNNNNNNNNN", // Unreal Lumen
    "BNNNNNNNNNNNN", // Unreal Static
    "N--NNNNNNNN--", // Unreal Path
    "BN-NNNNNNN-N-", // Godot Forward+
    "B--N-NNN---N-", // Godot Mobile
    "---N-NNN-----", // Godot Compatibility
    "N--NNNNN-NN--", // Blender EEVEE
    "N--NNNNN-NN--", // Blender Cycles
};
constexpr const char *fallbacks[] = {
    "Keep local lighting and verify a native bake or live lights",
    "Skip ambient occlusion and report lost shading",
    "Use existing shadows without contact detail",
    "Keep local reflections and request probe recapture",
    "Skip volumetrics and report missing scattering",
    "Keep the local world and match the sky manually",
    "Lock exposure manually before recapture",
    "Request scene-linear images before tone mapping",
    "Disable the LUT on both capture copies",
    "Recapture both views with deep focus",
    "Recapture both views without motion blur",
    "Recapture both views without bloom",
    "Recapture both views without vignette",
};
static_assert(std::size(routes) == static_cast<unsigned>(LookProfile::BlenderCycles) + 1);
static_assert(std::size(fallbacks) == static_cast<unsigned>(LookFeature::Vignette) + 1);

bool known(LookProfile profile)
{
    return profile > LookProfile::Unknown && profile <= LookProfile::BlenderCycles;
}

bool valid_id(const std::string &s)
{
    return !s.empty() && s.size() <= 128 &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= 33 && c <= 126; });
}

bool valid_camera(const LookCapture &c)
{
    const auto &[x, y, w, h] = c.crop;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || w > c.width || h > c.height ||
        x > c.width - w || y > c.height - h)
        return false;
    for (double v : {c.near_m, c.far_m, c.lens, c.sensor_mm, c.pixel_aspect, c.shift_x, c.shift_y})
        if (!std::isfinite(v)) return false;
    if (c.near_m <= 0 || c.far_m <= c.near_m || c.lens <= 0 || c.pixel_aspect <= 0 ||
        c.eye < LookEye::Mono || c.eye > LookEye::Right)
        return false;
    return (c.projection == LookProjection::Perspective && c.sensor_mm > 0) ||
           (c.projection == LookProjection::Orthographic && c.sensor_mm == 0);
}

} // namespace

LookPolicy look_policy(LookProfile profile, LookFeature feature)
{
    const auto i = static_cast<unsigned>(feature);
    if (!known(profile) || i >= std::size(fallbacks))
        return {LookRoute::Unsupported, "Keep local settings and request a known profile and feature"};
    const auto row = routes[static_cast<unsigned>(profile)];
    const char route = i < row.size() ? row[i] : '-';
    return {route == 'N' ? LookRoute::VerifyNative :
            route == 'B' ? LookRoute::VerifyBaked : LookRoute::Unsupported, fallbacks[i]};
}

std::string_view look_sampling_policy(LookProfile profile)
{
    // Exactly one measured Mansion policy. Compare the complete canonical records,
    // including JSON types, so absent, null and numeric seeds cannot alias each other.
    using P = LookProfile;
    if (profile == P::Blendity)
        return R"json({"exposure_ev":0,"eye":"Mono","policy":"center1-ev0-v1","profile":"Blendity",)json"
               R"json("sampler":{"algorithm":"path-center","samples":1,"seed":1,"seed_state":"applied"},)json"
               R"json("scene":"mansion","settings":{"algorithm":"path-center","aperture_radius_m":0,)json"
               R"json("backend":"Embree","clamp_indirect":10,"denoise":"off","device":"CPU","engine":"Path",)json"
               R"json("focus_distance_m":10,"guiding_updates":0,"height":1080,"jitter":"center","max_bounces":4,)json"
               R"json("samples":1,"seed":1,"seed_rule":"pcg_hash(pixel*9781+sample*6271+1)","target":1,)json"
               R"json("width":1920},"version":2,"view":"Standard-sRGB"})json";
    if (profile == P::UnityUrp)
        return R"json({"exposure_ev":0,"eye":"Mono","policy":"center1-ev0-v1","profile":"UnityUrp",)json"
               R"json("sampler":{"algorithm":"urp-center","samples":1,"seed":null,"seed_state":"inapplicable"},)json"
               R"json("scene":"mansion","settings":{"antialiasing":"None","gain":1,"hdr":true,"msaa":1,)json"
               R"json("order":"gain,clamp01,sRGB,round8","passFormat":"R32G32B32A32_SFloat",)json"
               R"json("postProcessing":false,"quality":"Ultra","renderScale":1,"volumePostExposure":0,)json"
               R"json("volumeStack":"None"},"version":2,"view":"Standard-sRGB"})json";
    return {};
}

LookSamplingResult compare_look_sampling(std::string_view reference, std::string_view destination)
{
    if (reference == look_sampling_policy(LookProfile::Blendity) &&
        destination == look_sampling_policy(LookProfile::UnityUrp))
        return LookSamplingResult::ControlsOnly;
    return LookSamplingResult::Invalid;
}

bool valid_look(const LookCapture &c)
{
    if (c.version != 1 || !known(c.profile) || !valid_camera(c) || !std::isfinite(c.exposure_ev))
        return false;
    for (auto id : {&c.build, &c.hardware, &c.image, &c.scene, &c.revision, &c.camera, &c.pose,
                    &c.color_space, &c.view, &c.quality, &c.jitter, &c.denoise})
        if (!valid_id(*id)) return false;
    if (c.output != LookOutput::Display &&
        !(c.output == LookOutput::Linear && c.view == "identity"))
        return false;
    return c.filters.size() <= 32 && std::all_of(c.filters.begin(), c.filters.end(), valid_id);
}

LookMismatch compare_look(const LookCapture &a, const LookCapture &b)
{
    using M = LookMismatch;
    if (!valid_look(a) || !valid_look(b)) return M::Invalid;
    if (a.scene != b.scene || a.revision != b.revision) return M::Scene;
    if (a.frame != b.frame || a.time_us != b.time_us) return M::Time;
    if (a.width != b.width || a.height != b.height || a.crop != b.crop) return M::Crop;
    if (a.eye != b.eye) return M::Eye;
    if (a.camera != b.camera || a.pose != b.pose || a.projection != b.projection ||
        a.near_m != b.near_m || a.far_m != b.far_m || a.lens != b.lens ||
        a.sensor_mm != b.sensor_mm || a.pixel_aspect != b.pixel_aspect ||
        a.shift_x != b.shift_x || a.shift_y != b.shift_y)
        return M::Camera;
    if (a.output != b.output || a.color_space != b.color_space || a.view != b.view)
        return M::Output;
    if (a.exposure_ev != b.exposure_ev) return M::Exposure;
    if (a.filters != b.filters) return M::Filters;
    if (a.seed != b.seed || a.quality != b.quality || a.jitter != b.jitter || a.denoise != b.denoise)
        return M::Sampling;
    return M::Match;
}

} // namespace bl::ll125
