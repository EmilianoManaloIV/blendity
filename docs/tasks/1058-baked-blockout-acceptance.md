# 1058: Baked Blockout acceptance

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Independently test intact, edited, combined and source-free meshes with two labeled groups and an excluded room. Include sensor-only transfer, transforms and duplicate floors.

## Scope

Own Baked Blockout acceptance within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1026, 1033, 1034, 1041. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tests/vg124/baked/
- tools/vg124/baked.py
- tests/vg124/test_1058.cpp
- docs/tasks/1058-baked-blockout-acceptance.md
- changelog.d/1058-baked-blockout-acceptance.md

## Acceptance criteria

1. Compare geometry hashes, topology, UVs, materials, original collider IDs and Undo before and after. Verify group-only changes, clear and restore on reconnect and manual fallback for leaks.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Verification design

Use 1009 mansion and floors. Independently reconstruct solid occupancy and exterior reachability
with portal and window handling. Pin A/C/D membership and B-only alarm. Drive actual editor
Bake and retained-source rejection, regeneration with stale and current tokens, scene round trip,
Undo/Redo, transformed owners and vg1 clear/replay. Compare a nonempty mesh and collider
baseline at each boundary. Keep automatic recovery separate from manual box assignment.
Hub runs the joined Windows and Linux groups plus editor. Independent code-reviewer checks
the tested diff and identifies remaining dependencies.

### Independent fixture evidence

Run `py -3 -B tools/vg124/baked.py --fixtures tests/fixtures/vg124` against the joined fixtures.
The oracle partitions space at the source cuboid edges and compares face-connected empty cells
with the target room boxes. Raw mansion A and B connect through the doorway and raw D reaches the
exterior through the high window. Capping D's authored window isolates other damage. The combined
variant leaks A/B through the open door, and with a temporary A/B portal it still leaks A.
The edited roof variant leaks A/B/C. The intact, stripped and imported inputs enclose all four
target boxes with the temporary openings capped. The stacked floors have identical horizontal
footprints and separate enclosed volumes. The independent point-sample oracle reproduces eight
mansion and four floor transitions and all four fade traces.

Verified against the 1009 worktree fixture candidate `e73e3e6bd5cad9ebf94a31ff8150a95c2fefd2ba`.
These checks establish reference geometry and traces. Actual Bake, mesh/Undo invariants, recovery,
and vg1 connectivity require the joined native checks.

### Joined verification

Run `blendity_tests --group vg124_1058` and `--group editor` in isolated projects on Windows
and Linux. Registration comes from 1013, including the separately compiled baked helper.
The main test uses two actual Bake operations, 1030 retained-room recovery, 1035 Generate, 1032 map picking and splitting, and the 1034
regeneration preview. Commit with 1026, round-trip through 1014 and duplicate through 1020.
Feed the 1041 sender's analytic-only output to the 1011 receiver, with no AC2 snapshot.
This tests the sender and receiver state machines in process. Socket delivery and engine-side
effects require the separate bridge journeys.
