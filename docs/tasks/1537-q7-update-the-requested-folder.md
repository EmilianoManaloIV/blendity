# 1537: Update the requested folder

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q7 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Give the Hub a reversible update for the existing dist/windows folder after Q6 verifies both Windows variants.

## Scope
- In scope for Q7 is the behavior below. Dependencies include Q6.
- Exclude publication, deployment and unrelated changes.

## Likely files
- tools/verification/deploy127_windows.py and tests/test_deploy127_windows.py. The Hub owns invocation and Q8 owns final launches.

## Acceptance criteria
1. Verify current files and back up only the affected distribution. Stage on the same drive, wait for editor exit and swap the verified payload into the existing Windows distribution. Preserve custom files and older recovery data.
2. Require reviewed current and Q6 payload hashes and explicit ownership of replaced or retired files. Refuse unowned collisions and linked paths.
3. Preserve the previous tree for Q8 rollback. Verify restoration and retain any failed tree. Leave stable installs and projects alone.

## Tests and checks to run
Run isolated Python tests with temporary distributions for repeated updates, rollback, stale inputs, editor timeout, preservation and interrupted swaps. No compiled or geometry changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1537-q7-update-the-requested-folder.md

## Outcome
On base 5e67f8624, deploy127_windows.deploy stages a verified sibling tree and
retains the original in previous/. rollback verifies and restores it, retaining
the failed candidate. The Hub supplies reviewed prior ownership and Q6 verified.json
files, then passes the returned recovery directory to Q8. Serialize these operations.
An interrupted process between renames can require manual restoration from previous/.

Windows scratch verification with py -B tests/test_deploy127_windows.py covered
twelve cases including injected rename and post-swap failures. The independent
hard-link regression failed before repair. _check now rejects multiply linked
regular files before staging, preserving their shared identity. The independent
rollback rename failure and retry test also passes. The PowerShell process
query returned false for an empty temporary folder. Busy and restart scenarios
use test doubles. No live deployment, native launch or build was attempted.
Independent checks, Q6 packaging and Q8 final acceptance remain with the Hub.