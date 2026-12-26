# 1324: Use saved scene identity in the Unreal persistence trial

- **Status:** in review
- **Authorization:** Hub assignment 1324 under approved 1.2.6 task 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086, existing production identity and bake guards
- **Implementation:** identity1324 with sequential independent testing and review
- **PR:** Hub integration pending

## Goal

UE P2 passed live checks but Lobby.log line 1989 refused to bake a temporary source. Exercise the real opt-in on the disposable sender copy.

## Scope

Unreal persistence harness only, plus a default-off shared sender command. No changes to editor, bridge, canonical fixtures, other trials or saved projects.

## Likely files

- tools/artist126/hub/room/smoke.py
- tools/artist126/hub/room_unreal/room126.py, README.md and focused Python tests
- changelog.d/1324-unreal-identity.md

## Acceptance criteria

1. Only Unreal persistence enables identity via livelink identity enable after opening room.scene and before starting Live Link on sender zero. Reconnect opens the same copy without enabling again. Keep default commands and timing.
2. Require a fresh sender copy and exactly one generated room.scene.ll125/identity regular file containing 32 lowercase hex bytes. Reject links, malformed, missing or changed markers. Record evidence after the first sender and require the same identity after reconnect and in independent verification.
3. Match source and restored sender to staged fixture hashes with only that sender metadata allowed. Reject extra files or source edits. Preserve live-only verification of persistent runs and all bake and offline gates.

## Tests and checks to run

Offline command and file controls, mocked cold reopen, Unreal and shared Python suites, fragment and whitespace checks. No native launches or performance workload.

## Risks and edge cases

The canonical verifier checks known files only. Do not accept pre-seeded metadata or let a replacement identity pass on replay. A marker alone cannot establish a successful bake.

## Documentation to update

Unreal trial README and round fragment.

## Outcome

Independent testing passed seven focused controls. Local suites passed 37 Unreal and 18 shared room tests. Independent read-only review approved. P2 replay passed live and failed persistence on the missing marker. Editor startup creates an empty Assets/Scenes directory (src/editor/editor.cpp line 184), allowed only on the running sender with no extra files. Hub retains fresh native bake and offline reopen verification.
