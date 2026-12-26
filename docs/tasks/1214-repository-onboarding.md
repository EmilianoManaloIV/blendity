# 1214: Repository onboarding

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 059 belongs to accounts.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** [ADR 0169](../decisions/0169-project-git.md) governs CLI credentials, account verification and reviewed remote actions.
- **Implementation:** accounts worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

List repositories for the chosen account. Offer Open and Create with explicit destination, visibility and permission review. Keep local Git usable offline.

## Scope

Plan 059 covers repository onboarding. Coordinate with 057 Repository inventory, 058 Browser sign-in. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Files

`src/editor/artist126/accounts`, `src/editor/version_control_github.cpp`, `tests/artist126/accounts`, and the matching changelog fragment.

## Acceptance criteria

1. List GitHub.com repositories visible to the selected active CLI account. Fetch a bounded page on the Version Control worker and verify the login before and after reading that page. Clear the page on failure, cancellation or account change.
2. Show public, private or internal visibility and distinguish write access from read-only access or an unknown permission. Open leads to the existing reviewed clone flow with the repository, account and absolute destination visible before confirmation.
3. Create leads to reviewed private publication with the destination namespace, active account, GitHub authorization requirement and initial files visible before confirmation. Setting origin and pushing remain separate. Local Project Git stays usable offline.
4. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
5. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

ADR 0169. Test a126_accounts_repos with synthetic CLI repository rows, permission and visibility labels, stale identities and offline errors. Wire Open to reviewed clone and Create to private publish.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1214-repository-onboarding.md with the relevant guide changes under ADR 0123.

## Outcome

The Repositories tab requests one page of up to twelve entries through GitHub CLI, with an active-login check on both sides of the fetch. The list shows GitHub's reported repository visibility and access. A full page enables the next page; the last page may be empty when the total is an exact multiple of twelve.

Opening a listed repository fills the existing clone review and clears the old destination field. Create opens private publication with an explicit repository URL under the active login, followed by initial-file and authorization review. Origin and push retain their own confirmations.

The independent fixture exposed partial parsing when GitHub CLI output ended after an array comma. Both repository and account readers now require the closing array bracket before parsing. The syntax check, fixture rerun and reviewer verdict are recorded in the accounts handoff. Joined Windows and Linux editor checks and live GitHub acceptance require Hub coordination.

- [GitHub REST API repository list for the authenticated user](https://docs.github.com/en/rest/repos/repos#list-repositories-for-the-authenticated-user)
- [GitHub CLI API and JSON filtering](https://cli.github.com/manual/gh_api)
