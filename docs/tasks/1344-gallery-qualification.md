# 1344: Qualify the complete visual gallery

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5, audit7fed issue 4
- **Requirements:** R-05, Q-03, Q-05, task 1132
- **Decisions:** ADR 0123 and 0134, no new decision
- **Implementation:** planning task for cross-producer evidence binding
- **PR:** #555 via Hub

## Goal
Prevent a signed best-shot list or stale gallery from passing visual qualification.

## Scope
Consume collect.py output and verify evidence offline. Leave producers, bake, live, timing, publication and native runs to their owners.

## Likely files
tools/ll125/qualification/qualify.py and isolated Python tests.

## Acceptance criteria
1. Require exact joined SHA, all 110 scene/profile cells, exact 1126 ticks and eyes (506 shots), unique manifests and source receipts, and separate hashed profile evidence. Reject duplicate, omitted, substituted or extra entries.
2. Replay review claims from read-only raw observations against pinned gallery inputs. Match frame clock, scene revision, stereo consistency and full producer result. Reject failed measurements even under a blocked parent, diagnostics, preview, uncalibrated and incomplete captures.
3. Only uniformly absent observations may support a separately evidenced and approved unavailable row. No pass for exceptions. Preserve independent signoff.

## Tests and checks to run
Focused Python qualification discovery, producer-shaped synthetic matrices, tamper and missing-file controls, independent test then review. Hub owns joined checks and real evidence.

## Risks and edge cases
Scene revision is distinct from joined SHA. Never infer a lock from successful diagnostic decoding. Do not modify raw inputs.

## Documentation to update
changelog.d/1344-gallery-qualification.md and Hub sample with bundle layout.

## Outcome
On base 7feddffca, py -B -m unittest discover -s tools/ll125/qualification passed 24 tests.
Independent test engineer added nine controls in test_gallery_qualification.py, including
raw replay with mocked decoding and comparison. Independent review found a raw receipt
could double as a review report. Combined digest checks, raw path exclusion and regression
controls were approved on re-review. Changelog check and git diff --check passed.

Keep input/1132 collector stdout beside gallery/ and raw/ and, for relay evidence,
strict/, wire/ and run/. Keep separate hashed review files outside raw/. The consumer
replays into disposable storage. The ten pinned plans matched collect.schedule and
an empty raw tree returned 110 unavailable cells with zero passes. No real visual
acceptance, joined checks or publication here. Hub owns integration with 1343 and
1345, qualification instructions, native evidence, independent signoff and CI.
