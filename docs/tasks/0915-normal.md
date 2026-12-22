# 0915: Normal map CPU and GPU parity

- **Status:** in review
- **Authorization:** Owner requested fixing test failures during 1.2.2 verification
- **Requirements:** R-04, R-05, Q-03
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Rendering follow-up to 0896
- **PR:** #549

## Goal
Diagnose and fix the normal-mapped sphere 97.31% within three instead of 97.5% on the Windows GPU run. This reproduced on both 1f28e7e1 and 1d3f836c.

## Scope
Correct the specific shading or sampling mismatch, retaining the documented material and mapping semantics. Keep the existing fixture, CPU reference, device checks, pixel counts and tolerances. Do not shift rendering to fallback. Avoid unrelated pipeline or material edits.

## Likely files
- `src/render/gpu_raster.cpp`, `src/render/shading.cpp`, `tests/test_gpu.cpp`

## Acceptance criteria
1. The unchanged textured materials comparison passes with actual GPU output, with no decrease in the other cases.
2. Preserve all material features and CPU and GPU coverage. Check a focused regression or negative control.

## Tests and checks to run
Run BLENDITY_TEST_FILTER="gpu views: textured materials draw on the card" with --group gpu and a fresh BLENDITY_GPU_DIFF_DIR. Compare exported diagnostics with the same device and settings. Run the neighboring GPU and render tests and request independent review.

## Risks and edge cases
Preserve seams, transformed normals, depth, UV derivatives, grazing views and handedness. Require evidence for any numerical change.

## Documentation to update
- `changelog.d/0915-normal.md` and this task outcome.

## Outcome
The CPU and GPU use the same tangent-space perturbation and strength formula for this sphere. The mapped normal can face the sun where the underlying triangle faces away. Both renderers calculate the shadow offset from the geometric normal, so the slope multiplier reaches four there.

The CPU sets the depth bias to 1.5 divided by the map resolution in `src/render/raster.cpp` (`render_shadow_map`). The GPU frame used the fixed default of 0.002, or 4.096 depth texels at 2048. After slope adjustment the two thresholds could differ by 10.384 depth texels. The GPU frame now uses the CPU rule at its own resolution. `src/editor/gpu_views.cpp` forwards this value to `src/render/gpu_raster.cpp`, where `shadow_lookup` applies the same slope formula as `ShadowMap::lookup`. The CPU reference, map sizes, filtering and material math are unchanged.

Run the render group with `BLENDITY_TEST_FILTER=0915` to compare the CPU map and GPU frame metadata at 512 and 2048. The old fixed value fails both resolutions. This check uses no GPU. The unchanged textured-material test above must separately confirm device coverage and pixel agreement for every row. In a fresh isolated dump compare `r126_06_cpu.png`, `r126_06_gpu.png` and `r126_06_diff.png`. The historical comparison in `tests/test_gpu.cpp` identified a discrepancy on the underside. The amplified differences on the underside disappeared with both fixes.

Independent review passed. All six bias checks passed on Windows and reduced Linux. The unchanged normal map comparison improved from 97.31% to 97.61% with this change alone and 99.98% with the separate 0916 projection fix. See [the comparison](../perf/0910-results.md#viewport-shadows).
