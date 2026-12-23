# 1041: Live Link sender and status

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Send membership after the correct collider snapshots. Manage per-peer capabilities, pending members, generation changes, disable, retirement and reconnect. Show sent versus verified.

## Scope

Own Live Link sender and status within Transfer and engines. Start inputs from 1011. Additional acceptance inputs from 1014, 1020. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/sender.h
- src/editor/vg124/sender.cpp
- src/editor/livelink.cpp
- src/editor/livelink.h
- src/editor/livelink_window.cpp
- tests/vg124/test_1041.cpp
- docs/tasks/1041-live-link-sender-and-status.md
- changelog.d/1041-live-link-sender-and-status.md

## Acceptance criteria

1. Mix current and old clients. An interrupted set cannot leave stale actions or erase another group. Handle delayed offers, large groups, repeated records and missing acknowledgments.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification plan

Use one VolumeSender per connection. Observe the actual outgoing AC2 record, including unsupported retirements. Send vg1 after object and collider updates and before sync_end. Require active owners and matching trigger parts and revisions. Keep sequences through removal and suppress unchanged groups. Show queued sets and pending groups without claiming receiver verification. Resolve decimal profile IDs through ProfileCatalog and send only effective requests.

Exercise legacy and delayed offers, analytic and trigger members, replacement with unchanged source, missing and disabled owners, isolated retirement and restoration, chunking and reconnect. Independent test engineer and code reviewer follow implementation. Hub runs joined Live Link, editor and bridge checks.

## Candidate

The Live Link sender batches chunks on the connection queue and tracks group sequences independently. A shared comparison of model, catalog and active owners skips per-peer rebuilding on idle frames while allowing undo and same-revision edits. The scene identity supplied by the editor survives undo and changes on open. Retire previous groups before sending the new scene even if the IDs and payloads are identical. Cache each legacy greeting. Six native tests in tests/vg124/test_1041.cpp cover lifecycle, profiles, same-revision edits, inherited activity and interrupted sets. Native execution, real mixed-client streams, bridge behavior and performance remain Hub checks.
