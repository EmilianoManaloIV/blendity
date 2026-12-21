# 0895: first use and recovery

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** GPU owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Vulkan discovery, OptiX enumeration, cache setup, docking and pipeline creation in gpu_device.cpp and gpu_views.cpp. Compare opening Render first versus requesting the device list first. Share one readiness result with the UI.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/render/gpu_device.cpp`
- `src/editor/gpu_views.cpp`
- `src/editor/editor_commands.cpp`

## Acceptance criteria
1. Target ≤100 ms blocking and ≤50 ms for first feedback. Verify cold, warm, invalid-cache and CPU fallback paths. Preserve requested device, prevent duplicate setup and handle closing during initialization.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0895 cases, then gpu,render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0895-devices.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
