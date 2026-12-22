# 0943: Simplify compound collider proposals without closing passages

- **Status:** approved
- **Authorization:** owner approved the 1.2.3 plan, row 0943, through Hub on 2026-12-21.
- **Requirements:** R-01, R-02, R-03, R-08, Q-01, Q-03
- **Decisions:** ADR 0196 and the 0932 model contract
- **Implementation:** assigned geometry worker
- **PR:** Hub integration pending

## Goal
Reduce the cost of a detached collider fit while preserving every existing opening.

## Scope
- In scope are equivalent shapes, provable containment and exact rectangular unions in local metres. Use zero additional error and zero added occupancy, even for narrow unmarked gaps.
- Initial clearance checks, approximate refitting, installation, ID allocation and registration belong to other tasks.

## Likely files
- src/scene/ac123/merge.h and merge.cpp
- tests/ac123/test_merge.cpp

## Acceptance criteria
1. Validate every part and unique ID before reduction. Preserve manual and locked parts and distinct collision settings.
2. Remove redundant automatic duplicates and contained boxes before merging adjacent or overlapping boxes. Return deterministic survivors independent of input order.
3. Keep gaps and stepped profiles open. Refuse uncertain unions including unrepresentable bounds.
4. Accept reducible proposals exceeding 64 parts. For invalid limits or unattainable budgets return an explanation and no partial output. Avoid claiming a global minimum from greedy reduction.
5. Existing unit tests and stress checks show no regressions.

## Tests and checks to run
- Unit tests under run_ac123_merge_tests, then registered group and editor on Windows and Linux through Hub and full suite in CI.
- Hub stress replay of building and over-budget fits, including passage checks.

## Risks and edge cases
Floating-point rounding can erase small gaps. Restrict unions to exact axis-aligned boxes. Keep unsupported containment intact. Bound work on large proposals.

## Documentation to update
- changelog.d/0943-merge.md

## Outcome
Implemented deterministic ID-ordered reduction with a 4096-input cap and 20 million pair checks.
Independent testing supplied six cases including 120 permutations. Review identified equivalent
opposite quaternion signs, now handled with a regression check. Clang syntax checks and a separate
20,000-case exact fraction endpoint comparison passed. The isolated test syntax check used one
shared math header via stdin. Hub still needs to register and run ac123_merge, editor, stress and CI
on the integrated revision. No runtime clearance or release claim.
