# 0936: Auto Collider mesh analysis

- **Status:** in review
- **Authorization:** owner approved the 1.2.3 plan on 2026-12-21, row 0936
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196
- **Implementation:** task chat for geometry
- **PR:** Hub integration pending

## Goal
Give fitting a reliable local surface classification before it assigns solid interiors.

## Scope
Consume one evaluated 0932 snapshot. Keep source face indices. No evaluation, fitting, repair, world conversion or editor changes.

## Likely files
- src/scene/ac123/input.h and input.cpp
- tests/ac123/test_input.cpp

## Acceptance criteria
1. Closed consistently oriented components report watertightness, handle count and containment depth independent of global winding. Odd depth identifies cavities.
2. Open sheets report boundary loops and cannot authorize a solid. Flag thin closed shells by a volume to area thickness estimate at or below 1 mm.
3. Invalid arrays, nonfinite coordinates, collapsed triangles, inconsistent winding, pinches and nonmanifold edges never authorize interiors.
4. Accept separated surfaces with overlapping bounds. Reject real crossings, self intersections and unresolved contact.
5. Respect cancellation and work and memory limits without publishing partial solids.

## Tests and checks to run
Run input tests and editor on Windows and Linux through Hub, editor and curved stress and full CI via Hub. Check fragments locally.

## Risks and edge cases
Concave faces require triangulation. Close parallel surfaces and numeric uncertainty must fail conservatively. Triangle pair checks need pruning and bounded work.

## Documentation to update
changelog.d/0936-input.md with architecture entry.

## Outcome
Independent test engineer added ten cases and checked fixture topology and thickness by script. Clang C++17 syntax checks against 0932 and fragment checks passed. Review fixes rebase triangulation, check both folded edge tips and test the 0932 coordinate cap. A float32 probe reproduced the translated notch area loss and recovered the signed double area of -10 after rebasing. Hub owns native ac123_input and editor runs, stress, CI and publication.
