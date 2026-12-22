# 0942: Stairs and ramps

- **Status:** approved
- **Authorization:** Owner approved 0932–0970 in the 1.2.3 Hub dispatch on 2026-12-21.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196
- **Implementation:** assigned geometry worker
- **PR:** Hub integration pending

## Goal
Keep individual step heights by default. Allow a designer to choose a continuous incline per flight while keeping level turns and clear space overhead.

## Scope
- In: Detached local Y-up fits for separate closed rectangular tread and landing solids, closed straight extrusions with integral landings, existing triangular ramps and explicit conversion of regular, filled, axis-aligned flights. Match adjoining steps by shared edge, constant rise, run, width and base. Keep the bottom plane. Reject ambiguous conversion.
- Out: Arbitrary welded turns or curved stairs, general decomposition, padding, manual reconciliation, route clearance certification, UI and registration. Other rounds own these.

## Likely files
- src/scene/ac123/stairs.h and stairs.cpp
- tests/ac123/test_stairs.cpp

## Acceptance criteria
1. Default fitting preserves each tread and landing as a box, including straight, L and U layouts. Preserve a source wedge as a hull.
2. Only opt-in conversion replaces regular flights with outward convex hulls. Check slope endpoints, clear headroom, level landings and the empty inside of turns. Never fill below a raised base.
3. Reject invalid/open geometry, ambiguous branches, cancellation and exhausted limits without partial output. Repeat fits deterministically.
4. Existing unit tests and stress checks show no regressions.

## Tests and checks to run
- Independent stairs tests and review. Hub runs run_ac123_stairs_tests(), affected groups and editor on Windows and Linux, full CI and relevant physics/editor stress checks.
- Local fragment and whitespace checks.

## Risks and edge cases
Near-equal dimensions, disjoint components, nonfinite vertices, irregular flight starts, reversed travel, hull winding and budget fallback.

## Documentation to update
changelog.d/0942-stairs.md. Guidance and lessons belong to 0969.

## Outcome
Implemented the detached fitter and four independent tests. Review found an equal-size L landing was absorbed by the outgoing flight. The fix preserves level contact at flight entry, and the reviewer approved the revised test and code. An isolated Clang probe checked part types and counts in both modes for 0933 stair, stair-high, ramp, ramp-steep and separate L and U layouts (12 cases), including the two turn heights. Clang syntax checked the implementation and tests with 0932 headers. Hub still owns joined execution, stress, route checks, CI and publication.

A same-size lower approach with no level neighbor is geometrically indistinguishable from another regular step. Use a distinct landing footprint for that case. The fitter provides a geometry candidate only. Orchestration must reconcile manual parts and test protected space and routes before application.
