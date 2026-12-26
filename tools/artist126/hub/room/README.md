<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# First Unity room transfer

Use Python 3.11+ and the task 1157 generator in the joined checkout. Run controls from the root.

```powershell
py -B -m unittest discover -s tools/artist126/hub/room -v
```

The controls generate a real source room, then use synthetic receiver records in memory. They launch no editors. Before joining task 1157, set `ROOM126_TEST_FIXTURE` to the absolute path of that candidate's `a126_room_fixture.py` for these tests only.

Reserve an editor and GPU slot through the Hub before running the live check. Use a licensed Unity editor with graphics available, a pinned full Blendity binary that stays in the launched process, and a new directory outside all projects. Keep the executable digests and Git revision with the Hub's build record. Substitute the paths below.

```powershell
$probe = 'tools/artist126/hub/room/smoke.py'
$trial = 'D:/scratch/new-room-trial'
$sender = 'D:/build/Blendity-full.exe'
$unity = 'D:/unity/Editor/Unity.exe'
py -B $probe run $trial $sender $unity
py -B $probe verify $trial $sender $unity
```

The runner creates separate source, sender and Unity projects, embeds the checkout's bridge, and records the actual Unity PID. It withholds the sender's ceiling image, connects through PID-checked local discovery and captures the missing-map state. It then restores the image and starts a fresh sender against the same scene. The same Unity process reconnects. The second sender steps `perf frames`, selects Staircase, deletes it, waits for the Blockout and keeps sending. A missed capture fails the run. Increase `--frames` on a new trial if the edit arrived before the second observation. Logs, RGB captures and PNGs stay in the trial. The first capture and sender duration set a minimum frame budget before deletion. The probe checks imported meshes and maps across two updates and fails on a lost or replaced connection. It holds discovery in this Unity session without modifying EditorPrefs. On failure the runner gives its launched children a bounded opportunity to exit, then terminates and reaps remaining children by their own process handles.

Inspect the three JSON snapshots and the two actual/flat pairs. The camera looks straight up at the editable room from a fixed point. Each 128×128 frame must differ from its flat material control at 1,024 or more pixels by at least eight channel levels and show red-channel variation. The ceiling must stay unchanged after deletion. This narrow framing complements the fixture's 640×360 camera checks. The verifier compares imported submesh directions, UV counts, X bounds, owned mesh GUIDs, decoded RGBA samples and tracked stair descendants. It allows one mesh message for the rebuild, one delete, no extra sync and no new material or texture messages. The bridge's legacy counters omit handled extensions. Inspect the transport trace separately before claiming a minimal byte count.

The receipt binds build, bridge, probe, source and capture hashes. This checks accidental drift. Only credit captures witnessed from the reserved run. The connection ordinal is local to the trial. Keep these observations separate from task 007 JSONL events. Only instrumented sender and receiver events with real object aliases, revisions, transfer sizes and monotonic timestamps qualify for those measurements.

## Save and reopen without a sender (097)

Use a new path for each attempt. Reserve both Unity launches in the same Hub window. From the joined checkout, use the executable variables above and a pinned candidate including the Unity material name fix.

```powershell
$probe = 'tools/artist126/hub/room/smoke.py'
$trial = 'D:/blab/rooms126/trial-unity-persist-' + [guid]::NewGuid().ToString('N')
py -B $probe run $trial $sender $unity --frames 30000 --persist
py -B $probe verify $trial $sender $unity --persist
```

Without the flag, run keeps the original three captures and one Unity launch. Verify launches no editor and always checks the extra evidence for a marked trial. Explicit --persist rejects an ordinary trial. Use the original checkout for older receipts because they pin the probe digest.

After capture 2 the probe records the live scene, saves Assets/Room126.unity through Unity's scene-saving hook and saves assets. Once both senders and Unity exit successfully, the runner retains receipt.json and starts Unity again on the same scratch project with empty discovery preferences and Live Link held. It explicitly opens that scene without a sender or fixture imports. Review unity.log, offline.log, saved.json, reopened.json and offline-receipt.json alongside the original evidence. Compare all linked objects, hierarchy and local transforms (five decimal places) including inactive helpers, project scope, material and shader ownership, external material and texture IDs or embedded sharing patterns, mesh GUIDs, vertex positions, UV0, per-slot indices, assignments and main texture RGBA. Only process-local instance numbers may change. The baked room keeps its staircase. The editable staircase and descendants must stay deleted.

Keep failed trials intact. Missing offline evidence fails verification. A passing offline control suite alone earns no Unity acceptance. Reopen checks scene contents and does not repeat the live render comparisons.

## Native object IDs

Keep instance, instances and stairFamily as JSON integers. Unity 2022.3
uses signed 32-bit instance IDs. Starting with UNITY_6000_5_OR_NEWER the
probe writes EntityId.ToULong as an unsigned 64-bit integer. Read the
original JSON with Python's integer decoder. A float conversion can merge
different objects. IDs are local to the running editor. After reopening,
compare persistent scene and mesh ownership separately.

For offline compatibility checks stage smoke.prepare and the four-editor
adapter in separate disposable directories. Compile package Runtime, then
Editor referencing Runtime, then each staged Assets/Editor separately
referencing both assemblies. Use the target editor's Managed/UnityEngine
UnityEngine and UnityEditor DLLs and NetStandard/ref/2.1.0/netstandard.dll.
Define UNITY_EDITOR and UNITY_2022_3_OR_NEWER. For 6000.6.7f1 also define
UNITY_2023_1_OR_NEWER and the 6000.0, 6000.5 and 6000.6 OR_NEWER symbols.
Run both the room controls above and the shared identity tests with
`py -B -m unittest discover -s tests/artist126/unity1375`.

Compilation against 2022.3.22f1 and 6000.6.7f1 does not verify native
JsonUtility serialization. In a reserved editor run compare the emitted
integers with native IDs, including the deleted staircase and its helpers.
