# 1221: Branch actions

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 066 belongs to branch.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** branch worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Create, switch and merge with a preview of affected assets. Handle detached states, divergent history, protected branches and cancelled actions.

## Scope

Plan 066 covers branch actions. Coordinate with 063 Branch workspace, 065 Branch picker. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/branch`, `tests/artist126/branch`, `stress/artist126/branch`, `tools/artist126/branch_checks`. Use only the relevant subset.

## Acceptance criteria

1. Create, switch and merge with a preview of affected assets. Handle detached states, divergent history, protected branches and cancelled actions.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1221-branch-actions.md with the relevant guide changes under ADR 0123.

## Outcome

The disposable Git room verified previews, stale state, cancellation, creation, switch, protected main, a fast-forward and refused divergence. Divergent merges require external Git. The pass ran 237 focused checks without failures on Windows against the proposed shared Git API. Independent review and candidate IDs are recorded in the branch handoff. Hub owns shared integration and Linux verification.

Focused checks under tests/artist126/branch against src/editor/artist126/branch. Disposable Git repository preview, stale state, cancel, create, switch, protected and divergent merge in a126_branch_actions. Joined editor and live checks remain with Hub.
