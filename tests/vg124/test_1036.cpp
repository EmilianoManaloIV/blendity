// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/postfx.h"

namespace {
using namespace bl::vg124;

Profile post_profile(Id id, Fields fields) {
  Profile profile;
  profile.id = id;
  profile.purpose = "post_processing";
  profile.fields = std::move(fields);
  return profile;
}

Group post_group(GroupId id, std::vector<std::string> keys) {
  Group group;
  group.id = id;
  group.profile_keys = std::move(keys);
  return group;
}

bool has_gap(const PostFxFrame &frame, const std::string &name) {
  return std::any_of(frame.gaps.begin(), frame.gaps.end(), [&](const std::string &gap) {
    return gap.find(name) != std::string::npos;
  });
}

void check_neutral(const PostFxFrame &frame) {
  CHECK(frame.exposure == 0);
  CHECK(frame.tint_r == 1);
  CHECK(frame.tint_g == 1);
  CHECK(frame.tint_b == 1);
  CHECK(frame.contrast == 1);
  CHECK(frame.saturation == 1);
  CHECK(frame.bloom == 0);
  CHECK(frame.vignette == 0);
}

using PreviewPixels = std::array<std::uint32_t, 64>;

PreviewPixels preview_pixels(const FilterStack &stack) {
  PreviewPixels pixels;
  pixels.fill(0xff808080u);
  pixels[27] = 0xffffffffu;
  RenderTarget target;
  target.color = pixels.data();
  target.width = target.height = target.stride = 8;
  target.hdr.assign(pixels.size(), Vec3{0.25f, 0.25f, 0.25f});
  target.hdr[27] = {4, 4, 4};
  for (const auto &pass : stack.passes) pass(target, nullptr);
  return pixels;
}
} // namespace

void run_vg124_1036_tests() {
  using namespace bl::vg124;

  test("Post-processing stays steady across joined rooms and blends into the priority cellar", [] {
    const Fields interior_fields{{"exposure", 2.0}, {"tint_r", 0.6}, {"bloom", 0.8}};
    const Fields cellar_fields{{"exposure", -4.0}, {"tint_b", 0.4}, {"vignette", 0.8}};
    ProfileCatalog catalog;
    catalog.profiles = {post_profile(21, interior_fields), post_profile(22, cellar_fields)};
    Group rooms = post_group(1, {"21"});
    Group cellar = post_group(2, {"22"});
    rooms.blend_distance = cellar.blend_distance = 1;
    cellar.priority = 10;
    const std::vector<BlendBox> room_boxes{{{0, -3, -3}, {4, 3, 3}}, {{4, -3, -3}, {8, 3, 3}}};
    const std::vector<BlendBox> cellar_boxes{{{5, -2, -2}, {7, 2, 2}}};
    auto at = [&](PostFxState &camera, float x) {
      std::vector<PostFxSample> samples;
      const double room_depth = union_depth({x, 0, 0}, room_boxes);
      const double cellar_depth = union_depth({x, 0, 0}, cellar_boxes);
      // Supply the higher-priority sample first to check that input order does not win.
      if (cellar_depth >= 0) samples.push_back({&cellar, cellar_depth});
      if (room_depth >= 0) samples.push_back({&rooms, room_depth});
      return sample_postfx(camera, catalog, samples, 0.1);
    };

    PostFxState walking, outside;
    check_neutral(at(walking, -1));
    CHECK_NEAR(at(walking, 0.5f).exposure, 1, 1e-6);
    for (float x : {3.9f, 4.0f, 4.1f}) {
      const auto frame = at(walking, x);
      CHECK_NEAR(frame.exposure, 2, 1e-6);
      CHECK_NEAR(frame.tint_r, 0.6, 1e-6);
      CHECK_NEAR(frame.bloom, 0.8, 1e-6);
      CHECK(frame.gaps.empty());
    }
    const auto overlap = at(walking, 5.5f);
    CHECK_NEAR(overlap.exposure, -1, 1e-6);
    CHECK_NEAR(overlap.tint_r, 0.8, 1e-6);
    CHECK_NEAR(overlap.tint_b, 0.7, 1e-6);
    CHECK_NEAR(overlap.bloom, 0.4, 1e-6);
    CHECK_NEAR(overlap.vignette, 0.4, 1e-6);
    CHECK_NEAR(at(walking, 6).exposure, -4, 1e-6);
    check_neutral(at(outside, -1));
    CHECK_NEAR(at(walking, 6).exposure, -4, 1e-6);
    check_neutral(at(walking, 9));
    CHECK(catalog.profiles[0].fields == interior_fields);
    CHECK(catalog.profiles[1].fields == cellar_fields);
  });

  test("Each camera has its own easing history and can cancel an active profile", [] {
    ProfileCatalog catalog;
    catalog.profiles = {post_profile(21, {{"exposure", 4.0}, {"smooth", true}})};
    Group room = post_group(1, {"21"});
    room.transition_seconds = 1;
    PostFxState first, second;
    const std::vector<PostFxSample> inside{{&room, 1}};
    CHECK_NEAR(sample_postfx(first, catalog, inside, 0.25).exposure, 0.625, 1e-6);
    CHECK_NEAR(sample_postfx(second, catalog, inside, 0.5).exposure, 2, 1e-6);
    CHECK_NEAR(sample_postfx(first, catalog, {}, 0.125).exposure, 0.171875, 1e-6);

    first = {}; // Removal or preview stop drops a single camera's state.
    check_neutral(sample_postfx(first, catalog, {}, 0));
    CHECK_NEAR(sample_postfx(second, catalog, inside, 0.25).exposure, 3.375, 1e-6);
    CHECK_NEAR(sample_postfx(second, catalog, {}, 0.25).exposure, 2, 1e-6);
    check_neutral(sample_postfx(second, catalog, {}, 0.5));
  });

  test("Binding repair skips unusable profiles and leaves the shared profile and overrides intact", [] {
    const Fields shared{{"exposure", 2.0}, {"tint_g", 0.5}};
    const Fields override_fields{{"exposure", 3.0}};
    const Fields invalid_override{{"exposure", std::string("bad type")}};
    Profile unsupported = post_profile(23, {{"exposure", 9.0}});
    unsupported.version = 2;
    ProfileCatalog catalog;
    catalog.profiles = {post_profile(21, shared), post_profile(22, {{"exposure", 6.0}}),
                        unsupported, post_profile(24, {{"exposure", 8.0}})};
    Group room = post_group(1, {"99", "22", "23", "24", "21", "25"});
    Group other_room = post_group(2, {"21"});
    catalog.profiles.push_back(post_profile(25, {{"exposure", 10.0}}));
    catalog.bindings[room.id] = {{"21", {21, true, override_fields}}, {"22", {22, false, {}}},
                                {"24", {24, true, invalid_override}}};

    PostFxState camera;
    const auto preview = sample_postfx(camera, catalog, {{&room, 1}}, 0);
    CHECK_NEAR(preview.exposure, 3, 1e-6);
    CHECK_NEAR(preview.tint_g, 0.5, 1e-6);
    CHECK(has_gap(preview, "99"));
    CHECK(has_gap(preview, "23"));
    CHECK(has_gap(preview, "24"));
    CHECK_NEAR(sample_postfx(camera, catalog, {{&other_room, 1}}, 0).exposure, 2, 1e-6);
    CHECK(catalog.profiles[0].fields == shared);
    CHECK(catalog.bindings.at(room.id).at("21").overrides == override_fields);
    CHECK(catalog.bindings.at(room.id).at("24").overrides == invalid_override);

    catalog.profiles.clear(); // The referenced assets can unload without removing the bindings.
    check_neutral(sample_postfx(camera, catalog, {{&room, 1}}, 0));
    CHECK(catalog.bindings.at(room.id).at("21").overrides == override_fields);
  });

  test("Disabling, unloading or canceling a post profile clears only that group immediately", [] {
    ProfileCatalog catalog;
    const auto cellar_profile = post_profile(22, {{"exposure", 6.0}});
    catalog.profiles = {post_profile(21, {{"exposure", 2.0}}), cellar_profile};
    Group room = post_group(1, {"21"});
    Group cellar = post_group(2, {"22"});
    cellar.priority = 10;
    room.transition_seconds = cellar.transition_seconds = 60;
    auto &binding = catalog.bindings[cellar.id]["22"];
    binding.profile_id = 22;
    const std::vector<PostFxSample> both{{&room, 1}, {&cellar, 1}};
    const std::vector<PostFxSample> room_only{{&room, 1}};
    PostFxState camera;

    CHECK_NEAR(sample_postfx(camera, catalog, both, 60).exposure, 6, 1e-6);
    binding.enabled = false;
    CHECK_NEAR(sample_postfx(camera, catalog, both, 0).exposure, 2, 1e-6);
    binding.enabled = true;
    CHECK_NEAR(sample_postfx(camera, catalog, both, 0).exposure, 2, 1e-6);
    CHECK_NEAR(sample_postfx(camera, catalog, both, 60).exposure, 6, 1e-6);

    CHECK_NEAR(sample_postfx(camera, catalog, room_only, 30).exposure, 4, 1e-6);
    catalog.profiles.back().label = "Renamed Cellar";
    CHECK_NEAR(sample_postfx(camera, catalog, room_only, 0).exposure, 4, 1e-6);
    catalog.profiles.pop_back(); // The fading group is absent from the current samples.
    CHECK_NEAR(sample_postfx(camera, catalog, room_only, 0).exposure, 2, 1e-6);

    catalog.profiles.push_back(cellar_profile);
    CHECK_NEAR(sample_postfx(camera, catalog, both, 60).exposure, 6, 1e-6);
    cancel_postfx(camera, cellar.id);
    CHECK_NEAR(sample_postfx(camera, catalog, room_only, 0).exposure, 2, 1e-6);
    CHECK_NEAR(sample_postfx(camera, catalog, both, 0).exposure, 2, 1e-6);
  });

  test("Editing a source field, binding override or reference order updates the current preview", [] {
    ProfileCatalog catalog;
    catalog.profiles = {post_profile(21, {{"exposure", 2.0}}), post_profile(22, {{"exposure", 8.0}})};
    Group room = post_group(1, {"21", "22"});
    catalog.bindings[room.id]["21"] = {21, true, {{"vignette", 0.25}}};
    auto &override_value = std::get<double>(catalog.bindings.at(room.id).at("21").overrides.at("vignette"));
    auto &source_value = std::get<double>(catalog.profiles.front().fields.at("exposure"));
    PostFxState camera;
    const std::vector<PostFxSample> inside{{&room, 1}};

    auto frame = sample_postfx(camera, catalog, inside, 0);
    CHECK_NEAR(frame.exposure, 2, 1e-6);
    CHECK_NEAR(frame.vignette, 0.25, 1e-6);
    source_value = 4;
    frame = sample_postfx(camera, catalog, inside, 0);
    CHECK_NEAR(frame.exposure, 4, 1e-6);
    CHECK_NEAR(frame.vignette, 0.25, 1e-6);
    override_value = 0.75;
    frame = sample_postfx(camera, catalog, inside, 0);
    CHECK_NEAR(frame.exposure, 4, 1e-6);
    CHECK_NEAR(frame.vignette, 0.75, 1e-6);
    std::swap(room.profile_keys[0], room.profile_keys[1]);
    frame = sample_postfx(camera, catalog, inside, 0);
    CHECK_NEAR(frame.exposure, 8, 1e-6);
    CHECK_NEAR(frame.vignette, 0, 1e-6);
  });

  test("Post-processing ignores ineligible samples and flags values outside the native range", [] {
    const Fields extremes{{"exposure", -32.0}, {"contrast", 0.0}, {"saturation", 4.0}};
    ProfileCatalog catalog;
    catalog.profiles = {post_profile(21, extremes)};
    Group group = post_group(1, {"21"});
    Group duplicate = group;
    Group disabled = post_group(2, {"21"});
    disabled.enabled = false;
    Group actor_only = post_group(3, {"21"});
    actor_only.cameras = false;
    Group no_layers = post_group(4, {"21"});
    no_layers.layer_mask = 0;
    PostFxState camera;

    check_neutral(sample_postfx(camera, catalog, {{nullptr, 1}, {&group, -1},
                 {&disabled, 1}, {&actor_only, 1}, {&no_layers, 1}}, 0));
    check_neutral(sample_postfx(camera, catalog, {{&group, std::numeric_limits<double>::quiet_NaN()}}, 0));
    check_neutral(sample_postfx(camera, catalog, {{&group, 1}, {&duplicate, 1}}, 0));

    group.weight = 0.25f;
    const auto within_range = sample_postfx(camera, catalog, {{&group, 1}}, 0);
    CHECK_NEAR(within_range.exposure, -8, 1e-6);
    CHECK_NEAR(within_range.contrast, 0.75, 1e-6);
    CHECK_NEAR(within_range.saturation, 1.75, 1e-6);
    CHECK(within_range.gaps.empty());

    group.weight = 1;
    const auto clipped = sample_postfx(camera, catalog, {{&group, 1}}, 0);
    CHECK_NEAR(clipped.exposure, -16, 1e-6);
    CHECK_NEAR(clipped.contrast, 0.01, 1e-6);
    CHECK_NEAR(clipped.saturation, 2, 1e-6);
    CHECK(has_gap(clipped, "exposure"));
    CHECK(has_gap(clipped, "contrast"));
    CHECK(has_gap(clipped, "saturation"));
    CHECK(catalog.profiles[0].fields == extremes);
  });

  test("Preview adds grading, bloom and vignette to a copy of an authored camera stack", [] {
    CameraFilters authored;
    auto *existing = static_cast<ColorGradingEffect *>(authored.add("Color Grading"));
    CHECK(existing != nullptr);
    if (!existing) return;
    existing->exposure = -0.25f;
    FilterStack base;
    base.height = 720;
    authored.contribute(base);
    const auto original_pixels = preview_pixels(base);
    CHECK(base.passes.size() == 1);
    CHECK(base.card.size() == 1);
    CHECK(!base.needs_hdr);

    PostFxState camera;
    const auto old_scene = sample_postfx(camera, {}, {}, 0);
    check_neutral(old_scene);
    CHECK(old_scene.gaps.empty());
    const auto old_stack = postfx_stack(base, old_scene);
    CHECK(old_stack.height == 720);
    CHECK(old_stack.passes.size() == 1);
    CHECK(old_stack.card.size() == 1);
    CHECK(preview_pixels(old_stack) == original_pixels);

    ProfileCatalog catalog;
    catalog.profiles = {post_profile(21, {{"exposure", 0.75}, {"tint_r", 0.8}, {"tint_g", 0.65},
                        {"tint_b", 0.5}, {"contrast", 1.25}, {"saturation", 0.75},
                        {"bloom", 0.25}, {"vignette", 0.5}})};
    Group room = post_group(1, {"21"});
    const auto frame = sample_postfx(camera, catalog, {{&room, 1}}, 0);
    CHECK(frame.gaps.empty());
    const auto temporary = postfx_stack(base, frame);
    CHECK(temporary.height == 720);
    CHECK(temporary.needs_hdr);
    CHECK(temporary.passes.size() == 4);
    CHECK(temporary.card.size() == 4);
    if (temporary.card.size() == 4) {
      CHECK(temporary.card[0].kind == PostPass::ColorGrading);
      CHECK_NEAR(temporary.card[0].p[0], -0.25, 1e-6);
      const auto &grade = temporary.card[1];
      CHECK(grade.kind == PostPass::ColorGrading);
      CHECK_NEAR(grade.p[0], 0.75, 1e-6);
      CHECK_NEAR(grade.p[1], 0.25, 1e-6);
      CHECK_NEAR(grade.p[2], -0.25, 1e-6);
      CHECK_NEAR(grade.p[16], 0.8, 1e-6);
      CHECK_NEAR(grade.p[17], 0.65, 1e-6);
      CHECK_NEAR(grade.p[18], 0.5, 1e-6);
      CHECK(temporary.card[2].kind == PostPass::Bloom);
      CHECK_NEAR(temporary.card[2].p[0], 0.25, 1e-6);
      CHECK(temporary.card[3].kind == PostPass::Vignette);
      CHECK_NEAR(temporary.card[3].p[0], 0.5, 1e-6);
    }

    FilterStack expected = base;
    ColorGradingParams grade;
    grade.exposure = 0.75f;
    grade.contrast = 0.25f;
    grade.saturation = -0.25f;
    grade.gain = {0.8f, 0.65f, 0.5f};
    BloomParams bloom;
    bloom.intensity = 0.25f;
    VignetteParams vignette;
    vignette.intensity = 0.5f;
    expected.passes.push_back([grade](RenderTarget &target, const FilterFrame *) { apply_color_grading(target, grade); });
    expected.passes.push_back([bloom](RenderTarget &target, const FilterFrame *) { apply_bloom(target, bloom); });
    expected.passes.push_back([vignette](RenderTarget &target, const FilterFrame *) { apply_vignette(target, vignette); });
    const auto pixels = preview_pixels(temporary);
    CHECK(pixels == preview_pixels(expected));
    CHECK(pixels != original_pixels);

    CHECK(base.passes.size() == 1);
    CHECK(base.card.size() == 1);
    CHECK(!base.needs_hdr);
    CHECK_NEAR(existing->exposure, -0.25, 1e-6);
    CHECK(preview_pixels(base) == original_pixels);
    const auto restored = postfx_stack(base, sample_postfx(camera, catalog, {}, 0));
    CHECK(restored.passes.size() == 1);
    CHECK(restored.card.size() == 1);
    CHECK(preview_pixels(restored) == original_pixels);
  });
}
