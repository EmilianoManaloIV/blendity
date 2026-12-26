// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_shader.h"

void test_a126_material_shader() {
  using namespace bl::artist126::material;

  test("Live Link translates linear color, HDR emission, opacity, tangent normal and packed ORM", [] {
    Material source;
    source.base_color = Vec3(1);
    source.emission = {1, 2, 3};
    source.emission_strength = 2;
    source.metallic = 1;
    source.roughness = 1;
    source.alpha = 0.8f;
    source.alpha_clip = 0.3f;
    source.surface = int(MaterialSurface::Cutout);
    source.double_sided = true;
    ShaderTexels texels;
    texels.base = Vec4(0.2f, 0.4f, 0.6f, 0.5f);
    texels.emission = Vec3(2, 0.5f, 1);
    texels.normal = Vec3(0.8f, 0.5f, 0.9f);
    texels.orm = Vec3(0.8f, 0.25f, 0.75f);
    ShaderInputs inputs;
    CHECK(translate_shader(source, texels, inputs));
    CHECK(inputs.base_color == Vec3(0.2f, 0.4f, 0.6f));
    CHECK(inputs.emission == Vec3(4, 2, 6));
    CHECK_NEAR(inputs.tangent_normal.x, 0.6f, 0.00001f);
    CHECK_NEAR(inputs.tangent_normal.y, 0.0f, 0.00001f);
    CHECK_NEAR(inputs.tangent_normal.z, 0.8f, 0.00001f);
    CHECK_NEAR(inputs.occlusion, 0.8f, 0.00001f);
    CHECK_NEAR(inputs.roughness, 0.25f, 0.00001f);
    CHECK_NEAR(inputs.metallic, 0.75f, 0.00001f);
    CHECK_NEAR(inputs.smoothness, 0.75f, 0.00001f);
    CHECK_NEAR(inputs.opacity, 0.4f, 0.00001f);
    CHECK_NEAR(inputs.cutoff, 0.3f, 0.00001f);
    CHECK(inputs.alpha_mode == MaterialSurface::Cutout);
    CHECK(inputs.double_sided);
  });

  test("Live Link uses source factors for absent maps and separate masks override ORM", [] {
    Material source;
    source.base_color = {0.1f, 0.2f, 0.3f};
    source.roughness = 0.8f;
    source.metallic = 0.4f;
    source.alpha = 0.6f;
    source.surface = int(MaterialSurface::Transparent);
    ShaderInputs inputs;
    CHECK(translate_shader(source, {}, inputs));
    CHECK(inputs.base_color == source.base_color);
    CHECK(inputs.emission == Vec3(0));
    CHECK(inputs.tangent_normal == Vec3(0, 0, 1));
    CHECK(inputs.occlusion == 1.0f);
    CHECK(inputs.opacity == 0.6f);
    CHECK(inputs.alpha_mode == MaterialSurface::Transparent);
    ShaderTexels texels;
    texels.orm = Vec3(0.3f, 0.2f, 0.1f);
    texels.metallic = 0.5f;
    texels.roughness = 0.5f;
    CHECK(translate_shader(source, texels, inputs));
    CHECK_NEAR(inputs.roughness, 0.4f, 0.00001f);
    CHECK_NEAR(inputs.metallic, 0.2f, 0.00001f);
    CHECK_NEAR(inputs.smoothness, 0.6f, 0.00001f);
    CHECK_NEAR(inputs.occlusion, 0.3f, 0.00001f);

    source.normal_strength = 0.5f;
    source.alpha = 1.0f;
    source.alpha_clip = 1.0f;
    source.surface = int(MaterialSurface::Cutout);
    texels.normal = Vec3(1.0f, 0.5f, 0.5f);
    CHECK(translate_shader(source, texels, inputs));
    CHECK_NEAR(inputs.tangent_normal.x, std::sqrt(0.5f), 0.00001f);
    CHECK_NEAR(inputs.tangent_normal.y, 0.0f, 0.00001f);
    CHECK_NEAR(inputs.tangent_normal.z, std::sqrt(0.5f), 0.00001f);
    CHECK_NEAR(length(inputs.tangent_normal), 1.0f, 0.00001f);
    CHECK(inputs.opacity == 1.0f && inputs.cutoff == 1.0f);
  });

  test("Live Link keeps the last usable shader inputs when a sample or source is invalid", [] {
    Material source;
    ShaderInputs inputs;
    CHECK(valid_surface_source(source));
    CHECK(translate_shader(source, {}, inputs));
    const Vec3 last_color = inputs.base_color;
    const float last_roughness = inputs.roughness;
    source.base_color = Vec3(0.2f);
    source.roughness = 0.9f;
    ShaderTexels texels;
    texels.orm = Vec3(1, kNaN, 0.25f);
    CHECK(!translate_shader(source, texels, inputs));
    texels = {};
    texels.base = Vec4(0.2f, 0.3f, 0.4f, -0.5f);
    CHECK(!translate_shader(source, texels, inputs));
    texels = {};
    texels.normal = Vec3(0.5f);
    CHECK(!translate_shader(source, texels, inputs));
    texels.normal = Vec3(0.5f, kInf, 1.0f);
    CHECK(!translate_shader(source, texels, inputs));
    source.emission_strength = kInf;
    CHECK(!valid_surface_source(source));
    CHECK(!translate_shader(source, {}, inputs));
    source.emission_strength = 1;
    source.surface = int(MaterialSurface::Glass);
    CHECK(!valid_surface_source(source));
    source.surface = int(MaterialSurface::Opaque);
    source.offset.x = kNaN;
    CHECK(!valid_surface_source(source));
    source.offset.x = 0.0f;
    source.emission = Vec3(std::numeric_limits<float>::max());
    texels = {};
    texels.emission = Vec3(2.0f);
    CHECK(valid_surface_source(source));
    CHECK(!translate_shader(source, texels, inputs));
    CHECK(inputs.base_color == last_color);
    CHECK(inputs.roughness == last_roughness);
    CHECK(inputs.alpha_mode == MaterialSurface::Opaque);
  });
}
