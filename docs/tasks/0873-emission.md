# 0873: Emission from a textured panel

- **Status:** in review
- **Authorization:** owner-approved Studio matrix 42-46 via Hub, b515c74b
- **Requirements:** R-05, R-10
- **Decisions:** ADR 0121, ADR 0134
- **Implementation:** assigned worker
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Make a textured emitter predictable on a neutral receiving surface and invalidate obsolete lighting after edits.

## Scope
- Include linear material evaluation, power, world area, occlusion, bake participation, interactive paths and cache keys.
- Exclude changes to tone mapping or fabricated parity between estimators.

## Likely files
- src/editor/lighting.cpp, src/render/pathtracer.cpp, src/render/lightmapper.cpp and tests/test_lighting.cpp.

## Acceptance criteria
1. Use a dark background and neutral receiver. Compare known pre-display linear values. Set thresholds before implementation. Exact color products within 0.00001 per channel, numerical zero within 0.00001, doubled strength within 1 percent with the same samples. For integrated fixed-seed lighting compare against the area integral within 5 percent. A fully blocking opaque wall admits at most 1 percent. Movement farther away reduces illumination. Larger world area increases it.
2. Keep self emission, indirect light and bake flags distinct. Check black texels, channel tint and matching cache invalidation. Report interactive limitations separately from CPU, GPU and baked results.
3. Unlit Checker and Noise materials with black Base Color and white Color 2 retain a nonzero power estimate of 0.5 within 0.00001. Color 2 and pattern scale edits invalidate the bake.
4. Existing lighting, render and editor checks remain clean.

## Tests and checks to run
- Hub runs filter 0873 and relevant groups on Windows and Linux, available GPU controls, editor stress and full CI. Report unsupported paths explicitly.

## Risks and edge cases
- Scene-linear values differ from encoded texture bytes and final display. Sampling distributions affect noise. A disabled estimator cannot prove parity. Avoid additional heavy per-frame texture work.

## Documentation to update
- Lighting guidance and changelog.d/0873-emission.md.

## Outcome
Independent source review approved the initial change. Follow-up review found that an unlit pattern could lose its second color entirely during light selection. Use both endpoints for an estimated mean and track the pattern settings. See the joined reruns below for runtime results.

The [material resolver](../../src/scene/material.cpp) loads image colors as sRGB unless Non-Color is set. [Surface evaluation](../../src/render/shading.cpp) multiplies linear color, strength and map per channel. The [light sampler](../../src/render/pathtracer.cpp) instead multiplied scalar luminances and used the smallest mip. The [box filter](../../src/image/image.cpp) drops the last odd column at half size. A 3 by 1 image whose only bright texel is at its right edge could therefore lose its only explicit emitter. The estimator now weights the full linear RGB mean by tint and caches immutable texture identities weakly. Light selection remains a power estimate, not a spatial map distribution. World area uses transformed triangle edges.

The [bake](../../src/render/lightmapper.cpp) suppresses emission on a private copy for excluded GI flags. It integrates visibility, cosine and solid-angle density with MIS when a gather ray can also see the emitter. The [editor key](../../src/editor/lighting.cpp) already included world transforms, geometry, strength and GI flags. It now includes emitting map references, file modification times, procedural sources and paint, UV mapping and color space. This does not watch for a silent external replacement that preserves timestamps or bypasses editor invalidation.

[Tests](../../tests/test_lighting.cpp) use a 1 m square at height 1 m above a small neutral receiver. An independent 128 by 128 midpoint integral predicts incident irradiance divided by pi. Compare zero and one bounce for double counting. The optional GPU case checks actual gathered texels, with the explicit emitter samples still on CPU. A CPU path trace checks strength, tint and occlusion. An interactive Preview Lighting test changes the emitting map after refinement. The [raster view](../../src/editor/render_view.cpp) can display the preview or saved data. Its sun-driven voxel bounce alone is not a mesh-light estimator. The [supplemental tests](../perf/0872-supplement.md#emission-and-preview-lighting) cover the Vulkan Scene display and final path tracing. Realtime GI parity remains open.

### Windows fixture correction

The first joined Windows run at 4a426bf3 reported nine failures in 41 checks (build/win-4a426bf3-r2/873.log). The nominal amber emitter returned RGB 0.000000, 0.103286, 0.478487 at strength two. The [PNG encoder](../../src/render/canvas.cpp) reads red from bits 16 through 23. Use packed amber 0xffff8000 and red 0xffff0000 in the edge, integral and preview fixtures. The earlier inputs placed the red channel in blue. All numerical thresholds and assertions remain unchanged. The [joined reruns](0865-release-1.2.1.md) passed 49 checks on full Windows and 46 each on reduced Windows and Linux.
