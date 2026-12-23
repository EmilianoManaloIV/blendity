# 1046: Godot editor bridge

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Bind Area3D shape identifiers to group resources. Persist only intended nodes. Support reconnect, clear, regeneration and local overrides.

## Scope

Own Godot editor bridge within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1047. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/godot/addons/blendity_livelink/link_applier.gd
- bridges/godot/addons/blendity_livelink/link_colliders.gd
- bridges/godot/addons/blendity_livelink/link_volumes.gd
- bridges/godot/addons/blendity_livelink/link_client.gd
- bridges/godot/addons/blendity_livelink/link_stream.gd
- bridges/godot/addons/blendity_livelink/link_discovery.gd
- bridges/godot/addons/blendity_livelink/plugin.cfg
- bridges/godot/volume_editor_test.gd
- bridges/godot/README.md
- tests/vg124/test_1046.cpp
- docs/tasks/1046-godot-editor-bridge.md
- changelog.d/1046-godot-editor-bridge.md

## Acceptance criteria

1. Save and reload a scene with renamed owners, trigger subsets and overlapping groups. No duplicates, missing resources or edits to unrelated nodes.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

Use a single persistent runtime child under the Live Link root, stable shape metadata
and decimal group keys. Stage contiguous vg1 chunks, resolve only matching AC2
trigger sources and reflect analytic local geometry across X. Retire affected
memberships on replacement, deletion or sync. Keep local runtime settings and
manual children. Discovery and plugin version are assigned by Hub.
Exercise overlapping trigger subsets, source mismatch, interrupted chunks,
analytic shapes and scene packing/reload through the real applier. Independent
test and review roles report evidence to Hub before joined acceptance.

## Verification record

Independent tester and reviewer checked the isolated candidate. Godot 4.7.2
headless passed volume_editor_test.gd (16 checks), ac123_test.gd (42 checks),
the 70-message smoke_test.gd replay and seven additional independent cases.
Regression coverage includes owner recreation during transfer, oversized
lines, duplicate identity keys and offline overlapping entry after reload.
Native vg124_1046, joined sender traffic and packaged export remain Hub gates.
