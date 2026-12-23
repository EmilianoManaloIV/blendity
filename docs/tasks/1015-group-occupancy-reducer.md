# 1015: Group occupancy reducer

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Aggregate unique actor and member contact pairs by group at fixed-step end. Queue deterministic Enter, Stay, Exit and cancellation records.

## Scope

Own Group occupancy reducer within Data and runtime. Start inputs from 1008. Additional acceptance inputs from 1009. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/events.h
- src/scene/vg124/events.cpp
- tests/vg124/test_1015.cpp
- docs/tasks/1015-group-occupancy-reducer.md
- changelog.d/1015-group-occupancy-reducer.md

## Acceptance criteria

1. A multi-collider actor crossing overlapping boxes receives one Enter and one final Exit. Test two actors, duplicate callbacks, teleport, unload and a real departure and return.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Fixed-step contract and verification

Use 1008 Event and a complete snapshot of live, resolved, enabled, filtered contacts from 1020.
Occupancy is per (group, logical actor, target). Distinct member IDs support one visit.
Order records by group, actor and target. Ignore zero IDs and unknown targets.
Accept step zero and allow gaps. Skip duplicate snapshots and snapshots older than the latest accepted
snapshot or teardown without changing occupancy.
Restoring emits Stay for present occupants and Cancel for lost occupants.
Explicit teardown cancels affected visits only, including last-member removal.
Allow teardown at the latest step or before sampling a newer step. Ignore older teardown.
A newer teardown still permits one snapshot at its step. Reset the clock on cancel_all.
Return a queue by value for deferred dispatch.
Use 1009 lobby ticks 0 through 7, duplicate contacts, same-step replacement,
two actors, independent camera, teleport out/back, partial unload, reset, invalid IDs,
stale steps, empty scene and deterministic order as focused regression cases.
Independent test-engineer and code-reviewer roles verify before Hub integration.

## Evidence

The Windows MSVC C++17 focused runner passed all 376 checks in seven cases
with the model header from 1008 revision 691e58cb. A separate scratch replay
derived duplicate contact snapshots from the seven 1009 JSON paths at e73e3e6b
and matched every expected Enter and Exit. Hub still owns the joined runtime,
registered vg124_1015 and editor groups, Linux and hosted checks.
