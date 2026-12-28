# 1266: Live Link Recovery controls

- **Status:** in review
- **Authorization:** Hub wiring.json, 1.2.6 assets and deletion rounds 033–040
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0230, persistent scene identity and negotiated operations
- **Implementation:** recoverywire
- **PR:** Hub integration pending

## Goal

Choose a project deletion policy and Recovery retention, inspect managed assets and resolve verified local removals without granting authority to legacy peers.

## Scope

Topic hunks in src/editor/editor.h, livelink_window.cpp and livelink.h/.cpp, supporting src/editor/artist126/recoverywire headers, tests/artist126/recoverywire and changelog.d. Connect the completed native inventory and serialized storage dispatch to the editor. Receiver transactions and revision allocation belong to their producers. Never infer committed identity events from a missing sender object or cache eviction.

## Likely files

Editor::draw_recovery, Editor::asset_sync_complete, Link::recovery_ready and Link::Impl::compare. Focused tests in tests/artist126/recoverywire/a126_recoverywire_test.cpp.

## Acceptance criteria

1. Offer Protected Sync, Two-way sync and Automatic restore through project settings, show retention and allow changes. Preserve read-only guards and existing lighting controls.
2. Require exactly one connected session on the selected application card, with a matching live persistent identity, Recovery capability, current identity and branch authority and completed inventory. Reject corrupt journals. Revalidate before action and discard stale bindings. Queue maintenance and assets status, preview, apply and restore through the existing storage service. No native adapter means no new destructive operation.
3. Observe verified removals, requery on click and require matching policy, event and revision. Keep native effects and checkpoints under the endpoint transaction.
4. Retire active, queued and deferred animation jobs naming deleted roots or targets, preserving unrelated jobs, legacy deletion and mesh cancellation.

## Tests and checks to run

Focused C++17 syntax and isolated CPU fixtures for binding, retirement, settings and ledgers. Hub verifies headless UI interactions, reopen, threaded sender and live receiver behavior on joined builds. No broad build or installation.

## Risks and edge cases

Recheck exact event and branch before native writes. Reject paused peers, duplicate identities, expired storage handles and invalid journals. A deleted child can invalidate an animation rooted at a surviving parent.

## Documentation to update

changelog.d/1266-recovery-controls.md and the Hub sample for adapter implementers.

## Outcome

The sender and window passed isolated Windows C++17 syntax checks with the components and probes headers from their producer branches. The asset, deletion and settings suites passed 903 checks in an isolated runner. Five independent Recovery tests passed 103 checks. No receiver on this base provides the native adapter. Live transactions, source Undo and interactive acceptance remain with Hub.
