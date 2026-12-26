# 1370: Verify frozen Mansion captures

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** Hub assignment for owner-approved 1.2.5 #555, section 4 of visual-next470b, base 214db0f36.
- **Requirements:** R-05, R-10, R-11
- **Decisions:** ADR 0216
- **Implementation:** planning task for cross-cutting proof and replay
- **PR:** #555 via Hub

## Goal
Compare only a proven, frozen mono Mansion reference and Unity URP pair. Preserve older diagnostic refusals.

## Scope
- In: offline Python collection, native Look validation adapter, raw replay and focused CPU checks.
- Out: public transport, editors, fixture alterations, release operations, GPU or broad builds.

## Likely files
| Owner | Files |
| --- | --- |
| 1370 | tools/ll125/visual/{collect.py,visual.py,test_relay_binding.py,urp_evidence.py,frozen*,test_frozen*}, focused tests under tests/, this spec and matching fragment |
| 1365 and producers | transaction validator and native capture receipts supplied separately |

## Acceptance criteria
1. Validate the complete 1365 run in order at 0 and 66, one session, distinct nonces and revisions. Bind original files, cameras, evaluated times, sampling, exposure and ordered output controls. Reject drift, aborts, missing or redirected files, stale observations and tampering.
2. Require independent material and override observations, observed landmarks and distinct calibrated scene probes before comparison. Use valid_look and compare_look on both outputs and existing visual.compare thresholds. Preserve measured failures. Control success alone grants no parity.
3. Replay through qualify.replay_eye with a source-bound manifest. Legacy paired diagnostic, partial and invented lock claims stay blocked.

## Tests and checks to run
Focused Python visual and qualification tests, offline diagnostic negatives, native adapter smoke check, independent test then review. Hub owns joined runs and CI. No stress changes.

## Risks and edge cases
A static clock at zero, a bypassed volume, or a repeated image alone proves no lock. A room without visible probes remains blocked.

## Documentation to update
Matching changelog fragment and offline usage.

## Outcome
During CPU verification the base collector called check_wire without the mandatory 1364 victim. Restore relay replay from source_ids and reject wrong deletion IDs. The 1365 contract owner confirmed that URP has no seed, so Look v1 is unrepresentable. Keep native Look eligibility blocked and use shared pixel thresholds only for diagnostics. Never substitute a nominal seed.

### CPU evidence

- With 1365's transaction module from 3545613a1 on the temporary import path, unittest discovery under tools/ll125/visual passed 47 tests. Without that dependency the joined case skips and the audit refuses. The producer contracts checked were bdca7d4a4, fff85e0be, 6df4a67fb, cf719627a and 7565e3c77.
- Qualification test_qualify.py passed 12 tests. test_frozen.py exercises replay_eye with isolated control inputs and real RGB buffers, plus separate structural and raw decode tests. See tools/ll125/visual/frozen.md for replay.
- Read-only replay of 1132 v20cd/next/{pin0,pin66,again0,again66} retained all four blocks and matched all 16 audit.json decoded hashes. The 1371 pilot's card reader reproduced card/UnityUrp/observed.json.
- Independent test found a repeated observer and unobserved Unity material accepted. Both now fail closed. py -3 -B tests/ll125/test_1370.py passed after the fix.
- Live repeat, abort recovery, independently observed probe groups, native Look eligibility, human review and joined CI remain unverified. Native valid_look and compare_look were not invoked because no valid v1 pair can be constructed from these receipts. See src/scene/ll125/ll125_look.h LookCapture::seed and ll125_look.cpp compare_look.
- Independent review found stale sender and receiver fingerprints and unchecked geometry and bake signatures. Added per-role cross-tick rejection and canonical Base64 SHA-256 checks with regressions. All 47 visual tests passed again with 3545613a1. Read-only re-review approved after rerunning all five frozen tests and the independent observation regression.
