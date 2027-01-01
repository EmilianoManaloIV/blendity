# 1476: Classify duplicates

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L2 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0212 and ADR 0221
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Reconcile one observed native mesh against the current active delivery without touching any placement or deleting data.

## Scope
- In scope for L2 is the behavior below. Dependencies include C2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/link_duplicates.h and .cpp, tests/test_link_duplicates.cpp, this spec and its fragment. Hub owns registration. Bridges own native receipts, reference checks and applying quarantine.

## Acceptance criteria
1. Distinguish a replayed delivery from an intentional copy or manual asset. Quarantine only proven generated duplicates. Leave uncertain ownership for review.
2. Require two independently verified generated resources, distinct native identities, matching C2 binding and mesh at the same LOD, the same positive revision and delivery, and proof the extra resource is unchanged and unused.
3. Preserve the active resource, manual assets, intentional copies and other placements. Review conflicting, stale or incomplete evidence. Repeated reconciliation must never request a second move of a quarantined resource.

## Tests and checks to run
Run tests_link_duplicates and editor on Windows and Linux in Hub slots with scratch project and trash. Check the fragment. No geometry changes or stress sections.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1476-l2-classify-duplicates.md

## Outcome
Implemented link_duplicates::reconcile against C2 link_identity::keys. Four tests in tests_link_duplicates cover replay and quarantine, preserved copies, conflicting evidence and reference checks. Local py tools/dev/changelog.py check passed. Hub registration, combined builds, execution, independent review and bridge application remain pending under the shared resource schedule.
