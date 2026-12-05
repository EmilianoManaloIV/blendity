# 0713: Reject out-of-range Toon point lights before normalization

- **Status:** in review
- **Authorization:** Standing owner approval for in-goal task specs above the weekly reserve.
- **Requirements:** R-03, R-05, Q-04, Q-07
- **Decisions:** Preserve ADR 0020 for Toon shading, ADR 0118 for shadow masks, and the existing range curves and light order. No new ADR needed for this internal exact reuse.
- **Implementation:** Separate source, independent test and review roles. Hub controls builds, functional checks, timing and publication.
- **PR:** Pending accepted evidence. Targets main.

## Goal

Reduce time spent on out-of-range Point lights while drawing Toon materials in the CPU Scene view, including transparent Toon surfaces.

## Scope

- In: The scalar Toon branch of `Renderer3D::light_surface`. Reuse its existing distance for the existing Point falloff and defer direction normalization until range contributes.
- Out: Point light ordering, light or material quality, SIMD, lilToon, PBR, spot and area behavior, mask/shadow order, scene and bake settings, and spatial culling. Task 0701 separately investigates the scalar PBR cutoff.

## Likely files

- `src/render/raster.cpp` in `Renderer3D::light_surface`.
- Scratch exact 0709 real pose and bounded material/light vectors. Reuse affected existing render, lighting and editor groups.
- This task, a performance report, and `changelog.d/0713-toon-point-falloff.md` if retained.

## Acceptance criteria

1. Keep the exact Point range curve and fallback. Preserve render results at zero distance, both sides of the range cutoff, both falloff modes, zero and unusual light inputs, and cases with lightmaps, probes and shadow masks. Keep every non-Point operation and the order of contributing Point, spot, area and directional lights.
2. Match stock/candidate color, HDR, depth, IDs and visibility on opaque and sorted-forward ordinary paths within GCC and both MSVC Release flavors. The real Scene pose retains the same 63 raw outputs across seven steady moves and the same Undo endpoint.
3. Count Point visits and range rejections in a separate instrumented build by RGB shading route and material. Show the actual real fixture hits the intended branch. Use same-flavor compiler or disassembly evidence where useful to identify existing computation reuse.
4. Run mirrored ordinary timing, with stock bookends on two distinct cores, 8 GiB and zero swap. Require a real forward-shaded or frame benefit outside drift and preserve the deferred and unlit controls, including a case where most Point lights contribute.
5. Run the relevant lighting, render and editor groups and quick rendering/editor stress. Use ADR 0134 for the whole suite on CI.

## Tests and checks to run

- The actual 0709 CPU low-quality rig drag with exact pose, camera, buffers and Undo.
- Existing Toon and rendering tests plus focused finite and unusual Point light vectors. Keep actual clock runs separate from output capture and count instrumentation.
- Native dependency-free and optional Release comparison within flavor. Keep the original object and link order.

## Risks and edge cases

- Point attenuation in the scalar PBR branch has different exceptional arithmetic. Leave it unchanged.
- Spot and area falloff depend on direction and geometry. Leave their current calculations and order in place.
- Compiler common-subexpression elimination may already reuse the distance. Verify whether avoiding normalization after a zero falloff is observable in real time.
- A high visit count does not prove a high rejection count. Require the separate branch observation before claiming causality.

## Documentation to update

Record exact, counted and timed evidence separately. If retained, update a scoped performance report and use the usual ADR 0123 changelog fragment.

## Outcome

The first count process matched all 63 accepted raw payloads and their matched poses. Its sorted-forward route logged 117,800 Toon and 5,380 PBR calls per steady move, and 6,651,720 Point-loop entries. Point counts include pre-rejection visits from both material families. The separate no-capture process reproduced the same counters and the quiet guard completed cleanly. [Verified census](D:/Blendity-agent-scratch/0709-scene-drag-count/run-c1/profile.json) · [Mirrored phase timing](D:/Blendity-agent-scratch/0709-scene-drag-timing-v2/combined-f1-r1.json)

The GCC Release pair differed only at raster slot 171 after inserting the same fixture entry in both products. All 90 direct cases matched 450 complete output planes across opaque and sorted Toon. The cases include stock-vs-candidate comparisons around both range curves and the direction fallback, actual visible blending, exceptional values, mixed light types and baked visibility guards. The corrected invocation uses an explicit scratch output. The first invocation wrote its test output under the WSL home directory through the service default, and its verified artifacts were relocated to scratch. Both runs produced identical receipts. The real CPU Scene and separate range rejection count are documented below. [Direct receipt](D:/Blendity-agent-scratch/0713-toon-point-falloff/independent/exact-a/verified.json) · [Link receipt](D:/Blendity-agent-scratch/0713-toon-point-falloff/independent/build-a/build.json)

The quiet real CPU Scene capture passed with the reviewed raster change. It reproduced the seven steady Off drag moves, their pose and camera, actual Undo, exact submitted/rasterized geometry and all 63 accepted payloads. The guard recorded exit zero and no taint. Direct vectors separately cover HDR and display behavior where the real Scene receipt exports other planes. Range rejection and elapsed measurements remain distinct. [Scene receipt](D:/Blendity-agent-scratch/0713-toon-point-falloff/independent/scene-a/verified.json) · [Clean guard and adapter binding](D:/Blendity-agent-scratch/0713-toon-point-falloff/scene-launch/jobs/a/hub-accepted.sha256)

The separate stock census completed on the same real pose with a clean guard and zero swap. Every steady move reached 6,361,200 sorted Toon Point falloff evaluations. Of those, 6,118,322 returned zero (96.18%). All 578,070–602,370 deferred Toon Point evaluations per move also returned zero. The same run found 12.23–12.27 million zero-falloff deferred PBR visits per move, behind the separate scalar PBR route. This qualifies the Toon workload for isolated timing. [Verified range census](D:/Blendity-agent-scratch/0713-toon-point-falloff/route-count/run-c2/verified.json)

The admitted forward window completed with zero guard taint. On seven fresh actual drag moves, median paired savings were 15.89 ms for ordinary frame body, 14.57 ms for the complete Scene draw and 14.42 ms for the full main raster flush. Corresponding within-window stock drift was 0.72, 0.92 and 1.46 ms. This is one order. The reverse run and its across-window stock comparison determine repeatability. Complete Scene and flush clocks include their other work. [Forward process](D:/Blendity-agent-scratch/0713-toon-point-falloff/timing/run-f1/process.json) · [Forward guard](D:/Blendity-agent-scratch/0713-toon-point-falloff/timing/run-f1/window.log)

The reverse timing window completed cleanly. Ordinary frame-body savings were 15.89 ms forward and 14.03 ms reverse, both above the 3.18 ms matched stock-drift threshold. The full Scene and raster flush gains also cleared their respective thresholds in both orders. The native and retention checks below passed. Joined ordinary release checks remain. [Performance report](../perf/0713-toon-point-falloff.md)

The ordinary GCC retention fixture passed all opaque and sorted cells with 16 in-range Toon Point lights or an unlit material. Stock and candidate matched 40 complete planes. Both lit samples changed when the lights were removed, and both unlit outputs remained byte-identical. The separate uninstrumented control clock is documented below. [Retention parity](D:/Blendity-agent-scratch/0713-toon-point-falloff/retention-controls/exact-a/verified.json)

The isolated four-cell Linux control clock completed with a clean guard. Opaque all-in-range Toon saved time in every pair. Sorted all-in-range and both unlit controls had mixed comparisons. No cell showed a repeatable slowdown outside stock drift. [Control receipt](D:/Blendity-agent-scratch/0713-toon-point-falloff/retention-controls/clock-a/receipt.json)

The dependency-free and optional MSVC Release pairs each matched 450 complete output planes across all 90 direct cases. The first wrapper stopped at an undefined packaging helper after linking. The recovery verified the linked products and ran both comparisons without rebuilding. Independent source review approved the change on #532. All joined release tests passed. [Source review](D:/Blendity-agent-scratch/0713-toon-point-falloff/independent/source-review-532.md) [Recovery record](D:/Blendity-agent-scratch/0713-toon-point-falloff/native-exact-recovery/RUN.md) · [Dependency-free parity](D:/Blendity-agent-scratch/0713-toon-point-falloff/native-exact-recovery/exact-dep/verified.json) · [Optional parity](D:/Blendity-agent-scratch/0713-toon-point-falloff/native-exact-recovery/exact-opt/verified.json)

The exact combined GCC build on #532 passed 9,951 lighting, 40,721 render and 4,440 editor checks. Tested control and candidate ran the same 995 unit cases, 26 quick editor-render rows and 39 responsiveness rows. The two-core, 8 GiB functional service completed without swap. These stress runs verify the routes and outcomes. The isolated mirrored rig measurements provide the performance evidence. [Joined Linux result](D:/Blendity-agent-scratch/0713-toon-point-falloff/joined-gcc/functional/suites-a/summary.json)

The combined Windows dependency-free Release build passed 9,949 lighting, 40,706 render and 4,440 editor checks. The control and candidate completed matching editor-render and responsiveness routes, with 26 and 39 quick rows respectively. [Windows dependency-free result](D:/Blendity-agent-scratch/0713-toon-point-falloff/joined-windows/functional/run-dep-a/dep/summary.json)

The combined Windows optional-library Release build passed 10,005 lighting, 40,827 render and 4,466 editor checks. Both arms completed the same 26 editor-render and 39 responsiveness rows. [Windows optional result](D:/Blendity-agent-scratch/0713-toon-point-falloff/joined-windows/functional/run-opt-a/opt/summary.json)
