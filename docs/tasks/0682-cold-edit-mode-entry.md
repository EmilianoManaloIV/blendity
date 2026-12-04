# 0682: Reduce the first frame entering Edit Mode on a dense mesh

- **Status:** in review
- **Authorization:** The owner granted standing approval for in-goal task specs and ADRs on 2026-12-04 Pacific while more than 10% of the weekly Codex allowance remains.
- **Requirements:** R-05, R-07, Q-04.
- **Decisions:** Preserve the first-entry overlap schedule in ADR 0162, edit representation, overlay and Undo semantics. Record an ADR before changing cache ownership or a mode-transition contract.
- **Implementation:** Modeling implementer with independent test and review. Coordinate mesh and Scene files with tasks 0677 and 0680.
- **PR:** [#530](https://github.com/EmilianoManaloIV/blendity/pull/530) targets main. Initial reviewed head `4dfbd5a718d7be55c83af1b777c4aec1f5ee20b4`.

## Goal

Reduce the cold foreground work when opening a dense mesh in Edit Mode. Keep selection, geometry, view and overlap feedback correct.

## Scope

- In: Isolate the Edit command, flat render-mesh and edge-cache construction, first Scene raster and cage work, and the foreground overlap launch. Optimize a measured synchronous source with an exact control.
- Out: Lower edit display quality, delay required feedback, change selection or Undo semantics, or credit time moved outside the first frame without accounting for where it went.

## Likely files

- `src/editor/scene_view.cpp`, `src/editor/scene_overlays.cpp`, `src/editor/render_view.cpp` and `src/scene/mesh.cpp`.
- A separate CPU cage trial owns the cage calls in `src/editor/scene_overlays.cpp` and the overlay projection helpers in `src/render/raster.cpp` and `src/render/raster.h`. Coordinate the raster diff with 0678 before combining changes.
- `src/editor/zfight.cpp` only if the stock phase split implicates foreground preparation or publication there.
- A focused editor or modeling regression and the task changelog fragment if retained.

## Acceptance criteria

1. Reproduce the #525 500k sphere response and a 50k control in independent processes on two distinct cores with 8 GiB and no swap. Preserve the original two preframes. Record dispatch, first and following frame times and time to valid overlap feedback separately.
2. Attribute cold flat-mesh and edge preparation, Scene raster and cage work, and overlap key, launch and eventual publication. Use stock cache prewarming as a separately timed control and preserve the ordinary Edit route in the actual before/after comparison.
3. Require a repeatable improvement in both orders, with exact original mesh bytes, active object and mode, entry selection and history depth, Scene color, depth and IDs, and ordered completed overlap pairs. Verify the bound Edit toggle, real selection and Undo of a known edit. Preserve smaller-mesh behavior.
4. For the cage trial, compare the ordered CPU draw records and Scene buffers before combining with the flat-mesh change. Reuse clip-space vertex positions only within the current CPU cage draw. Preserve the separate world and view-projection operations, near clipping, depth tests, draw order, every element mode and the GPU route. Exercise orthographic and perspective views, visible and culled primitives, selected and hidden geometry, serial and threaded batches, and the memory fallback. Check allocation and packing costs alongside projection and the whole frame.

## Tests and checks to run

- Run the focused exact fixture, affected Windows and Linux modeling and editor groups, and relevant quick stress on the combined tree.

## Risks and edge cases

- The original measurement combines command and first headless frame. The tray label proves worker launch, and further measurement is needed to attribute elapsed time.
- Cold render-mesh preparation and edit-cage traversal are different costs. A cache-prewarm control can merely move the cost.
- The Modeling Tools panel can request overlap refresh before the overlay does. Preserve progress and same-frame input behavior along either route.

## Documentation to update

- Record the phase split, matched exact evidence and first-response cost. Add a performance changelog fragment for retained code.

## Outcome

The quiet #525 responsiveness report measured 333.3 ms across the single Enter Edit Mode sample on the dense sphere, with Overlap check in the tray. The fixture has 500,738 vertices, 501,760 faces and 2,004,992 corners. The timer stops after the command and first step in this case. Exact foreground stand-ins include cold flat-mesh and edge preparation, edit-cage projection and raster work, and overlap key and worker launch. Stage attribution before selecting a change. [Stress timing and stimulus](../../stress/stress_main.cpp#L6703) · [Edit entry](../../src/editor/scene_view.cpp#L1676) · [Mesh cache](../../src/scene/mesh.cpp#L1406) · [Overlap scheduling](../decisions/0162-coalesce-heavy-edit-overlap-scans.md)

The exact #525 quiet ordinary run completed all eight paired cases. The first Edit Mode envelope for the 500,000-face preset had a 332.22 ms cold median and a 168.28 ms median after explicit flat mesh and incidence preparation. The two first-frame differences were 166.90 and 160.40 ms. Preparation itself took 90.97 ms median in the warmed arm. Dispatch was 1.31 and 1.02 ms, respectively. The cold first frame reported 122.67 ms for flat-mesh builds and 13.94 ms for edge builds, while the warmed arm reported zero for those phases. Status reached current after a 1,430.11 ms cold median and a 1,209.58 ms warmed median. These are envelope and attribution controls, distinct from a net product improvement.

At the 50,000-face preset the cold and warmed first envelopes were 46.91 and 30.54 ms. Explicit preparation took 9.00 ms median. Both sizes use the stock headless Custom tier at scale 1 and two physical cores. The formatter had incorrectly rejected the valid Custom tier value of -1. The corrected formatter accepted the original raw results without rerunning frames. Scope and exact output still need the separate internal-phase trace and stock cold/warm proof. [Preset and edit entry](../../src/editor/editor.cpp) · [Render mesh cache](../../src/scene/mesh.cpp)

Raw logs, result hashes and the recovered report are in scratch `0682-cold-entry/blendity-0682-ordinary.0HlMmG7z`. The encompassing timing window counted zero interfering builds or tests.

The separate clean trace reproduced a 331.66 ms dense cold first-frame envelope. Its first-frame medians included 120.13 ms recorded for flat mesh building, 13.82 ms for edge building, 86.89 ms for the cage scope and 57.35 ms for raster flush. These timers include nested work and should be read by scope. The foreground overlap key and launch took 2.03 and 0.09 ms. The current-overlap receipt on the cold arm arrived after a median of 1,510.51 ms. The smaller trace reported a 45.52 ms cold first-frame envelope.

The trace and ordinary binaries produced identical first and completed Scene color, depth and picking data on both Cold and explicitly warmed paths. The saved original scene and ordered overlap lists also matched. Both sphere overlap lists were empty. The real bound Tab, known face selection/deletion and Undo witness passed. The clean window and role-owned capture separate this stock equality proof from the still-pending candidate timing. Raw trace logs are in scratch `0682-cold-entry/blendity-0682-trace.K8u2blcD`. Proof logs, digests and the canonical stock data archive are in `0682-cold-entry/blendity-0682-proof.CjtPIZ4o`.

The cage subphase observer matched the exact archived Scene proof for both fixtures and both cold and prewarmed paths. Its dense first-frame medians for cold and prewarmed entry were 25.15 and 20.78 ms for line preparation and 37.91 and 29.28 ms for dots. World projection was under 0.85 ms in both. Whole-frame and outer cage observer controls varied by run order, so the phase split identifies work to compare on uninstrumented builds. The same vertex-to-clip transform currently runs at both line endpoints and again for the vertex dot. A separate trial will compare reuse of that homogeneous position while preserving the rest of the renderer's arithmetic. Raw receipts are in scratch `0682-cold-entry/cage-phases`.

The frozen flat-normal candidate ran on the two-core, 8 GiB, zero-swap Linux fixture in both ordinary orders. The dense 500k scene's dispatch plus first-frame times moved from 337.00 to 244.95 ms and from 334.53 to 247.66 ms. The two dense first-response gains were 92.05 and 86.88 ms. First flat build moved from 124.42 to 70.89 ms and from 130.41 to 71.78 ms. Overlap feedback was valid 148.47 and 136.06 ms earlier. The later-frame maximum changed by −0.59 and +0.38 ms. At 50k, the first-response changes were −5.52 and +3.39 ms, within the 11.38 ms spread of the two stock runs. The small fixture has no repeatable speed claim. The ordinary and separate proof runs shared a zero-taint window. The proof matched every archived original scene, first and completed Scene color, depth and ID plane, ordered overlap list, and the real Tab/click/Undo journey at both sizes. Scratch evidence is in `0682-cold-entry/flat-normal-compare/receipts/{ordinary-a,proof-a}`.
Both exact #526 native product configurations passed the render, modeling, and editor groups. The dependency-free build passed 40,706 render, 33,135 modeling and 4,464 editor checks. The Vulkan and Blender-library build passed 40,827 render, 35,461 modeling and 4,486 editor checks. Each replay verified the original app and test packages before building the same frozen flat-normal replacement, then verified the candidate in a scratch source mirror with the tracked fixtures. Both builds use the pinned MSVC 14.51.36231 release configuration. Raw logs and input provenance are in scratch `0682-cold-entry/native-product-gates`.

The cage-only #525 candidate now passes the dependency-free native Windows direct comparison. All 14 cases matched in the plain and traced builds. Raw framebuffer, depth, picking IDs, world record replay and prepared command data matched. Each variant also matched its own plain versus instrumented framebuffer and world record. The two full app replays matched the originals after verifying the timestamp fields. The ordinary Linux stock and candidate render and editor groups passed 40,721 and 4,440 checks each. This verifies the direct cage calculation and those suites. Independent Linux direct proof, the editor journey and paired performance are separate. Receipt is in scratch `0682-cold-entry/cage-clip-windows-link-r2/proof-cage-r2-a`.

The dependency-free Linux cage-only candidate passed the same 14-case direct proof, using exact stock and candidate app replays and independent GCC header closures. The plain and traced receipts match framebuffer, depth, IDs, ordered command data, and world replay. The same-variant controls matched the visible planes with and without counting. The real Editor timing and native GPU bypass are still separate. See scratch `0682-cold-entry/cage-clip-linux-functional/receipts-direct-functional-a`.

The flat-only #527 combined Linux builds passed identical ordered lists of 435 modeling, 326 render and 361 editor tests. Render and editor passed 40,721 and 4,440 assertions on both builds. Modeling passed 33,135 on stock and 33,137 on candidate. The first wrapper stopped at aggregate equality. The unchanged worker-poll test produces different passing assertion counts even when replaying the same stock binary. An independent check preserved that result and required the exact named lists and zero failures. The old full logs did not identify which test produced the two additional assertions. The separate paired quick editor and geometry stress passed, with the documented common pre-existing curved result. The exact combined source now advances onto PR #528 for final verification.

The final #528 production diff passed independent source review. The ordinary coverage audit, command sweep, HCI and cited manual checks passed. The strict widget audit returned exit 1 with the same 173 uncovered labels and byte-identical report on the candidate and #528 parent. Task 0698 tracks the separate chain fix. Scratch receipts are in flat-publication-draft/review-flat-528.md and flat-publication-draft/chain-audits-a/summary.json.

The combined #528 dependency-free Windows release package passed all three required groups: 40,706 render, 33,135 modeling, and 4,469 editor assertions. The package was sealed before and after the tests, and the named witnesses passed. Scratch receipt is in flat-only-528-windows/j528-a/verify-dep-v528-a/summary.json.

The combined #528 optional-library Windows release package also passed the three affected groups. It recorded 40,827 render, 35,458 modeling, and 4,495 editor assertions. The named witnesses passed and the package and source were checked again after the runs. Scratch receipt is in flat-only-528-windows/j528-a/verify-opt-v528-a/summary.json.

The combined #528 Linux builds each passed the same 435 modeling, 326 render and 361 editor tests in order. Stock and candidate recorded 33,135 and 33,136 modeling assertions, respectively. Both recorded 40,721 render and 4,440 editor assertions. Each of the eight balanced focused controls for the unchanged round 669 overlap worker-poll test passed 57 assertions. The full modeling totals do not identify the test responsible for the extra assertion. Scratch receipt is in flat-only-528/receipts/units-check-a/summary.json.

The paired combined #528 Linux quick stress matched stock, candidate and the verified #527 behavior summary. Editor recorded zero crashes, stale pictures or missed changes. Modifiers completed 7,902 operations and built 90 shapes with zero problems. Curved completed 1,934 operations with the same one pre-existing geometry problem and 24 operation results with increased overlap. Its 178 projected draws included 61 refusals, zero problems and zero increased-overlap results. Scratch receipt is in flat-only-528/receipts/stress-check-a/summary.json.

The joined revision on task 0698 passed the required route and exact widget-baseline check, the independent coverage self-tests, HCI, sweep, citations, performance tools, and fragment audits. The strict widget report is unchanged at 173 existing gaps. The joined application and test sources match the sealed 0682 product verification because task 0698 changes only Python and shell verification files and documentation.
