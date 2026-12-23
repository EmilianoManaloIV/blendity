# 1042: Unity editor bridge

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Map stable owner and part IDs to generated trigger relays, group definitions and local profile bindings. Support update, save and explicit runtime persistence.

## Scope

Own Unity editor bridge within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1043. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/unity/com.blendity.livelink/Editor/
- bridges/unity/com.blendity.livelink/Tests/Editor/
- bridges/unity/README.md
- tests/vg124/test_1042.cpp
- docs/tasks/1042-unity-editor-bridge.md
- changelog.d/1042-unity-editor-bridge.md

## Acceptance criteria

1. Unity built-in and URP can refresh and reopen without duplicate objects, changed project settings, lost user callbacks or missing manually authored components.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and verification

Use one persistent runtime component per decimal group ID under the link root.
Reassemble ordered vg1 chunks before resolving generated AC2 triggers against the
installed source or creating owner-local analytic triggers. Retire stale groups
without removing project bindings. Keep previews disabled for players until the
user chooses Persist Volume Groups and saves. Recheck chunk loss, duplicate IDs,
source replacement, callback retention, reconnect and analytic transforms with
EditMode fixtures. Hub coordinates independent review and joined engine runs.

## Joined package check

Use tools/unity_meta.py for every new Editor, Runtime and test asset. Verify path-derived identifiers, exact importer metadata and the complete bridge job on the updated package.
