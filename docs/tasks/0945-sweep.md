# 0945: Avatar sweeps

- **Status:** in review
- **Authorization:** owner approval of the 1.2.3 Auto Colliders plan on 2026-12-21, dispatch row 0945
- **Requirements:** R-01, Q-01, Q-03
- **Decisions:** ADR 0196, shared model 0932
- **Implementation:** geometry task
- **PR:** Hub integration pending

## Goal
Show where an upright player first loses clearance on a proposed route.

## Scope
Check fitted world obstacles and explicit capsule bottom waypoints. Navigation supplies support and identifies vertical step transitions. Exclude walking supports. No controller simulation or generation of walkable paths.

## Likely files
- src/scene/ac123/sweep.h and sweep.cpp
- tests/ac123/test_sweep.cpp

## Acceptance criteria
1. Report minimum raw and reserved gap, penetration, first blocker and snag position across continuous segments, including endpoints and narrow turns. Triggers report physical contact separately.
2. At radius 300 mm and reserve 20 mm classify 639/640/641 mm doors as blocked/caution/clear. Repeat with 10 mm fitted padding and 659/660/661 mm openings.
3. Report overhead headroom, maximum step, drop and slope. Accept movement limits at equality. Invalid or unresolved inputs return unknown.

## Tests and checks to run
Hub runs ac123_sweep and editor on Windows and Linux, full CI, fixture and Play comparisons. No changed mesh stress paths.

## Risks and edge cases
Thin beams between endpoints, rotated convex parts, invalid numbers and repeated waypoints. Predictions cannot prove controller traversal.

## Documentation to update
changelog.d/0945-sweep.md with architecture entry.

## Outcome
Independent script checks confirmed both doorway bands, beam and turn snag positions and the slope boundary. The test engineer identified a low beam reported as unrestricted. The revised sweep starts its overhead search at the lower cap and uses a closed form on level routes. Independent source review found no blocking issues. Added a vertical lift case for the general overhead search. Native execution, integration with navigation, Play and CI remain pending Hub checks.
