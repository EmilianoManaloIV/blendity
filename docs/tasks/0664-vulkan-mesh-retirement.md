# 0664: Retire aged Vulkan mesh buffers without blocking a held pose

- **Status:** in review
- **Authorization:** Owner approved the draft tasks and ADRs in the Blendity Hub.
- **Requirements:** R-13, Q-07
- **Decisions:** ADR 0161. Extends the lifetime work in ADR 0159.
- **Implementation:** Planning-led Vulkan change with separate test engineer and code reviewer.
- **PR:** [#515](https://github.com/EmilianoManaloIV/blendity/pull/515), published head `f394d1254237c75025bad7253073077633256c76`.

## Goal

Avoid editor-thread deallocation spikes during a sustained IK or FK gesture. Preserve the pose, springs, current memory pressure limits and resource lifetime.

## Scope

- In: The Vulkan path for retiring unused ordinary and skinned mesh buffers from both age sweeps. Use the measured skin and ordinary mesh buffers as the retirement payload. Keep descriptor-pool and RT bookkeeping on the renderer thread.
- Out: Changing the age thresholds, skipping frames, moving a batch to mouse release, or changing pressure behavior on another backend.

## Likely files

- `src/render/gpu_raster.cpp`, `gpu_raster.h`, and the raster's ray-shadow allocation helpers in `gpu_raster_rt.cpp` and `gpu_raster_rt.h`.
- `src/editor/gpu_views.cpp` and `src/editor/gpu_skin.cpp` if age-only removal needs an explicit path.
- `tests/test_gpu.cpp`, ADR 0161 and its index, and a `changelog.d/0664-vulkan-mesh-retirement.md` fragment.

## Acceptance criteria

1. Keep logical age eviction batched and invalidate row IDs in the same order. After the owning scene work is complete, detach handles before queueing any off-thread release. Keep slot reuse, descriptor pools, pending uploads and skin/RT bookkeeping safe.
2. Bound queued and actively freeing allocations by count and actual allocated bytes. Verify existing pressure and allocation-failure behavior, and join before renderer or device teardown. Test repeated add/remove, slot reuse, uploads, skin retirement, and failure or fallback.
3. Verify exact rendering and same-frame posing after the two expiry routes. Cover at least 600 uninterrupted distinct movement events per gesture on Shinano and SideRail, including the ordinary and skin age boundaries, with one spring step over 57 chains on each movement. Check the release frame and later frame for a moved hitch. Close Q-07 only if all required measured intervals stay at or under 16.67 ms.

## Tests and checks to run

- Focused GPU lifetime and rendering tests, then GPU and editor groups in the supported Windows and Linux builds, including a native Vulkan run.
- Use two-window detach/resize and active device change where supported. Exercise memory-pressure backpressure and joins independently from the cadence check.
- Run the sustained matrix in an exclusive window. Record actual deadline misses, current and prior fence waits, each component of mesh release, pending memory and IDs, first move, and mouse release.

### Lifetime test cases

Use the existing raster test conventions in `tests/test_gpu.cpp`. Exercise ordering with a controlled release gate or equivalent event trace. Cadence comparisons use the native timed suite.

| Case | Proof |
|---|---|
| Pending upload, removal and immediate slot reuse | Stage an update to an old mesh without submitting the update. Retire the mesh, reuse its numeric slot for a differently shaped mesh, then render and compare the replacement with a fresh raster reference. Observe the release while the old handles are still pending and again after they have been destroyed. The upload must neither target retired handles nor alter the replacement. |
| Skin and ordinary resource ownership | Retire a posed skin and check that its ID rejects palette updates immediately. Render a replacement in the recycled slot before releasing the old allocations. Verify old handles are retired once and the replacement renders identically after the queue drains. Keep the existing skin parity and duplicate removal cases. |
| Backpressure and fallback | Hold one batch in progress, fill the configured retirement limits with small fixtures, and verify in-flight allocations count against both limits. Release the test gate and check that pressure handling completes, with no pending bytes or lost handles. Inject allocation failure after the vertex buffer is allocated and verify the partial pair is cleaned up. Exercise synchronous recovery if enqueue is unavailable. |
| Fence failure and device teardown | Simulate an unsuccessful wait while the resource is still owned and verify no early release is submitted. Close or switch the raster with retirement in progress. Record that releases finish before device destruction, including error paths. |
| Scene and skin age sweeps | With a sustained drag on both fixtures, observe the underlying age sweeps and resource generation changes. Physical frees must not introduce additional logical invalidations. Check present acceptance, spring steps, deadline misses and release-frame cadence separately. |

Source anchors are `VulkanRaster::add_mesh`, `remove_mesh`, `free_buffer`, `drop_pending` and `destroy` in `src/render/gpu_raster.cpp`. The existing round 519 tests cover skin removal and CPU/card output parity. The round 565 tests show how to inject draw failures and compare a render with a fresh reference. They leave queued retirement and concurrent teardown to the new cases.

## Risks and edge cases

- Deallocation can contend with driver submission even on a worker. Time those calls, and retain the synchronous pressure fallback.
- The owning device and allocator must outlive pending frees. A failed wait cannot release resources until safe teardown.
- Repeated ID generation changes force full transparent-row prep on SideRail. Preserve one logical eviction sweep even if physical frees are queued.

## Documentation to update

- ADR and index, this task outcome, and architecture and performance changelog sections under ADR 0123.

## Outcome

Clean tracing tied the reproducible call-320 hitch to one ten-mesh eviction. The observed sweep took 13.75 ms and moved to call 321 when the sweep was shifted by one call. Running before submission reduced one fence wait from 1.12 ms to 0.004 ms, but the frame still took 22.53 ms. The measured cost is concentrated in releasing ordinary mesh and skin buffers.

A one-mesh-per-frame experiment eliminated the two Shinano deadline misses and increased SideRail misses from 3 to 20 over 1,200 SideRail movements. On SideRail the repeated ID bumps rebuilt all 360 instance rows and repeatedly repacked transparency. Holding ordinary age-only removal during the test gesture made call 320 meet budget in all four cases, but each run still missed at movement 580. Direct tracing confirmed that the separate 600-gather skin-stand expiry retired the same ten skinned meshes during movement 580. In the clean Shinano IK capture, skin cleanup totalled 9.92 ms and ordinary mesh-buffer release totalled 3.99 ms. The scene fence and RT cleanup each totalled under 0.01 ms. A second clean trace split the skin span. Across ten retirements, skin-buffer release took 9.85 ms and ordinary mesh-buffer release took 4.23 ms. Descriptor frees took 0.006 ms in total. The ordinary age sweep showed the same split at call 320. This supports moving detached buffer allocations and leaving descriptor-pool calls and RT cleanup on the renderer thread.

[Clean sweep shift](D:/Blendity-agent-scratch/0657/0660-sweep-shift/summary.json) · [Fence split](D:/Blendity-agent-scratch/0657/0660-sweep-submit/summary.json) · [Paced releases](D:/Blendity-agent-scratch/0657/0660-sweep-budget/summary.json) · [Deferred ordinary age removal](D:/Blendity-agent-scratch/0657/0660-sweep-hold/summary.json) · [Skin-stand and release component trace](D:/Blendity-agent-scratch/0657/0660-retirement-attribution/shinano-ik-combined-1/output.log) · [Descriptor and buffer split](D:/Blendity-agent-scratch/0657/0660-skin-release-split/shinano-ik-combined-1/output.log)

Independent review identified a device-wide allocation limit that applies while retired buffers remain physically allocated. The raster and its ray shadows now share the count. At the cap, allocation waits for pending frees and refuses the request if the count stays at the cap. An allocation pressure result can retry once after retirement frees memory. Independent regressions gate the worker at the device limit and inject an allocation pressure result. Both exercise slot reuse and exact mesh readback. The revised allocator passed independent source review. [Vulkan device memory allocation limit](https://docs.vulkan.org/refpages/latest/refpages/source/vkAllocateMemory.html#VUID-vkAllocateMemory-maxMemoryAllocationCount-04101)

The joined native Windows build passed all 65 focused retirement checks on the NVIDIA GeForce RTX 4070 SUPER. These cover pending uploads, failed waits, slot reuse with old allocations still held, posed skins, byte and allocation limits, retry under injected pressure, synchronous fallback, and teardown ordering. [Native retirement log](D:/Blendity-agent-scratch/0657/0664-win-libs-final/retirement/run.log)

The joined release app and tests built in all three local configurations before and after introducing pacing. The native GPU group includes the existing window, device switch, and ray-shadow cases. The table records the final paced candidate.

| Build | GPU group | Editor | Animation |
| --- | ---: | ---: | ---: |
| Windows with Blender libraries | 2,267 | 4,496 | 6,378 |
| Dependency-free Windows | 186 | 4,470 | 6,374 |
| Dependency-free Ubuntu WSL | 187 | 4,448 | 6,378 |

The first joined worker candidate completed 4,800 sustained movement events, with one accepted card frame and one spring step over 57 chains on each. The eight runs each missed one deadline exactly at their ten-mesh retirement. Ordinary expiry peaked at 23.41–27.24 ms and isolated skin expiry at 17.47–24.25 ms. All release and following frames met the budget. The worker performed all 80 physical batches. The heaviest ordinary case also spent 3.37 ms settling the scene before detachment. Isolated skin retirement missed with a wait of at most 0.005 ms. The retirement candidate requires further latency work before publication. [Ordinary expiry](D:/Blendity-agent-scratch/0657/0664-sustained-default/summary.json) · [Isolated skin expiry](D:/Blendity-agent-scratch/0657/0664-sustained-skin-age/summary.json) · [Quiet-window log](C:/blab/0661-0664-production-gpu.log)

The slow phase moved with the point where retirement runs. Ordinary expiry coincided with 9.77–14.53 ms in presentation. Isolated skin expiry ran before scene submission and coincided with 1.24–9.58 ms in the render call. The worker took 13.32–16.40 ms to release all ten batches back-to-back, with zero queue or memory-cap fallbacks. A scratch replay with 8 ms between physical mesh batches met all 4,800 movement deadlines and all release and following deadlines, with a worst interval of 16.30 ms. Logical eviction stayed batched in both routes. A per-buffer trial had two misses outside the retirement windows. The production candidate adds the mesh-batch pacing with pressure and shutdown bypasses. [Batch-paced tests](D:/Blendity-agent-scratch/0657/0664-paced-batch-default/summary.json) · [Isolated skin paced tests](D:/Blendity-agent-scratch/0657/0664-paced-batch-skin-age/summary.json) · [Paced window log](C:/blab/0664-paced-retirement.log)

The final production replay retired all ten batches in each of the eight cases and met the frame budget on each expiry and through the subsequent physical releases. The ordinary expiry intervals ranged from 9.67 to 16.46 ms, and the isolated skin expiry intervals from 7.55 to 14.45 ms. All eight release and following frames also met budget. Every movement presented a card frame and stepped 57 spring chains once. Two of the 4,800 movements exceeded the budget before either retirement started in their respective runs. SideRail IK move 383 took 17.65 ms, with increased transparency and rig overlay work. SideRail FK move 18 took 23.66 ms, including 9.41 ms in the scene render call with a 0.004 ms previous-scene fence wait. Q-07 remains open for those unrelated intervals. [Ordinary production replay](D:/Blendity-agent-scratch/0657/0664-production-paced-default/summary.json) · [Isolated production replay](D:/Blendity-agent-scratch/0657/0664-production-paced-skin-age/summary.json) · [Quiet-window log](C:/blab/0664-production-paced.log)
