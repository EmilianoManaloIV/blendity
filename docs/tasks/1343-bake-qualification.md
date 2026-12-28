# 1343: Bind bake qualification to 1131 capture evidence

- **Status:** in review
- **Authorization:** Hub #555 issue 3 on 7feddffca
- **Requirements:** Q-03, Q-05 and task 1141
- **Decisions:** ADR 0123, 0134
- **Implementation:** bake1343
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Prevent reviewed bake claims from overriding receiver refusals or missing evidence.

## Scope
Offline qualification of input/1131 only. Preserve the producer rules, the independent review requirement and the other matrices.

## Likely files
tools/ll125/qualification/qualify.py, focused Python tests and the 1343 fragment.

## Acceptance criteria
1. Require the reviewed manifest.json bytes, joined revision and capture kind. Run the repository 1131 validator against that bundle before counting any bake rows.
2. Invalid profiles, probe identities, optional imports or previews, contradicted color or native support, bad raw assets, offline failures and control data block credit. Retain strict metadata and measurement checks.
3. A verified refusal can only support a documented unavailable exception matching the recorded warning and fallback. No summary or preflight alone qualifies.

## Tests and checks to run
CPU synthetic qualification suite with positive and tampered inputs, independent test then review, fragment and diff checks. Hub owns joined and native runs.

## Risks and edge cases
The bundle must remain stationary during validation. The validator checks retained samples and state transitions. Human review still establishes provenance and hardware coverage.

## Documentation to update
Matching changelog fragment. Hub to reconcile shared qualification instructions after joining the matrix changes.

## Outcome
The checker calls the sibling 1131 entry point on the original bundle and compares the manifest before and after validation. The former standalone measurement classifier is removed. Synthetic CPU fixtures cover all 110 rows including 25 documented refusals. No engine qualification is claimed.

Windows CPU verification passed all 22 qualification tests. Independent test-engineer /root/tester ran 21 qualification tests and 16 producer checks, identified the need to bind the exception read to the digest and verified the added swap regression. Independent reviewer /root/review approved after 11 reconciliation tests and six focused cases. All 190 fragments passed. Hub must correct tools/ll125/qualification/README.md lines 71-72 when joining 1344, verify the joined candidate and retain real captures for release review.
