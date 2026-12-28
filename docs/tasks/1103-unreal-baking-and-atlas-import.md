# 1103: Unreal baking and atlas import

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub 1103
- **Requirements:** R-05, R-06 (transfer), R-11, Q-03 through Q-06. R-10 camera filters remain unchanged.
- **Decisions:** ADR 0183 identity and separate storage precedent, 0123, proposed 0213 per 1065
- **Implementation:** Unreal editor module
- **PR:** Hub integration

## Goal
Check an explicitly staged static room before using native CPU Lightmass. Inspect a Blendity colour page without applying imported lighting to the project.

## Scope
- In scope are editor console actions for qualification, native build and cancellation, and separate validated BAP1/BAB1 inspection.
- Staging, asset persistence, live transport, camera effects, GPU Lightmass and cooking belong to other tasks or the Hub. Never change project settings or replace local overrides.

## Likely files
- bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkBake.cpp
- tools/ll125/tests/1103/

## Acceptance criteria
1. Require an explicit saved stage, static lighting, eligible static mesh with UV2 and baked light. Reject Lumen, partition, Play and unsupported inputs before build.
2. Support native cancellation. No automatic save. Reopen and cook the isolated room with Hub.
3. Validate page hash, format, bounds and current revisions. Show correctly oriented colour separately with direct inclusion identified. Reject stale, malformed or unsupported inputs without replacing an existing preview.

## Tests and checks to run
CPU fixture checks for eligibility, cancellation, invalid input, repeat inspection and orientation. Hub checks editor responsiveness, native cancellation, persistence and cook, platform suites and stress per checks.md.

## Risks and edge cases
Large files need bounded worker processing. Native operations use Unreal's progress, cancellation and persistence. Inspection makes no undoable scene edit.

## Documentation to update
changelog.d/1103-unreal-baking-and-atlas-import.md

## Outcome
CPU checks passed with Clang 21 on Windows. Independent tests caught nonfinite density acceptance with fast math. Integer exponent checks fixed it and both optimization modes passed. See tools/ll125/tests/1103/README.md for remaining Hub Unreal and cook checks. Independent review evidence in the Hub return.
