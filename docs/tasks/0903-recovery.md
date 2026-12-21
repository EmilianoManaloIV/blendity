# 0903: save and recovery

- **Status:** in review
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

## Focused implementation plan
The checkpoint path compares a matching-size file with stream iterators and
accepts zero-byte files as recovery points even though publication rejects
empty scenes. Compare bounded blocks and require exact EOF. Exclude empty
files from selection and pruning. Exercise binary data across block boundaries,
stale entries and blocked storage in the reserved editor recovery tests.

## Outcome
Checkpoint equality now reads 64 KiB blocks with a final EOF check. For the
131,073-byte synthetic input, equality requires three block reads and a peek.
The former stream iterator loop visited 131,073 characters. These are source
operation counts, not disk read counts or timings. Empty files no longer
consume retention slots or mask the last usable checkpoint. History checks
may require additional metadata reads on platforms without cached file sizes.

Run the editor group for the two 0903 cases, 0835 interrupted writes and
retention, and 0860 branch recovery. Confirm the last byte differs, the prior
copy survives and a blocked recovery directory preserves the saved entry.
Independent review and 29 checks per Windows configuration passed. Linux, 0883 integration and measurements
of incremental save, autosave, branching, Git status and recovery remain
pending with the Hub. No serialization or Git behavior changed.
