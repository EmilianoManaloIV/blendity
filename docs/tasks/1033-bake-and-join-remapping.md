# 1033: Bake and join remapping

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Carry memberships through supported Bake, Unbake, rebake, duplication, live Blockout join and general mesh join. Capture owner maps before removal. Keep existing geometry rules.

## Scope

Own Bake and join remapping within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1014, 1030. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/remap.h
- src/editor/vg124/remap.cpp
- src/editor/blockout_editor.cpp
- src/editor/blockout_join.cpp
- src/editor/object_ops.cpp
- tests/vg124/test_1033.cpp
- docs/tasks/1033-bake-and-join-remapping.md
- changelog.d/1033-bake-and-join-remapping.md

## Acceptance criteria

1. Check transformed parents and negative scale. Refused joins change nothing. Lost identity becomes a repair prompt. Combining volumes alone never invokes a geometry join.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification decisions

Capture affected owner frames before scale folding or removal. After successful joins rebase analytic boxes and hulls into surviving frames, preserving member IDs and group order. Never transfer trigger parts between colliders. Bake promotes analytic members from hidden branches to the baked owner with a reversible `vg-bake:<piece ID>:vg-bake:<holder ID>:` prefix on provenance. Unbake restores only verified descendants. Warn on missing identity or unusable transforms. Duplication uses the common 1014 copy path and its owner map.

Compare full world matrices across mirrored, rotated parents, Bake, Unbake, rebake and joins. Check shared and disabled memberships, missing sources, trigger identity, empty scenes and refusal without mutation. The Hub runs joined editor, duplicate, save and Undo scenarios. Independent reviewer per METHOD.


The two IDs follow the consecutive tags handled by the scene copy code. Restore checks both IDs and ancestry, including on copies. Capture moving leaves before each reparent. Disable a previously inactive membership if the join would otherwise activate it. Delete nested mesh selections through the existing batch API.

Eight focused tests include a rotated door leaf under nonuniform scale, an inactive child branch, confirmed and refused operations, copied baked pieces and repair diagnostics. C++17 syntax passed against the shared headers. Hub execution remains pending.
