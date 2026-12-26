# 1192: Other deletion policies

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 037 belongs to deletion.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** deletion worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Require confirmation for reverse deletion. Test rejection, automatic restore and offline changes without deletion loops.

## Scope

Plan 037 covers other deletion policies. Coordinate with 036 Protected Sync. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/deletion`, `tests/artist126/deletion`, `stress/artist126/deletion`, `tools/artist126/deletion_checks`. Use only the relevant subset.

## Acceptance criteria

1. Require confirmation for reverse deletion. Test rejection, automatic restore and offline changes without deletion loops.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Use a126_deletion_policy.h and .cpp with a126_deletion_policy.cpp tests. Bind decisions to a current prompt and revision. Check stale confirmation, echo and reconnect. Follow ADR 0055 for compatibility. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1192-other-deletion-policies.md with the relevant guide changes under ADR 0123.

## Outcome

The workstream implements the focused CPU fixtures described above. Integrated Windows and Linux editor checks and real destination verification are pending Hub coordination.
