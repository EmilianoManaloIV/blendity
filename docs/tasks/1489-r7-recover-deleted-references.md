# 1489: Recover deleted references

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R7 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0221 for revision barriers and ADR 0223 for scoped project settings
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Recover deleted references as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for R7 is the behavior below. Dependencies include R6, C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/reference_recovery.h and .cpp, tests/test_reference_recovery.cpp and the matching fragment. Hub owns registration, editor controls and shared wiring.

## Acceptance criteria
1. Test automatic removal with seven-day configurable recovery, keep missing, and review first. Restore once without sending anything back.
2. Consume confirmed R6 deletions only. Read C3 reference_deletion and reference_retention_days at removal. Keep and review retain the placement until an explicit decision.
3. Retain the R4 reference geometry, world matrix and scoped identity separately from active references across reload. Expire at the exact configured day boundary. Restore a missing one-way reference once. Never overwrite a newer placement or consume a stale review decision.
4. Fail closed on invalid storage, stale input and repeated operations. Preserve unrelated data.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1489-r7-recover-deleted-references.md

## Outcome
Implemented reference_recovery::Store in src/scene/reference_recovery.cpp. The cache stores R2 geometry under the placement and R4 deletion revision. A restored object remains marked missing until the engine returns or the user explicitly removes it. Retention starts at removal. Zero days permits no recovery.

tests/test_reference_recovery.cpp, tests_reference_recovery covers the R6 confirmed path, default and custom expiry, reload from an R4 checkpoint, exclusion from R5 outbound inventory, review and keep, stale actions, storage errors, damaged bytes and subtree protection. The Hub owns joined builds and registration, editor policy controls, scene checkpoint persistence, U6 binding, expiry scheduling and independent verification. No build or native run was assigned to R7. Static producer-interface checks and py tools/dev/changelog.py check passed in the R7 worktree.

### Review repair 2
The R4 scene checkpoint now stores review, missing or the selected removal deadline alongside the deletion revision and object ID. A live restore leaves the immutable detached geometry available to the saved scene until expiry. Keep changes the checkpoint even without an object-count change. A manual removal stages geometry from the attached placement, with zero days selecting no recoverable file. Live cleanup cannot use an unsaved newer revision as evidence that the saved copy can be purged.

Added tests in tests/test_reference_apply_session.cpp for failed scene replacement, discard, review, keep, retry, save and one-shot reload. tests/test_reference_recovery.cpp also covers an unsaved zero-day removal followed by a newer source update. Joined execution awaits a Hub slot.
