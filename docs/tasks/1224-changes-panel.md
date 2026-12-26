# 1224: Changes panel

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 069 belongs to visualgit.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply ADR 0169 and ADR 0123. Record any new architectural decision before implementation.
- **Implementation:** visualgit worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Group changes with thumbnails, exclusions and a clear commit count. Verify artist edits never require file-by-file staging.

## Scope

Plan 069 covers changes panel. Coordinate with 060 Commit defaults, 068 Visual comparisons. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/visualgit`, `src/editor/version_control.cpp`, `src/editor/version_control.h`, `tests/artist126/visualgit`, `stress/artist126/visualgit`, `tools/artist126/visualgit_checks`. Use only the relevant subset.

## Acceptance criteria

1. Show Modeling, Materials, Lighting, Scenes and Other in that order, preserving status order within a group. Show supported asset thumbnails and keep excluded and conflicted paths visible for review. Keep ignored paths visible for inspection and out of the commit selection.
2. Show the exact commit count after exclusions. Use the Commit defaults selector for unstaged and untracked files, and preserve existing partial staging when staged files take precedence.
3. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
4. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_visualgit_changes.h and .cpp and version_control.cpp. Check MM, untracked, ignored cache, exclusion and empty selection. Use producer commit defaults and preserve partial staging. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1224-changes-panel.md with the relevant guide changes under ADR 0123.

## Outcome

Grouped rows remain inspectable. Selecting a supported row requests its thumbnail and caches up to 24 results until refresh. Inspect ignored files pages through the Git inventory separately. Working diff and Staged diff remain available. Review commit uses the exact eligible working paths with auto_stage, and Commit staged uses the reviewed index. Clang syntax checked the editor and grouping code against the Git producer overlay. See the visualgit handoff for final checks and remaining joined coverage.
