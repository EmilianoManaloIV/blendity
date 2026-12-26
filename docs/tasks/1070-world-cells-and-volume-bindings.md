# 1070: World cells and volume bindings

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1070 at 439a18a3
- **Requirements:** R-05, R-06, R-10, R-11, Q-03 through Q-06
- **Decisions:** ADR 0208, 0209, 0218
- **Implementation:** contract worker 1070
- **PR:** Hub integration

## Goal
Keep a shared sensor resident across scope changes and require trusted local opt-in for every effect.

## Scope
Typed room, collection and streaming cell IDs, typed shared references, staged replacement and unload,
and eligibility for already verified VG1 effects. Render, filter and GI dependencies are opaque references
(R-05/10/11). Preserve existing file and wire formats (R-06). No editor edits or undo entries (Q-05),
transport, scheduling, engine actions or persistence changes.

## Likely files
src/scene/ll125/ll125_cells.{h,cpp}, tests/ll125/test_1070.cpp and documentation below.

## Acceptance criteria
1. Two scopes share one sensor. Unloading either preserves the other until last release.
2. Typed IDs cannot alias. Reject invalid, duplicate and stale updates without changing committed counts.
3. Loading and unloading retain prior data until commit. Cancellation restores prior residency and
   reconnect can rebuild from complete snapshots.
4. Missing, disabled, mismatched or unsupported local bindings stay inert. Match exact effective VG1
   profile details and group, with no mutation of local settings.

## Tests and checks to run
Q-03 CPU fixtures for all criteria, fragment and whitespace checks. Hub runs joined Windows/Linux,
editor, Volume Group and responsiveness stress and CI. Bound updates and avoid scene scans (Q-04/06).

## Risks and edge cases
Late completion after cancellation, same numeric ID across kinds, profile changes under a reused key.

## Documentation to update
docs/decisions/0218-ll125-cells.md and changelog.d/1070-world-cells-and-volume-bindings.md.

## Outcome
Independent test engineer supplied four cases. ADR 0209 sample checked with PowerShell. Hub native runs, review return and integration tracked in the Hub handoff.
