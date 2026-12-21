# 0891: brush feedback

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-02, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Sculpt owner with independent verification
- **PR:** pending Hub integration

## Goal
Split brush work, normals, surface updates and redraw on 100k and 500k meshes in sculpt.cpp. Profile CPU and GPU paths separately.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/sculpt.cpp`

## Acceptance criteria
1. Aim for 16.7 ms typical working frames on the reference system. Preserve stroke samples, final positions, symmetry, masks and Undo. Compare slow frames and peak memory.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0891 cases, then sculpt and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0891-sculpt.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
