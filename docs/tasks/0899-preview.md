# 0899: preview and reflections

- **Status:** approved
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
Pending implementation and independent verification.
