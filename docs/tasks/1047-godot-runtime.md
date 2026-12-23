# 1047: Godot runtime

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Translate shape enter and exit signals to actor occupancy. Expose typed group signals, per-camera environment and local audio-bus adapters.

## Scope

Own Godot runtime within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1015, 1018, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/godot/addons/blendity_livelink/volumes/
- bridges/godot/volume_test.gd
- tests/vg124/test_1047.cpp
- docs/tasks/1047-godot-runtime.md
- changelog.d/1047-godot-runtime.md

## Acceptance criteria

1. Run an exported game without the editor. Verify teleports, local environment copies, correct signal order, sensor removal and scene unload.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification plan

Use the persisted Live Link root and shape metadata from 1046. Reduce Area3D body shape contacts by numeric group ID and logical actor at physics boundaries. Emit typed enter, stay, exit and cancellation signals. A missing last sensor cancels. Scene teardown restores owned channels. Match version-one effects by explicit local key and purpose. Duplicate camera environments only while active and use named project audio buses. Exercise two shapes, adjacent sensors, teleport, disabled or missing metadata, unload, local isolation and baseline restoration in volume_test.gd under headless Godot. Request exported and joined checks from Hub. Independent test engineer and reviewer follow implementation.

## Joined Freight receiver review

Untagged StaticBody3D architecture must not count as gameplay actors when it intersects a received trigger. Preserve AnimatableBody3D and other moving body fallbacks and honor an explicit blendity_actor group on a static body or ancestor. Check actual overlapping bodies in headless Godot and replay the transferred Freight scene to verify the 48 crossings.
