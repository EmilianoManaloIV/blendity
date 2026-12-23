# 1008: Volume Group contract

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** [draft #553](https://github.com/EmilianoManaloIV/blendity/pull/553) via Hub

## Goal

Define scene-scoped persistent group and member IDs, labels, source revisions, transforms, enabled flags, targets and profile references. Share example records.

## Scope

Own Volume Group contract within Data and runtime. Start inputs from none. Additional acceptance inputs from none. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/model.h
- src/scene/vg124/model.cpp
- docs/decisions/0208-volume-groups.md
- tests/vg124/test_1008.cpp
- docs/tasks/1008-volume-group-contract.md
- changelog.d/1008-volume-group-contract.md

## Acceptance criteria

1. Rename and reorder without ID changes. One shape can serve two groups. Missing references stay unresolved. Existing collider records remain byte compatible.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

Use a scene Model with separate Member and Group vectors, group member IDs and profile keys. Keep box and convex geometry owner-local. Collider references name a part or explicitly request all triggers. Validate unique nonzero identities and finite geometry separately from reference resolution. Test empty scenes, shared members, rename and reorder, dangling references, invalid records and lossless decimal IDs. The Hub verifies joined persistence and collider bytes. Independent review follows METHOD.

## Outcome

Eight independent model tests passed all 87 checks in a focused Windows MSVC C++17 executable. The Hub owns joined vg124_1008 and editor runs on Windows and Linux, old-scene reload, exact collider byte comparison and CI. Review evidence accompanies the candidate handoff.
