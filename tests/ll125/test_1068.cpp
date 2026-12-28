// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_look.h"

namespace {
using namespace bl::ll125;
using Reason = LookMismatch;

LookCapture capture()
{
    return {1, LookProfile::Blendity, "build", "gpu", "digest", "house", "rev1", "door",
            "pose", -1, -42, 7, 1920, 1080, {10, 20, 1800, 1000}, LookEye::Left,
            LookProjection::Perspective, 0.1, 1000, 50, 36, 1, 0, 0, LookOutput::Display,
            1, "sRGB", "standard", {"bloom", "lut"}, "high", "off", "off"};
}

bool differs(const LookCapture &b, Reason reason)
{
    const auto a = capture();
    return compare_look(a, b) == reason && compare_look(b, a) == reason &&
           compare_look(b, b) == (reason == Reason::Invalid ? Reason::Invalid : Reason::Match);
}
} // namespace

void run_ll125_1068_tests()
{
    using namespace bl::ll125;
    test("Mansion Path and URP sampling is diagnostic only and rejects altered settings", [] {
        using S = LookSamplingResult;
        const auto path = look_sampling_policy(LookProfile::Blendity);
        const auto urp = look_sampling_policy(LookProfile::UnityUrp);
        CHECK(look_sampling_policy(LookProfile::UnityHdrp).empty());
        CHECK(compare_look_sampling(path, urp) == S::ControlsOnly);
        CHECK(compare_look_sampling(urp, path) == S::Invalid);
        CHECK(compare_look_sampling({}, urp) == S::Invalid);
        CHECK(compare_look_sampling(path, path) == S::Invalid);
        CHECK(path.find(R"("seed":1,"seed_state":"applied")") != std::string_view::npos);
        CHECK(urp.find(R"("seed":null,"seed_state":"inapplicable")") != std::string_view::npos);
        auto change = [](std::string_view record, std::string_view field, const char *value) {
            std::string changed(record);
            const auto pos = changed.find(field);
            CHECK(pos != std::string::npos);
            if (pos != std::string::npos) changed.replace(pos, field.size(), value);
            return changed;
        };
        CHECK(compare_look_sampling(change(path, "path-center", "urp-center"), urp) == S::Invalid);
        CHECK(compare_look_sampling(change(path, "bounces\":4", "bounces\":5"), urp) == S::Invalid);
        CHECK(compare_look_sampling(path, change(urp, "null", "1")) == S::Invalid);
        CHECK(compare_look_sampling(path, change(urp, "msaa\":1", "msaa\":2")) == S::Invalid);
        CHECK(compare_look_sampling(path, change(urp, "inapplicable", "unknown")) == S::Invalid);
    });

    test("Cross-renderer recapture matches again after the eye is corrected", [] {
        const auto a = capture();
        auto b = a;
        b.profile = LookProfile::UnityUrp;
        b.build = "other";
        b.hardware = "cpu";
        b.image = "another";
        b.eye = LookEye::Mono;
        CHECK(compare_look(a, b) == Reason::Eye);
        b.eye = a.eye;
        CHECK(compare_look(a, b) == Reason::Match);
    });

    test("Camera, clock, crop, colour, filter order and sampling must match exactly", [] {
        auto b = capture();
        b.scene = "room";
        CHECK(differs(b, Reason::Scene));
        b = capture(); b.revision = "rev2";
        CHECK(differs(b, Reason::Scene));
        b = capture(); b.frame++;
        CHECK(differs(b, Reason::Time));
        b = capture(); b.time_us++;
        CHECK(differs(b, Reason::Time));
        b = capture(); b.width++;
        CHECK(differs(b, Reason::Crop));
        b = capture(); b.height++;
        CHECK(differs(b, Reason::Crop));
        b = capture(); b.crop[0]++;
        CHECK(differs(b, Reason::Crop));
        b = capture(); b.crop[1]++;
        CHECK(differs(b, Reason::Crop));
        b = capture(); b.crop[2]++;
        CHECK(differs(b, Reason::Crop));
        b = capture(); b.crop[3]++;
        CHECK(differs(b, Reason::Crop));
        b = capture(); b.eye = LookEye::Right;
        CHECK(differs(b, Reason::Eye));
        b = capture(); b.camera = "other";
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.pose = "moved";
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.near_m *= 2;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.far_m++;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.lens++;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.sensor_mm++;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.pixel_aspect *= 2;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.shift_x = -0.1;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.shift_y = 0.2;
        CHECK(differs(b, Reason::Camera));
        b = capture(); b.color_space = "P3";
        CHECK(differs(b, Reason::Output));
        b = capture(); b.view = "filmic";
        CHECK(differs(b, Reason::Output));
        b = capture(); b.exposure_ev = std::nextafter(1.0, 2.0);
        CHECK(differs(b, Reason::Exposure));
        b = capture(); b.filters.clear();
        CHECK(differs(b, Reason::Filters));
        b = capture(); b.filters[0] = "bloom-2";
        CHECK(differs(b, Reason::Filters));
        b = capture(); b.filters = {"lut", "bloom"};
        CHECK(differs(b, Reason::Filters));
        b = capture(); b.seed++;
        CHECK(differs(b, Reason::Sampling));
        b = capture(); b.quality = "low";
        CHECK(differs(b, Reason::Sampling));
        b = capture(); b.jitter = "taa";
        CHECK(differs(b, Reason::Sampling));
        b = capture(); b.denoise = "on";
        CHECK(differs(b, Reason::Sampling));
    });

    test("Even identical incomplete or malformed captures cannot be compared", [] {
        CHECK(!valid_look({}));
        auto b = capture();
        b.version++;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.profile = LookProfile::Unknown;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.profile = static_cast<LookProfile>(99);
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.eye = LookEye::Unknown;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.projection = LookProjection::Unknown;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.output = LookOutput::Unknown;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.output = LookOutput::Linear;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.projection = LookProjection::Orthographic;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.near_m = 0;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.far_m = 0.1;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.lens = 0;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.sensor_mm = 0;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.pixel_aspect = -1;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.crop[0] = -1;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.crop[1] = (std::numeric_limits<int>::max)();
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.crop[2] = 0;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.crop[3] = 1080;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.width = 0;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.height = -1;
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.filters[1].clear();
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.filters.resize(33, "lut");
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.scene = "two words";
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.image.resize(129, 'a');
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.view.push_back(127);
        CHECK(differs(b, Reason::Invalid));
        b = capture(); b.pose.push_back(0);
        CHECK(differs(b, Reason::Invalid));
        for (auto id : {&LookCapture::build, &LookCapture::hardware, &LookCapture::image,
                        &LookCapture::scene, &LookCapture::revision, &LookCapture::camera,
                        &LookCapture::pose, &LookCapture::color_space, &LookCapture::view,
                        &LookCapture::quality, &LookCapture::jitter, &LookCapture::denoise}) {
            b = capture();
            (b.*id).clear();
            CHECK(differs(b, Reason::Invalid));
        }
        for (auto field : {&LookCapture::near_m, &LookCapture::far_m, &LookCapture::lens,
                           &LookCapture::sensor_mm, &LookCapture::pixel_aspect,
                           &LookCapture::shift_x, &LookCapture::shift_y, &LookCapture::exposure_ev}) {
            b = capture();
            b.*field = std::numeric_limits<double>::infinity();
            CHECK(differs(b, Reason::Invalid));
            b.*field = std::numeric_limits<double>::quiet_NaN();
            CHECK(differs(b, Reason::Invalid));
        }
    });

    test("Linear and orthographic captures need identity view and a zero sensor respectively", [] {
        auto a = capture();
        a.view = "identity";
        auto b = a;
        b.output = LookOutput::Linear;
        CHECK(compare_look(a, b) == Reason::Output);
        a = b;
        b.projection = LookProjection::Orthographic;
        b.sensor_mm = 0;
        CHECK(compare_look(a, b) == Reason::Camera);
        b.crop = {0, 0, 1920, 1080};
        b.filters.assign(32, std::string(128, '~'));
        CHECK(compare_look(b, b) == Reason::Match);
        b.filters.clear();
        CHECK(compare_look(b, b) == Reason::Match);
    });

    test("Each renderer has an explicit verification route and fallback for each feature", [] {
        using P = LookProfile;
        using F = LookFeature;
        using R = LookRoute;
        constexpr P profiles[] = {P::Blendity, P::UnityBuiltin, P::UnityUrp, P::UnityHdrp,
                                  P::UnrealLumen, P::UnrealStatic, P::UnrealPath, P::GodotForwardPlus,
                                  P::GodotMobile, P::GodotCompatibility, P::BlenderEevee, P::BlenderCycles};
        struct Row { F feature; char expected[13]; };
        constexpr Row rows[] = {
            {F::Indirect, "NBBBNBNBB-NN"},
            {F::AmbientOcclusion, "N-NN-N-N----"},
            {F::ContactShadows, "N--NNN------"},
            {F::Reflections, "NNNNNNNNNNNN"},
            {F::Volumetrics, "N--NNNNN--NN"},
            {F::Sky, "NNNNNNNNNNNN"},
            {F::Exposure, "NNNNNNNNNNNN"},
            {F::ToneMapping, "N-NNNNNNNNNN"},
            {F::Lut, "N-NNNNNN----"},
            {F::DepthOfField, "N-NNNNNN--NN"},
            {F::MotionBlur, "N-NNNNN---NN"},
            {F::Bloom, "N-NNNN-NN---"},
            {F::Vignette, "N-NNNN------"},
        };
        for (std::size_t i = 0; i < std::size(profiles); ++i) {
            auto b = capture();
            b.profile = profiles[i];
            CHECK(compare_look(capture(), b) == Reason::Match);
            for (const auto &row : rows) {
                const auto policy = look_policy(profiles[i], row.feature);
                const auto expected = row.expected[i];
                CHECK(policy.route == (expected == 'N' ? R::VerifyNative :
                                       expected == 'B' ? R::VerifyBaked : R::Unsupported));
                CHECK(policy.fallback && *policy.fallback);
            }
        }
        CHECK(look_policy(P::Unknown, F::Sky).route == R::Unsupported);
        CHECK(look_policy(static_cast<P>(99), F::Sky).route == R::Unsupported);
        CHECK(look_policy(P::Blendity, static_cast<F>(-1)).route == R::Unsupported);
    });
}
