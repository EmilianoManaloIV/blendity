# 1517: Resolve author and push identity

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G3 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0169 (existing Git isolation and worker boundary)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Resolve author and push identity as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G3 is the behavior below. Dependencies include G2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/git_author.{h,cpp}, project_git.h Request and project_git.cpp repository inspection and identity resolution, tests/test_git_author.cpp and the round fragment. Hub owns registration, UI account selection and push wiring.

## Acceptance criteria
1. Use verified account identity and private email by default. Preserve repository overrides and global settings. Check push rights independently and support offline commits.
2. Explicit manual author pairs retain their existing meaning. For automatic identity, preserve each configured repository field across account changes. Fill missing fields from a verified login, numeric ID and optional name using command-local Git options.
3. Accept local commits without a network call using repository, manual or still-selected verified identity. Reject malformed automatic identity when required. Never write identity settings.
4. Check the active viewer and destination permission together. Deny unknown, changed, read-only or failed results independently of authorship.

## Tests and checks to run
Exercise isolated scratch commits and inspect author and committer, config bytes, partial overrides, repeated use and stale snapshots. Inject permission responses including cancellation and offline failures. Hub runs git_author, project_git and editor on Windows and Linux. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1517-g3-resolve-author-and-push-identity.md

## Outcome
Implemented locally on 5e67f8624. Status returns repository fields for G8 review. The Git worker uses the same defaults in `git_author.cpp::resolve_author` and `author_options`. The Hub connects G2 successful login to `verify_author` and gates Push with `check_push_access`. See C:/blab/p127/returns/G3-api.md.

GitHub documents [ID-based private addresses](https://docs.github.com/en/account-and-profile/reference/email-addresses-reference) and [repository viewer permissions](https://docs.github.com/en/enterprise-cloud@latest/graphql/reference/repos). Older accounts can explicitly configure a legacy address. Branch rules and the remote still determine final push acceptance.

`py tools/dev/changelog.py check` passed for 471 fragments and `git diff --check` passed. Native builds and `tests/test_git_author.cpp::run_git_author_tests` await Hub registration and a resource slot. Live profile and permission responses remain unverified.

Review repair 2 uses the default GitHub CLI directory across browser login, account checks, switching, profile, permission and Git transport. The reviewed login goes to Git as a per-command credential username. The [GitHub CLI helper](https://github.com/cli/cli/blob/trunk/pkg/cmd/auth/gitcredential/helper.go) checks a requested username for named accounts. The two-directory test in tests/test_git_author.cpp injects CLI and push results. Native and live transport verification remain pending.
