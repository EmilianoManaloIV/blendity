# 0940: Protect openings during collider fitting

- **Status:** in review
- **Authorization:** Owner approved the 1.2.3 plan on 2026-12-21, row 0940.
- **Requirements:** R-01, R-03, Q-01
- **Decisions:** ADR 0196
- **Implementation:** 0940 geometry worker
- **PR:** Pending Hub integration

## Goal
Keep a passage open when fitting would otherwise pad or merge solids across it.

## Scope
- In scope are aligned box segments of a single wall or straight tunnel, including stepped arch profiles and rotated assemblies. Project along the shared local Z direction. Protect empty horizontal spans between solids at each height across the full wall depth. Accept separate user exclusion volumes.
- Mesh segmentation, routing, candidate selection and editor integration belong to other tasks.

## Likely files
- src/scene/ac123/voids.h and voids.cpp
- tests/ac123/test_voids.cpp

## Acceptance criteria
1. Protect an open doorway and a raised window. A back panel converts a through hole into a recess and removes automatic protection there.
2. Preserve the changing width of an arch and a narrow rotated gap through a deep tunnel. Allow touching jambs and reject intruding padding or a bridging merge.
3. Preserve user exclusions even without automatic openings. Invalid geometry, mixed source frames and over-budget inputs fail closed.

## Tests and checks to run
- Unit checks in run_ac123_voids_tests, then affected groups and editor on Windows and Linux and full CI via Hub.
- Hub stress checks for collider fitting and editor regressions.

## Risks and edge cases
Projection requires complete source segments. A conservative candidate bound can reject a feasible fit. Tiny features and large coordinate rounding require care.

## Documentation to update
- changelog.d/0940-voids.md

## Outcome
Independent test design exposed a float midpoint shift of 0.015625 m near 500 km. The detector now refuses imprecise output and openings below the shared part minimum. A Python model matched 1,000 seeded integer wall layouts against a cell oracle. Hub native checks and joined verification remain pending.
