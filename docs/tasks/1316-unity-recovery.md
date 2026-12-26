# 1316 Unity paired asset recovery

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 tasks 033–040 and Hub wiring 1316
- **Requirements:** 1188–1195, Unity destination
- **Decisions:** ADR 0211 and 0212, no new dependency
- **Implementation:** catalogunity
- **PR:** Hub integration pending

## Goal
Preserve local work and recover unused Unity outputs after an explicit retirement.

## Scope
Only Unity paired receiver and focused tests. Keep legacy behavior. No editor launches or real projects.

## Likely files
Unity package Editor/LiveLinkProject.cs, LiveLinkWorld.cs, LiveLinkClient.cs, recovery helpers and bridge tests.

## Acceptance criteria
1. Track receiver-created mesh assets by scope, owner, slot and native GUID under type folders. Never claim legacy assets.
2. Hold missing objects for local Restore or persistent per-owner Unlink. Allow automatic restore. Require separate two-way confirmation with current inventory and explicit local removal.
3. Only an explicit newer root operation releases ownership. Recheck references, local edits, scope and revision. Preserve asset and metadata in local Recovery outside imports. Restore without overwrite. Require local authority for expiry after configurable seven-day default.
4. Interrupt and reopen synthetic storage. Reject conflicts, stale sessions and partial inventories.

## Tests and checks to run
Focused CPU storage and policy checks, offline Unity reference compilation, fragment and diff checks. Hub owns Unity replay, live sender, saved-scene Undo, shared dependencies and joined tests.

## Risks and edge cases
Ambiguous GUIDs, shared references, changed metadata, incomplete snapshots, duplicate frames, clock rollback and partial writes must retain data. Transient or external resources have no disk retirement authority.

## Documentation to update
1316 fragment and Hub sample and return.

## Outcome
23 disposable storage checks and 7 offline Unity gate checks passed. Real editor, saved-scene and joined sender checks remain with Hub. Only new paired native meshes are eligible. The project setting controls retention and expiry is locally opt-in.
