# 1055: Packaged gameplay verification

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Build standalone Unity, packaged Unreal and exported Godot samples. Exercise baked resources with Blendity closed. Test Blender save and reopen separately.

## Scope

Own Packaged gameplay verification within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1042, 1044, 1046, 1049, 1050. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tools/vg124/packaged/
- tests/vg124/test_1055.cpp
- docs/tasks/1055-packaged-gameplay-verification.md
- changelog.d/1055-packaged-gameplay-verification.md

## Acceptance criteria

1. Persist IDs, handlers and profiles through update, restart and offline load. Verify callbacks and weights in each game, including intentionally unbound actions. Log unavailable pipelines individually.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Verification design

Use 1009 lobby and two vg1 updates retaining group 100 and three effect IDs.
A trusted Hub configuration supplies editor build and player argv for each isolated
sample. Check bake metadata, two fresh offline launches of the same artifact,
ordered bound Enter and Exit calls, silent unbound key, and every weight within
0.0001. Check Blender metadata in separate save and reopen processes. Reject
missing or stale output, wrong IDs and duplicate callbacks. Exercise orchestration
with disposable subprocesses separately from Hub-only engine acceptance.

## Evidence and review

The independent code reviewer approved the runner and follow-up sidecar hashes,
manifest test and Unreal staging. Four Python tests and a separate 17-case
subprocess suite passed. Blender 5.2.2 reopened the saved metadata in a new
process. Godot 4.7.2 loaded the saved scene twice headlessly and matched
both callbacks and all weights. See the [run instructions](../../tools/vg124/packaged/README.md).
Joined native tests and all three packaged game runs require Hub resources.

The companion exports resolved fields. Verify all trigger defaults, authored gain and remaining audio defaults after the round trip. Verify that the source catalog stays unchanged.

## Unreal scratch map verification

The hub reproduced a UE 5.8.4 save failure when the packaged probe tried to reuse the engine Entry map. Start in a fresh copied project, verify its identity and reject dirty maps before creating a blank nonpartitioned level for the two bakes. Keep map creation confined to that unattended probe. Verify profile persistence and the single bound trigger crossing after cooking, then repeat without editor input.
