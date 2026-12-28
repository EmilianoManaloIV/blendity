# 1212: Repository inventory

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 057 belongs to git.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** ADR 0169 guards repository inspection. ADR 0123 defines changelog fragments.
- **Implementation:** git worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Detect the repository root, nested projects, staged hunks, untracked files, ignored caches and conflicts. Compare the display with Git on a disposable repository.

## Scope

Plan 057 covers repository inventory. Coordinate with None. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/git`, `tests/artist126/git`, `stress/artist126/git`, `tools/artist126/git_checks`. Use only the relevant subset.

Hub assigned src/core/project_git.cpp and src/core/project_git.h. Inventory exposes ignored paths and Diff supplies bounded binary pairs for the changes panel. Verify staged and working bytes.

## Acceptance criteria

1. Detect the repository root, nested projects, staged hunks, untracked files, ignored caches and conflicts. Compare the display with Git on a disposable repository.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Use src/editor/artist126/git/a126_git_inventory: resolve nearest repository from nested directory, compare Status XY and ignored cache visibility against disposable Git, reject missing roots. Cover in tests/artist126/git and tools/artist126/git_checks. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1212-repository-inventory.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows C++17 run passed all 140 checks across the five Git tasks. Disposable repositories used real Git with intercepted push transport. Independent test engineering added byte comparisons and commit and restore checks. The Hub owns joined builds, editor interaction, settings persistence and Live Link checks. Independent code review approved the candidate after the concurrent staging and push fixes. See the Git workstream handoff for revisions.
