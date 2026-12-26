# 1241: Snapping

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 086 belongs to placement.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** placement worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Separate wall, corner, opening and floor targets from editor grid, vertex, edge and face settings. Test rotated rooms, scaled parents and active mode feedback.

## Scope

Plan 086 covers snapping. Coordinate with 085 Placement modes. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/placement`, `src/editor/blockout_tool.cpp`, `tests/artist126/placement`, `stress/artist126/placement`, `tools/artist126/placement_checks`. Use only the relevant subset.

## Acceptance criteria

1. Separate wall, corner, opening and floor targets from editor grid, vertex, edge and face settings. Test rotated rooms, scaled parents and active mode feedback.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1241-snapping.md with the relevant guide changes under ADR 0123.

## Outcome

The tool uses an 8 cm feature tolerance and an independent 25 cm architectural fallback to preserve ground drags. Editor reads the move grid, V and three target switches. Clang C++17 syntax passed with Hub declarations. Isolated checks passed for 20 geometry assertions and 2,160 rotated opening cases. Joined drag, persistent project, dense hover and stress checks remain with Hub. Review and commits tracked in the placement handoff.

### Dispatch checks
Exercise the room tool press, drag, release and height stages and opening constraints. Free and Ctrl preserve unsnapped coordinates. Verify bounded snap distance, finite results, rotated and nonuniform transforms, disabled global snapping, and unchanged scene on cancellation. Avoid kernel builds or scene copies during pointer movement. Use a126_placement_snap.h and blockout_tool.cpp. Joined editor and blockout stress checks belong to Hub.
