# 1240: Placement modes

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 085 belongs to placement.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** placement worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Show Free, Blockout and Editor in the viewport. Default to Blockout in new projects and restore the last choice per project.

## Scope

Plan 085 covers placement modes. Coordinate with 006 Settings, 081 Interface system. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/placement`, `src/editor/blockout_tool.cpp`, `tests/artist126/placement`, `stress/artist126/placement`, `tools/artist126/placement_checks`. Use only the relevant subset.

## Acceptance criteria

1. Show Free, Blockout and Editor in the viewport. Default to Blockout in new projects and restore the last choice per project.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1240-placement-modes.md with the relevant guide changes under ADR 0123.

## Outcome

Mode selection and project switching tests added. Clang C++17 syntax passed for the test and for the tool against settings declarations. Joined runtime and project persistence remain with Hub. Review and commits tracked in the placement handoff.

### Dispatch checks
Use a126_placement_mode.h and blockout_tool.cpp with the project settings store. Test stable lower-case choices and fallback, selected state and switching without scene edits. Exercise viewport clicks, cancellation and project isolation in joined editor checks. No file IO in the frame loop. Hub owns settings persistence and shared declarations.
