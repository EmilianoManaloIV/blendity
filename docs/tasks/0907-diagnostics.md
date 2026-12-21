# 0907: explain slow frames

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-04, Q-03, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Diagnostics owner with independent verification
- **PR:** pending Hub integration

## Goal
Reuse the existing profiler and counters to separate input, jobs, UI, geometry, draw, uploads and presentation. Add missing low-overhead markers where a concrete question requires them.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881,0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `tools/perf_suite.py`

## Acceptance criteria
1. A recorded slow action points to a reproducible workload and measured phase. Check instrumentation on and off, avoid personal paths and keep results local. New dashboard UI is optional.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the tooling deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0907-diagnostics.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
