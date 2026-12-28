# 1338: Unity scene-linear evidence ingestion

- **Status:** in review
- **Authorization:** Hub assignment for owner-authorized 1.2.5 release blocker
- **Requirements:** R-05 camera and colour, R-06 evidence interchange, R-10 applied filters, Q-03 CPU tests, Q-05 read-only captures. Offline checks do not affect editor frame time.
- **Decisions:** ADR 0216 and ADR 0134
- **Implementation:** ingest1338 on a300a64b2
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555), integration pending

## Goal
Verify native Unity scene-linear captures against the rendered Blendity reference and preserve blockers for missing observations.

## Scope
Offline validation and tests in tools/ll125/visual. Consume 1336 and 1337 contracts. No renderer or editor changes, GPU work, project edits or qualification claims.

## Likely files
capture.py, collect.py, linear.py, a provenance reader, visual tests and README.

## Acceptance criteria
1. Seal actual raw outputs and producer records. Verify hashes, orientation, dimensions, precision, profile and scene-linear origin without deriving light from display pixels.
2. Cross-check observed camera, exposure, controls and clock against independent evidence and scheduled shot. Missing observations and mismatches stay blocked.
3. Preserve legacy diagnostics, metric thresholds, material and review requirements. Reject altered evidence and recover on clean inputs.

## Tests and checks to run
Run focused Python discovery, mutation and recovery checks, independent test engineering then review, fragment check and diff check. Hub owns joined and native checks.

## Risks and edge cases
A request, a linear project or a valid digest alone cannot establish render state. Avoid upgrading unsupported profiles or filling unknown fields.

## Documentation to update
Visual README and changelog.d/1338-unity-linear-ingestion.md. Existing ADR applies.

## Outcome
The collector preserves native HDR samples and per-file receipts in a blocked diagnostic.
Independent synthetic testing covered matrices, timestamps, hashes, control mismatches and recovery.
Review identified truncated PNG error handling and unexpected fields. Regression checks cover both.
The original Mansion shots at ticks 0 and 66 still stop at capture controls. Hub must exercise
joined producers, verify orientation and transfer, and establish shared controls before comparison.
Final CPU discovery passed 29 tests, all 185 fragments validated and independent re-review approved.
