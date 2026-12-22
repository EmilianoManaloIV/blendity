# 0910: results and rollback

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-09, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Documentation owner with independent verification
- **PR:** pending Hub integration

## Goal
Update affected guidance, profiler notes, changelog fragments and both manuals. Publish before/after results with hardware, methodology, known limits and reproducible steps. Rehearse prior → candidate → prior in scratch.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0908,0909. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `docs/perf/0910-results.md`
- `tools/check_rollback_122.py`

## Acceptance criteria
1. Require matching file hashes, working prior launch and explained screenshot differences. Keep backups. Check packaged bridge versions, references, internal links and table readability.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the Hub deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0910-manual.md` and this task outcome.

## Outcome
The [verification record](../perf/0910-results.md) includes the 0865 rehearsal
and preliminary functional checks. The RGB comparison now separates known timing
fields for manual review on that fixture. Four offline tests cover unreadable subtrees, modified
files, mismatched dimensions, input reuse and changed pixels. The shared PNG
helpers close their streams before returning. Run
`py -3 -B tools/test_check_rollback_122.py` from the repository root.

Review caught silent directory enumeration failures. The checker now reports unreadable subtrees as failures. The two manuals now describe direct face editing and diagnostics. All 185 references were cited. The [development rehearsal](../perf/0910-results.md) matched all 350 prior runtime files. Independent review passed for the source updates. Repeat the comparison and installer rehearsal on the final package.
