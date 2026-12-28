# 1227: Connected workflow

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 072 belongs to visualgit.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply ADR 0169 and ADR 0123. Record any new architectural decision before implementation.
- **Implementation:** visualgit worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Exercise sign-in through branch creation, commit, push, pull request and review in a test repository. Confirm remote actions and recover from rejected pushes.

## Scope

Plan 072 covers connected workflow. Coordinate with 062 Commit and push, 064 Branch sync barrier, 066 Branch actions, 069 Changes panel, 070 Conflict resolution, 071 GitHub activity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/visualgit`, `src/editor/version_control.cpp`, `src/editor/version_control.h`, `tests/artist126/visualgit`, `stress/artist126/visualgit`, `tools/artist126/visualgit_checks`. Use only the relevant subset.

## Acceptance criteria

1. Exercise sign-in through branch creation, commit, push, pull request and review in a test repository. Confirm remote actions and recover from rejected pushes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

tools/artist126/visualgit_checks and version_control.cpp. Exercise disposable local Git push rejection, recovery and branch flow. Use synthetic account and PR responses only. Reserve hosted checks for Hub. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1227-connected-workflow.md with the relevant guide changes under ADR 0123.

## Outcome

- The disposable fixture at `tools/artist126/visualgit_checks/connected.py` passed on Windows with Git 2.54.0 and Python 3.14. Run it with `py -3 -B tools/artist126/visualgit_checks/connected.py` or `python3 -B tools/artist126/visualgit_checks/connected.py`.
- The two clones verify the exact staged blob, excluded working and local-only contents, rejected push with both tips intact, fetched divergence, reviewable merge, two-parent commit, retried push and the peer's final tree. The fixture grants Git only the local file protocol, disables external configuration and hooks, and cleans up every repository on exit.
- This evidence covers local Git transport. The linked a126_visualgit_hosted.cpp fixture exercises project_github::execute with intercepted CLI responses for sign-in, switched account, unconfirmed and unpushed drafts, duplicate submission and review details. The editor checks preferred accounts for fetch and push, binds pushes to the reviewed branch, origin and HEAD, and offers a separate retry. Nested projects explicitly opt into the enclosing repository and keep setup and GitHub publishing at the root. Repository settings use the settings owner hook, and branch saves stop Live Link before changing files. The independent reviewer approved the corrected candidate with the required Git core patch. Joined Windows and Linux editor checks and hosted GitHub operation remain pending.
- The independent native suite in tests/artist126/visualgit/a126_visualgit_tests.cpp passed 99 checks in nine cases. The editor source passed Clang C++17 syntax checking with Git and accounts producer headers and the requested settings declarations. This does not cover the joined branch gate or editor runtime.
- The review fix requires the core hunk in the visualgit handoff after the adapted branch patch. Tested the combined core on disposable Git and syntax checked the editor and requested panel tests against the producer overlay.
