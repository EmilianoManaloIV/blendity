# 0839: N-gon selection and edge marks

- **Status:** approved for dispatch
- **Authorization:** Owner request via Hub for hidden triangulation, whole flat face selection and quicker hard-edge and UV marking.
- **Requirements:** R-02, R-03, R-04
- **Decisions:** ADR 0186
- **Implementation:** 0839 worker, Hub verification and publication
- **PR:** pending

## Goal
Keep triangulation invisible during selection and make flat regions usable as a single selection for modeling and UV work.

## Scope
- In scope are the Edit cage, face selection, visible edge picking, and explicit hard/UV marks.
- Excludes topology changes, UV packing, and rewriting individual-face operators.

## Likely files
Editor selection, cage, menus and UV operations under src/editor, tests/test_modeling.cpp and the round fragment.

## Acceptance criteria
1. A selected flat same-material region hides internal diagonals. Clicking, boxing and entering N-gon mode select entire regions.
2. Mark and clear sharp and seam flags on the visible outline with independent and paired actions. Preserve topology and unrelated marks.
3. Ordinary triangle editing remains available outside N-gon mode.

## Tests and checks to run
Hub runs focused 0839, modeling, editor and GPU checks on Windows/Linux plus modifiers_ngon and editor stress, independent review and CI.

## Risks and edge cases
Preserve material boundaries, explicit edge selection, Undo and changed geometry. Avoid connecting faces through non-manifold edges.

## Documentation to update
ADR 0186 and changelog.d/0839-ngon-selection.md with README entry.

## Outcome
The Edit cage and face gestures now use the same region map. Separate Individual preferences start off for N-gon mode. Mesh > UV and the UV Editor expose Mark Sharp + Seam and Clear Sharp + Seam. Four modeling tests cover the cage, box, region inset, selection transitions, marks, Undo, materials and deformation. Static changelog, HCI and coverage checks passed during implementation. Joined native tests, device checks, independent review and CI remain with the Hub.

## Review follow-up
Require all corners to agree with the first face's plane, prevent transitive wrapping of curved surfaces, and rebuild hidden edges from the accepted groups. Normalize Edge selections before editing and after Select Coplanar. Add cylinder, shallow fold and Dissolve regressions.
