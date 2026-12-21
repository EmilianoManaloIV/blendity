# 0881: repeatability

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-04, Q-03, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Measurement owner with independent verification
- **PR:** pending Hub integration

## Goal
Extend tools/bench_studio.py and studio_pairs.py only where metrics are missing. Record input, first feedback, first usable frame, completion, memory and actual renderer. Separate cold runs from repeats.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0880. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `tools/bench_studio.py`
- `tools/studio_pairs.py`
- `tools/test_studio_pairs.py`

## Acceptance criteria
1. The harness detects altered inputs, skipped operations, wrong device, missing frames and changed output. Verify with deliberately invalid receipts.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the tooling deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0881-measure.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
