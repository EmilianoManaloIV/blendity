# 0659: Queue Vulkan presentation without waiting for the scene on the CPU

- **Status:** in review
- **Authorization:** Owner approved task 0659 and ADR 0159 in the Hub for the 60 fps physics-enabled IK/FK goal.
- **Requirements:** R-13, Q-07
- **Decisions:** ADR 0159. Builds on task 0204, Views without the wait.
- **Implementation:** Render worker and separate test and reviewer roles, coordinated by the Hub.
- **PR:** Pending.

## Goal

Keep drawing and accepting rig input while the graphics queue orders the current scene render and its presentation. Verify the effect on actual frame intervals in Shinano and SideRail with physics active.

## Scope

- In: recording and retiring the existing Vulkan presentation buffers, dependencies for copying view images, render timing collection, same-window and multiwindow presentation, and failures or skipped acquisitions.
- Out: frame skipping, lowered render quality, changes to the rig solver, changes to the owner's GPU or driver configuration, and unrelated renderer redesign.

## Likely files

- `src/render/gpu_raster.cpp` for `present_window`, `begin`, `settle`, the two existing presentation slots, and swapchain composition.
- `tests/test_gpu.cpp` and the editor card presentation test path for exact pixels and lifecycle cases.
- `docs/decisions/0159-vulkan-queued-presentation.md`, the decision index and `changelog.d/0659-vulkan-queued-presentation.md`.

## Acceptance criteria

1. Require a retired presentation slot before resetting its command buffer or writing its staging memory. Submit presentation after the scene on the same graphics queue and explicitly order scene-color writes before their transfer reads. Keep scene-buffer and CPU-readback waits.
2. Verify stable pixels and correct current-frame pixels through a new render, reuse of the same view slot, two windows, dirty UI, filter output, resize, minimize, and close. Order clear and overlapping transfers where they write the same target. Check acquisition and submission failures without counting skipped or out-of-date frames as confirmed presentations.
3. Verify timestamp collection when scene queries finish later. Compare total editor frame intervals, including the next frame's renderer wait and presentation-slot retirement. Repeat both gestures and both fixtures with physics active. Report every interval over 16.67 ms and the worst interval. The owner's consistent-60-fps goal remains open if any required interval exceeds the budget.

## Tests and checks to run

- Build release app and tests. Run relevant GPU and editor suites, and use a reserved GPU window for stock/candidate image comparisons and timing. Run synchronization validation where available. The current machine's Vulkan loader enumerates no Khronos validation layer.
- Record shader, raster path, swapchain acquisition and return status, and spring counts per movement. Compare baseline and candidate in alternating order and include startup as a separate sample.

## Risks and edge cases

- Later writes to a reused color slot must wait for prior presentation copies. Reallocation must not retire memory while a graphics command references it. Swapchain shutdown and semaphore reuse have different retirement requirements.
- Moving the wait can shift latency into the next frame. Measure through a final drain, and verify queued frames show the intended scene and UI contents.

## Documentation to update

- ADR 0159, its index, this spec outcome and changelog sections for architecture and performance per ADR 0123.

## Outcome

The stage split isolated the major CPU presentation span and identified `begin()` calling the render `settle()` fence even after the presentation buffer's independent ready check. See the scratch stage trace and the Khronos Vulkan Guide synchronization examples. In 24 alternating 60-frame runs, every movement processed 57 spring chains. SideRail went from 208/480 to 27/480 intervals over 16.67 ms, with maximum 30.80 to 25.04 ms. Mean editor work fell from 17.04 to 11.21 ms. The median present begin span for each SideRail run fell from 4.85–6.24 ms to less than 0.01 ms. Standalone Shinano went from 4/240 to 10/240 misses. Stable raster screenshot pixels matched. The prototype has remaining tail latency and needs image-lifetime validation before publication. This scratch experiment used the blend-shape optimization and the earlier Play ordering, isolating the renderer change.

A separate trace with queued presentation and the overlay bypass recorded exactly one spring step on all 480 movement frames. SideRail FK still had ten missed intervals across three runs. Collection took 11.67–12.46 ms on those frames while deformation and binding counts stayed constant. This residual path needs separate investigation. See the [scratch trace](D:/Blendity-agent-scratch/0657/pose-tail-detail-result.md).

The initial Windows release app and tests built with the Blender libraries. The editor group passed 4,490 checks and the two focused Vulkan cases passed 24 checks, including exact offscreen composition and once-only async timestamp collection. Broader card and native window checks are tracked separately.

Independent review required explicit transfer synchronization into and out of UI composition and explicit transfer scopes on the scene pass's external dependencies. The implementer updated both, and the reviewer approved the final source and test diff. The reviewed raster source SHA-256 is `9fbecb3cd7dd8607ab76605623a23a40ea404a5bde6668a07506cd7e6f0132e6`.

The reviewed build passed 4,496 editor and 1,860 GPU checks on Windows with Blender's libraries, 4,462 editor and 186 GPU checks in the dependency-free Windows build, and 4,448 editor and 187 GPU checks in the dependency-free Linux build. Tests requiring a physical Vulkan device were verified on the RTX 4070 SUPER. The command sweep, HCI, citation, and required coverage audits passed. The optional strict widget-label audit has the same 173 uncovered labels as the base.

The integrated timing run alternated the Play pose fix alone with the reviewed Vulkan change, in two 60-move runs per fixture and gesture. The RTX 4070 SUPER accepted a card presentation on all 960 moves. Every move stepped springs once and processed 57 chains. The cap was 120 fps to leave room to measure the 16.67 ms budget. The first move's work is reported separately in the raw run data.

| Fixture and gesture | Intervals over 16.67 ms | Worst interval |
|---|---:|---:|
| Shinano IK | 7/120 → 0/120 | 27.17 → 16.42 ms |
| Shinano FK | 8/120 → 6/120 | 28.61 → 19.34 ms |
| SideRail IK | 82/120 → 9/120 | 35.93 → 22.31 ms |
| SideRail FK | 51/120 → 9/120 | 27.13 → 22.90 ms |

SideRail mean editor work fell from 18.47 to 11.42 ms for IK and from 16.92 to 11.65 ms for FK. The consistent-60-fps goal remains open. See the [per-frame timing report](D:/Blendity-agent-scratch/0657/0659-integrated-timing/report.txt). It lists every missed interval and the first move samples.

The exact full-library Windows renderer passed native queueing in two test-owned windows, resize, minimize, restore, detach with work queued, and continued drawing after the other window closed. Async query results were collected once. A separately linked fault harness verified acquire not-ready, timeout, two out-of-date results, surface loss, present out-of-date, and submit out of memory, with recovery after each applicable case.

Windows Graphics Capture received each GDI calibration frame and zero frames after Vulkan presentation on both the base and candidate. A separate Vulkan probe read the acquired swapchain image after composition and before its present transition. It matched exact RGB in both windows, after slot reuse, with fresh filtered pixels and dirty UI, after resize and restore, and after the other window closed. The probe uses the real submit and present path and reads the copies after their fences. Physical scanout and synchronization-layer validation were unavailable on this machine.

- Local source: `src/render/gpu_raster.cpp` (`present_window`, `begin`, `settle`, `compose`).
- Scratch benchmark: `D:/Blendity-agent-scratch/0657/present-overlap-attribution/summary.json` and `present-overlap-parity/checked.json`.
- Khronos guidance on ordering writes and presentation resource lifetime. [Synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) · [Swapchain semaphore reuse](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html)
