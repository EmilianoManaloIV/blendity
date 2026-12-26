# 1219: Branch sync barrier

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 064 belongs to branch.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** branch worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Pause all links before checkout. Show additions, changes and deletions once the new branch is ready. Keep receivers untouched until Sync and recover a failed checkout.

## Scope

Plan 064 covers branch sync barrier. Coordinate with 005 Revision rules, 035 Source deletion, 036 Protected Sync, 063 Branch workspace. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/branch`, `tests/artist126/branch`, `stress/artist126/branch`, `tools/artist126/branch_checks`. Use only the relevant subset.

## Acceptance criteria

1. Pause all links before checkout. Show additions, changes and deletions once the new branch is ready. Keep receivers untouched until Sync and recover a failed checkout.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1219-branch-sync-barrier.md with the relevant guide changes under ADR 0123.

## Outcome

Barrier transition, concurrent checkout, stale ticket and verified recovery tests passed. The disposable Git room exercised a real switch under the gate. Receiver delivery remains unverified. The pass ran 237 focused checks without failures on Windows against the proposed shared Git API. Independent review and candidate IDs are recorded in the branch handoff. Hub owns shared integration and Linux verification.

Focused checks under tests/artist126/branch against src/editor/artist126/branch. Barrier epoch gating and drain before checkout, stale callbacks, diff and verified rollback in a126_branch_barrier. Joined editor and live checks remain with Hub.
