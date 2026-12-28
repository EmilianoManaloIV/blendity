# 1458: Make the Windows plog notice independent of upstream availability

- **Status:** in review
- **Authorization:** Owner requested the 1.2.6 CI repair
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** Hub
- **PR:** #556

## Goal
Windows job 161407431300 exhausted all three HTTP 503 attempts fetching a license. Remove that network dependency.

## Scope
Store the exact pinned plog license next to the SDK script and preserve its bytes across checkouts. Retain the source revision, digest, destination, archive checks and retry behavior.

## Acceptance criteria
Stage the verified notice without a second download. Missing or modified notices must fail before publishing the SDK. Keep existing archive and cleanup guarantees.

## Tests and checks to run
Verify upstream bytes, offline staging, bad and missing licenses, archive retries, scratch cleanup, changelog and staged whitespace. Review before push.

## Risks and edge cases
Line ending conversion invalidates the digest. Record the upstream commit so updates can replace the notice and pin together.

## Documentation to update
Add the round changelog fragment.
