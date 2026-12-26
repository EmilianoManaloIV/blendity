# 1403 Combined Live Link verification

- **Status:** in review
- **Authorization:** Owner requested both draft PR updates and continuing integration.
- **Requirements:** R-05, R-06, R-11
- **Decisions:** ADR 0183 and 0213
- **Implementation:** Preserve 1.2.5 ancestry under the 1.2.6 draft.
- **PR:** #556

## Goal

Keep the 1.2.5 lightmap, material capture and mesh fixes alongside 1.2.6 recovery and identity handling. Keep 1.2.5 independently releasable.

## Scope

Reuse reviewed conflict resolutions from 1391 and 1392 and the remaining capture and atlas compatibility work from 1393. Retain later Unity ID and recovery changes.

## Tests and checks to run

Compile against both Unity API versions. Check UV0, atlas assignment, rollback, paired recovery and mesh export. Run the combined build and independent review before publication.

## Risks and edge cases

Preserve full-width keys, reject unowned atlas edits and keep triangle and UV ordering aligned.

## Documentation to update

Document the integration in the changelog and report remaining native checks in the draft.

## Outcome

Pending combined verification.
