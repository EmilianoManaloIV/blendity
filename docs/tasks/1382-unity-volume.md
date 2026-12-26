# 1382: Record Unity volume controls and offline wall inventory

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** 1.2.5 #555 Unity disposable probe on c1fbed510
- **Requirements:** R-01, R-07, Q-03, Q-05
- **Decisions:** ADR 0208, 0209, 0210
- **Implementation:** routine tooling
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Give Hub inspectable Unity evidence across real physics queries, disconnect and scene persistence.

## Scope
Opt-in batch smoke projects only, using the 1381 stage contract. Preserve baseline assertions, original captures and production code. No qualification or native runs here.

## Likely files
- tools/ll125/volumes/probes/VGProbe.cs and Unity launch notes
- tests/ll125/test_unity1382.py (independent tester)
- This spec and changelog.d/1382-unity-volume.md

## Acceptance criteria
1. Default baseline remains available. Supplemental Mixed and Freight retain original checks and record native queries separately.
2. Journal real controls, legacy traffic, group metadata and supported callbacks with provenance. Record unsupported evidence as gaps.
3. Require actual EOF and fresh stream on reconnect, ordered ticks and atomic acknowledgements.
4. Save an Edit Mode wall with an unmanaged box. Record native generated ownership, geometry, stable IDs and scene hashes through refresh and separate offline reimport. Reject missing, moved or replaced controls and stale inputs. Offline must never enter Play or connect.

## Tests and checks to run
Focused CPU regressions and static review, then Hub runs matched disposable native sessions. No geometry stress or builds here.

## Risks and edge cases
Play changes can vanish. Missing labels, scope receipts and local consumers cannot be inferred. Preserve raw data on failures.

## Documentation to update
Unity launch notes and matching changelog fragment.

## Outcome
Focused Roslyn compilation passed against the Unity 2022.3.22f1 managed modules and .NET Standard 2.1 reference assemblies. The independent tester flagged socket readiness as ambiguous. The probe now requires a zero-byte read before acknowledging closure. Eight source regressions passed, along with four walk controls, one staging manifest check and the read-only regression and incomplete-input cases from test_sandbox.py against 470b.

Hub retains the native runs in tools/ll125/volumes/UNITY1382.md, integrated checks and CI. No native observation or release pass follows from these CPU checks. The current fixture lacks a member label channel and scope transport. Complete sync callbacks, legacy actions, unbound crossings and applied local effects remain open.

Independent review identified a box height error. The final probe checks the frozen 0.75 by 0.75 by 0.25 m dimensions and 250 mm first-column shift. The reviewer approved probe blob 5db2360e4d23f567c716fdef0545dd6d6ddf0b88 after rechecking the fix and the Mixed creation point. The managed compile and all eight source checks passed again.
