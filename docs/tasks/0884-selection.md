# 0884: selection and Undo

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Editor owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile selection membership, transform history, duplicate, delete and Undo on 10,000 cubes. One owner integrates editor.cpp changes for 0883–0886.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/editor.cpp`

## Acceptance criteria
1. Target ≤100 ms to undo the 10,000-object deletion. Preserve active object, ordering, one Undo per edit, Redo, reopened state and bounded history memory.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0884 cases, then editor and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0884-selection.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
