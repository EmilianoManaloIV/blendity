# 0884: selection and Undo

- **Status:** in review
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
- Hub reserved the pending Undo fields in `src/editor/editor.h` and the 0884 group in `tests/test_editor.cpp`.

## Acceptance criteria
1. Target ≤100 ms to undo the 10,000-object deletion. Preserve active object, ordering, one Undo per edit, Redo, reopened state and bounded history memory.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0884 cases, then editor and animation (Undo budget) checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0884-selection.md` and this task outcome.

## Outcome
At `8f30955f`, `Editor::selected_objects(true)` hashed all selected IDs, including 10,000 leaves in both the flat and stress grids. The new pass indexes only selected parents, filters in selection order and keeps no persistent cache. `Editor::finish_object_change` retains the selection before Duplicate or Delete for the deferred commit. Previously `commit_undo` saw only new or cleared IDs. `restore_state` now moves the ID vectors and carries the snapshot charge through Redo, accounting for changed selection capacity and trimming the stack.

Use `BLENDITY_TEST_FILTER=0884` for `tests/test_editor.cpp::tests_selection_0884` (flat cubes, transform, history, nested selection and reopen). Compare the full `stress/stress_main.cpp::parity_objects` rows, including the frames after Undo, in Hub's 0881 window. Capture the selection, duplicate, delete, commit and restore zones and the test's position command on both builds. Check the restored selection separately because the old build lost it.

Review follow-up: `Editor::reset_scene_history` drops pending edits on New Scene and successful Open. The nested fixture replaces the scene immediately after Delete in both paths, using `open_scene_for_test` to bypass the dirty-scene prompt and checking history after the next frame.

`git diff --check` and `py tools/dev/changelog.py check` passed (44 applicable fragments). Builds, runtime checks, review of the follow-up and paired timings remain pending Hub scheduling. No speedup or 100 ms result claimed.

Hub follow-up. Independent review passed. 37 joined full Windows checks passed for selection, Undo, Redo and scene replacement. Joined stress and paired measurements remain open.
