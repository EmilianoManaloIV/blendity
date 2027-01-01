# 1532: Test the connected room early

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q2 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Test the connected room early as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for Q2 is the behavior below. Dependencies include B1, B8, L8, I8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- tools/verification/connected_room127.py, connected_room127/ConnectedRoom.cs, tests/test_connected_room127.cpp and tests/test_connected_room127.py. Hub registers tests_connected_room127 in p127_connected_room127. C5 owns room127, L8 owns interrupted replay.

## Acceptance criteria
1. Combine rooms, cut a doorway, edit a wall and change target platform. Verify one mesh per linked source and stable placements, materials, colliders and UVs in Unity.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Generate two adjacent B6 rooms in the C5 scene and reject an oversized opening before cutting both shells. Save desktop and standalone_vr via C3, widening the shared wall from 3 to 4 m. Compare two paired live Unity captures against C5 and each other, including the opening, object and asset identity, UVs and collider shapes. Reject stale or duplicate evidence. Native checks require the Hub slot and the verification-only pair_command.inc overlay. No kernel changes or stress sweep.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1532-q2-test-the-connected-room-early.md

## Outcome
Local candidate at 5e67f8624 plus Q2 files. tests/test_connected_room127.cpp uses B4/B6 Smart Combine and the C3 project store. tools/verification/connected_room127.py runs the stages against one Unity process. ConnectedRoom.cs checks both apertures, live ownership, the four C5 catalog entries and placement bindings. C5 IDs 10–15 must follow 10, and 20–21 must follow 20. L8 owns detached replay coverage.

Fourteen controls passed with PYTHONPATH pointing to the C5 tools/verification directory and py -B tests/test_connected_room127.py -v, including staging, project refusal, duplicate and stale observations and individual binding changes, repeated UV pairs and collinear UVs. The Q5 independent JoinedLaunchers.test_connected_room_launcher_selects_fixture_exporter passed using this launcher and verify/tests/test_main.cpp. py -B tools/dev/changelog.py check passed. Joined C++ and Unity remain unverified pending L1 canonical source routing, paired verification build and Hub slot. This checks saved target settings via C3. It does not exercise Inspector controls or claim texture delivery.

Review repair 2. ConnectedRoom.Inspect records local vertices and indices. connected_room127.mapped checks every triangle against room127.geometry and Mesh.uvs, including face boundaries and projected area. src/scene/export.cpp and Unity GlbReader.ReadPrimitive each invert V and mirror X. The second capture accounts for the 4/3 wall edit while retaining the original UVs. Offline controls include partial collapse, conflicting aliases and receiver reindexing. Native evidence still requires fresh captures.
