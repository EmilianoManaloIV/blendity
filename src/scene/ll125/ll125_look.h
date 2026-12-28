// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bl::ll125 {

enum class LookProfile {
    Unknown, Blendity, UnityBuiltin, UnityUrp, UnityHdrp, UnrealLumen, UnrealStatic,
    UnrealPath, GodotForwardPlus, GodotMobile, GodotCompatibility, BlenderEevee, BlenderCycles
};
enum class LookEye { Unknown, Mono, Left, Right };
enum class LookProjection { Unknown, Perspective, Orthographic };
enum class LookOutput { Unknown, Linear, Display };

// Complete applied settings only. See ADR 0216 for canonical IDs and stage ordering.
struct LookCapture {
    int version = 0;
    LookProfile profile = LookProfile::Unknown;
    std::string build, hardware, image, scene, revision, camera, pose;
    std::int64_t frame = 0, time_us = 0;
    std::uint64_t seed = 0;
    int width = 0, height = 0;
    std::array<int, 4> crop{}; // Top-left x, y, width, height, half-open.
    LookEye eye = LookEye::Unknown;
    LookProjection projection = LookProjection::Unknown;
    double near_m = 0, far_m = 0;
    double lens = 0, sensor_mm = 0; // Focal length in mm or ortho width in m (sensor zero).
    double pixel_aspect = 0, shift_x = 0, shift_y = 0;
    LookOutput output = LookOutput::Unknown;
    double exposure_ev = 0;
    std::string color_space, view;
    std::vector<std::string> filters;
    std::string quality, jitter, denoise;
};

enum class LookMismatch {
    Match, Invalid, Scene, Time, Crop, Eye, Camera, Output, Exposure, Filters, Sampling
};
bool valid_look(const LookCapture &capture);
LookMismatch compare_look(const LookCapture &a, const LookCapture &b);

// V2 sampler evidence is separate from a complete v1 LookCapture. These records
// are canonical JSON from the frozen pilot. A controls check never grants Match.
enum class LookSamplingResult { Invalid, ControlsOnly };
std::string_view look_sampling_policy(LookProfile profile);
LookSamplingResult compare_look_sampling(std::string_view reference, std::string_view destination);

enum class LookFeature {
    Indirect, AmbientOcclusion, ContactShadows, Reflections, Volumetrics, Sky,
    Exposure, ToneMapping, Lut, DepthOfField, MotionBlur, Bloom, Vignette
};
enum class LookRoute { Unsupported, VerifyNative, VerifyBaked };
struct LookPolicy {
    LookRoute route;
    const char *fallback;
};
LookPolicy look_policy(LookProfile profile, LookFeature feature);

} // namespace bl::ll125
