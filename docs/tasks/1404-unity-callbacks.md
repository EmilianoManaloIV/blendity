# 1404: Observe Unity alarm callbacks across apply and disabled reconnect

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** 1.2.5 #555 Unity disposable instrumentation on 5195e8156
- **Requirements:** Q-03, Q-05
- **Decisions:** ADR 0209, 0210, 0134
- **Implementation:** routine tooling
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Distinguish retired triggers from lost observers during the controls trial. Capture actual sync callbacks and verify working handlers with native positive crossings.

## Scope
Only disposable Unity controls. No changes to sender, bridge, baseline checks, shared journal validator or pinned trials. Keep unsupported cases explicit.

## Likely files
- tools/ll125/volumes/probes/VGProbe.cs and tools/ll125/volumes/UNITY1382.md
- tests/ll125/test_unity1404.py (independent tester)
- This spec and changelog.d/1404-unity-callbacks.md

## Acceptance criteria
1. Attach local alarm listeners before controls apply and retain them through disconnect and second apply. Local slots provide no effects, activation, geometry or observations.
2. Preserve callback order, duplicates, actor, binding and timing. Keep sync separate from crossings with a single events row per tick including reconnect.
3. Require actual Ready profile and physical Enter/Exit positives. Treat disabled observations as valid only with intact previously proven listeners, retired trigger and negative native query. Fail closed for lost identity, missing positives, unexpected callbacks or incomplete coverage.
4. Preserve baseline and offline guards and explicit gaps for uninstrumented fixtures.

## Tests and checks to run
Focused CPU regressions including negative controls. Independent test then read-only review. No builds, editor sessions or geometry stress.

## Risks and edge cases
Retire clears effects while leaving local bindings. A boolean disabled state alone cannot prove absence of callbacks. Restoration must positively confirm the same listener.

## Documentation to update
Unity run notes and matching changelog fragment.

## Outcome
The read-only fcf7 controls journals show Enter and Exit at ticks 2, 4 and 5. Ticks 3 and 6 report an inactive group 200 and no ready callback. The new probe observes local alarm delegates before the receiver indexes its scene. Source checks cover observer continuity and raw windows. CPU execution of the audit rejects silent unproven listeners, wrong actors, stray sync callbacks and invalid edge sequences. The independent tester and implementer each ran 13 Unity CPU tests successfully. Four walk checks also passed.

No build or native run. Hub must qualify fresh controls after integration. No callback credit for other cases, including Freight without a trigger effect. Missing labels and other existing gaps remain blocking.
