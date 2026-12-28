# 1387: Accept the sender session schedule in the Unity volume probe

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** 1.2.5 #555 P0 audit83b1 on 83b11b1ad
- **Requirements:** Q-03, Q-05
- **Decisions:** ADR 0209, 0134
- **Implementation:** routine disposable tooling
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Allow legacy and effects to reach the Unity receiver with the real sender plans.

## Scope
Only Unity plan consumption and focused CPU coverage. Preserve sender schedule, revision, phase and offline checks. No production, sealed stage, build or native changes.

## Likely files
- tools/ll125/volumes/probes/VGProbe.cs
- tests/ll125/test_unity1387.py (independent tester)
- This spec and changelog.d/1387-unity-plan.md

## Acceptance criteria
1. Exercise the actual Unity plan parser against all four supplement.create_plan results and offline reuse of wall.
2. Require 32 lowercase hex digits for the first token and a distinct equally valid second token only for controls and wall including offline. Legacy and effects require an explicit empty second string.
3. Reject malformed, absent, duplicated or inappropriate tokens, wrong case, revision and phase sequence. Preserve baseline and offline checks.

## Tests and checks to run
Focused CPU plan tests, 1382 checks and test_supplement. Independent test then read-only review. No geometry stress or native runs.

## Risks and edge cases
A missing field must not silently default to an empty string. Offline uses wall identity with no new connection.

## Documentation to update
Matching changelog fragment and Hub handoff.

## Outcome
The independent CPU test runs VGPlan.Parse and the package MiniJson in memory with PowerShell 7. A counted rerun confirmed five accepted inputs from the sender including offline wall reuse and 130 rejected mutations. All eight 1382 tests and seven supplement controls passed. No Unity process or sealed stage involved. Hub retains native and integrated qualification.
