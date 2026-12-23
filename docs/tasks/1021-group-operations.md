# 1021: Group operations

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Implement create, label, add, remove, select all, split, merge, duplicate, lock, delete and bulk assign across unrelated owners.

## Scope

Own Group operations within Authoring. Start inputs from 1008. Additional acceptance inputs from 1014. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/commands.h
- src/editor/vg124/commands.cpp
- tests/vg124/test_1021.cpp
- docs/tasks/1021-group-operations.md
- changelog.d/1021-group-operations.md

## Acceptance criteria

1. One Undo per operation. Resolve name collisions and conflicting settings before merge. Removing a group keeps source shapes, parentage and unrelated memberships intact.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Authoring acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Command contract and focused fixtures

Use the published GroupCommand API with Model and ProfileCatalog. Each accepted edit
advances revision once. The editor caller records one snapshot for a changed result.
SelectAll returns resolved IDs without changing state. Reject missing groups, malformed
IDs, locked edits and conflicting merges atomically. Explicit target preference keeps
the target settings and overrides. Allocate fresh IDs, suffix colliding names, preserve
member objects and unrelated links. Split and duplicate inherit profile overrides.
Test an empty scene, mixed owners, shared membership, invalid bulk edits, a missing
member, lock/unlock, conflicting merges with and without explicit resolution,
duplicate/split and deletion. Hub verifies editor Undo and IO on joined inputs.

### Browser controls

1022 and 1026 delegate command controls to this module. Use five rows and
per-editor state. Use the Pick page selection for bulk edits. Mark a source
before merging into an active target. Show a separate confirmation to discard
conflicting settings. Commit once via volume_commit after a successful edit.
Verify the controls with the joined Browser, Pick and Undo adapters.

Deleted and merged IDs remain reserved as empty catalog binding maps. This
removes all overrides and uses the reservation keys preserved by scene IO
and checked by the copy allocator. Validate model identity before selection
and catalog structure before edits. Exercise imported deletion, merge,
ambiguous selection and mismatched profile IDs.
