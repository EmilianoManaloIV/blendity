# 0887: first operation

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-08, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Modeling owner with independent verification
- **PR:** pending Hub integration

## Goal
Trace Grid, Array and Spin / Lathe from invocation through first preview and final geometry. Separate setup from sustained dragging. Profile before reusing buffers or scheduling work.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/mesh_tools.cpp`

## Acceptance criteria
1. Bring the 104–118 ms first-use cases within the 100 ms limit, with 50 ms as the stretch goal. Preserve parameters, topology, cancellation, Undo and Redo.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0887 cases, then modeling and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0887-tools.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
