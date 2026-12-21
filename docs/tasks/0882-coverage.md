# 0882: stress coverage

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Reliability owner with independent verification
- **PR:** pending Hub integration

## Goal
Own tools/studio_stress.py and inventory. Reconcile the 67 prior sections with the new registry. Investigate Paint Mode and Research not starting, missing UI upload and splat measurements, Smart UV units, denoiser fallback and reduced Linux library gaps.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0880. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `tools/studio_stress.py`
- `tools/studio_inventory.py`
- `tools/test_studio_stress.py`

## Acceptance criteria
1. Each expected route is measured, failed or explicitly unavailable. Rebuild comparable Windows and Linux baselines separately. Do not rank the 606 and 520 unmatched rows as regressions.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the tooling deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0882-coverage.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
