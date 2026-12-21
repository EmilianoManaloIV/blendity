# 0888: drawing and Push/Pull

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-01, Q-02, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Geometry owner with independent verification
- **PR:** pending Hub integration

## Goal
Minimize the six Windows and three Linux curved problem cases. Classify the 394 overlap reports per platform by seed, contact and scale. Own draw_tool.cpp and affected geometry kernels.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/draw_tool.cpp`
- `src/scene/mesh_tools4.cpp`

## Acceptance criteria
1. No new failing seeds, overlaps or lost UVs, material IDs or winding. Add an exact reproduction and negative control for each correction. Keep detector tolerances unchanged.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0888 cases, then modeling and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0888-geometry.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
