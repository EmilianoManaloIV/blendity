# 0911: release decision

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Hub owner with independent verification
- **PR:** pending Hub integration

## Goal
Check the approved release base, all owner decisions, independent review and green required checks. Refresh the verified local editor after publication. Use clean release builds and exercise installer, launch and rollback.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0909,0910. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `docs/handoff/README.md`

## Acceptance criteria
1. Owner merges. Keep tag and public release actions behind their existing authorization. Confirm published hashes and links only after authorized publication. Missing required platform evidence blocks signoff.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the Hub deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0911-release.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
