# 0684: Reduce the cost of a fresh CPU Game view

- **Status:** in review
- **Authorization:** The owner granted standing approval for in-goal task specs and ADRs on 2026-12-04 Pacific while more than 10% of the weekly Codex allowance remains.
- **Requirements:** R-05, Q-07.
- **Decisions:** Preserve the existing Game viewport, filter order and render output. Record an ADR before changing any cache or render ordering contract.
- **Implementation:** Renderer implementer with independent test and review. Coordinate shared files with 0678 and 0680.
- **PR:** Pending. Targets main.

## Goal

Reduce the time it takes to draw a known CPU Game view when the image must be rendered again. Keep the camera, filters, pixels and existing reuse behavior.

## Scope

- In: Attribute time to the deferred renderer, shadows, filtered camera passes, inner and outer resolve or upscale and the viewport cache. Evaluate a targeted fix only after isolating a recurring cost.
- Out: Lower quality settings, changed camera output, changed GPU support, native window presentation and claims about combined Scene and Game layouts from a single active tab.

## Likely files

- `src/editor/render_view.cpp` for Game rendering and the camera pipeline.
- `src/editor/scene_view.cpp` for viewport cache routes or renderer files only if attribution implicates them.
- `tests/test_editor.cpp`, `tests/test_render.cpp` and the task changelog fragment if retained.

## Acceptance criteria

1. Trace the fixed-camera CPU Game fixture at the same viewport dimensions. Compare forced redraws to held reads in both orders and retain the chosen active tab in each receipt. Measure individual filters while keeping the raster HDR input and target sizes unchanged.
2. Require exact stock color, depth and IDs wherever the candidate changes render or cache state. Keep camera and filter changes visible on the same frame. Include small, idle and forced-redraw controls and any affected layout or transform.
3. Establish a repeatable gain on two distinct cores with an 8 GiB memory cap and zero swap. Report each nested phase with its scope and keep native window presentation separate.

## Tests and checks to run

- Run the affected Windows and Linux renderer and editor checks. Compare raw planes on equivalent camera and fixture inputs before full hosted verification.

## Risks and edge cases

- A Game row and a Scene row select different view paths. Their difference alone cannot isolate post-processing.
- Disabling Bloom before target selection can change the upstream raster HDR path. Hold that input fixed for a diagnostic filter bypass.
- Camera resolve and cache copy can be included in broader viewport timings. Preserve their scope when reporting phase totals.

## Documentation to update

- Record the authoritative tab and timing scopes, exact output and accepted tradeoffs. Add a performance changelog fragment for retained code.

## Outcome

In the quiet #525 world-like fixture, the CPU Scene mean and longest were 79.1 and 88.3 ms. The selected Game tab averaged 126.3 ms and reached 130.3 ms. The raw report labels the tab as Scene plus Game, but Default keeps both views in the same leaf and `window Game` selects that tab. The last profile recorded zero Scene work and 120.2 ms Game work. Raster and filters still need separate attribution. [Stress fixture](../../stress/stress_main.cpp#L7462) · [Default layout](../../src/editor/workspaces.cpp#L21) · [Game renderer](../../src/editor/render_view.cpp#L1851)

The exact #525 paired quiet run confirmed Game was the only active viewport. All stock and trace arms matched the Game output and the internal color, depth and ID planes for each workload. The forced-raster target was 782 × 383 with 299,506 HDR pixels. The ordinary Game medians were 122.63–122.69 ms for the world and 51.50–51.67 ms for the small scene. Cached frames in the two trace orders took 0.588–0.596 ms for the world and 0.320–0.323 ms for the small scene.

The world trace medians were 79.34–79.88 ms for raster, including 71.55–72.08 ms in shade, and 38.86–39.04 ms for Bloom. The small trace measured 9.50–9.58 ms raster and 40.00–40.03 ms Bloom. Vignette took about 1.6 ms in both. Shadow builds, resolves and cache writes were immaterial in these paired warmed redraws. The timings are nested where the phase contains another phase. These results make the CPU Bloom implementation the next exact-output candidate, including its fixed pyramid, HDR eligibility and per-stage cost.

Raw files and binary pins are in scratch `0684/receipts/baseline-a`. The shared quiet window counted zero interfering builds or tests. [Camera passes](../../src/editor/render_view.cpp#L1851) · [CPU Bloom implementation](../../src/render/camera_filter.cpp#L971)

The optional-library Win64 direct-output gate passed on MSVC 14.51.36231 with release floating-point and link flags. Stock and the rolling-read candidate each passed 48 checks. All nine payloads matched byte-for-byte, including the odd strided HDR backing before and after the effect, opposite-corner no-HDR inputs and outputs, two raw F12 rasters, and both decoded F12 PNGs. This establishes exactness for those independent output cases. The dependency-free build, matched Linux Game proof, and timed performance comparisons remain open. Receipts are in scratch `0684/bloom-exact/win-opt-{stock,candidate}-a` and `win-builds/0684-opt/parity.json`.

The published shade timer encloses opaque deferred shading, the optional CPU splat pass and sorted forward surfaces. The world fixture includes six transparent Toon material definitions and two glass definitions. The recorded 71.55–72.08 ms is a total for these phases. Separate their wall time at the existing stage boundaries and compare exact color, depth, IDs and HDR before assigning the remaining Game cost to opaque shading. [Shade timer](../../src/render/raster.cpp#L948) · [World fixture materials](../../src/editor/editor.cpp#L4929)

The dependency-free Win64 direct-output gate subsequently passed with the same pinned MSVC release settings under the conventional test build. Its independently captured stock and candidate byte sequences matched for all nine odd/strided HDR, no-HDR, raw F12 and decoded PNG payloads. Native exact-output coverage is complete for these cases in both build variants. The matched Linux Game proof, performance pair and broader suites remain open. The dependency-free receipts are in scratch `0684/bloom-exact/win-dep-{stock,candidate}-a` and `win-builds/0684-dep/parity.json`.

The rolling Bloom candidate reduced forced Game frame work in both measured orders. At a 782 × 383 raster, the world fixture's median Game work fell from 121.72 to 115.17 ms and from 123.37 to 114.80 ms. The small fixture went from 51.43 to 45.81 ms and from 52.15 to 45.95 ms. At the Low tier's 524 × 257 raster, the world fixture went from 77.69 to 70.54 ms and from 77.66 to 70.84 ms. The median held-frame differences were within 0.012 ms. The figures cover ordinary Game and filter work together.

All three CPU fixtures matched the final Game pixels and exact internal ARGB, depth, IDs and float HDR values before and after filtering. Each ordinary arm has twenty forced and twenty held samples. The zero-taint window used two physical cores, 8 GiB and zero swap. The separate Windows probes already matched nine captured outputs in each build variant. The broader ordinary render and editor suites are the remaining gate. Raw receipts are in scratch `0684/bloom-rolling/receipts/paired-a`.

The ordinary Win64 candidate groups passed on the pinned 14.51.36231 build. Dependency-free passed 40,719 render and 4,470 editor checks. The optional-library variant passed 40,840 render and 4,496 editor checks. The archived test executables and fixtures were verified before launch. These checks cover the candidate before integration. Combined app and test verification on the current published stack remains required.

The ordinary Linux render and editor groups passed against the pinned #525 base. Stock and candidate each passed 40,721 render and 4,440 editor checks. The runner verified the pinned source inputs before and after the checks. The #527 integration patch preflight matched the stock camera-filter blob from #525 and applied without changes to the patch. The new app, test and stress relink runs under the WSL compile lease. Render/editor groups and filter/editor stress run afterward as separate functional checks.

The stock stage split completed in a reserved window at 06:49 Pacific. The World opaque medians were 36.10 and 37.20 ms, and sorted forward was 36.89 and 37.80 ms. Small opaque took 8.61 and 8.26 ms and did not invoke sorted forward. Neither scene invoked splats. World and Small matched all nine exact outputs across the ordinary and observer captures. The split attributes the stock fixture. It does not add independent Bloom or whole-frame speed claims. Raw receipt is in scratch `0684/game-shade-split/receipts/shade-a`. Task 0691 tracks that follow-up separately.

The combined #527 candidate used exactly one replacement implementation unit. The stock app, tests and stress executables replayed the published baseline byte for byte. Linux stock and candidate passed 40,721 render and 4,440 editor checks each. Quick filters completed the HDR Bloom row and the random stacks with zero problems. Both editor_fuzz runs completed 1,500 frames and 2,674 events with no crashes, stale pictures or missed changes. These are portability and behavior checks. The earlier quiet paired runs supply the headroom measurements.

The combined Windows dependency-free build passed 40,706 render and 4,469 editor checks on MSVC 14.51.36231. The optional package built through the same pinned clean lane and passed 40,827 render and 4,495 editor checks. Receipts are in scratch `0684/joined-527/receipts/check-a` and `0684/joined-527-windows/joined-a`.
