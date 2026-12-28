# 1444: Preserve the paired Unity scene baseline through reload

- **Status:** in review
- **Authorization:** Hub 1444 on 2d5ae0824 following pairunity9
- **Requirements:** 1.2.6 paired room persistence and recovery, 033–040 and 097
- **Decisions:** none needed
- **Implementation:** pair1444
- **PR:** Hub integration pending

## Goal
Keep the first Unity session’s saved files as independent evidence when the recovery probe reopens them.

## Scope
The normal pairunity9 trial saved Cases again before the reload removal. The receipt hash differed by the serialized indirect specular color. Prevent reload saves and fail on unexpected dirty state. Keep exact byte comparisons and the original two removal schedules. Exclude product edits, native runs, historical receipt changes and publication.

## Likely files
tools/artist126/hub/paired/unity/PairProbe.cs and README.md, tests/artist126/pairunity/test_paired_unity.py and matching fragment.

## Acceptance criteria
1. Save the normal intact first-session baseline for 71, skip it for the immediate comparison, and preserve the final first-session save for both.
2. A clean reload must poll without saving. Reject unexpected dirty state before recovery or the planned removal. Do not discard or save unexpected changes to the reopened room.
3. Verify that genuine byte changes in either saved scene, including the observed lighting field, still fail strict verification. Preserve retained versus committed outcomes, removal evidence and reverse/cancel checks.

## Tests and checks to run
Focused offline paired Unity tests, C# compilation against local Unity references, changelog and whitespace checks. No geometry stress applies. Hub reserves both native modes on a future joined pin.

## Risks and edge cases
The deliberate removal changes the scene in memory. Check cleanliness before it. Never infer deletion credit from retention or weaken a hash check to accept a resave.

## Documentation to update
Local paired Unity instructions and changelog.d/1444-unity-baseline.md.

## Outcome
All 22 paired and 18 room controls passed. The paired suite checks normal and immediate ordering, executes the dirty-scene guard with doubles and rejects a lighting-only file change. Roslyn compiled the probe and bridge against Unity 2022.3.22f1 and 6000.6.7f1 references. Native evidence requires the joined Hub pin and a fresh reserved trial.
