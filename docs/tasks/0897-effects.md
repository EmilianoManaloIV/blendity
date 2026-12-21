# 0897: filters and effects

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Viewport owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Line Art, Edge Outline, Halftone and Hatching with fixed input frames. Measure CPU preparation and GPU work independently. Share raster changes through the rendering owner.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/render/camera_filter.cpp`

## Acceptance criteria
1. Meet the existing Line Art ratio budget with unchanged comparison work. Compare thin edges, silhouettes, transparency, camera motion and still frames. No automatic quality reduction.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0897 cases, then render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0897-effects.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
