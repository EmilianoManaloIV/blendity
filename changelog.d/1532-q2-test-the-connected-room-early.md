## 2026-12-28 (round 1532): Check a connected room in Unity

**Asked:** Catch duplicated linked meshes and lost bindings after a wall edit and a platform change.

**Added (task 1532)**
- A disposable room trial combines two box rooms with a doorway, widens a shared wall and switches from desktop to standalone VR. The Unity probe compares both live snapshots, tests the opening and counts the source assets.

**Checked:** Fourteen offline controls and the mocked launcher registration check passed. The trial compares each imported triangle to C5 face corners and rejects collapsed UVs and conflicting asset identities. The paired Unity run and joined C++ checks await a Hub slot.

<!-- tools/README.md -->
append:
## Connected Unity room trial (round 1532)

Run the connected room trial from a joined verification checkout with `py -B tools/verification/connected_room127.py NEW_DIRECTORY TESTS_EXE SENDER_EXE UNITY_EXE`. Use an absolute scratch path without spaces outside projects, a Hub slot with `ROOM126_SLOT_END` and the verification-only sender hook in `tools/artist126/hub/paired/sender/README.md`. Keep both captures, input stages, logs and receipt.
