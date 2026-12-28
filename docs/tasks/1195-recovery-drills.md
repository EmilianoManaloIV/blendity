# 1195: Recovery drills

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 040 belongs to deletion.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** deletion worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Exercise interrupted moves, duplicate IDs, Undo, offline deletion, engine rename and shared maps in two scenes. Repeat sync to confirm stable results.

## Scope

Plan 040 covers recovery drills. Coordinate with 035 Source deletion, 036 Protected Sync, 037 Other deletion policies, 039 Retention. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/deletion`, `tests/artist126/deletion`, `stress/artist126/deletion`, `tools/artist126/deletion_checks`. Use only the relevant subset.

## Acceptance criteria

1. Exercise interrupted moves, duplicate IDs, Undo, offline deletion, engine rename and shared maps in two scenes. Repeat sync to confirm stable results.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Use tests/artist126/deletion/a126_deletion_drills.cpp to combine production APIs for two scenes and replay. Coordinate actual file move and shared map checks with assets via Hub. Follow ADR 0055 for compatibility. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1195-recovery-drills.md with the relevant guide changes under ADR 0123.

## Outcome

The workstream implements the focused CPU fixtures described above. Integrated Windows and Linux editor checks and real destination verification are pending Hub coordination.
