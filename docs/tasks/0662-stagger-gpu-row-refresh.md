# 0662: Spread opaque GPU row refreshes and keep transparent refreshes together

- **Status:** in review
- **Authorization:** Owner approved the draft tasks and ADRs in the Blendity Hub.
- **Requirements:** R-13, Q-07
- **Decisions:** ADR 0160 updates the row-refresh contract in ADR 0125.
- **Implementation:** Planning-led GPU cache change with separate test engineer and code reviewer.
- **PR:** [#514](https://github.com/EmilianoManaloIV/blendity/pull/514), published head `20e1c4fe02010b5f8865a0e4631d4e6a499b4a25`.

## Goal

Avoid rebuilding all rows of the environment on one movement frame while a rig is posed. Preserve resource lifetimes, render output and the periodic revalidation of rows.

## Scope

- In: Runtime scheduling for periodic instance-row refresh in the existing GPU view cache. Opaque rows may refresh in separate cohorts. Transparent rows refresh together.
- Out: Changes to material or transparency rendering, cache eviction thresholds, physics, scanout and intentional render quality. The CPU skin scan is separately scoped in task 0661.

## Likely files

- `src/editor/gpu_views.cpp`, row-copy eligibility, per-slot refresh tracking and cache publication.
- `src/editor/editor.h`, the runtime row cache state and its contract.
- `tests/test_gpu.cpp`, row refresh, verification, resource lifetime and pixel tests.
- `docs/decisions/0160-gpu-row-refresh-cohorts.md`, its index, and a `changelog.d/0662-stagger-gpu-row-refresh.md` fragment.

## Acceptance criteria

1. In normal row-cache use, visit the row cohorts due since that slot last published a valid gather. Opaque rows use positional cohorts. The previous frame's transparent rows use one common cohort. Interleaved windows, a dormant slot, and counter wrap cannot miss a refresh. A delay of at least 64 global calls refreshes every row before any copy.
2. Keep existing whole-gather invalidation on device, different global view inputs, stale card IDs, or unrecordable rows. Leave exact full verification independent. Verify an intentionally unversioned material edit is detected in verify mode and repaired by its ordinary periodic refresh. Keep pixel and packed-data parity, including transparent row order and changes in visibility or layer settings.
3. Over at least 320 global calls with several interleaved slots, keep live material textures and baked pages and corner buffers, age out unused resources, and reconstruct correctly after eviction or device change. Compare card IDs, unexpected uploads, rendered pixels and guard deadlines.
4. In alternating physics-enabled Shinano and SideRail IK/FK runs, record every missed 16.67 ms interval, scene-side row and see-through work, and the first move. Confirm one spring step across 57 chains per movement. Test this change by itself and on the joined skin-optimization stack. Keep the existing performance contract until the app build passes every required measurement.

## Tests and checks to run

- Target the round 471 GPU instance-row cases and add checks for one, two and four slots, 64-call gaps, scheduled refresh counting and forced verify.
- Build release app and tests. Run GPU and editor groups in the Windows Blender-library build, dependency-free Windows and Linux. Verify native pixels on the reserved card.
- Repeat the quiet SideRail and Shinano matrix, recording packed transparency, startup and poll or fence cost separately.

## Risks and edge cases

- Fully spreading transparent rows triggered frequent whole packing of sorted see-through triangles and worsened the benchmark. Shared transparent refresh still uses the actual rebuild path. A live scene can still repack on real changes or invalidation.
- Updating only the material texture dependency list would miss baked page textures and corner buffers. Continue running the existing reconstruction for each due row.
- Extra refresh cohorts can increase ordinary per-frame work. Record whole-gesture timing and texture/mesh traffic as well as the deterministic peak.

## Documentation to update

- Accepted ADR and index, task outcome and architecture and performance fragment under ADR 0123. Note any compatibility and time-budget limits.

## Outcome

The original path rebuilt all 360 SideRail instance rows at IK movement 39 and FK movement 42. The host GPU stage took roughly 4 ms and the timed scene fence took less than 0.006 ms on the representative traced frames. A prototype with independent cohorts for all rows increased transparency repacking and deadline misses, from 1 to 10 across 360 movements. It was rejected. [Initial comparison](D:/Blendity-agent-scratch/0657/0660-gpu-row-cohort-timing/report.txt)

The revised prototype refreshed transparent rows together and lowered the per-run IK host GPU peaks from 4.10–5.13 ms to 1.36–1.67 ms. SideRail IK had no misses across 180 moves, down from one, and FK had no misses in either variant. The worst FK interval rose from 15.10 to 16.13 ms. [Revised comparison](D:/Blendity-agent-scratch/0657/0660-gpu-row-shared-transparency-timing/report.txt)

The two scratch optimizations together met the 16.67 ms budget on all 720 tested movements, compared with three misses in the control. Worst SideRail intervals were 14.77 ms for IK and 15.31 ms for FK. All samples recorded one spring step and card acceptance. [Combined comparison](D:/Blendity-agent-scratch/0657/0660-combined-follow-ups/report.txt)

The native round 662 regressions passed 320 checks, including all 12 independently edited opaque materials in one interleaved slot at 64 global calls. Explicit verification passed 318 checks and reported zero stale pictures. The original round 471 cases passed 114 checks and found zero pixel differences. Their steady-state fixtures verify the draw count and warm two actual poses before measuring. The 5,000-object scene rebuilt at most 318 rows per measured frame against a 324-row bound, and the six-mesh avatar peaked at 205 rows with the expected shared transparent cohort. [Native logs](D:/Blendity-agent-scratch/0657/0662-win-libs-final)

The release app and tests built in each configuration. Vulkan-specific cases ran on the native Windows NVIDIA GeForce RTX 4070 SUPER. Dependency-free builds exercised their available paths.

| Build | GPU group | Editor |
| --- | ---: | ---: |
| Windows with Blender libraries | 2,202 | 4,496 |
| Dependency-free Windows | 186 | 4,463 |
| Dependency-free Ubuntu WSL | 187 | 4,448 |

In the same quiet window as task 0661, paired 120-movement cases exercised the row refresh alone and with the weight scan. On SideRail, the maximum rows rebuilt per move fell from 360 to 75 for IK and 77 for FK. With the optimized weight scan, worst host GPU work fell from 4.38 to 4.08 ms for IK and from 4.32 to 3.95 ms for FK. Both settings met all 480 deadlines. The joined FK peak was 15.75 ms on the first move, compared with a 14.62 ms peak with the weight scan alone. This short replay leaves long-duration cache expiry to task 0664. [Row-refresh comparison](D:/Blendity-agent-scratch/0657/0662-production-replay/summary.json) · [Weight-scan controls](D:/Blendity-agent-scratch/0657/0661-production-replay-v2/summary.json) · [Quiet-window log](C:/blab/0661-0664-production-gpu.log)

Sources: `src/editor/gpu_views.cpp` (row reuse, full verification, texture and corner resources, transparent sorting), `tests/test_gpu.cpp` (round 471 lifetime and render-cache cases), and ADR 0125.
