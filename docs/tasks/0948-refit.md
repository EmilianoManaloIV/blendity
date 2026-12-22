# 0948: Refit and locks

- **Status:** in review
- **Authorization:** Owner approved the 1.2.3 plan on 2026-12-21, row 0948.
- **Requirements:** Q-01, Q-03
- **Decisions:** none needed
- **Implementation:** assigned 0948 worker
- **PR:** Hub integration pending

## Goal
Widen a doorway while keeping a hand-adjusted floor and stable collider references.

## Scope
- Reconcile detached generated parts using persistent source face sets. Honor locks, manual edits, face exclusions and selection.
- Fitting geometry, saving provenance, Undo, clearance and applying previews belong to consumers.

## Likely files
- src/scene/ac123/refit.h and refit.cpp
- tests/ac123/test_refit.cpp

## Acceptance criteria
1. Reordered, uniquely corresponding parts retain IDs. Manual and locked parts retain their complete values.
2. Refit selected faces only and omit excluded generated faces. Refuse unsafe boundary crossings and unresolved protected edits atomically.
3. Split and merged automatic parts receive deterministic fresh IDs above the allocation floor. Reject overflow and invalid ownership.
4. Existing affected tests and stress checks show no regressions.

## Tests and checks to run
- Hub runs the refit group and editor on Windows and Linux, full CI and editor stress.
- Check the fragment and whitespace locally.

## Risks and edge cases
Lost or reused face identity can invalidate correspondence. Require persistent IDs and fail closed on ambiguous protected matches. Recheck clearance after reconciliation.

## Documentation to update
- changelog.d/0948-refit.md

## Outcome
Implemented detached face matching and atomic refusal. Independent static test review identified
missing assertions for orphan diagnostics, protected splits, generated exclusions and ID permutation.
Added those cases and corrected partial automatic exclusions after independent review.
Fragment validation passed. Hub still needs to run ac123_refit, editor, stress and CI on the joined revision.
The module requires callers to retain face provenance and recheck clearance before applying.
