# 1487: Prevent feedback

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R5 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0221, no new protocol or storage
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Keep engine placements and their generated collision local in Blendity while sending ordinary artist edits to connected engines.

## Scope
- In scope for R5 is the behavior below. R2 geometry is installed by R4. Use reference_apply::is_reference on the live owner, including scene clones. ADR 0221 governs paired root operations.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/reference_exclusion.{h,cpp}, outbound filtering in src/editor/livelink.cpp and tests/test_reference_exclusion.cpp. L1 owns mesh payload changes. Hub owns registration, R4 marker loading and filtering editor.cpp delete history before IDs lose their provenance.

## Acceptance criteria
1. Inspect outgoing full sync, updates, deletes, undo and reconnect. No engine reference or automatic collider derived from it returns to its origin.
2. Preserve existing project data and unaffected behavior. A same-name local object still syncs. Preserve full hierarchy identity validation and count only published objects on the wire.

## Tests and checks to run
Capture loopback sync and reconnect, edits, collider changes, delete and undo. Check ordinary traffic as a positive control and exercise hidden references. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1487-r5-prevent-feedback.md

## Outcome
Local candidate on 5e67f8624. The sender filters R4 markers and managed trigger children before capture and comparison. tests_reference_exclusion covers clone and incomplete inventories, loopback sync, transforms, collision, deletion, Undo and reconnect. git diff --check and py tools/dev/changelog.py check passed. No geometry operator changed, so geometry stress does not apply.

Hub integration remains required for R4 marker loading, registration, Editor::delete_selected before record_roots, and the independent ll125_edit_base walk in src/editor/ll125/ll125_session.cpp Sessions::refresh_edits. The last two call sites are outside R5 file ownership. Verify paired deletion while disconnected, replay after Undo and a negotiated edits peer on the joined build. Run reference_exclusion, livelink and editor on Windows and Linux under the Hub schedule. Native tests and independent review pending. Local only per owner.