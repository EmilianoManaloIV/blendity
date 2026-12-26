# 1225: Conflict resolution

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 070 belongs to visualgit.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply ADR 0169 and ADR 0123. Record any new architectural decision before implementation.
- **Implementation:** visualgit worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Compare local and incoming assets. Offer an explicit choice or preserve both binary versions. Verify recovery on cancellation and no unreviewed overwrite.

## Scope

Plan 070 covers conflict resolution. Coordinate with 063 Branch workspace, 068 Visual comparisons. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/visualgit`, `src/editor/version_control.cpp`, `src/editor/version_control.h`, `tests/artist126/visualgit`, `stress/artist126/visualgit`, `tools/artist126/visualgit_checks`. Use only the relevant subset.

## Acceptance criteria

1. Compare local and incoming assets. Offer an explicit choice or preserve both binary versions. Verify recovery on cancellation and no unreviewed overwrite.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Review stage 2 (local) and stage 3 (incoming) in the existing comparison panel with metadata for the base. Check that the returned snapshot, requested snapshot, current snapshot and selected path agree before exposing the choices. Verify cancellation, a stale snapshot, an occupied copy path and a successful preserve-both operation in a disposable Git fixture. Verify deletion through the existing Version Control panel test. Joined Windows and Linux editor checks remain with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1225-conflict-resolution.md with the relevant guide changes under ADR 0123.

## Outcome

The disposable binary conflict fixture at `tools/artist126/visualgit_checks/conflict.py` passed against the Git producer core via `a126_visualgit_conflict.cpp`. It checks canceled and stale requests, refusal to overwrite an existing copy, and the resolved index after preserving the opposite side. The Version Control panel retains the controls and metadata covered by `tests/test_version_control.cpp`. Independent review accepted the correction for empty merges. Joined editor execution remains pending.
- Review regression passed with the combined Git producer, adapted branch core and requested merge_pending patch. Keeping local for the sole binary conflict left zero changed paths. The fixture confirmed a two-parent full-index merge with unchanged pixels. It also checked the separate ignored inventory.
