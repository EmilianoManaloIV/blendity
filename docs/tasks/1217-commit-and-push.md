# 1217: Commit and push

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 062 belongs to git.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** ADR 0169 governs the guarded Git service. ADR 0123 defines changelog fragments.
- **Implementation:** git worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Separate local Commit from Commit and Push. Verify ignored and recovery files stay excluded, push failures leave a valid local commit, and retries avoid duplicates.

## Scope

Plan 062 covers commit and push. Coordinate with 060 Commit defaults, 061 Commit scopes. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/git`, `tests/artist126/git`, `stress/artist126/git`, `tools/artist126/git_checks`. Use only the relevant subset.

Hub assigned src/core/project_git.cpp and src/core/project_git.h. Commit through a temporary index and revalidate the approved push tuple. Test exact tree and rejected retry.

## Acceptance criteria

1. Separate local Commit from Commit and Push. Verify ignored and recovery files stay excluded, push failures leave a valid local commit, and retries avoid duplicates.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.
4. If another Git client advances HEAD between commit and refresh, never push its revision.
5. Keep the index locked across the final staged selection check and commit, even if the entire index is selected.

## Tests and checks to run

Use src/editor/artist126/git/a126_git_commit: revalidate snapshots, stage only automatic selection and commit exact paths, exercise local commit and rejected push then push-only retry. Cover in tests/artist126/git and tools/artist126/git_checks. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1217-commit-and-push.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows C++17 run passed all 140 checks across the five Git tasks. Disposable repositories used real Git with intercepted push transport. Independent test engineering added byte comparisons and commit and restore checks. The Hub owns joined builds, editor interaction, settings persistence and Live Link checks. Independent code review approved the candidate after the concurrent staging and push fixes. See the Git workstream handoff for revisions.
