# 1516: Connect accounts through the browser

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G2 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0169, existing CLI worker and user credential storage
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect accounts through the browser as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G2 is the behavior below. Dependencies include G1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/project_github.h and .cpp, tests/test_project_github.cpp, this spec and the matching fragment. Hub owns editor controls, cancellation and G1 result binding.

## Acceptance criteria
1. Complete sign-in without typing terminal commands. Test cancel, offline access, account switch and revoked access. Keep credentials out of project files.
2. Preserve existing project data and unaffected behavior.
3. Supply G3 verify_author with the verified login. G3 owns the profile lookup and rejects stale switched identities.

## Tests and checks to run
Use injected Commands in run_project_github_tests to verify fixed browser URL and arguments, CLI-only credential handling, identity refresh after switching, cancellation, missing tool, offline and revoked access. No real browser or account. Hub runs the editor group on Windows and Linux and verifies UI wiring. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1516-g2-connect-accounts-through-the-browser.md

## Outcome
Local candidate on 5e67f8624. In src/core/project_github.cpp, execute handles Op::BrowserLogin through Commands.open_browser and a bounded, cancellable CLI process. Only a successful api user response supplies the active login. G3 owns verification of the matching author profile. See GitHub CLI v2.102.0 [AuthFlow](https://github.com/cli/cli/blob/v2.102.0/internal/authflow/flow.go) for noninteractive URL and clipboard handling.

Three mock cases in tests/test_project_github.cpp (filter "GitHub browser") use the existing editor registration in tests/test_main.cpp. git diff --check and py tools/dev/changelog.py check passed locally (471 fragments). Native tests await Hub allocation. No live authentication, installation, release or PR. Hub must replace terminal controls, disclose clipboard use, retain cancellation and gate delivery by operation and project. If clipboard copying fails, the artist must cancel and retry. Custom GH_CONFIG_DIR is ignored for sign-in and verification. Subsequent account operations must still check the active identity.