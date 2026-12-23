# 1131: Bake and probe acceptance

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 rounds 1063-1142, base 439a18a3
- **Requirements:** R-05 and R-10 matched linear captures before display transforms, R-06 persisted assets, R-11 GI composition, Q-03 regression tests, Q-04/Q-06 job responsiveness, Q-05 rollback
- **Decisions:** ADR 0010, 0012, 0097, 0098, 0183
- **Implementation:** assigned verification worker
- **PR:** Hub stack pending

## Goal
Identify missing and unsafe bake results for each of eleven renderer profiles.

## Scope
- In scope are offline capture and lifecycle checks for isolated calibration copies.
- Engine operation, undo UI, frame profiling and changes to peers belong to joined checks.

## Likely files
- tools/ll125/bake_check/ (Python checker, controls and tests)

## Acceptance criteria
1. Require every profile and route to provide matched imagery and durable assets after offline reopen or an exercised refusal with warning and fallback.
2. Compare color, direction, mask, direct contribution and moving receivers. Reject duplicate lighting and changes to native work.
3. Check explicit native job progression, volume samples, reflection recapture, isolated page replacement, stale detach and cancellation with recovery.
4. Keep synthetic evidence separate from engine measurements. Reject incomplete or malformed evidence.

## Tests and checks to run
Run Python unittest discovery and positive and corrupted control bundles. Hub runs joined engine captures, offline restart, stress and CI.

## Risks and edge cases
Descriptor-only probes, old peer fallbacks, stale revisions and incomplete writes can masquerade as successful results.

## Documentation to update
Changelog fragment and local checker guide.

## Outcome
Nine Python tests passed with py -3 -B -m unittest discover -s tools/ll125/bake_check -v. Independent tests covered corruption, refusal and recovery. Independent review confirmed fixes for contradictory refusal evidence and missing native progression. Synthetic coverage only. Hub retains joined engine, cancellation timing, CI and publication checks.

## Joined integration on 48a814e1
Hub approved receiver probes under tools/ll125/bake_check. Exercise actual Unity,
Unreal, Godot and Blender native eligibility and atlas acceptance or refusal on
isolated copies. Collect receiver diagnostics and fixture identity, reject missing
or contradictory observations, and keep eligibility distinct from completed
bakes and visual qualification. Test the collector and accessible CPU decoders.
Hub schedules editor execution, profiling and persistent capture checks separately.

Joined CPU results on the 48a814e1 base include 15 passing tests, the real
Blender receiver decoder under bundled Python and offline Unity API checks
for 2022.3.22f1 and 6000.6.7f1. Independent tests exercise log contradictions,
profile mismatch and damaged artifacts. Independent review confirmed fixes for
partial import permission and independence of volume and reflection eligibility.
Run the joined editor probes in tools/ll125/bake_check/README.md before any
runtime claim. No editor, GPU job, shared build or installation ran here.
