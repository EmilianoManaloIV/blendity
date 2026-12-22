# 0938: Rotated primitives

- **Status:** in review
- **Authorization:** Owner approved 0932 through 0970 on 2026-12-21 through Hub dispatch.
- **Requirements:** Auto Colliders 1.2.3 row 0938
- **Decisions:** none needed
- **Implementation:** assigned geometry worker
- **PR:** Hub integration pending

## Goal
Fit collision around sloping and diagonal point sets without forcing box and capsule axes onto the world grid.

## Scope
- In scope are deterministic local primitive candidates for 0958 using 0932.
- Selection, mesh sampling, transforms into owner space, registration and publication belong to other rounds.

## Likely files
- src/scene/ac123/oriented.h and oriented.cpp
- tests/ac123/test_oriented.cpp

## Acceptance criteria
1. A sloped rectangular solid and its reflected copy get tight enclosing boxes. A diagonal rod gets an enclosing Y-axis capsule rotated into place. A sphere encloses its samples.
2. Reordering input including equal and nearly equal extents gives identical results. Return a proper rotation after reflection.
3. Apply nonnegative padding once. Reject invalid input without changing output.
4. Hub checks affected groups and stress for regressions.

## Tests and checks to run
- Independent tests in run_ac123_oriented_tests, static checks here, Windows and Linux units plus editor stress on Hub.

## Risks and edge cases
Repeated eigenvalues can hide box edges. Compare geometric frames too. Bounds are conservative estimates without a global volume guarantee. Reject zero-volume unpadded candidates.

## Documentation to update
- changelog.d/0938-oriented.md

## Outcome
Independent test cases passed in an isolated assertion harness with the live 0932 model. A separate probe checked 300 fits and reversed inputs. Hub owns joined build, suite, stress and CI evidence.
