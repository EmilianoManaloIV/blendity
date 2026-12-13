# 0665: Isolate the remaining SideRail pose hitches

- **Status:** in review
- **Authorization:** Owner approved task 0665 in the Blendity Hub. Diagnostic findings from task 0664 define the approved scope.
- **Requirements:** R-13, Q-07
- **Decisions:** ADR 0159, ADR 0160 and ADR 0161 remain in effect. Add an ADR if the measured fix changes their contracts.
- **Implementation:** Planning-led timing investigation with independent test and review.
- **PR:** [Task branch review targeting main](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr+head%3Atask%2F0665-siderail-pose-tail-latency).

## Goal

Find the work that still pushes a sustained SideRail IK or FK movement past 16.67 ms and verify a scoped fix when the cause reproduces.

## Scope

- In: The GPU submission and Scene recording paths associated with the isolated FK spike, and transparency gathering and rig overlay work associated with the IK spike. Use the current published retirement pacing as the baseline.
- Out: Render quality changes, movement or physics changes, and changes to the existing cache expiry thresholds.

## Likely files

- `src/editor/gpu_views.cpp` and `src/editor/editor.h` for transparency pack provenance and the ordinary age sweep. Observe `src/render/gpu_raster.cpp` in the scratch timing build.
- `src/editor/editor.cpp` and the rig overlay renderer for timing the IK path.
- `tests/test_gpu.cpp` or the relevant editor tests if a production change needs a new regression.

## Acceptance criteria

1. Use scratch-only timing probes to separate the time in command recording, allocation or upload, queue submission, and previous-scene and presentation waits. For the IK spike, separate transparent packing and rig overlay work.
2. Compare transparency refresh frames, full-rebuild frames and other frames separately in clean exact-build replays. Reproduce or characterize the four observed misses. Identify the underlying operation before proposing a source change. Record when the evidence supports leaving a path unchanged.
3. Preserve same-frame IK and FK posing, one spring step across 57 chains per movement, card acceptance and exact rendering checks. Run at least 600 distinct movements per gesture on both fixtures with ordinary expiry and the isolated skin expiry route, including release and the next frame. Report every interval above 16.67 ms before closing Q-07.

## Tests and checks to run

- Run the native timed matrix with the same scratch Shinano and SideRail copies and the same input routes as task 0664. Record device and process conditions and repeat any candidate result outside the frame budget.
- Build release app and tests and run the affected groups and editor on the supported Windows and Linux configurations. Add a focused regression for a verified behavioral cause.

## Risks and edge cases

- A transient driver or scheduling delay can resemble a repeatable editor cost. Compare timestamps and repeat the affected case.
- The current shared transparency cohort and paced retirement have independent regression coverage. Keep their resource lifetime and parity checks while diagnosing these intervals.

## Documentation to update

- This task outcome and the performance section of its [changelog fragment](../../changelog.d/0665-siderail-pose-tail-latency.md). ADRs 0159–0161 retain their existing contracts for row refresh, scene completion and detached retirement.

## Outcome

Task 0664 removed the observed retirement hitches in both expiry routes. Two production replay intervals remained before retirement. SideRail IK move 383 took 17.65 ms alongside increased transparency and overlay work. SideRail FK move 18 took 23.66 ms, with a 9.41 ms scene render call and a 0.004 ms previous-scene fence wait. The current trace identifies where time accumulated. The underlying operations remain to be verified.

[IK and FK replay results](D:/Blendity-agent-scratch/0657/0664-production-paced-skin-age/summary.json) · [Retirement task](../tasks/0664-vulkan-mesh-retirement.md)

A second clean replay did not reproduce those two intervals. SideRail FK instead exceeded the budget at movement 570 (17.33 ms, with higher overlay and skin-key time) and at movement 580 (16.79 ms, with all 360 rows rebuilt and 2.07 ms in transparency). Both occurred in the isolated skin-expiry lane. Record absolute presentation and physical-free timestamps at the next capture to separate the cost of logical invalidation from any remaining overlap with the worker.

[Repeat results](D:/Blendity-agent-scratch/0657/0664-production-repeat-skin-age/summary.json) · [Quiet-window log](C:/blab/0664-production-repeat.log)

Across all 4,800 SideRail frames, the four default-expiry runs met the budget on all 2,400 movements. The four isolated-expiry runs contained all four misses. Grouping each run by GPU call modulo 64 and counting full rebuilds separately isolated a recurring cost. Across 76 scheduled transparency refresh frames, the per-run median cadence was 12.87–13.50 ms, versus 10.44–10.65 ms for other frames. The corresponding medians for transparency work were 1.86–1.95 ms and 0.15–0.18 ms. The 17.65 ms IK miss fell on that phase, with transparency work near the other refresh samples and 4.38 ms in the rig overlay. The 16.79 ms miss was the full 360-row rebuild at skin expiry. The two other FK misses fell off the refresh phase. This makes the recurring transparency cost a separate headroom target while the intermittent render-call and overlay spikes still need finer timing.

[First replay traces](D:/Blendity-agent-scratch/0657/0664-production-paced-skin-age) · [Repeat traces](D:/Blendity-agent-scratch/0657/0664-production-repeat-skin-age) · [Shared transparency phase](../../src/editor/gpu_views.cpp)

The existing renderer counters can narrow the first capture. Sample per-draw deltas from `Raster::detail()` for target setup, frame writes, texture tables and staging, command recording, and submission. The submission counter includes command-buffer completion, fence reset, and `vkQueueSubmit`. Add individual timers there only if that counter accounts for the spike. The trace’s current render-call timer includes all of these stages, so the 9.41 ms observation alone cannot identify submission as the cause.

On refresh frames, split transparency list construction from final sorting and packing. The current transparency timer includes both. For overlay spikes, distinguish the IK target overlay from bones, controls, and icons. Both contribute to the same rig-overlay counter. Correlate these deltas with accepted-present timestamps, slot and phase, and physical retirement events.

[Renderer counters](../../src/render/gpu_raster.h#L354) · [Async render path](../../src/render/gpu_raster.cpp#L3868) · [Transparency timer](../../src/editor/gpu_views.cpp#L2240) · [Rig overlay timing](../../src/editor/scene_overlays.cpp#L675)

The normal row-reuse path can keep a transparent triangle list when the row and see-through keys match. A scheduled row refresh instead enters the gather path and queues a fresh transparency job. Any queued job prevents reuse of the previous frame’s packed corner buffer. The first capture should count queued jobs, triangles rebuilt, corners packed, and corner uploads at this boundary. If unchanged transparent geometry accounts for the recurring cost, test whether dependency refresh can keep a proven-equivalent triangle list and packed result. The current see-through key alone is insufficient for this test. Check mesh content, material transparency and vertex-colour inputs, instance indices, camera and culling, equal-depth order, and recovery from raw unversioned material edits. Require exact packed and rendered output parity before taking that path.

[Row reuse and refresh paths](../../src/editor/gpu_views.cpp#L2041) · [Triangle jobs](../../src/editor/gpu_views.cpp#L1798) · [Stable sort and packing](../../src/editor/gpu_views.cpp#L736)

Comparison against each replay's same-phase median separated the four misses. On FK move 18 the scene render call was 9.22 ms above its median. On IK move 383 the rig overlay was 2.54 ms above its transparency-phase median. On repeat FK move 570 the 3D overlays were 3.14 ms above their median. The only full-rebuild miss has no same-run full-rebuild peer. A default-mode IK frame also reached 4.31 ms in the rig overlay at a non-refresh call, so the next capture should time rig overlays independently from transparency.

For the rig overlay, separate the driven-bone scan, the icon candidate scan, control geometry, and IK pole lookup. A pole lookup visits the scene for each displayed pole. If that dominates, a draw-local ordered list of IK constraints can serve pole lookup without keeping scene pointers across frames. It must preserve the first matching constraint, including disabled constraints and duplicate names. For the 3D overlay spike, split static and dynamic overlay recording, including evaluated mesh, collider, and probe work.

[Same-phase comparison](D:/Blendity-agent-scratch/0657/0665-baseline-attribution.json) · [Scene icon pass](../../src/editor/scene_overlays.cpp#L670) · [IK pole lookup](../../src/editor/rig_controls.cpp#L235)

### Paired capture

The quiet-window capture kept the retirement baseline fixed and ran the four fixture and gesture pairs in both expiry lanes. The control build missed two of 4,800 movement deadlines. The instrumented build missed five of 4,800. Each run accepted all 600 movements, stepped 57 spring chains once per movement, and presented release and the following frame.

On scheduled SideRail refreshes, the scene normally gathered 61 transparent jobs, emitted 24,419 triangles and packed 73,257 corners. A refresh spent a median 0.70–0.76 ms sorting and 0.75–0.77 ms packing. Vulkan retained the prior corner upload on typical scheduled and full refreshes because the bytes matched. Preserve the fresh list as the validation input, then keep the prior pack only when exact triangle order, layout and vertex inputs are proven to match.

In the ordinary age lane, SideRail IK movement 254 and FK movement 257 waited 2.79 ms and 2.91 ms respectively for the scene just submitted. Scene queue submissions took about 0.04 ms and no retirement worker overlapped either frame. The next movements rebuilt all 360 rows and repeated transparency packing. The isolated FK miss at movement 580 also rebuilt all 360 rows with no worker overlap. The previously observed overlay spikes did not recur at the same movement positions in this pair.

[Control and instrumented traces](D:/Blendity-agent-scratch/0657/0665-diagnostic-attribution.json) · [Quiet-window log](C:/blab/0665-diagnostic-pair.log)

### Ordinary expiry fence experiment

A scratch build moved the existing age sweep immediately before submission. The first retirement settle for each SideRail gesture fell from 2.79–2.91 ms to 0.004 ms. The affected age intervals were 10.31 ms for IK and 10.07 ms for FK, with the next intervals at 13.72 ms and 13.33 ms. Each of the four runs retired ten mesh batches, accepted all 600 movements, and met the release and following deadlines. SideRail FK missed at movements 2, 194 and 196 outside the retirement window. Those frames combined higher UI, spring and rig-icon time with other scene work.

The production change moves only due, under-budget ordinary mesh expiry before an eligible asynchronous scene submission. Retiring a mesh still removes its own baked-corner blocks. Pressure handling, expired textures, standalone corner cleanup, synchronous draws and traced-shadow draws retain their existing placement. The row generation is captured before expiry so the next draw still invalidates stale card IDs.

[Scratch replay](D:/Blendity-agent-scratch/0657/0665-age-submit-probe-default/summary.json) · [Stage breakdown](D:/Blendity-agent-scratch/0657/0665-age-submit-probe-attribution.json) · [Quiet-window log](C:/blab/0665-age-submit-window.log)

### Joined production replay

Two untainted full matrices verified all 9,600 accepted movements and all release and following frames. The scheduled refresh and the first full rebuild after ordinary or skin expiry reused the packed corners in the typical SideRail sample. The scheduled transparency median fell from 1.87–1.91 ms to 0.41–0.46 ms across the four gesture and expiry combinations. For SideRail, the measured ordinary age fence wait was at most 0.0054 ms with the joined change. The eight SideRail expiry intervals were 11.23–12.93 ms and the following intervals were 12.29–14.27 ms. Release and the following frame met the 16.67 ms budget in all sixteen cases.

Eleven SideRail movements exceeded the budget. Ten were ordinary frames and one was a scheduled refresh whose transparency stage reused the packed corners. None occurred on an expiry or full rebuild, and none overlapped worker releases. Relative to each run and phase median, the missed frames had a median excess of 3.16 ms outside the 3D views, 3.03 ms in the Scene draw, and 0.23 ms in presentation. The editor time outside 3D views includes input, simulation, dock widgets, rig icons and post-dock work. Rig icon and spring time alone account for only part of that excess. The SideRail p95 also rose between the diagnostic and combined runs. Compare the two packages side by side in the same quiet window before drawing a conclusion about overall cadence. Q-07 remains open. A follow-up probe can use buffered editor-thread phase timings and existing dock window counters to separate the remaining sources.

| Replay | SideRail case | Movements over 16.67 ms |
|---|---|---|
| First | Ordinary expiry, IK | 44 at 17.19 ms, 338 at 18.34 ms |
| First | Ordinary expiry, FK | 172 at 17.13 ms, 453 at 18.80 ms, 462 at 16.80 ms, 492 at 17.19 ms |
| Repeat | Ordinary expiry, IK | 142 at 17.14 ms, 216 at 16.91 ms |
| Repeat | Ordinary expiry, FK | 131 at 17.59 ms, 416 at 20.33 ms |
| Repeat | Isolated skin expiry, IK | 200 at 16.98 ms |

[Matched phase metrics](D:/Blendity-agent-scratch/0657/0665-timing-comparison.json) · [Every missed interval and stage delta](D:/Blendity-agent-scratch/0657/0665-production-attribution.json) · [Instrumented package receipt](D:/Blendity-agent-scratch/0657/0665-production-timing/built.json) · [Quiet window](C:/blab/0665-production-pair.log)

### Joined build and regression checks

Both release binaries built on Windows with the Blender libraries, on Windows without them, and on Ubuntu WSL without them. The final Windows application hash matched the stock bank used for the joined timing probe. The task's two native Vulkan tests ran 449 checks with zero failures. They verified equal-depth order, refresh and full invalidation, material edits, instance shifts, UVs, vertex colours, highlights, age at call 256, retirement before submission, live mesh retention, and the dormant Scene slot's exact pixels and geometry after reload.

| Local configuration | GPU checks | Editor checks | Animation checks |
|---|---:|---:|---:|
| Windows with Blender libraries and native Vulkan | 2,716 | 4,496 | 6,378 |
| Windows without Blender libraries | 186 | 4,462 | 6,374 |
| Ubuntu WSL without Blender libraries | 187 | 4,448 | 6,378 |

All checks in the table passed. The independent reviewer approved both changes and the final regression blob. The two full-invalidation fixtures each recorded one card draw, two rebuilt rows, zero copied rows, and one reused corner pack. The dependency-free configurations exercised the CPU coverage and reported their Vulkan skips.

[Native focused log](D:/Blendity-agent-scratch/0657/0665-win-libs-verified/transparency-pack/run.log) · [Native full groups](D:/Blendity-agent-scratch/0657/0665-win-libs-verified) · [Dependency-free Windows groups](D:/Blendity-agent-scratch/0657/0665-win-dep-frozen) · [WSL groups](D:/Blendity-agent-scratch/0657/0665-linux-final-tests)

### Same-window SideRail comparison

The RTX 4070 SUPER ran the instrumented baseline, two joined repetitions, and a second baseline back to back in one quiet window. The baseline missed 32 of 2,400 movement deadlines and the joined build missed 5 of 2,400. The joined p95 was lower in all four paired gestures. Ordinary-phase p95 varied with run order. The scheduled transparency stage remained at 1.93–2.02 ms in the baseline and 0.44–0.46 ms in the joined runs. All release and following intervals met the budget.

| Pair and gesture | Baseline p95 | Joined p95 |
|---|---:|---:|
| First IK | 16.22 ms | 14.15 ms |
| First FK | 14.24 ms | 14.18 ms |
| Reverse-order IK | 14.11 ms | 13.74 ms |
| Reverse-order FK | 14.49 ms | 13.21 ms |

The joined misses were distributed across the ordinary host work. A separate scratch probe timed the work inside and outside the Scene window without changing the product. Its per-phase evidence is available for the remaining Q-07 investigation.

[Same-window results, including every late interval](D:/Blendity-agent-scratch/0657/0665-paired-siderail.json) · [Editor phase probe](D:/Blendity-agent-scratch/0657/0665-editor-phase-attribution.json) · [Quiet window](C:/blab/0665-paired-siderail.log)
