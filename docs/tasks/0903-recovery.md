# 0903: save and recovery

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Projects owner with independent verification
- **PR:** pending Hub integration

## Goal
Measure incremental save, autosave, branching, Git status and recovery in scratch projects. Check interrupted writes, failed storage and stale history. Coordinate scene serialization with 0883.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0883. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/core/project_files.cpp`
- `src/core/project_git_status.cpp`

## Acceptance criteria
1. Restore exact unsaved state or the last valid checkpoint as defined by the operation. Verify saved files, history and project boundaries. Prevent UI stalls and unintended changes to owner projects.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0903 cases, then editor and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0903-recovery.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
