# 0931: Package and verify the Blendity 1.2.2 candidate

- **Status:** in review
- **Authorization:** Owner requested the Start menu refresh, release packaging and verification, and accepted current performance.
- **Requirements:** R-07, R-09, Q-03, Q-04
- **Decisions:** ADR 0123 and ADR 0169

## Scope

Prepare the cumulative draft at 59e1f51e for artifact verification. Set the editor version to 1.2.2 and keep the four Live Link clients at 1.2.1. The owner merges. This task does not authorize a tag, a public release or a change to an existing release.

## Acceptance

Verify the local clean Windows release binaries, runtime files, installer, launcher, fallback, editor startup and rollback. Check clean hosted packages and install tests on Windows, Linux and macOS, plus the manuals and bridge archives. Keep a record of failures, retries and skipped paths. The previous performance results stand, including their recorded limitations.

Run the changelog check and dry run. Fold the fragments and recheck the manuals after the stack is merged on main. Require separate authorization for a release tag on the reviewed main revision.
