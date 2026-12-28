# 1213: Browser sign-in

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 058 belongs to accounts.
- **Requirements:** R-01, R-07, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** accounts worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Open GitHub authorization in the browser. Support cancellation, expiry, multiple accounts and switching. Keep credentials out of files and logs.

## Scope

Plan 058 covers browser sign-in. Coordinate with 006 Settings, 057 Repository inventory. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/accounts`, `src/editor/version_control_github.cpp`, `tests/artist126/accounts`, `stress/artist126/accounts`, `tools/artist126/accounts_checks`. Use only the relevant subset.

## Acceptance criteria

1. Open GitHub authorization in the browser. Support cancellation, expiry, multiple accounts and switching. Keep credentials out of files and logs.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

ADR 0169. Test a126_accounts_auth with two logins, switch verification, cancel, expiry and no diagnostic echo. Keep device code in user terminal. Use existing editor GitHub panel and remember preferred login by repository.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1213-browser-sign-in.md with the relevant guide changes under ADR 0123.

## Outcome

Version Control opens the fixed GitHub device page and supplies the existing GitHub CLI command for the user's terminal. GitHub CLI owns the device code, expiration and credential storage. The editor expires the sign-in guidance after 15 minutes and provides a cancellation path that directs the user to stop the terminal command.

The worker obtains an account list through filtered GitHub CLI JSON, then verifies the active login through the GitHub API. Switching uses the explicit account and rechecks the active login. Preference records use a canonical GitHub HTTPS repository key under the editor's local preferences directory and contain a login identifier.

MSVC C++17 syntax check passed for the two implementation translation units. Independent Windows fixture run passed 304 checks, including the existing GitHub service cases. Joined Windows and Linux editor checks remain with Hub.

- [GitHub CLI login and credential storage](https://cli.github.com/manual/gh_auth_login)
- [GitHub CLI account status schema in v2.102.0](https://github.com/cli/cli/blob/v2.102.0/pkg/cmd/auth/status/status.go)
- [GitHub CLI account switching](https://cli.github.com/manual/gh_auth_switch)
- [GitHub device authorization and expiry](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps#device-flow)
