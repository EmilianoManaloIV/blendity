# 1528: Connect Recovery

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Recovery as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U6 is the behavior below. Dependencies include U1, H7, L5, L7, R7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_recovery.h and .cpp, tests/test_hub_recovery_page.cpp, with shared registration coordinated by the hub.

## Acceptance criteria
1. Separate project recovery, mesh history and deleted references. Show revision, size, status and destination before restore or download.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Exercise U1 section switching, L4 metadata and L7 export with no overwrite, stale R7 restore refusal, and H7 missing scenes in scratch. Use H6 for separate backup copies and H7 for explicit project choices. Show destinations before confirmation. The host supplies serialized L7 and R7 transactions under ADR 0221, with no editor or sync startup. H7 owns tests/test_hub_recovery.cpp. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1528-u6-connect-recovery.md

## Outcome
Local candidate on 5e67f8624. src/editor/hub_recovery_page.cpp implements the U1 recovery_page factory. H7 inspect/recover and H6 restore_backup run on workers. Mesh history uses L4 list and L7 history_download/HistoryRestore::apply. R7 Store::list, bytes and restore recheck a selected copy. Host supplies scoped transactions via bind_recovery and holds exclusive cache access. Closed scenes use U1 reference transactions. Mesh history defers live work until connected editor confirmation.

tests/test_hub_recovery_page.cpp run_hub_recovery_page_tests covers missing scenes and cancellation, separate H6 copies, binary downloads without replacement, stale mesh history and expired references. Static producer header comparison and py tools/dev/changelog.py check passed (471 fragments). No build slot assigned. Joined Windows/Linux tests, independent review, registration, native dialogs and transaction wiring remain with Hub.


## Approved repair for review finding 3

The selected revision and restore mode go from mesh_actions through a process-local MeshReview into the original project and scene. Only a successful dispatch for that exact scene in the current editor publishes the request. Refuse a different installation before launching and explain how to select the revision there. The delivery worker verifies the saved scene digest before staging. The p127_hub_open recording launcher checks external refusal, mismatched selection and ordinary handoff. The p127_hub_recovery_page fixture checks a blocked open followed by a normal open. The Live Link panel requires confirmation on the matching source and one paired managed history127 receiver. Link::review_mesh reserves a fresh revision. history_session::Delivery uses L7 under the cache lock and stages a verified GLB and optional source before sending. Link::Impl::pump_restore checks the active peer, scope, source and native receipt before replacing source meshes. Review pauses comparison until resume. Engine-only holds geometry until a changed mesh stamp. The gates live with the current connection. Disconnect or uncertain application requires reconciliation. No cross-process rollback guarantee.

Retain all independent cases. The additional p127_hub_recovery_page test exercises all three factory requests, disconnected refusal and a paired loopback receipt. Run joined with L7 receiver changes and U1 closed-scene tests. Static checks only until a slot is assigned.
