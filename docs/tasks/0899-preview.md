# 0899: preview and reflections

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Lighting owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile preview refinement, path tracing, invalidation and capture reuse separately. Check CPU, Vulkan and OptiX only where supported. Compare directional realtime bounce with the existing control.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/lighting.cpp`
- `src/editor/render_view.cpp`
- `src/render/pathtracer.cpp`

## Acceptance criteria
1. Preserve emission, occlusion and color bounds and actual backend evidence. Keep mixed 384 px reflection p95 below 8 ms on the same fixture and cap targets at 2,752,512 bytes. Direct realtime emissive transport remains a separate feature.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0899 cases, then lighting,render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0899-preview.md` and this task outcome.

## Outcome
Candidate on 840457be. A single planar candidate counts its visible IDs directly. The composite calculates the source row once and uses a horizontal flip at matching dimensions. For any pixel x in [0,w), floor((2x+1)w/(2w)) equals x. An arithmetic check covered all 73,920 coordinates for dimensions 1 through 384. Downscaled axes retain the pixel-center formula. Every visible capture still redraws, including repeated views with the same stored reflection probe. No new image cache or lifetime dependency.

### Hub comparison

- Apply the same lighting tests, editor test getter and gather log change to the comparison build. Run the lighting group with BLENDITY_TEST_FILTER=0899 and BLENDITY_PROFILE_0899=1 in the quiet window on both revisions. Save raw logs and build identities. Compare the display checksum and color, clipping, movement and coverage checks first.
- The mixed 384 by 256 Scene draw after adding the stored probe warms the fixture. The next 40 draws measure CPU mirror work including compositing. Require sorted observation 38 below 8 ms and peak target bytes at most 2,752,512. Keep total draw time separate. Repeated draws reuse the stored probe, never a previous planar image.
- Compare CPU build and 4096 incoming-radiance calls separately. Preview reports accumulated headless frame time for each 32, 64 and 256 sample stage, including other frame work. Replacement through the first new stage includes invalidation. Directional control and Live GI use the existing two sun angles and three receiver spots.
- The extra one-bounce preview defaults to CPU. With the GPU slot, repeat with BLENDITY_PREVIEW_0899=gpu and BLENDITY_GPU_BACKEND=vulkan or optix separately where supported. Require positive GPU texels and the corresponding backend in the gather time log for credit. Record missing logs, fallback and unsupported paths separately. The CPU trace and planar capture stay CPU.

Builds, focused and joined checks, stress, hardware runs, timing and independent review remain pending. No speedup claimed.

Hub follow-up. Independent review passed. All 96 focused Windows lighting checks passed. Joined stress and paired measurements remain open.
