# 1356 Preserve wall openings during collider edits

- **Status** in review
- **Authorization** Hub integration assignment 1356 under the approved 104-task Blendity 1.2.6 plan
- **Requirements** Auto Colliders, architectural clearance after manual edits
- **Decisions** No new ADR needed
- **Implementation** Assigned geometry integration worker
- **PR** #556 via Hub

## Goal

Three hosted #556 logs report a ready collider after widening a front panel across a passage with a detached rear wall. A permissive excess distance must never authorize sealing protected air.

## Scope

Keep usable detected openings on unpadded, proven box reconstructions. Preserve the pitched roof exception for conflicting samples. Leave explicit exclusions, route checks, stair choices, interfaces and regression assertions intact.

## Likely files

- `src/scene/ac123/fit.cpp` in candidate selection inside `fit`
- `tests/ac123/test_fit.cpp` in the detached rear wall test

## Acceptance criteria

1. Reproduce the original refusal failures at lines 72–76 and 478 against 3a89f6bd7. Keep the initial detached wall preview usable and preserve its opening through candidate selection.
2. Reject the blocking manual edit with no parts and an actionable protected error. Allow a safe edit. Preserve complete shell exclusion and reject a partial exclusion.
3. Keep existing pitched roofs, ramps, stairs and padded openings working.

## Tests and checks to run

Run focused CPU fit, angled and stair choice tests. Check the diff and changelog. Hub retains joined suites, stress and hosted verification.

## Risks and edge cases

A sampled gap may intersect a tilted surface. Rejecting every such fit would lose valid roof candidates. Ignoring every gap would allow later edits to block unrelated passages.

## Documentation to update

Add `changelog.d/1356-fit-openings.md` for the regression.

## Outcome

The isolated Windows Clang runner reproduced four failures in 649 checks on the base. All 649 existing checks passed after the correction.
Independent testing extended the same fixture to cover the side opening, upward extension, retained identity and capsule clearance. All 660 checks passed across 27 cases. Joined verification remains with Hub.
Independent review approved. The tests exercise pitched roofs and multiple clear openings separately. A mixed roof and doorway on the same candidate remains untested.
