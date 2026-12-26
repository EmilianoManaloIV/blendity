# 1218: Branch workspace

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 063 belongs to git.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** ADR 0169 governs safe worktree writes. ADR 0123 defines changelog fragments.
- **Implementation:** git worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Offer a per-branch snapshot of unsaved work, tracked edits, staged portions and new project files. Verify restoration and keep the snapshot on conflict.

## Scope

Plan 063 covers branch workspace. Coordinate with 057 Repository inventory, 060 Commit defaults. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/git`, `tests/artist126/git`, `stress/artist126/git`, `tools/artist126/git_checks`. Use only the relevant subset.

Hub assigned src/core/project_git.cpp and src/core/project_git.h. Save via guarded stash and branch-specific ref. Validate checkout trees and retain recovery on apply conflict.

## Acceptance criteria

1. Offer a per-branch snapshot of unsaved work, tracked edits, staged portions and new project files. Verify restoration and keep the snapshot on conflict.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Use src/editor/artist126/git/a126_git_workspace: save confirmed editor buffers first via editor save guard, snapshot tracked, staged and untracked files per branch using guarded Git, restore with index, retain on conflict, verify on a disposable repository. Cover in tests/artist126/git and tools/artist126/git_checks. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1218-branch-workspace.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows C++17 run passed all 140 checks across the five Git tasks. Disposable repositories used real Git with intercepted push transport. Independent test engineering added byte comparisons and commit and restore checks. The Hub owns joined builds, editor interaction, settings persistence and Live Link checks. Independent code review approved the candidate after the concurrent staging and push fixes. See the Git workstream handoff for revisions.
