# 0939: Convex decomposition

- **Status:** in review
- **Authorization:** Owner approved 0932-0970 on 2026-12-21 through the 1.2.3 Hub.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196 and 0932 model
- **Implementation:** Codex geometry worker
- **PR:** Pending Hub integration

## Goal
Fit concave solids with convex pieces while leaving known openings clear.

## Scope
- Split closed indexed triangle solids using face planes. Check the final pieces against protected points.
- 0958 owns padding, IDs, selection and final route checks. No new dependencies.

## Likely files
- src/scene/ac123/hulls.h and hulls.cpp
- tests/ac123/test_hulls.cpp

## Acceptance criteria
1. A concave solid yields repeatable outward convex pieces with matching total volume, at most 64 vertices and 124 triangles each and within the requested part limit up to 64.
2. Preserve a notch and reject contact with any supplied cavity point. Fail without partial pieces on malformed, degenerate or over-budget input.
3. Existing unit and geometry stress checks show no regressions.

## Tests and checks to run
- Independent native tests through run_ac123_hulls_tests. Hub runs affected groups and editor on Windows and Linux, full CI and editor stress.
- Local isolated script checks for geometry oracles and diff hygiene.

## Risks and edge cases
Bound plane splits and refuse uncertain thin geometry. Check float conversion and inconsistent winding.

## Documentation to update
- changelog.d/0939-hulls.md

## Outcome
An independent tester supplied the sheared notch and rejection cases and verified the 5 cubic metre fixture. Independent review found excessive work on a 64-vertex convex input and invalidation of aliased input. A validated convex fast path and deferred output assignment resolved both on re-review. Four cases passed in an isolated Clang harness against 0932, including the limit regression and a hollow cube of volume 56 cubic metres. Native registration, joined platform checks, stress and CI remain with the Hub.
