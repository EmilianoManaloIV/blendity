# 1445: Retry temporary Windows collaboration SDK outages

- **Status:** in review
- **Authorization:** Hub assignment 1445 for the approved 1.2.6 integration.
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** local commit for Hub integration

## Goal
Recover from HTTP 503 while opening a pinned dependency. Hub reported Backend.max_conn reached in Windows jobs 161203492943 and 161046432703 at Stage the pinned collaboration SDK.

## Scope
Change packaging/fetch_collab_sdk.py, add offline tests/test_fetch_collab_sdk.py and changelog.d/1445-collab-sdk-retry.md. Leave workflows, URLs, versions, digests, packaging checks and release behavior intact.

## Acceptance criteria
1. Retry only HTTP 503 raised by urlopen, for either pinned resource separately. Wait two then four seconds before the second and third attempts. Close failed responses before waiting. Propagate the last error without further delay. Retain per-open timeouts of 90 seconds for the archive and 30 for the license. At most twelve seconds of explicit sleep across both resources.
2. Preserve success output, verification order, required SDK files, bounded license read and final rename. A license retry must not redownload the SDK.
3. Never retry other HTTP status codes, connection failures, reads, invalid payloads, validation failures or local file errors. Preserve scratch cleanup and rejection of an existing destination.

## Tests and checks to run
Exercise main with mocked opens and sleeps, a tiny disposable ZIP and fixture digests. Check success, isolated retries, exhaustion, permanent failures, malformed inputs, local errors and cleanup. Check pinned inputs against the parent. Run focused unit tests, changelog validation, whitespace checks and independent review. No downloads, builds, editor launches, installation or workflow edits.

## Risks and edge cases
Keep retry handling strictly around opening the response. Avoid sleeping after the final error or treating a partial transfer as a valid archive. Socket timeouts remain per blocking operation, not whole-job deadlines.

## Documentation to update
Record the staging change and offline coverage in the round fragment.

## Outcome
Offline mocked staging passed eight tests, including independent exhaustion for both requests and failure during a partial read. Comparison with the parent confirmed all six pinned constants and unchanged staging logic outside the two response openers. The Windows staging steps in build.yml and release.yml are unchanged. Hosted CI and live upstream behavior remain unverified.
