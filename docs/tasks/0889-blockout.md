# 0889: Blockout

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** B-06, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Architecture owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Field edits on 100- and 400-piece interiors. Compare dirty regions and full rebuilds in blockout_field.cpp and blockout_mesh.cpp. Include the narrow wall gap at L-stair seed 442.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/blockout_field.cpp`
- `src/scene/blockout_mesh.cpp`

## Acceptance criteria
1. Meet the existing interior budgets or record the miss. Target ≤100 ms for the slow 100-room edit. Preserve openings, volume, closure, face labels and clearances. Track the two tiny faces and unresolved region.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0889 cases, then blockout and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0889-blockout.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
