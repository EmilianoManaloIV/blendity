// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_effects.h"

void test_a126_material_effects() {
  using namespace bl::artist126::material;
  test("Ordinary surfaces stay native while unsupported effects follow each material's setting", [] {
    const EffectRevision revision{"wall-paint", 12, 9};
    Material source;
    CHECK(decide_effects(source, true, "ask", revision).action == EffectAction::Native);
    source.procedural = int(Procedural::Checker);
    source.vertex_color = true;
    source.coat = 0.7f;
    auto automatic = decide_effects(source, true, "automatic", revision);
    CHECK(decide_effects(source, true, "", revision).action == EffectAction::Bake);
    CHECK(automatic.action == EffectAction::Bake);
    CHECK(automatic.bakeable == (ProceduralColor | VertexColor));
    CHECK(automatic.omitted == LightingLayers);
    CHECK(automatic.limitation.find("lighting layers") != std::string::npos);

    const auto editable = decide_effects(source, true, "editable", revision);
    CHECK(editable.action == EffectAction::ClosestNative && !editable.bakeable);
    CHECK(editable.omitted == (ProceduralColor | VertexColor | LightingLayers));
    CHECK(editable.limitation.find("procedural color") != std::string::npos);
    CHECK(decide_effects(source, true, "ask", revision).action == EffectAction::Ask);
  });

  test("Cancelled and outdated bake prompts retain the last working material", [] {
    Material source;
    source.mapping = int(MaterialMapping::Box);
    const EffectRevision asked{"wall-paint", 12, 9};
    CHECK(decide_effects(source, true, "ask", asked, &asked).action == EffectAction::Bake);
    const EffectRevision edited{"wall-paint", 13, 9};
    const EffectRevision reconnected{"wall-paint", 12, 10};
    const EffectRevision same_name{"ceiling-paint", 12, 9};
    for (const auto &current : {edited, reconnected, same_name}) {
      CHECK(decide_effects(source, true, "ask", current, &asked).action == EffectAction::Ask);
    }
    const auto cancelled = decide_effects(source, true, "ask", asked, nullptr);
    CHECK(cancelled.action == EffectAction::Ask);
    CHECK(cancelled.bakeable == SpatialMapping && cancelled.omitted == 0);
    CHECK(!cancelled.limitation.empty());
    const auto denied = decide_effects(source, false, "ask", asked, &asked);
    CHECK(denied.action == EffectAction::KeepPrevious && denied.bakeable == 0);
    CHECK(!denied.limitation.empty());
    CHECK(decide_effects(source, true, "ask", {"", 12, 9}, &asked).action == EffectAction::KeepPrevious);
    CHECK(decide_effects(source, true, "ask", {"wall-paint", 12, 0}, &asked).action == EffectAction::KeepPrevious);
    CHECK(source.mapping == int(MaterialMapping::Box));
    for (auto option : unsupported_effect_options) {
      CHECK(decide_effects(source, false, option.setting, asked, &asked).action == EffectAction::KeepPrevious);
    }
    CHECK(decide_effects(source, true, "ask", {"wall-paint", 0, 9}, &asked).action == EffectAction::KeepPrevious);
    CHECK(decide_effects(source, true, "unknown", asked).action == EffectAction::KeepPrevious);
    source.roughness = kNaN;
    CHECK(decide_effects(source, true, "automatic", asked).action == EffectAction::KeepPrevious);
  });

  test("Editable approximation can drop refraction and procedural layers while preserving the source", [] {
    Material source;
    source.surface = int(MaterialSurface::Glass);
    source.alpha = 0.4f;
    source.ior = 1.33f;
    source.procedural = int(Procedural::Noise);
    source.base_map = {"paint.png", false};
    source.roughness_map = {"roughness.png", true};

    const EffectRevision revision{"paint", 2, 1};
    const auto bake = decide_effects(source, true, "automatic", revision);
    CHECK(bake.action == EffectAction::Bake && bake.bakeable == ProceduralColor);
    CHECK(bake.omitted == Refraction);
    const auto approximation = closest_native_surface(source);
    CHECK(approximation && approximation->surface == int(MaterialSurface::Transparent));
    CHECK(approximation && approximation->alpha == source.alpha);
    CHECK(approximation && approximation->base_map.empty());
    CHECK(approximation && approximation->roughness_map.path == source.roughness_map.path);
    CHECK(source.surface == int(MaterialSurface::Glass) && source.ior == 1.33f);
    CHECK(source.procedural == int(Procedural::Noise) && source.base_map.path == "paint.png");

    source.surface = int(MaterialSurface::Volume);
    const auto volume = decide_effects(source, true, "automatic", revision);
    CHECK(volume.action == EffectAction::ClosestNative && !volume.bakeable);
    CHECK(volume.omitted == (Volume | ProceduralColor));
    CHECK(volume.limitation.find("volume shading") != std::string::npos);

    Material lit;
    lit.sheen = 0.3f;
    lit.emission_map = {"lamp.png", false};
    const auto lighting_only = decide_effects(lit, true, "automatic", revision);
    CHECK(lighting_only.action == EffectAction::ClosestNative && lighting_only.bakeable == 0);
    CHECK(lighting_only.omitted == LightingLayers);
    const auto native_light = closest_native_surface(lit);
    CHECK(native_light && native_light->emission_map.path == "lamp.png" && native_light->sheen == 0);
    CHECK(lit.sheen == 0.3f);
  });
}
