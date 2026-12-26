# 1353: Replay strict live evidence before qualification

- **Status:** in review
- **Authorization:** Owner-approved 1.2.5 work via Hub assignment for #555, audit20cd gap 1 on 52a191a9a.
- **Requirements:** Q-03, task 1141 live qualification
- **Decisions:** ADR 0055 and 0123. No protocol change.
- **Implementation:** Assigned planning task for integration across 1130 and 1141
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Prevent a signed table of pass labels from qualifying live evidence without a matching wire replay.

## Scope
- Replay live/verify.py with mandatory wire, pinned gallery and strict receiver records. Compare all 40 observations with the reviewed matrix.
- Exclude visual and bake handling, engine runs and publication.

## Likely files
- tools/ll125/qualification/qualify.py, live_replay.py, test_qualify.py, live_fixture.py, test_live_replay.py and README.md
- Independent regressions under tests/ as needed.

## Acceptance criteria
1. Accept all ten scenes across four receivers only when the pinned verifier agrees on identity, status and evidence path. Support E/live.json with E/visual captures and a matrix beside strict/.
2. Substituted gallery plans or scenes even with updated source hashes, missing or corrupt relay bytes, stale captures, changed reports, duplicate or missing cells and substituted labels cannot qualify. No direct fallback.
3. Existing qualification coverage remains effective, including independent CLI policy checks.

## Tests and checks to run
- CPU qualification unittest discovery and historical read-only q7fed comparison. Independent test then review. Changelog and diff checks.
- Hub retains native, joined and CI gates. No geometry stress applies.

## Risks and edge cases
Relative paths depend on the capture directory. Keep report and capture files stationary. A replay verifies consistency, not operator identity.

## Documentation to update
Update qualification live instructions and changelog.d/1353-live-replay.md.

## Outcome
- Windows CPU: py -3 -B -m unittest discover -s tools/ll125/qualification passed 36/36. test_live_replay.py covers substitutions, changed digests, pin drift, missing cells and damaged reconnect streams. CLI fixture substitutes synthetic plan pins only.
- Independent test-engineer found a replacement plan with a matching source receipt passed the original replay. live_replay.check_gallery now binds plan hashes to qualify.GALLERY and scene bytes to each plan. Independent CLI retest rejected all three resealed substitutions, rejected synthetic inputs under production pins and credited both valid synthetic layouts.
- Read-only producer_rows replay of q7fed/all4/checked-matrix.json at 7feddffca4e8659a7750b1cdc5e8deb08bd270f8 matched 40/40. This historical result cannot qualify the joined release. Hub must rerun on its final pin with 1352 and complete independent release gates.
- Independent review approved the implementation and requested a direct production CLI regression. Added test_production_cli_rejects_synthetic_plan_pins and reran all six focused cases successfully.
