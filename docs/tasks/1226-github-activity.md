# 1226: GitHub activity

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 071 belongs to accounts.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** accounts worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Show pull requests, changed files, review status, checks and account activity. Verify offline, read-only and wrong-account states.

## Scope

Plan 071 covers github activity. Coordinate with 058 Browser sign-in, 059 Repository onboarding, 067 History graph. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/accounts`, `src/editor/version_control_github.cpp`, `tests/artist126/accounts`, `stress/artist126/accounts`, `tools/artist126/accounts_checks`. Use only the relevant subset.

## Acceptance criteria

1. Show pull requests, changed files, review status, checks and account activity. Verify offline, read-only and wrong-account states.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

ADR 0169. Use the Version Control worker for an explicit refresh of up to 12 recent events from the verified GitHub account. Validate identity before and after activity and review-decision reads and enforce the selected repository's preferred login. Show review status in the existing PR detail view beside files, commits and checks. Preserve read-only browsing and local Git operations. Retain GitHub API names with leading dashes as display rows and keep Open unavailable for them. Clone completion stays bound to its reviewed repository and login. Browser sign-in instructions require explicit verification of the expected login after terminal sign-in.

Use the injected GitHub CLI and PR fixtures to cover success, empty activity, malformed or truncated responses, denied and offline access, cancellation, and an identity change before or after a read. Joined verification includes the disposable two-account Git fixture, Version Control UI and local Git offline.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1226-github-activity.md with the relevant guide changes under ADR 0123.

## Outcome

The activity client and Version Control GitHub panel passed a focused Windows Clang C++17 syntax check. The independent focused suite passed 645 checks in 25 cases. Four headless editor cases compiled for joined execution. Independent review approved the corrected product and test tree 4963caa3bf3e15308155dd0c59b404b203e51b00. The fixes verify an expected login, preserve mixed repository pages and invalidate a previous clone action. GitHub CLI credential-file fallback remains an acceptance decision for Hub. The Hub schedules joined editor builds and disposable-account acceptance.
